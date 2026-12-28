int flua_rt_dispatch(lua_State *L, CallInfo *ci, int id, int ip) {
  return -2;
}

int flua_rt_badpc(lua_State *L) {
  luaG_runerror(L, "no native continuation for this Lua function");
  return -2;
}

#ifdef FLUA_PROFILE
typedef struct {
  unsigned long long entries, fast, loops, completed;
} FluaCounters;
static FluaCounters flua_counters[FLUA_PROTOS];
static unsigned long long flua_transfers;
static unsigned long long flua_inherited_sequences;

typedef struct {
  int id, pc, n;
  unsigned mask;
  unsigned long long count;
} FluaSample;
static FluaSample flua_samples[2048];
static unsigned long long flua_dropped;

void flua_rt_sample(CallInfo *ci, int pc, int n, unsigned tags) {
  unsigned mask = 0;
  for (int j = n - 1; j >= 0; j--) {
    if (!(tags & 3u)) return;
    mask |= ((tags & 3u) == 2u) << j;
    tags >>= 2;
  }
  int id = ci_func(ci)->p->flua_id;
  unsigned pos = ((unsigned)id * 2654435761u + (unsigned)pc * 971u + mask * 17u + (unsigned)n) & 2047;
  for (int probe = 0; probe < 16; probe++, pos = (pos + 1) & 2047) {
    FluaSample *s = &flua_samples[pos];
    if (!s->count) {
      s->id = id;
      s->pc = pc;
      s->mask = mask;
      s->n = n;
    }
    if (s->id == id && s->pc == pc && s->mask == mask && s->n == n) {
      s->count++;
      return;
    }
  }
  ++flua_dropped;
}

void flua_rt_loop_hit(CallInfo *ci) {
  flua_counters[ci_func(ci)->p->flua_id].completed++;
}
static void flua_profile_output(void) {
  fprintf(stderr, "{\"event\":\"flua-profile\",\"mode\":\"runtime\",\"interpreter_transfers\":%llu,\"functions\":[",
          flua_transfers);
  const char *comma = "";
  for (int i = 0; i < FLUA_PROTOS; i++) {
    const FluaCounters *c = &flua_counters[i];
    if (!c->entries && !c->loops && !c->fast) continue;
    fprintf(stderr,
            "%s{\"id\":%d,\"entries\":%llu,\"fast_entries\":%llu,\"loop_attempts\":%llu,\"fast_loops\":"
            "%llu}",
            comma, i, c->entries, c->fast, c->loops, c->completed);
    comma = ",";
  }
  fprintf(stderr, "],\"key\":\"%s\",\"dropped\":%llu,\"inherited_sequences\":%llu,\"samples\":[", FLUA_PROFILE_KEY,
          flua_dropped, flua_inherited_sequences);
  comma = "";
  for (int i = 0; i < 2048; i++) {
    const FluaSample *s = &flua_samples[i];
    if (!s->count) continue;
    char types[11];
    for (int j = 0; j < s->n; j++)
      types[j] = (s->mask >> j) & 1 ? 'f' : 'i';
    types[s->n] = '\0';
    fprintf(stderr, "%s{\"id\":%d,\"pc\":%d,\"types\":\"%s\",\"count\":%llu}", comma, s->id, s->pc, types, s->count);
    comma = ",";
  }
  fputs("]}\n", stderr);
}
#endif

void luaV_execute(lua_State *L, CallInfo *ci) {
  for (;;) {
    Proto *p = ci_func(ci)->p;
#ifdef FLUA_COMPAT
    if (p->flua_id < 0) {
#ifdef FLUA_PROFILE
      ++flua_transfers;
#endif
      if (flua_run_loaded(L, ci) == -2) return;
      ci = L->ci;
      continue;
    }
#endif
    int ip = (int)(ci->u.l.savedpc - p->code);
#ifdef FLUA_PROFILE
    if (!ip && !(ci->callstatus & CIST_HOOKYIELD)) ++flua_counters[p->flua_id].entries;
#endif
    if (L->hookmask) luaG_tracecall(L);
    if (flua_rt_dispatch(L, ci, p->flua_id, ip) == -2) return;
    ci = L->ci;
  }
}

