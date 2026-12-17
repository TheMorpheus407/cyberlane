// CL_FOR_EACH(macro, a, b, c) expands to macro(a) macro(b) macro(c), for up to 1024 arguments. Used by the
// declaration macros of base/enum.h and base/reflect.h; translated code does not use it directly.
#pragma once

#define CL_PARENS ()
#define CL_EXPAND(...) CL_EXPAND5(CL_EXPAND5(CL_EXPAND5(CL_EXPAND5(__VA_ARGS__))))
#define CL_EXPAND5(...) CL_EXPAND4(CL_EXPAND4(CL_EXPAND4(CL_EXPAND4(__VA_ARGS__))))
#define CL_EXPAND4(...) CL_EXPAND3(CL_EXPAND3(CL_EXPAND3(CL_EXPAND3(__VA_ARGS__))))
#define CL_EXPAND3(...) CL_EXPAND2(CL_EXPAND2(CL_EXPAND2(CL_EXPAND2(__VA_ARGS__))))
#define CL_EXPAND2(...) CL_EXPAND1(CL_EXPAND1(CL_EXPAND1(CL_EXPAND1(__VA_ARGS__))))
#define CL_EXPAND1(...) __VA_ARGS__

#define CL_FOR_EACH(macro, ...) __VA_OPT__(CL_EXPAND(CL_FOR_EACH_STEP(macro, __VA_ARGS__)))
#define CL_FOR_EACH_STEP(macro, first, ...) macro(first) __VA_OPT__(CL_FOR_EACH_AGAIN CL_PARENS(macro, __VA_ARGS__))
#define CL_FOR_EACH_AGAIN() CL_FOR_EACH_STEP
