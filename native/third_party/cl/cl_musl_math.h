/* The functions of the math library that are not exact in every C library, as musl computes them
 * (native/third_party/musl-math). Included from cl_luaconf.h at the end of Lua's luaconf.h: Lua reaches
 * them through l_mathop(sin) and the like, so `math.sin`, `math.cos`, `x ^ y` and the rest give the bits they gave in
 * the WebAssembly build (wasmoon 1.16.0, emscripten's musl), on Linux and on Windows alike. The exact functions
 * (sqrt, floor, ceil, fabs, fmod, frexp, ldexp) stay the C library's: every correct library gives the same bits. */
#ifndef CL_MUSL_MATH_H
#define CL_MUSL_MATH_H

#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

double cl_musl_sin(double);
double cl_musl_cos(double);
double cl_musl_tan(double);
double cl_musl_asin(double);
double cl_musl_acos(double);
double cl_musl_atan(double);
double cl_musl_atan2(double, double);
double cl_musl_exp(double);
double cl_musl_log(double);
double cl_musl_log2(double);
double cl_musl_log10(double);
double cl_musl_pow(double, double);

#ifdef __cplusplus
}
#endif

/* In Lua's files only: what l_mathop names becomes musl's. <math.h> is in already, so its declarations are not
 * touched. */
#if defined(CL_LUACONF) && (defined(LUA_CORE) || defined(LUA_LIB))
#define sin cl_musl_sin
#define cos cl_musl_cos
#define tan cl_musl_tan
#define asin cl_musl_asin
#define acos cl_musl_acos
#define atan2 cl_musl_atan2
#define exp cl_musl_exp
#define log cl_musl_log
#define log2 cl_musl_log2
#define log10 cl_musl_log10
#define pow cl_musl_pow
#endif

#endif
