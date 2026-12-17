// The math functions whose last bits depend on the library: two machines, or Node and this code, may differ in the
// last digit. The rules core must not include this header (it has its own table for angles, sim/math/trig); the
// league's statistics may, where a result is rounded for a report anyway.
//
// exp, log, log10, sin and cos are V8's (fdlibm, native/third_party/fdlibm/fdlibm.h): the league's results depend on
// their last bits, and the C library differs from Node there (see port/design/port-league.md).
#pragma once

#include <cmath>
#include <initializer_list>

#include "third_party/fdlibm/fdlibm.h"

namespace cl::base::inexact {

inline constexpr double PI = 3.141592653589793;

inline double log(double x) noexcept {
  return fdlibm::log(x);
}
inline double exp(double x) noexcept {
  return fdlibm::exp(x);
}
/** `Math.log10(x)`. */
inline double log10(double x) noexcept {
  return fdlibm::log10(x);
}
inline double sin(double x) noexcept {
  return fdlibm::sin(x);
}
inline double cos(double x) noexcept {
  return fdlibm::cos(x);
}
inline double tan(double x) noexcept {
  return std::tan(x);
}
inline double atan(double x) noexcept {
  return std::atan(x);
}
/** `Math.fround(x)`: the nearest single-precision number, as a double. */
inline double fround(double x) noexcept {
  return static_cast<double>(static_cast<float>(x));
}
inline double atan2(double y, double x) noexcept {
  return std::atan2(y, x);
}
/** `Math.pow(x, y)` and `x ** y`. */
inline double pow(double x, double y) noexcept {
  return std::pow(x, y);
}

/**
 * `Math.hypot(x, y)`, computed as V8 computes it (scaled by the larger value, a compensated sum of the squares),
 * so that it does not depend on the C library.
 */
inline double hypot(double x, double y) noexcept {
  const double ax = std::fabs(x);
  const double ay = std::fabs(y);
  if (std::isinf(ax) || std::isinf(ay)) return HUGE_VAL;
  if (std::isnan(ax) || std::isnan(ay)) return std::nan("");
  const double max = ax > ay ? ax : ay;
  if (max == 0) return 0;
  double sum = 0;
  double compensation = 0;
  for (const double value : {ax, ay}) {
    const double n = value / max;
    const double summand = n * n - compensation;
    const double preliminary = sum + summand;
    compensation = (preliminary - sum) - summand;
    sum = preliminary;
  }
  return std::sqrt(sum) * max;
}

}  // namespace cl::base::inexact
