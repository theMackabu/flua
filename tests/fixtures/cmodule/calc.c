#include <lauxlib.h>
#include <lua.h>

static int twice(lua_State *L) {
  lua_Integer value = luaL_checkinteger(L, 1);
  lua_pushinteger(L, luaL_intop(+, value, value));
  return 1;
}

static int apply(lua_State *L) {
  luaL_checktype(L, 1, LUA_TFUNCTION);
  lua_call(L, lua_gettop(L) - 1, LUA_MULTRET);
  return lua_gettop(L);
}

int luaopen_native_calc(lua_State *L) {
  lua_newtable(L);
  lua_pushcfunction(L, twice);
  lua_setfield(L, -2, "twice");
  lua_pushcfunction(L, apply);
  lua_setfield(L, -2, "apply");
  return 1;
}
