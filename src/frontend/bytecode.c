
static int bc_writer(lua_State *L, const void *src, size_t size, void *ud) {
  BCProgram *out = ud;
  (void)L;
  if (!size) return 0;
  if (size > (size_t)-1 - out->length) return 1;
  if (out->length + size > out->capacity) {
    size_t cap = (out->length + size) * 2;
    if (cap < size + out->length) return 1;
    char *buf = realloc(out->chunk, cap);
    if (!buf) return 1;
    out->chunk = buf;
    out->capacity = cap;
  }
  memcpy(out->chunk + out->length, src, size);
  out->length += size;
  return 0;
}

static int bc_count(const Proto *f) {
  int n = 1;
  for (int i = 0; i < f->sizep; ++i)
    n += bc_count(f->p[i]);
  return n;
}

static int bc_collect(BCProgram *out, const Proto *f, int env, int parent, int child_slot) {
  int index = out->count++;
  BCProto *p = &out->protos[index];
  p->parent = parent;
  p->child_slot = child_slot;
  p->source = f;
  p->owner = out->state;
  p->env = env;
  p->count = f->sizecode;
  p->params = f->numparams;
  p->stack = f->maxstacksize;
  p->constants = f->sizek;
  p->vararg = isvararg(f);
  p->vararg_table = (f->flag & PF_VATAB) != 0;
  p->upvalues = f->sizeupvalues;
  p->line = f->linedefined;
  p->ops = calloc(p->count, sizeof(BCIns));
  if (!p->ops || !p->count) return 0;
  for (int pc = 0; pc < p->count; ++pc) {
    Instruction i = f->code[pc];
    OpCode op = GET_OPCODE(i);
    if (op >= NUM_OPCODES) return 0;
    BCIns *decoded = &p->ops[pc];
    decoded->name = opnames[op];
    decoded->word = i;
    decoded->line = luaG_getfuncline(f, pc);
    decoded->a = GETARG_A(i);
    decoded->k = GETARG_k(i);
    switch (getOpMode(op)) {
    case iABC:
      decoded->b = GETARG_B(i);
      decoded->c = GETARG_C(i);
      break;
    case ivABC:
      decoded->vb = GETARG_vB(i);
      decoded->vc = GETARG_vC(i);
      break;
    case iABx:
      decoded->bx = GETARG_Bx(i);
      break;
    case iAsBx:
      decoded->sbx = GETARG_sBx(i);
      break;
    case isJ:
      decoded->sj = GETARG_sJ(i);
      break;
    case iAx:
      break;
    }
    if (op == OP_JMP && GETARG_sJ(i) < 0) {
      int start = pc + 1 + GETARG_sJ(i);
      int close = pc + 1 < f->sizecode && GET_OPCODE(f->code[pc + 1]) == OP_CLOSE;
      if (start >= 0) p->ops[start].loop_end = pc + 1 + close;
    }
  }
  if (f->sizep) {
    p->children = calloc(f->sizep, sizeof(int));
    if (!p->children) return 0;
  }
  for (int i = 0; i < f->sizep; ++i) {
    p->children[i] = out->count - index;
    const Proto *child = f->p[i];
    int inherited = -1;
    for (int j = 0; j < child->sizeupvalues; j++) {
      const Upvaldesc *uv = &child->upvalues[j];
      if (!uv->instack && uv->idx == env) inherited = j;
    }
    if (!bc_collect(out, child, inherited, index, i)) return 0;
  }
  for (int pc = 0; pc < p->count; pc++) {
    const BCIns *op = &p->ops[pc];
    if (GET_OPCODE(op->word) != OP_CLOSURE || op->bx >= f->sizep) continue;
    const char *name = luaF_getlocalname(f, op->a + 1, pc + 1);
    if (!name && pc + 1 < p->count) {
      const BCIns *set = &p->ops[pc + 1];
      OpCode code = GET_OPCODE(set->word);
      if ((code == OP_SETTABUP || code == OP_SETFIELD) && !set->k && set->c == op->a && set->b < p->constants &&
          ttisshrstring(&f->k[set->b])) {
        TString *field = tsvalue(&f->k[set->b]);
        const char *key = getstr(field);
        if (strspn(key, "_0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") == tsslen(field)) name = key;
      }
    }
    if (name && name[0] != '(') out->protos[index + p->children[op->bx]].name_hint = name;
  }
  return 1;
}
static int bc_finish(BCProgram *out, const char *path) {
  lua_State *L = out->state;
  const Proto *f = clLvalue(s2v(L->top.p - 1))->p;
  out->protos = calloc(bc_count(f), sizeof(BCProto));
  if (!out->protos || !bc_collect(out, f, f->sizeupvalues ? 0 : -1, -1, -1)) {
    fprintf(stderr, "flua: could not read Lua prototypes from %s\n", path);
    return 0;
  }
  return 1;
}
int bc_load_script(BCProgram *out, const char *path, const char *bytes, size_t length, const char **diagnostic) {
  lua_State *L = luaL_newstate();
  if (!L) return 0;
  out->state = L;
  int status = path ? luaL_loadfilex(L, path, "t") : luaL_loadbufferx(L, bytes, length, "=(load)", "t");
  if (status == LUA_OK) return bc_finish(out, path ? path : "literal load");
  if (status == LUA_ERRSYNTAX) {
    const char *message = lua_tostring(L, -1);
    const char *source = path ? lua_pushfstring(L, "@%s", path) : "=(load)";
    char id[LUA_IDSIZE];
    luaO_chunkid(id, source, strlen(source));
    size_t n = strlen(id);
    if (message && !strncmp(message, id, n) && message[n] == ':') {
      *diagnostic = message + n;
      return 1;
    }
    return -1;
  }
  fprintf(stderr, "flua: %s\n", lua_tostring(L, -1));
  return 0;
}
int bc_load(BCProgram *out, const char *path, int binary, int expression) {
  lua_State *L = luaL_newstate();
  if (!L) return 0;
  out->state = L;
  int status = expression ? luaL_loadbufferx(L, path, strlen(path), "=(command line)", "t")
                          : luaL_loadfilex(L, strcmp(path, "-") == 0 ? NULL : path, binary ? "b" : "t");
  if (status != LUA_OK) {
    fprintf(stderr, "%s\n", lua_tostring(L, -1));
    return 0;
  }
  return bc_finish(out, path);
}
BCDebug bc_debug(const BCProto *p) {
  const Proto *f = p->source;
  BCDebug d = {0};
  _Static_assert(sizeof d.short_source >= LUA_IDSIZE, "increase source buffer");
  d.source = f->source ? getlstr(f->source, d.length) : "=?";
  if (!f->source) d.length = 2;
  d.last_line = f->lastlinedefined;
  luaO_chunkid(d.short_source, d.source, d.length);
  return d;
}

