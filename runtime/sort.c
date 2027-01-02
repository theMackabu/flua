static inline int flua_sort_slot(const TValue *arg, IdxT k) {
  return ttistable(arg) && k < hvalue(arg)->asize && !tagisempty(*getArrTag(hvalue(arg), k));
}

static inline void flua_sort_get(lua_State *L, IdxT i) {
  lua_lock(L);
  const TValue *arg = s2v(L->ci->func.p + 1);
  if (flua_sort_slot(arg, i - 1)) {
    arr2obj(hvalue(arg), i - 1, s2v(L->top.p));
    api_incr_top(L);
    lua_unlock(L);
    return;
  }
  lua_unlock(L);
  lua_geti(L, 1, i);
}

static inline void flua_sort_set(lua_State *L, IdxT i) {
  lua_lock(L);
  TValue *arg = s2v(L->ci->func.p + 1);
  if (flua_sort_slot(arg, i - 1)) {
    api_checkpop(L, 1);
    TValue *value = s2v(L->top.p - 1);
    obj2arr(hvalue(arg), i - 1, value);
    luaV_finishfastset(L, arg, value);
    L->top.p--;
    lua_unlock(L);
    return;
  }
  lua_unlock(L);
  lua_seti(L, 1, i);
}

static inline void flua_sort_pop(lua_State *L, int n) {
  lua_lock(L);
  api_checkpop(L, n);
  L->top.p -= n;
  lua_unlock(L);
}

static inline int sort_comp(lua_State *L, int a, int b) {
  lua_lock(L);
  StkId top = L->top.p;
  StkId fn = L->ci->func.p + 2;
  if (ttisnil(s2v(fn))) {
    const TValue *x = s2v(top + a);
    const TValue *y = s2v(top + b);
    int result;
    if (ttisfloat(x) && ttisfloat(y)) result = luai_numlt(fltvalue(x), fltvalue(y));
    else if (ttisinteger(x) && ttisinteger(y)) result = ivalue(x) < ivalue(y);
    else result = luaV_lessthan(L, x, y);
    lua_unlock(L);
    return result;
  }
  api_check(L, top + 3 <= L->ci->top.p, "stack overflow");
  setobjs2s(L, top, fn);
  setobjs2s(L, top + 1, top + a);
  setobjs2s(L, top + 2, top + b);
  L->top.p = top + 3;
  luaD_callnoyield(L, top, 1);
  api_checkpop(L, 1);
  int result = !l_isfalse(s2v(L->top.p - 1));
  L->top.p--;
  lua_unlock(L);
  return result;
}
