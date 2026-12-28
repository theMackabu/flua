#include <lauxlib.h>
#include <lua.h>

static int twice(lua_State *L) {
  lua_Integer n = luaL_checkinteger(L, 1);
  lua_pushinteger(L, luaL_intop(+, n, n));
  return 1;
}

static int apply(lua_State *L) {
  luaL_checktype(L, 1, LUA_TFUNCTION);
  lua_settop(L, 2);
  lua_call(L, 1, LUA_MULTRET);
  return lua_gettop(L);
}

int luaopen_native_calc(lua_State *L) {
  const luaL_Reg funcs[] = {{"twice", twice}, {"apply", apply}, {NULL, NULL}};
  luaL_newlib(L, funcs);
  return 1;
}
