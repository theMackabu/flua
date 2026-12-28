#include "bearssl_hmac.h"
#include "lauxlib.h"
#include "lua.h"

#define MT "lapis.bearssl.hmac"
static int finish(lua_State *L) {
  br_hmac_context *ctx = luaL_checkudata(L, 1, MT);
  size_t n;
  const char *data = luaL_checklstring(L, 2, &n);
  br_hmac_update(ctx, data, n);
  unsigned char out[64];
  size_t len = br_hmac_out(ctx, out);
  lua_pushlstring(L, (const char *)out, len);
  return 1;
}

static int create(lua_State *L) {
  static const char *const algorithms[] = {"sha1", "sha256", NULL};
  size_t n;
  const char *key = luaL_checklstring(L, 1, &n);
  int alg = luaL_checkoption(L, 2, NULL, algorithms);
  br_hmac_key_context kc;
  br_hmac_key_init(&kc, alg ? &br_sha256_vtable : &br_sha1_vtable, key, n);
  br_hmac_context *ctx = lua_newuserdatauv(L, sizeof *ctx, 0);
  br_hmac_init(ctx, &kc, 0);
  luaL_setmetatable(L, MT);
  return 1;
}

int luaopen_openssl_hmac(lua_State *L) {
  luaL_newmetatable(L, MT);
  lua_newtable(L);
  lua_pushcfunction(L, finish);
  lua_setfield(L, -2, "final");
  lua_setfield(L, -2, "__index");
  lua_pop(L, 1);
  lua_newtable(L);
  lua_pushcfunction(L, create);
  lua_setfield(L, -2, "new");
  return 1;
}