static int assign_native_ids(Proto *p, int id) {
  p->flua_id = id++;
  for (int i = 0; i < p->sizep; ++i)
    id = assign_native_ids(p->p[i], id);
  return id;
}

static int load_native(lua_State *L, const char *data, size_t length, int base) {
#ifndef FLUA_COMPAT
  flua_startup = 1;
#endif
  int status = luaL_loadbufferx(L, data, (size_t)length, "@flua", "b");
#ifndef FLUA_COMPAT
  flua_startup = 0;
#endif
  if (status == LUA_OK) assign_native_ids(clLvalue(s2v(L->top.p - 1))->p, base);
  return status;
}

#ifdef FLUA_SCRIPTS
typedef struct {
  int literal;
  const char *key;
  int size;
  const char *chunk;
  int length, base;
} FluaScript;
static FluaScript flua_scripts[FLUA_SCRIPTS];

int flua_rt_script(int index, int literal, const char *key, int size, const char *chunk, int length, int base) {
  flua_scripts[index] = (FluaScript){literal, key, size, chunk, length, base};
  return LUA_OK;
}

static void flua_source_name(lua_State *L, Proto *p, TString *source) {
  p->source = source;
  luaC_objbarrier(L, p, source);
  for (int j = 0; j < p->sizep; j++)
    flua_source_name(L, p->p[j], source);
}

static int flua_embedded(lua_State *L, const char *name, const char *text, size_t n, const char *mode) {
  const char *key = text ? text : name;
  if (!text) n = strlen(name);
  for (int j = 0; j < FLUA_SCRIPTS; j++) {
    FluaScript *file = &flua_scripts[j];
    if (!file->chunk || file->literal != (text != NULL) || (size_t)file->size != n || memcmp(file->key, key, n))
      continue;
    if (mode && !strchr(mode, 't')) {
      lua_pushfstring(L, "attempt to load a text chunk (mode is '%s')", mode);
      return LUA_ERRSYNTAX;
    }
    if (file->base < 0) {
      char id[LUA_IDSIZE];
      const char *source = text ? (name ? name : "?") : lua_pushfstring(L, "@%s", name);
      luaO_chunkid(id, source, strlen(source));
      if (!text) lua_pop(L, 1);
      lua_pushfstring(L, "%s%s", id, file->chunk);
      return LUA_ERRSYNTAX;
    }
    int status = load_native(L, file->chunk, file->length, file->base);
    if (status == LUA_OK) {
      Proto *p = clLvalue(s2v(L->top.p - 1))->p;
      if (p->source) {
        if (text) lua_pushstring(L, name ? name : "?");
        else lua_pushfstring(L, "@%s", name);
        flua_source_name(L, p, tsvalue(s2v(L->top.p - 1)));
        lua_pop(L, 1);
      }
    }
    return status;
  }
  return -1;
}
#endif

#ifdef FLUA_BUNDLE
int flua_rt_install(lua_State *L) {
  return 0;
}
int flua_rt_register(lua_State *L, const char *name, const char *bytes, int length, int base) {
  lua_getfield(L, LUA_REGISTRYINDEX, LUA_PRELOAD_TABLE);
  int status = load_native(L, bytes, length, base);
  if (status != LUA_OK) {
    lua_remove(L, -2);
    return status;
  }
  lua_setfield(L, -2, name);
  lua_pop(L, 1);
  return LUA_OK;
}
#endif

static int report_failure(lua_State *L) {
  const char *message = lua_tostring(L, 1);
  if (!message) {
    if (luaL_callmeta(L, 1, "__tostring") && lua_type(L, -1) == LUA_TSTRING) return 1;
    message = lua_pushfstring(L, "(error object is a %s value)", luaL_typename(L, 1));
  }
  luaL_traceback(L, L, message, 1);
  return 1;
}

#ifdef FLUA_C_MODULES
#define FLUA_DECLARE(name, open) extern int open(lua_State *);
FLUA_C_MODULES(FLUA_DECLARE)
#undef FLUA_DECLARE

