#include "module_data.h"
#include <lauxlib.h>
lua_Integer scaled(lua_Integer value) {
  return luaL_intop(*, value, SCALE_FACTOR);
}
