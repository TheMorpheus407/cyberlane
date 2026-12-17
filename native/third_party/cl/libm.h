/* The part of musl's src/internal/libm.h (musl 1.2.4 as in emscripten 3.1.50) that the double functions in
 * native/third_party/musl-math use, with their names prefixed cl_musl_. Taken over unchanged: the evaluation helpers,
 * the word access, the error helpers' prototypes. Changed: no long double shapes (not used here), no <endian.h> (not
 * on Windows), FORCE_EVAL empty as in emscripten's build, and fused multiply-add never used, as in WebAssembly. */
#ifndef CL_MUSL_LIBM_H
#define CL_MUSL_LIBM_H

#include <stdint.h>
#include <float.h>
#include <math.h>

/* WebAssembly has no fused multiply-add: musl's tables and paths without it are the ones the scripts ran on. */
#ifdef __FP_FAST_FMA
#undef __FP_FAST_FMA
#endif

#define hidden

/* Support non-nearest rounding mode.  */
#define WANT_ROUNDING 1
/* Support signaling NaNs.  */
#define WANT_SNAN 0
#define issignalingf_inline(x) 0
#define issignaling_inline(x) 0

#define TOINT_INTRINSICS 0

#ifdef __GNUC__
#define predict_true(x) __builtin_expect(!!(x), 1)
#define predict_false(x) __builtin_expect(x, 0)
#else
#define predict_true(x) (x)
#define predict_false(x) (x)
#endif

static inline float eval_as_float(float x)
{
	float y = x;
	return y;
}

static inline double eval_as_double(double x)
{
	double y = x;
	return y;
}

static inline double fp_barrier(double x)
{
	volatile double y = x;
	return y;
}

static inline void fp_force_eval(double x)
{
	volatile double y;
	y = x;
}

/* As emscripten's build: floating point exceptions are not observed, so nothing is forced to be evaluated for them. */
#define FORCE_EVAL(x) ((void)0)

#define asuint(f) ((union{float _f; uint32_t _i;}){f})._i
#define asfloat(i) ((union{uint32_t _i; float _f;}){i})._f
#define asuint64(f) ((union{double _f; uint64_t _i;}){f})._i
#define asdouble(i) ((union{uint64_t _i; double _f;}){i})._f

#define EXTRACT_WORDS(hi,lo,d)                    \
do {                                              \
  uint64_t __u = asuint64(d);                     \
  (hi) = __u >> 32;                               \
  (lo) = (uint32_t)__u;                           \
} while (0)

#define GET_HIGH_WORD(hi,d)                       \
do {                                              \
  (hi) = asuint64(d) >> 32;                       \
} while (0)

#define GET_LOW_WORD(lo,d)                        \
do {                                              \
  (lo) = (uint32_t)asuint64(d);                   \
} while (0)

#define INSERT_WORDS(d,hi,lo)                     \
do {                                              \
  (d) = asdouble(((uint64_t)(hi)<<32) | (uint32_t)(lo)); \
} while (0)

#define SET_HIGH_WORD(d,hi)                       \
  INSERT_WORDS(d, hi, (uint32_t)asuint64(d))

#define SET_LOW_WORD(d,lo)                        \
  INSERT_WORDS(d, asuint64(d)>>32, lo)

int    cl_musl___rem_pio2_large(double*,double*,int,int,int);
int    cl_musl___rem_pio2(double,double*);
double cl_musl___sin(double,double,int);
double cl_musl___cos(double,double);
double cl_musl___tan(double,double,int);

double cl_musl___math_xflow(uint32_t, double);
double cl_musl___math_uflow(uint32_t);
double cl_musl___math_oflow(uint32_t);
double cl_musl___math_divzero(uint32_t);
double cl_musl___math_invalid(double);

#include "cl_musl_math.h"

#endif