static void flua_preload_c(lua_State *L) {
  lua_getfield(L, LUA_REGISTRYINDEX, LUA_PRELOAD_TABLE);
#define FLUA_PRELOAD(name, open)                                                                                       \
  lua_pushcfunction(L, open);                                                                                          \
  lua_setfield(L, -2, name);
  FLUA_C_MODULES(FLUA_PRELOAD)
#undef FLUA_PRELOAD
  lua_pop(L, 1);
}
#endif

int flua_rt_start(const char *chunk, int length, int argc, char **argv) {
  lua_State *L = luaL_newstate();
  if (!L) return 1;
  lua_gc(L, LUA_GCSTOP);
#ifdef LUA_DEBUG
  luai_openlibs(L);
#else
  luaL_openlibs(L);
#endif
  lua_createtable(L, argc, 1);
  for (int i = 0; i < argc; ++i) {
    lua_pushstring(L, argv[i]);
    lua_rawseti(L, -2, i);
  }
  lua_setglobal(L, "arg");
  lua_gc(L, LUA_GCRESTART);
  lua_gc(L, LUA_GCGEN);
  int status = LUA_OK;
#ifdef FLUA_C_MODULES
  flua_preload_c(L);
#endif
#ifdef FLUA_BUNDLE
  status = flua_rt_install(L);
#endif
  if (status == LUA_OK) status = load_native(L, chunk, length, 0);
  if (status == LUA_OK) {
    int n = argc > 0 ? argc - 1 : 0;
    if (!lua_checkstack(L, n + 1)) {
      fputs("flua: too many arguments\n", stderr);
      lua_close(L);
      return 1;
    }
    int handler = lua_gettop(L);
    lua_pushcfunction(L, report_failure);
    lua_insert(L, handler);
    for (int i = 1; i < argc; ++i)
      lua_pushstring(L, argv[i]);
    status = lua_pcall(L, n, 0, handler);
    lua_remove(L, handler);
  }
  if (status != LUA_OK) {
    const char *message = lua_tostring(L, -1);
    fprintf(stderr, "%s\n", message ? message : "uncaught Lua error");
  }
  lua_close(L);
#ifdef FLUA_PROFILE
  flua_profile_output();
#endif
  return status == LUA_OK ? 0 : 1;
}

int flua_rt_fresh(lua_State *L, CallInfo *ci, int ip) {
  return !ip && !L->hookmask && !(ci->callstatus & CIST_HOOKYIELD);
}

int flua_rt_read_integer(CallInfo *ci, int reg, lua_Integer *out) {
  const TValue *value = s2v(ci->func.p + 1 + reg);
  if (!ttisinteger(value)) return 0;
  *out = ivalue(value);
  return 1;
}

int flua_rt_read_element(CallInfo *ci, int object, lua_Integer index, lua_Integer *out) {
  const TValue *table = s2v(ci->func.p + 1 + object);
  if (!ttistable(table)) return 0;
  Table *t = hvalue(table);
  lua_Unsigned slot = (lua_Unsigned)index - 1;
  if (slot >= t->asize || *getArrTag(t, slot) != LUA_VNUMINT) return 0;
  *out = getArrVal(t, slot)->i;
  return 1;
}

int flua_rt_loop_ok(lua_State *L, CallInfo *ci, int needed, int end, lua_Unsigned writes) {
#ifdef FLUA_PROFILE
  ++flua_counters[ci_func(ci)->p->flua_id].loops;
#endif
  if (L->stack_last.p - ci->func.p <= needed || L->hookmask || (ci->callstatus & CIST_HOOKYIELD)) return 0;
  StkId base = ci->func.p + 1;
  for (UpVal *cell = L->openupval; cell && uplevel(cell) >= base; cell = cell->u.open.next) {
    ptrdiff_t slot = uplevel(cell) - base;
    if (slot >= end || (writes & ((lua_Unsigned)1 << slot))) return 0;
  }
  return 1;
}