void bc_debug_source(BCDebug *d, const char *name) {
  d->source = name;
  d->length = strlen(name);
  luaO_chunkid(d->short_source, name, d->length);
}

int bc_locals(const BCProto *p, int pc) {
  const Proto *f = p->source;
  int n = 0;
  for (int j = 0; j < f->sizelocvars && f->locvars[j].startpc <= pc; j++)
    if (pc < f->locvars[j].endpc) ++n;
  return n;
}
const char *bc_local_name(const BCProto *p, int index) {
  return luaF_getlocalname(p->source, index, 0);
}
const char *bc_frame_local(const BCProto *p, int index, int pc) {
  return luaF_getlocalname(p->source, index, pc);
}
const char *bc_call_name(const BCProto *p, int pc, const char **name) {
  return funcnamefromcode(p->owner, p->source, pc, name);
}
int bc_hidden_varargs(const BCProto *p) {
  const Proto *f = p->source;
  return (f->flag & PF_VAHID) != 0;
}
const char *bc_upvalue_name(const BCProto *p, int index) {
  const Proto *f = p->source;
  TString *name = f->upvalues[index - 1].name;
  return name ? getstr(name) : "(no name)";
}

BCConstant bc_constant(const BCProto *p, int index) {
  const Proto *f = p->source;
  BCConstant k = {0};
  if (index < 0 || index >= f->sizek) return k;
  const TValue *v = &f->k[index];
  if (ttisinteger(v)) {
    k.type = BC_INT;
    k.integer = ivalue(v);
  } else if (ttisfloat(v)) {
    k.type = BC_FLOAT;
    k.number = fltvalue(v);
  } else if (ttisstring(v)) {
    k.type = BC_STRING;
    k.bytes = getlstr(tsvalue(v), k.length);
  } else if (ttisboolean(v)) {
    k.type = BC_BOOLEAN;
    k.integer = ttistrue(v);
  } else if (ttisnil(v)) k.type = BC_NIL;
  return k;
}

