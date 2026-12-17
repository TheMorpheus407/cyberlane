// Numbers as JavaScript has them. A TypeScript `number` is a `double` here, always; the functions below are the
// places where JavaScript's arithmetic differs from what C++ does with the same symbols. Translated code calls
// these and never <cmath>.
//
// Everything here is exact (the result is the correctly rounded one, the same on every machine). Functions whose
// last bits depend on the library (log, exp, sin, cos, pow) are in base/inexact.h and are not for the rules core.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace cl::base {

inline constexpr double Infinity = std::numeric_limits<double>::infinity();
inline constexpr double NaN = std::numeric_limits<double>::quiet_NaN();
inline constexpr double MAX_SAFE_INTEGER = 9007199254740991.0;
inline constexpr double MIN_SAFE_INTEGER = -9007199254740991.0;

/** `Number.isNaN(x)`, and `x !== x`. */
inline bool isNaN(double x) noexcept {
  return x != x;
}
/** `Number.isFinite(x)`. */
inline bool isFinite(double x) noexcept {
  return std::isfinite(x);
}
/** `Number.isInteger(x)`. */
inline bool isInteger(double x) noexcept {
  // Below 2^52 through an integer; everything finite from there on is whole.
  if (x > -4503599627370496.0 && x < 4503599627370496.0) return static_cast<double>(static_cast<std::int64_t>(x)) == x;
  return std::isfinite(x);
}
/** `Number.isSafeInteger(x)`. */
inline bool isSafeInteger(double x) noexcept {
  return isInteger(x) && std::fabs(x) <= MAX_SAFE_INTEGER;
}
/** What `if (x)` means for a number: neither zero nor NaN. */
inline bool truthy(double x) noexcept {
  return x != 0 && x == x;
}
/** `a || b` on numbers, for a `b` without side effects: `a` unless it is zero or NaN (`a.d - b.d || a.id - b.id`). */
inline double truthyOr(double a, double b) noexcept {
  return truthy(a) ? a : b;
}

// floor, ceil and trunc are the hottest calls of the rules core. Numbers below 2^52 take a path without the library
// call: truncate through a 64-bit integer (exact), step by one where needed, and keep the sign of a zero result.
namespace detail {
inline constexpr double kTwo52 = 4503599627370496.0;
inline bool fitsInteger(double x) noexcept {
  return x > -kTwo52 && x < kTwo52;
}
inline double signedZero(double result, double x) noexcept {
  return result == 0 ? std::copysign(0.0, x) : result;
}
}  // namespace detail

inline double floor(double x) noexcept {
  if (!detail::fitsInteger(x)) return std::floor(x);
  const auto whole = static_cast<double>(static_cast<std::int64_t>(x));
  return detail::signedZero(whole > x ? whole - 1 : whole, x);
}
inline double ceil(double x) noexcept {
  if (!detail::fitsInteger(x)) return std::ceil(x);
  const auto whole = static_cast<double>(static_cast<std::int64_t>(x));
  return detail::signedZero(whole < x ? whole + 1 : whole, x);
}
inline double trunc(double x) noexcept {
  if (!detail::fitsInteger(x)) return std::trunc(x);
  return detail::signedZero(static_cast<double>(static_cast<std::int64_t>(x)), x);
}
inline double abs(double x) noexcept {
  return std::fabs(x);
}
inline double sqrt(double x) noexcept {
  return std::sqrt(x);
}
/** `Math.sign(x)`: -1, 0, -0, 1 or NaN. */
inline double sign(double x) noexcept {
  return x > 0 ? 1.0 : x < 0 ? -1.0 : x;
}

/** `Math.round(x)`: halves go towards plus infinity (2.5 -> 3, -2.5 -> -2), unlike std::round. */
double round(double x) noexcept;