int flua_rt_numeric(lua_State *L, CallInfo *ci, int ip, int self) {
  if (!flua_rt_fresh(L, ci, ip)) return 0;
  const TValue *arg = s2v(ci->func.p + 1);
  if (self >= 0) {
    LClosure *cl = ci_func(ci);
    const TValue *v = cl->upvals[self]->v.p;
    if (!ttisLclosure(v) || clLvalue(v) != cl) return 0;
    if (!ttisinteger(arg) || ivalue(arg) > 512) return 0;
  }
  return ttisinteger(arg) ? 1 : ttisfloat(arg) ? 2 : 0;
}
lua_Integer flua_rt_arg_i64(CallInfo *ci) {
  return ivalue(s2v(ci->func.p + 1));
}
lua_Number flua_rt_arg_f64(CallInfo *ci) {
  return fltvalue(s2v(ci->func.p + 1));
}
void flua_rt_put_i64(CallInfo *ci, int offset, lua_Integer value) {
  setivalue(s2v(ci->func.p + 1 + offset), value);
}
void flua_rt_put_f64(CallInfo *ci, int offset, lua_Number value) {
  setfltvalue(s2v(ci->func.p + 1 + offset), value);
}
void flua_rt_put_bool(CallInfo *ci, int offset, int value) {
  if (value) {
    setbtvalue(s2v(ci->func.p + 1 + offset));
  } else {
    setbfvalue(s2v(ci->func.p + 1 + offset));
  }
}
void flua_rt_put_nil(CallInfo *ci, int offset) {
  setnilvalue(s2v(ci->func.p + 1 + offset));
}
int flua_rt_finish_results(lua_State *L, CallInfo *ci, int count) {
#ifdef FLUA_PROFILE
  ++flua_counters[ci_func(ci)->p->flua_id].fast;
#endif
  L->top.p = ci->func.p + 1 + count;
  luaD_poscall(L, ci, count);
  return ci->callstatus & CIST_FRESH ? -2 : -1;
}

int flua_rt_result_i64(lua_State *L, CallInfo *ci, lua_Integer value) {
  flua_rt_put_i64(ci, 0, value);
  return flua_rt_finish_results(L, ci, 1);
}
int flua_rt_result_f64(lua_State *L, CallInfo *ci, lua_Number value) {
  flua_rt_put_f64(ci, 0, value);
  return flua_rt_finish_results(L, ci, 1);
}

static const TValue *flua_slot(CallInfo *ci, int source) {
  return source < 0 ? ci_func(ci)->upvals[~source]->v.p : s2v(ci->func.p + 1 + source);
}

static int flua_short_field(Proto *p, const TValue *object, int key, TValue *result) {
  if (!ttistable(object) || key < 0 || key >= p->sizek || !ttisshrstring(&p->k[key])) return 0;
  lu_byte tag = luaH_getshortstr(hvalue(object), tsvalue(&p->k[key]), result);
  return !tagisempty(tag);
}

int flua_rt_string_function(lua_State *L, CallInfo *ci, int source, int library, int field, int length, int owner) {
  Proto *p = ci_func(ci)->p;
  if (owner != 256) {
    const TValue *fn = flua_slot(ci, owner);
    if (!ttisLclosure(fn)) return 0;
    p = clLvalue(fn)->p;
  }
  const TValue *object;
  TValue holder, method;
  if (source == 256) {
    Table *mt = G(L)->mt[LUA_TSTRING];
    if (!mt || tagisempty(luaH_getshortstr(mt, G(L)->tmname[TM_INDEX], &holder))) return 0;
    object = &holder;
  } else {
    object = flua_slot(ci, source);
    if (library >= 0) {
      if (!flua_short_field(p, object, library, &holder)) return 0;
      object = &holder;
    }
  }
  if (field >= 0) {
    if (!flua_short_field(p, object, field, &method)) return 0;
    object = &method;
  }
  return ttislcf(object) && fvalue(object) == (length ? str_len : str_byte);
}
lua_Integer flua_rt_string_length(CallInfo *ci, int source) {
  const TValue *text = flua_slot(ci, source);
  return ttisstring(text) ? (lua_Integer)tsslen(tsvalue(text)) : -1;
}
const char *flua_rt_string_data(CallInfo *ci, int source) {
  return getstr(tsvalue(flua_slot(ci, source)));
}