int bc_child(const BCProgram *program, int parent, int index) {
  if (parent < 0 || parent >= program->count) return -1;
  const Proto *f = program->protos[parent].source;
  if (index < 0 || index >= f->sizep) return -1;
  return parent + program->protos[parent].children[index];
}

int bc_capture(const BCProto *p, int upvalue) {
  const Proto *f = p->source;
  if (upvalue < 0 || upvalue >= f->sizeupvalues) return -1;
  const Upvaldesc *uv = &f->upvalues[upvalue];
  return uv->instack ? uv->idx : ~((int)uv->idx);
}

int bc_write_end(const BCProto *p, const BCIns *i) {
  OpCode op = GET_OPCODE(i->word);
  switch (op) {
  case OP_LOADNIL:
    return i->a + i->b + 1;
  case OP_SELF:
    return i->a + 2;
  case OP_CALL:
  case OP_TAILCALL:
  case OP_VARARG:
  case OP_TFORPREP:
  case OP_TFORCALL:
  case OP_TFORLOOP:
  case OP_FORPREP:
  case OP_FORLOOP:
    return p->stack;
  default:
    return i->a + !!testAMode(op);
  }
}

static void bc_number(TValue *v, const BCConstant *k) {
  if (k->type == BC_INT) {
    setivalue(v, k->integer);
  } else {
    setfltvalue(v, k->number);
  }
}

const char *bc_event(int tag) {
  switch (tag) {
  case TM_ADD:
    return "__add";
  case TM_SUB:
    return "__sub";
  case TM_MUL:
    return "__mul";
  case TM_MOD:
    return "__mod";
  case TM_POW:
    return "__pow";
  case TM_DIV:
    return "__div";
  case TM_IDIV:
    return "__idiv";
  case TM_BAND:
    return "__band";
  case TM_BOR:
    return "__bor";
  case TM_BXOR:
    return "__bxor";
  case TM_SHL:
    return "__shl";
  case TM_SHR:
    return "__shr";
  default:
    return NULL;
  }
}

int bc_compare(const BCConstant *x, const BCConstant *y) {
  TValue a, b;
  bc_number(&a, x);
  bc_number(&b, y);
  if (LTnum(&a, &b)) return -1;
  if (LTnum(&b, &a)) return 1;
  if (luaV_rawequalobj(&a, &b)) return 0;
  return 2;
}

