
int bc_byte_class(const char *p, size_t n, char *mask) {
  if (!n || n > 1024) return 0;
  size_t end = 1;
  if (p[0] == '%') {
    if (n < 2 || p[1] == 'b' || p[1] == 'f' || (p[1] >= '0' && p[1] <= '9')) return 0;
    end = 2;
  } else if (p[0] == '[') {
    if (end < n && p[end] == '^') ++end;
    do {
      if (end >= n) return 0;
      if (p[end++] == '%' && end < n) ++end;
    } while (end < n && p[end] != ']');
    if (end >= n) return 0;
    ++end;
  } else if (p[0] != 0 && strchr("^$()*+-?", p[0])) return 0;
  for (int c = 0; c < 256; c++) {
    int result = p[0] == '['   ? matchbracketclass(c, p, p + end - 1)
                 : p[0] == '%' ? match_class(c, (unsigned char)p[1])
                               : p[0] == '.' || c == (unsigned char)p[0];
    mask[c] = (char)(result != 0);
  }
  return (int)end;
}

int bc_valid_utf8(const char *text, size_t length) {
  const char *end = text + length;
  while (text < end) {
    text = utf8_decode(text, NULL, 1);
    if (!text || text > end) return 0;
  }
  return 1;
}
static const luaL_Reg pure_routines[] = {{"byte", str_byte},
                                         {"char", str_char},
                                         {"find", str_find},
                                         {"format", str_format},
                                         {"len", str_len},
                                         {"lower", str_lower},
                                         {"rep", str_rep},
                                         {"reverse", str_reverse},
                                         {"sub", str_sub},
                                         {"upper", str_upper},
                                         {"pack", str_pack},
                                         {"unpack", str_unpack},
                                         {"packsize", str_packsize},
                                         {NULL, NULL},
                                         {"offset", byteoffset},
                                         {"codepoint", codepoint},
                                         {"char", utfchar},
                                         {"len", utflen},
                                         {NULL, NULL}};

const char *bc_pure_name(int id) {
  for (int j = 0; pure_routines[j].name; j++)
    if (id == j) return pure_routines[j].name;
  return "";
}
int bc_pure_id(int utf8, const char *name, size_t length) {
  int index = 0;
  if (utf8) {
    while (pure_routines[index].name)
      ++index;
    ++index;
  }
  for (; pure_routines[index].name; index++) {
    const char *match = pure_routines[index].name;
    if (strlen(match) == length && !memcmp(name, match, length)) return index;
  }
  return -1;
}

typedef struct {
  size_t budget;
  int id, count;
  const BCConstant *args;
} BCExec;

static void *bc_bounded_alloc(void *opaque, void *p, size_t old, size_t size) {
  BCExec *work = opaque;
  if (!size) {
    free(p);
    return NULL;
  }
  if (!p) old = 0;
  if (size > old) {
    if (size - old > work->budget) return NULL;
    work->budget -= size - old;
  }
  return realloc(p, size);
}

static int bc_apply(lua_State *L) {
  BCExec *work = lua_touserdata(L, 1);
  lua_settop(L, 0);
  luaL_checkstack(L, work->count + LUA_MINSTACK, NULL);
  for (int j = 0; j < work->count; j++) {
    const BCConstant *x = &work->args[j];
    switch (x->type) {
    case BC_INT:
      lua_pushinteger(L, x->integer);
      break;
    case BC_FLOAT:
      lua_pushnumber(L, x->number);
      break;
    case BC_STRING:
      lua_pushlstring(L, x->bytes, x->length);
      break;
    case BC_BOOLEAN:
      lua_pushboolean(L, x->integer != 0);
      break;
    case BC_NIL:
      lua_pushnil(L);
      break;
    default:
      return luaL_error(L, "expected a scalar");
    }
  }
  const luaL_Reg *op = &pure_routines[work->id];
  if (op->func == str_format) {
    size_t size;
    const char *fmt = luaL_checklstring(L, 1, &size);
    if (memchr(fmt, 'p', size)) return luaL_error(L, "runtime pointer format");
  }
  if (op->func == str_rep && luaL_checkinteger(L, 2) > 65536) return luaL_error(L, "repetition budget exceeded");
  if (op->func == str_find && !lua_toboolean(L, 4)) {
    size_t length;
    const char *pattern = luaL_checklstring(L, 2, &length);
    if (length != strlen(pattern) || strpbrk(pattern, "^$*+?.([%-")) return luaL_error(L, "leave patterns to Lua");
  }
  if (op->func == str_pack || op->func == str_unpack || op->func == str_packsize) {
    if (strpbrk(luaL_checkstring(L, 1), "lLTs!")) return luaL_error(L, "target-dependent format");
  }
  return op->func(L);
}

int bc_pure(int id, const BCConstant *args, int count, BCConstant *results, int limit) {
  if (id < 0 || id >= (int)(sizeof pure_routines / sizeof *pure_routines) || !pure_routines[id].func) return -1;
  BCExec work = {4194304, id, count, args};
  lua_State *L = lua_newstate(bc_bounded_alloc, &work, 0);
  if (!L) return -1;
  lua_pushcfunction(L, bc_apply);
  lua_pushlightuserdata(L, &work);
  int n = -1;
  if (lua_pcall(L, 1, LUA_MULTRET, 0) != LUA_OK || lua_gettop(L) > limit) goto done;
  n = 0;
  for (int j = 1; j <= lua_gettop(L); j++) {
    BCConstant v = {0};
    const char *s;
    switch (lua_type(L, j)) {
    case LUA_TNUMBER:
      if (lua_isinteger(L, j)) {
        v.type = BC_INT;
        v.integer = lua_tointeger(L, j);
      } else {
        v.type = BC_FLOAT;
        v.number = lua_tonumber(L, j);
      }
      break;
    case LUA_TBOOLEAN:
      v.type = BC_BOOLEAN;
      v.integer = lua_toboolean(L, j);
      break;
    case LUA_TNIL:
      v.type = BC_NIL;
      break;
    case LUA_TSTRING: {
      v.type = BC_STRING;
      s = lua_tolstring(L, j, &v.length);
      if (v.length > 1048576) goto failed;
      char *copy = malloc(v.length + 1);
      if (!copy) goto failed;
      memcpy(copy, s, v.length + 1);
      v.bytes = copy;
      break;
    }
    default:
      goto failed;
    }
    results[n++] = v;
  }
  goto done;
failed:
  for (int j = 0; j < n; j++)
    free((void *)results[j].bytes);
  n = -1;
done:
  lua_close(L);
  return n;
}