int flua_rt_math(CallInfo *ci, int source, int library, int field, const char *name) {
#if !defined(FLUA_SELECT_LIBS) || defined(FLUA_USE_math)
  Proto *p = ci_func(ci)->p;
  const TValue *object = flua_slot(ci, source);
  TValue lib, value;
  if (library >= 0) {
    if (!flua_short_field(p, object, library, &lib)) return 0;
    object = &lib;
  }
  if (!flua_short_field(p, object, field, &value) || !ttislcf(&value)) return 0;
  for (const luaL_Reg *fn = mathlib; fn->name; fn++)
    if (!strcmp(fn->name, name)) return fvalue(&value) == fn->func;
#endif
  return 0;
}

int flua_rt_self(CallInfo *ci, int upvalue) {
  const TValue *value = ci_func(ci)->upvals[upvalue]->v.p;
  return ttisLclosure(value) && clLvalue(value) == ci_func(ci);
}

int flua_rt_callee(CallInfo *ci, int source, int expected) {
  const TValue *value = flua_slot(ci, source);
  return ttisLclosure(value) && clLvalue(value)->p->flua_id == expected;
}

static void flua_rt_store_number(CallInfo *ci, int source, int key, TValue *value) {
  Table *table = hvalue(flua_slot(ci, source));
  TString *name = tsvalue(&ci_func(ci)->p->k[key]);
  int result = luaH_psetshortstr(table, name, value);
  lua_assert(result == HOK);
  (void)result;
}
void flua_rt_set_field_i64(CallInfo *ci, int source, int key, lua_Integer value) {
  TValue v;
  setivalue(&v, value);
  flua_rt_store_number(ci, source, key, &v);
}
void flua_rt_set_field_f64(CallInfo *ci, int source, int key, lua_Number value) {
  TValue v;
  setfltvalue(&v, value);
  flua_rt_store_number(ci, source, key, &v);
}

lua_Integer flua_rt_utf8_limit(CallInfo *ci, int a) {
#if !defined(FLUA_SELECT_LIBS) || defined(FLUA_USE_utf8)
  const TValue *gen = flua_slot(ci, a);
  const TValue *state = flua_slot(ci, a + 1);
  const TValue *key = flua_slot(ci, a + 2);
  if (ttislcf(gen) && fvalue(gen) == iter_auxstrict && ttisstring(state) && ttisinteger(key) && ivalue(key) == 0 &&
      ttisnil(flua_slot(ci, a + 3)))
    return (lua_Integer)tsslen(tsvalue(state));
#endif
  return -1;
}

lua_Integer flua_rt_iterator_limit(CallInfo *ci, int a) {
  const TValue *gen = flua_slot(ci, a);
  const TValue *state = flua_slot(ci, a + 1);
  const TValue *key = flua_slot(ci, a + 2);
  if (!ttislcf(gen) || !ttistable(state) || !ttisnil(flua_slot(ci, a + 3))) return -1;
  Table *t = hvalue(state);
  if (t->metatable || !t->asize) return -1;
  unsigned hi = t->asize;
  if (fvalue(gen) == luaB_next) {
    if (!ttisnil(key) || !isdummy(t)) return -1;
    while (hi && tagisempty(*getArrTag(t, hi - 1)))
      --hi;
    return hi;
  }
  if (fvalue(gen) != ipairsaux || !ttisinteger(key) || ivalue(key) != 0) return -1;
  if (!tagisempty(*getArrTag(t, hi - 1))) {
    TValue extra;
    if (!isdummy(t) && !tagisempty(luaH_getint(t, (lua_Integer)hi + 1, &extra))) return -1;
    return hi;
  }
  unsigned lo = 0;
  while (hi - lo > 1) {
    unsigned mid = lo + (hi - lo) / 2;
    if (tagisempty(*getArrTag(t, mid - 1))) hi = mid;
    else lo = mid;
  }
  return lo;
}