BCConstant bc_fold(unsigned word, const BCConstant *x, const BCConstant *y) {
  BCConstant unknown = {0};
  OpCode code = GET_OPCODE(word);
  int op;
  if (code >= OP_ADD && code <= OP_SHR) op = LUA_OPADD + (code - OP_ADD);
  else if (code >= OP_ADDK && code <= OP_BXORK) op = LUA_OPADD + (code - OP_ADDK);
  else if (code == OP_ADDI) op = LUA_OPADD;
  else if (code == OP_SHLI) op = LUA_OPSHL;
  else if (code == OP_SHRI) op = LUA_OPSHR;
  else if (code == OP_UNM) op = LUA_OPUNM;
  else if (code == OP_BNOT) op = LUA_OPBNOT;
  else return unknown;
  if (op == LUA_OPPOW) return unknown;
  if ((op == LUA_OPIDIV || op == LUA_OPMOD || op == LUA_OPDIV) &&
      (y->type == BC_INT ? y->integer == 0 : y->number == 0))
    return unknown;
  TValue a, b, res;
  bc_number(&a, x);
  bc_number(&b, y);
  if (!luaO_rawarith(NULL, op, &a, &b, &res)) return unknown;
  if (ttisinteger(&res)) return (BCConstant){BC_INT, ivalue(&res)};
  if (ttisfloat(&res) && isfinite(fltvalue(&res))) return (BCConstant){BC_FLOAT, 0, fltvalue(&res)};
  return unknown;
}

BCConstant bc_number_string(const char *text, size_t size, int base, int exact) {
  if (base >= 2 && base <= 36) {
    lua_Integer n;
    if (b_str2int(text, (unsigned)base, &n) == text + size) return (BCConstant){BC_INT, n};
  } else if (!base) {
    TValue value;
    if (luaO_str2num(text, &value) == size + 1) {
      if (ttisinteger(&value)) return (BCConstant){BC_INT, ivalue(&value)};
      if (!exact) return (BCConstant){BC_FLOAT, 0, fltvalue(&value)};
      lua_Integer n;
      if (tointegerns(&value, &n)) return (BCConstant){BC_INT, n};
    }
  }
  return (BCConstant){BC_NIL};
}

BCConstant bc_math(const char *name, const BCConstant *x) {
  BCConstant unknown = {0};
  lua_Number n = x->type == BC_INT ? (lua_Number)x->integer : x->number;
  if (!strcmp(name, "abs")) {
    if (x->type == BC_INT) return (BCConstant){BC_INT, x->integer < 0 ? intop(-, 0, x->integer) : x->integer};
    n = fabs(n);
  } else if (!strcmp(name, "sqrt") && n >= 0) n = sqrt(n);
  else if (!strcmp(name, "floor") || !strcmp(name, "ceil")) {
    if (x->type == BC_INT) return *x;
    n = !strcmp(name, "floor") ? floor(n) : ceil(n);
    lua_Integer i;
    if (lua_numbertointeger(n, &i)) return (BCConstant){BC_INT, i};
  } else return unknown;
  if (!isfinite(n)) return unknown;
  return (BCConstant){BC_FLOAT, 0, n};
}

const char *bc_memory_message(void) {
  return MEMERRMSG;
}

int bc_gc_value(int index, int value, int pointer_size) {
  _Static_assert(sizeof(Table) == sizeof(void *) * 5 + 8, "update the target Table size");
  const unsigned defaults[LUA_GCPN] = {
    LUAI_GENMINORMUL, LUAI_MAJORMINOR, LUAI_MINORMAJOR,
    LUAI_GCPAUSE,     LUAI_GCMUL,      (unsigned)(LUAI_GCSTEPSIZE / sizeof(Table)) * (5u * pointer_size + 8u)};
  unsigned n = value < 0 ? defaults[index] : (unsigned)value;
  return (int)luaO_applyparam(luaO_codeparam(n), 100);
}

int bc_format(const BCConstant *value, char *buffer) {
  _Static_assert(LUA_N2SBUFFSZ <= 64, "increase the caller's number buffer");
  TValue v;
  bc_number(&v, value);
  return (int)luaO_tostringbuff(&v, buffer);
}

int bc_dump(BCProgram *out, int strip) {
  return lua_dump(out->state, bc_writer, out, strip) == 0;
}

