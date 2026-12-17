/* What makes the Lua of native/third_party/lua behave as the WebAssembly build the scripts were written against
 * (wasmoon 1.16.0, packages/script-host): included at the end of luaconf.h when CL_LUACONF is defined.
 *
 * The seed of the string hash. Lua computes it from the clock and from three addresses (the state, a local variable,
 * lua_newstate). The TypeScript host pins the clock to 0 for that call and runs every script in a fresh WebAssembly
 * instance, so every state there has the same seed; read from the global_State of such a state (2026-11-24):
 * 0xa22245bf. With it, strings hash as they did there, and a table with string keys is walked by `pairs` in the order
 * it was walked there. (Tables keyed by tables or functions still follow addresses, which differ; the README of
 * packages/script-host says the library and the examples never let a result depend on that order.) */
#ifndef CL_LUACONF_H
#define CL_LUACONF_H

#define luai_makeseed(L) ((void)(L), 0xa22245bfu)

/* table.sort picks a pivot from the clock when a partition of more than 100 elements comes out unbalanced
 * (ltablib.c). In the WebAssembly build that made the number of comparisons, and so the instructions a script used,
 * vary from run to run; here the "random" part is a constant, so a script uses the same instructions every time. */
#define l_randomizePivot() 0u

/* Windows: luaconf.h takes every _WIN32 for C89 ("broadly, Windows is C89", LUA_USE_C89), and lmathlib.c then
 * computes math.log(x, 2) as log(x)/log(2), which is one unit in the last place off log2(x) for some x (the
 * WebAssembly build was C99 and called log2; script.vm on the Windows laptop, 2026-11-25). Taken back here, after
 * luaconf.h has made its choices: what it decided under C89 that the WebAssembly build matched (Lua's own %a and hex
 * numerals: Windows' printf would write %a with trailing zeros) stays; lmathlib.c and llimits.h see C99 as on Linux. */
#if defined(LUA_USE_WINDOWS) && defined(LUA_USE_C89)
#undef LUA_USE_C89
#endif

#include "cl_musl_math.h"

#endif