static lu_byte flua_read_field(Table *t, TString *key, lua_Integer number, TString *index, TValue *out,
                               Table **backing) {
  for (int depth = 0; depth < 16; depth++) {
    lu_byte tag = key ? luaH_getshortstr(t, key, out) : luaH_getint(t, number, out);
    if (!tagisempty(tag)) {
      if (backing && !t->metatable) *backing = t;
      return tag;
    }
    if (!index || !t->metatable) break;
    if (backing && (t->asize || !isdummy(t))) backing = NULL;
    TValue next;
    if (tagisempty(luaH_getshortstr(t->metatable, index, &next)) || !ttistable(&next)) break;
    t = hvalue(&next);
  }
  return LUA_VNIL;
}

typedef struct {
  Table *table;
  TString *index;
} FluaSequence;
_Static_assert(sizeof(FluaSequence) <= 16, "sequence guard slot too small");

int flua_rt_input(lua_State *L, CallInfo *ci, int source, int key, int owner, int capture, void *bits) {
  _Static_assert(sizeof(lua_Integer) == 8 && sizeof(lua_Number) == 8, "FLua requires 64-bit Lua numbers");
  const TValue *v = flua_slot(ci, source);
  if (capture >= 0) {
    if (!ttisLclosure(v) || capture >= clLvalue(v)->nupvalues) return 0;
    v = clLvalue(v)->upvals[capture]->v.p;
  }
  TValue field;
  TString *index = L ? G(L)->tmname[TM_INDEX] : NULL;
  if (key == -1024) {
    if (!ttistable(v)) return 0;
    FluaSequence view = {hvalue(v), index};
    lu_byte tag = flua_read_field(view.table, NULL, 1, index, &field, &view.table);
    if (tag != LUA_VNUMINT && tag != LUA_VNUMFLT) return 0;
#ifdef FLUA_PROFILE
    if (view.table != hvalue(v)) ++flua_inherited_sequences;
#endif
    memcpy(bits, &view, sizeof view);
    return tag == LUA_VNUMINT ? 1 : 2;
  }
  if (key != -1) {
    if (!ttistable(v)) return 0;
    lu_byte tag;
    if (key >= 0) {
      Proto *p = ci_func(ci)->p;
      if (owner != 256) {
        const TValue *fn = flua_slot(ci, owner);
        if (!ttisLclosure(fn)) return 0;
        p = clLvalue(fn)->p;
      }
      if (key >= p->sizek) return 0;
      const TValue *k = &p->k[key];
      if (!ttisshrstring(k)) return 0;
      tag = flua_read_field(hvalue(v), tsvalue(k), 0, index, &field, NULL);
    } else tag = flua_read_field(hvalue(v), NULL, -2 - key, index, &field, NULL);
    if (tagisempty(tag)) return 0;
    v = &field;
  }
  if (ttisinteger(v)) {
    lua_Integer n = ivalue(v);
    memcpy(bits, &n, sizeof n);
    return 1;
  }
  if (ttisfloat(v)) {
    lua_Number n = fltvalue(v);
    memcpy(bits, &n, sizeof n);
    return 2;
  }
  return 0;
}

int flua_rt_element(const FluaSequence *view, lua_Integer index, int kind, void *bits) {
  Table *t = view->table;
  lua_Unsigned slot = (lua_Unsigned)index - 1;
  lu_byte expected = kind == 1 ? LUA_VNUMINT : LUA_VNUMFLT;
  if (slot < t->asize && *getArrTag(t, slot) == expected) memcpy(bits, getArrVal(t, slot), 8);
  else {
    TValue v;
    if (flua_read_field(t, NULL, index, view->index, &v, NULL) != expected) return 0;
    if (kind == 1) {
      lua_Integer value = ivalue(&v);
      memcpy(bits, &value, sizeof value);
    } else {
      lua_Number value = fltvalue(&v);
      memcpy(bits, &value, sizeof value);
    }
  }
  return 1;
}