typedef struct {
  const Proto *function;
  BCProgram output;
  int strip, status;
} BCDump;
static void bc_dump_protected(lua_State *L, void *data) {
  BCDump *d = data;
  d->status = luaU_dump(L, d->function, bc_writer, &d->output, d->strip);
}
int bc_dump_proto(const BCProto *p, int strip, BCConstant *result) {
  lua_State *L = p->owner;
  BCDump d = {p->source, {0}, strip, -1};
  ptrdiff_t top = savestack(L, L->top.p);
  int rc = luaD_rawrunprotected(L, bc_dump_protected, &d);
  L->top.p = restorestack(L, top);
  if (rc != LUA_OK || d.status) {
    free(d.output.chunk);
    return 0;
  }
  *result = (BCConstant){BC_STRING, 0, 0, d.output.chunk, d.output.length};
  return 1;
}

void bc_free(BCProgram *out) {
  for (int i = 0; i < out->count; ++i) {
    free(out->protos[i].ops);
    free(out->protos[i].children);
  }
  free(out->protos);
  free(out->chunk);
  if (out->state) lua_close(out->state);
}

static void show_literal(const BCProto *p, int index) {
  BCConstant v = bc_constant(p, index);
  if (v.type == BC_INVALID) return;
  printf("  ; K[%d] = ", index);
  if (v.type == BC_NIL) fputs("nil", stdout);
  else if (v.type == BC_BOOLEAN) fputs(v.integer ? "true" : "false", stdout);
  else if (v.type == BC_STRING) {
    putchar('"');
    for (size_t j = 0; j < v.length && j < 72; j++) {
      unsigned char c = (unsigned char)v.bytes[j];
      if (c == '"' || c == '\\') {
        putchar('\\');
        putchar(c);
      } else if (c >= 32 && c < 127) putchar(c);
      else printf("\\x%02x", c);
    }
    if (v.length > 72) fputs("...", stdout);
    putchar('"');
  } else {
    char buf[64];
    int size = bc_format(&v, buf);
    fwrite(buf, 1, (size_t)size, stdout);
  }
}
void bc_show_operands(const BCProto *p, int pc) {
  const BCIns *i = &p->ops[pc];
  OpCode op = GET_OPCODE(i->word);
  switch (getOpMode(op)) {
  case iABC:
    printf(" A=%d B=%d C=%d k=%d", i->a, i->b, i->c, i->k);
    if (op == OP_ADDI || op == OP_SHRI || op == OP_SHLI) printf("  sC=%d", GETARG_sC(i->word));
    if (op >= OP_EQI && op <= OP_GEI) printf("  sB=%d", GETARG_sB(i->word));
    break;
  case ivABC:
    printf(" A=%d vB=%d vC=%d k=%d", i->a, i->vb, i->vc, i->k);
    break;
  case iABx:
    printf(" A=%d Bx=%d", i->a, i->bx);
    break;
  case iAsBx:
    printf(" A=%d sBx=%d", i->a, i->sbx);
    break;
  case iAx:
    printf(" Ax=%d", GETARG_Ax(i->word));
    break;
  case isJ:
    printf(" sJ=%d", i->sj);
    break;
  }
  if (op == OP_JMP) printf("  -> %d", pc + 1 + i->sj);
  if (op == OP_FORLOOP || op == OP_TFORLOOP) printf("  -> %d", pc + 1 - i->bx);
  if (op == OP_FORPREP) printf("  skip -> %d", pc + 2 + i->bx);
  if (op == OP_TFORPREP) printf("  -> %d", pc + 1 + i->bx);
  if (op == OP_LOADK) show_literal(p, i->bx);
  if (op == OP_GETTABUP || op == OP_GETFIELD || op == OP_SELF || (op >= OP_ADDK && op <= OP_BXORK))
    show_literal(p, i->c);
  if (op == OP_SETTABUP || op == OP_SETFIELD || op == OP_EQK || op == OP_MMBINK) show_literal(p, i->b);
  if (i->k && (op == OP_SETTABUP || op == OP_SETFIELD || op == OP_SETI || op == OP_SETTABLE)) show_literal(p, i->c);
}