/** `Math.max(a, b)`: NaN if either is NaN, and +0 above -0. */
inline double max(double a, double b) noexcept {
  if (a != a || b != b) return NaN;
  if (a == b) return std::signbit(a) ? b : a;
  return a > b ? a : b;
}
/** `Math.min(a, b)`: NaN if either is NaN, and -0 below +0. */
inline double min(double a, double b) noexcept {
  if (a != a || b != b) return NaN;
  if (a == b) return std::signbit(a) ? a : b;
  return a < b ? a : b;
}
template <class... Rest>
double max(double a, double b, Rest... rest) noexcept {
  return max(max(a, b), static_cast<double>(rest)...);
}
template <class... Rest>
double min(double a, double b, Rest... rest) noexcept {
  return min(min(a, b), static_cast<double>(rest)...);
}

/** `a % b`: the remainder with the sign of `a`, exact, also for fractions. */
inline double mod(double a, double b) noexcept {
  // Whole numbers that are not negative, the common case (a cell index by the number of columns), as integers.
  if (a >= 0 && a < 4294967296.0 && b >= 1 && b < 4294967296.0) {
    const auto wholeA = static_cast<std::uint32_t>(a);
    const auto wholeB = static_cast<std::uint32_t>(b);
    if (static_cast<double>(wholeA) == a && static_cast<double>(wholeB) == b) return static_cast<double>(wholeA % wholeB);
  }
  return std::fmod(a, b);
}

/** The conversion `x | 0` performs: truncate, then wrap into 32 bits. NaN and the infinities give 0. */
std::int32_t toInt32Wrapped(double x) noexcept;
inline std::int32_t toInt32(double x) noexcept {
  // In range: plain truncation. Everything else (large values, NaN, the infinities) takes the general path.
  if (x > -2147483649.0 && x < 2147483648.0) return static_cast<std::int32_t>(x);
  return toInt32Wrapped(x);
}
/** The conversion `x >>> 0` performs. */
inline std::uint32_t toUint32(double x) noexcept {
  return static_cast<std::uint32_t>(toInt32(x));
}

/** `Math.imul(a, b)`. */
inline double imul(double a, double b) noexcept {
  return static_cast<std::int32_t>(toUint32(a) * toUint32(b));
}
/** `a & b`. */
inline double bitAnd(double a, double b) noexcept {
  return toInt32(a) & toInt32(b);
}
/** `a | b`; `x | 0` is `base::bitOr(x, 0)`. */
inline double bitOr(double a, double b) noexcept {
  return toInt32(a) | toInt32(b);
}
/** `a ^ b`. */
inline double bitXor(double a, double b) noexcept {
  return toInt32(a) ^ toInt32(b);
}
/** `~a`. */
inline double bitNot(double a) noexcept {
  return ~toInt32(a);
}
/** `a << n`. */
inline double shl(double a, double n) noexcept {
  return static_cast<std::int32_t>(toUint32(a) << (toUint32(n) & 31U));
}
/** `a >> n` (keeps the sign). */
inline double shr(double a, double n) noexcept {
  return toInt32(a) >> (toUint32(n) & 31U);
}
/** `a >>> n` (fills with zeros; the result is never negative). */
inline double ushr(double a, double n) noexcept {
  return toUint32(a) >> (toUint32(n) & 31U);
}

namespace detail {
[[noreturn]] void badIndex(double index, std::size_t length);
}

/** A number used as a position in a container of `length` elements; fails unless it is a whole number in range. */
inline std::size_t checkedIndex(double index, std::size_t length) {
  // Through signed 64-bit integers: one instruction each way, where unsigned conversions take several.
  // The comparison is false for NaN, negatives and everything from `length` on.
  if (!(index >= 0 && index < static_cast<double>(static_cast<std::int64_t>(length)))) detail::badIndex(index, length);
  const auto position = static_cast<std::int64_t>(index);
  if (static_cast<double>(position) != index) detail::badIndex(index, length);
  return static_cast<std::size_t>(position);
}

/** The size of a container as a number. */
inline double countOf(std::size_t size) noexcept {
  return static_cast<double>(static_cast<std::int64_t>(size));
}

}  // namespace cl::base
