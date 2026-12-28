#include "module_data.h"
#include <lauxlib.h>
#include <stddefer.h>

static int drops;
static int cleanup(lua_State *L) {
  ++drops;
  return 0;
}

static int object(lua_State *L) {
  lua_newuserdatauv(L, 1, 0);
  lua_newtable(L);
  lua_pushcfunction(L, cleanup);
  lua_setfield(L, -2, "__gc");
  lua_setmetatable(L, -2);
  return 1;
}

static int count(lua_State *L) {
  lua_pushinteger(L, drops);
  return 1;
}

static int resume_later(lua_State *L, int status, lua_KContext context) {
  luaL_argcheck(L, status == LUA_YIELD, 1, "expected suspension");
  lua_pushinteger(L, context + luaL_checkinteger(L, -1));
  return 1;
}

static int pause_here(lua_State *L) {
  lua_pushliteral(L, "paused");
  return lua_yieldk(L, 1, 10, resume_later);
}

static int scale(lua_State *L) {
  lua_Integer x = scaled(luaL_checkinteger(L, 1));
  { defer x = luaL_intop(+, x, 1); }
  lua_pushinteger(L, x);
  return 1;
}

static int late(lua_State *L) {
  if (luaL_loadstring(L, "return 6*7") == LUA_OK) {
    lua_call(L, 0, 1);
    return 1;
  }
  lua_pushboolean(L, 0);
  return 1;
}

static const luaL_Reg funcs[] = {{"scale", scale}, {"pause", pause_here}, {"object", object},
                                 {"count", count}, {"late", late},        {NULL, NULL}};

int luaopen_probe(lua_State *L) {
  luaL_newlib(L, funcs);
  return 1;
}
