// A TypeScript union of string literals is an enum here, declared with its literals once:
//
//   export type DamageType = "kinetic" | "tech" | "override";      CL_ENUM(DamageType, kinetic, tech, override_);
//
// The compiler then checks every use, which a std::string would not. The literal is the enumerator's name; a
// literal that is no C++ identifier is declared with CL_ENUM_NAMED and the pairs written out:
//
//   export type Mode = "4v4" | "4v4-human";      CL_ENUM_NAMED(Mode, (_4v4, "4v4"), (_4v4_human, "4v4-human"));
//
// In the identifier, every character that an identifier cannot have becomes `_`, and a leading digit gets `_` in front.
// A literal that is a C++ keyword gets one trailing underscore (`break_`), which the text form drops again.
// `CL_ENUM_DECLARED(Mode);` declares an enum that another header defines (headers that name each other's types).
// `base::str(value)` gives the literal, `base::enumFrom<Mode>(text)` the value for a literal.
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include "base/macros.h"
#include "base/optional.h"

namespace cl::base {

namespace detail {
/** Splits the stringified enumerator list of CL_ENUM into names, dropping one trailing underscore of each. */
std::vector<std::string> enumNamesFromList(std::string_view list);
[[noreturn]] void badEnumValue(std::size_t value, std::size_t count);
}  // namespace detail

/** An enum declared with CL_ENUM or CL_ENUM_NAMED. */
template <class E>
concept NamedEnum = std::is_enum_v<E> && requires(E value) {
  { clEnumNames(value) } -> std::convertible_to<std::span<const std::string>>;
};

/** The literals of the enum in declaration order. */
template <NamedEnum E>
std::span<const std::string> enumNames() {
  return clEnumNames(E{});
}

/** The literal of an enum value: what the TypeScript value is. */
template <NamedEnum E>
const std::string& str(E value) {
  const std::span<const std::string> names = clEnumNames(value);
  const auto index = static_cast<std::size_t>(value);
  if (index >= names.size()) detail::badEnumValue(index, names.size());
  return names[index];
}

/** The enum value for a literal, empty if the text is none of them. */
template <NamedEnum E>
Opt<E> enumFrom(std::string_view text) {
  const std::span<const std::string> names = clEnumNames(E{});
  for (std::size_t i = 0; i < names.size(); ++i) {
    if (names[i] == text) return static_cast<E>(i);
  }
  return none;
}

}  // namespace cl::base

#define CL_ENUM(Type, ...)                                                                             \
  enum class Type : std::uint16_t { __VA_ARGS__ };                                                     \
  inline std::span<const std::string> clEnumNames(Type /*unused*/) {                                   \
    static const std::vector<std::string> names = ::cl::base::detail::enumNamesFromList(#__VA_ARGS__); \
    return names;                                                                                      \
  }                                                                                                    \
  static_assert(true, "CL_ENUM ends with a semicolon")

// An enum of another header that includes this one in turn (a circle of headers): declared here, defined there.
#define CL_ENUM_DECLARED(Type) enum class Type : std::uint16_t

#define CL_ENUM_NAMED_ID(pair) CL_ENUM_NAMED_ID_ pair
#define CL_ENUM_NAMED_ID_(identifier, literal) identifier,
#define CL_ENUM_NAMED_TEXT(pair) CL_ENUM_NAMED_TEXT_ pair
#define CL_ENUM_NAMED_TEXT_(identifier, literal) literal,

#define CL_ENUM_NAMED(Type, ...)                                                                  \
  enum class Type : std::uint16_t { CL_FOR_EACH(CL_ENUM_NAMED_ID, __VA_ARGS__) };                 \
  inline std::span<const std::string> clEnumNames(Type /*unused*/) {                              \
    static const std::vector<std::string> names = {CL_FOR_EACH(CL_ENUM_NAMED_TEXT, __VA_ARGS__)}; \
    return names;                                                                                 \
  }                                                                                               \
  static_assert(true, "CL_ENUM_NAMED ends with a semicolon")
