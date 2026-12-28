#include "frontend/bytecode.h"
#ifdef FLUA_INTERNAL_TESTS
#define LUA_USER_H "ltests.h"
#endif
#define MAKE_LIB
#define LUA_USE_JUMPTABLE 0
#ifdef FLUA_INTERNAL_TESTS
#include "lua-internal-host.c"
#else
#include "onelua.c"
#endif
#include "lopnames.h"

#include "bytecode.c"
#include "constants.c"
