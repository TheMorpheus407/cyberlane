// Strings as JavaScript has them. A TypeScript `string` is a `std::string` holding UTF-8; positions and lengths in
// the functions below count UTF-16 code units, as JavaScript does, so that `length`, `slice`, `padStart` and the
// state hash agree with the TypeScript game for every text, not only for ASCII.
#pragma once

#include <concepts>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <type_traits>

#include "base/number.h"

namespace cl::base {

// ---- numbers to text and back ------------------------------------------------------------------------------------

/** `String(x)`, `x.toString()` and a number inside a template literal: the shortest text that reads back as `x`. */
std::string str(double x);
inline std::string str(bool x) {
  return x ? "true" : "false";
}
inline std::string str(std::string_view x) {
  return std::string(x);
}
inline std::string str(const std::string& x) {
  return x;
}
inline std::string str(const char* x) {
  return x;
}
/** Whole numbers of the integer types that the base library itself produces. */
template <std::integral T>
  requires(!std::same_as<T, bool> && !std::same_as<T, char>)
std::string str(T x) {
  return str(static_cast<double>(x));
}

namespace detail {
/** The texts one after another. */
std::string joined(std::initializer_list<std::string_view> texts);

/** A part of a template literal as text: in place when it is text already. */
template <class T>
auto textOf(const T& part) {
  if constexpr (std::convertible_to<const T&, std::string_view>) {
    return std::string_view(part);
  } else {
    return str(part);
  }
}
}  // namespace detail

/** A template literal: `` `leg ${i} of ${n}` `` is `base::cat("leg ", i, " of ", n)`. */
template <class... Parts>
std::string cat(const Parts&... parts) {
  return detail::joined({detail::textOf(parts)...});
}

/** `x.toString(radix)` for radix 2 to 36; whole numbers only, which is all the game formats this way. */
std::string toString(double x, double radix);
/** `x.toFixed(digits)`: rounds halves away from zero on the exact value, as JavaScript does. */
std::string toFixed(double x, double digits);
/** `x.toExponential(digits)`: `1.50e+3`, `2.5e-7`; a tie of the exact value is rounded to even (JavaScript: up). */
std::string toExponential(double x, double digits);
/** `Number(text)`: the whole text must be a number (surrounding white space allowed, empty text is 0), else NaN. */
double toNumber(std::string_view text);
/** `parseFloat(text)`: the longest numeric prefix, NaN if there is none. */
double parseFloat(std::string_view text);
/** `parseInt(text, radix)`; radix 0 means 10, or 16 after a `0x` prefix. */
double parseInt(std::string_view text, double radix = 0);

// ---- comparison --------------------------------------------------------------------------------------------------

/** Order of `a < b` on strings in JavaScript (by UTF-16 code unit): negative, zero or positive. */
double compare(std::string_view a, std::string_view b) noexcept;
/** `a < b` on strings. */
inline bool less(std::string_view a, std::string_view b) noexcept {
  return compare(a, b) < 0;
}
/**
 * `a.localeCompare(b)` for the texts the game sorts this way (ids and names): letters before their upper-case
 * forms, digits before letters, punctuation first, as the root collation orders ASCII. Text outside ASCII falls
 * back to code order.
 */
double localeCompare(std::string_view a, std::string_view b) noexcept;

// ---- the methods of String ---------------------------------------------------------------------------------------

/** `s.length`. */
double length(std::string_view s) noexcept;
/** `s.charCodeAt(i)`, NaN outside the string. */
double charCodeAt(std::string_view s, double index) noexcept;
/** `s.charAt(i)` and `s[i]`: one code unit as a string, empty outside the string. */
std::string charAt(std::string_view s, double index);
/** `String.fromCharCode(code)`. */
std::string fromCharCode(double code);
/** `s.slice(start, end)`; negative positions count from the end. */
std::string slice(std::string_view s, double start, double end = Infinity);
/** `s.substring(start, end)`. */
std::string substring(std::string_view s, double start, double end = Infinity);
/** `s.indexOf(needle, from)`, -1 if absent. */
double indexOf(std::string_view s, std::string_view needle, double from = 0) noexcept;
/** `s.lastIndexOf(needle)`, -1 if absent. */
double lastIndexOf(std::string_view s, std::string_view needle) noexcept;
/** `s.includes(needle)`. */
bool includes(std::string_view s, std::string_view needle) noexcept;
/** `s.startsWith(prefix)`. */
bool startsWith(std::string_view s, std::string_view prefix) noexcept;
/** `s.endsWith(suffix)`. */
bool endsWith(std::string_view s, std::string_view suffix) noexcept;
/** `s.padStart(length, fill)`. */
std::string padStart(std::string_view s, double length, std::string_view fill = " ");
/** `s.padEnd(length, fill)`. */
std::string padEnd(std::string_view s, double length, std::string_view fill = " ");
/** `s.repeat(count)`. */
std::string repeat(std::string_view s, double count);
/** True for a code point of JavaScript's white space, the set that `\s` and `trim` know. */
bool isSpace(char32_t cp) noexcept;
/** `s.trim()`. */
std::string trim(std::string_view s);
/** `s.toLowerCase()` for ASCII letters; other characters stay. */
std::string toLowerCase(std::string_view s);
/** `s.toUpperCase()` for ASCII letters; other characters stay. */
std::string toUpperCase(std::string_view s);
/** `s.replace(from, to)` with a string pattern: the first occurrence. */
std::string replace(std::string_view s, std::string_view from, std::string_view to);
/** `s.replaceAll(from, to)` with a string pattern. */
std::string replaceAll(std::string_view s, std::string_view from, std::string_view to);

// ---- UTF-16 ------------------------------------------------------------------------------------------------------

/** The UTF-16 code units of a UTF-8 string. */
std::u16string toUtf16(std::string_view s);
/** UTF-8 from UTF-16 code units; a lone surrogate is kept as its three-byte form. */
std::string fromUtf16(std::u16string_view s);

}  // namespace cl::base
