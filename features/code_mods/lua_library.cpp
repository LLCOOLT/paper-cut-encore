// Lua itself (libs/lua), built as one file: its core and the libraries a mod may have. Its parts for files, the system,
// C modules and debugging are not in the program at all. Built as C++, so that an error in a script is an exception and
// the destructors of the functions it passes run.
#define LUA_CORE
#define LUA_LIB
#define ltable_c
#define lvm_c
#include "../../libs/lua/src/lprefix.h"

#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <float.h>
#include <limits.h>
#include <locale.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stddef.h>
#include <time.h>

#include "../../libs/lua/src/luaconf.h"
#undef LUAI_FUNC
#undef LUAI_DDEC
#undef LUAI_DDEF
#define LUAI_FUNC static
#define LUAI_DDEC(definition)
#define LUAI_DDEF static

#include "../../libs/lua/src/lzio.c"
#include "../../libs/lua/src/lctype.c"
#include "../../libs/lua/src/lopcodes.c"
#include "../../libs/lua/src/lmem.c"
#include "../../libs/lua/src/lundump.c"
#include "../../libs/lua/src/ldump.c"
#include "../../libs/lua/src/lstate.c"
#include "../../libs/lua/src/lgc.c"
#include "../../libs/lua/src/llex.c"
#include "../../libs/lua/src/lcode.c"
#include "../../libs/lua/src/lparser.c"
#include "../../libs/lua/src/ldebug.c"
#include "../../libs/lua/src/lfunc.c"
#include "../../libs/lua/src/lobject.c"
#include "../../libs/lua/src/ltm.c"
#include "../../libs/lua/src/lstring.c"
#include "../../libs/lua/src/ltable.c"
#include "../../libs/lua/src/ldo.c"
#include "../../libs/lua/src/lvm.c"
#include "../../libs/lua/src/lapi.c"
#include "../../libs/lua/src/lauxlib.c"
#include "../../libs/lua/src/lbaselib.c"
#include "../../libs/lua/src/lcorolib.c"
#include "../../libs/lua/src/lmathlib.c"
#include "../../libs/lua/src/lstrlib.c"
#include "../../libs/lua/src/ltablib.c"
#include "../../libs/lua/src/lutf8lib.c"
#include "../../libs/lua/src/lua_port.c"
