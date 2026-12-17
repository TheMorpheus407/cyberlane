// A union of object types (`type Shape = Capsule | Disc`) is `base::Union<Capsule, Disc>`: a reference to an object
// that is one of the alternatives. Like every object reference it is copied by reference and compared by identity.
//
//   if (s.shape === "disc") { ... s.x ... }        if (const auto disc = s.tryAs<DiscShape>()) { ... disc->x ... }
//   s.r   (a field every alternative has)          CL_GET(s, r)
//
// Each alternative declares which field tells it apart with CL_TAG(DiscShape, shape); the field carries its value
// as default (`ShapeKind shape = ShapeKind::disc;`). Reading a union from JSON picks the alternative whose tag
// value the data has. A union whose alternatives are told apart by which keys they have (`"replace" in step`)
// declares no tags; reading then takes the first alternative that the data fits.
#pragma once

#include <concepts>
#include <cstddef>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "base/error.h"
#include "base/json.h"
#include "base/optional.h"
#include "base/ref.h"

namespace cl::base {

template <class T>
Json toJson(const T& value);
template <class T>
T fromJson(const Json& json, const std::string& where = "value");

namespace detail {
[[noreturn]] void wrongAlternative();
[[noreturn]] void noAlternative(const std::string& where, const Json& got);

template <class T>
concept Tagged = requires(const T* alternative) { clTagName(alternative); };
}  // namespace detail

template <class... Ts>
class Union {
 public:
  Union() noexcept = default;
  explicit Union(detail::NullHandle /*unused*/) noexcept {}
  template <class T>
    requires(std::same_as<T, Ts> || ...)
  Union(const Ref<T>& alternative) : value_(alternative) {}  // NOLINT(google-explicit-constructor)

  /** Whether the object is a `T`. */
  template <class T>
  [[nodiscard]] bool is() const noexcept {
    return std::holds_alternative<Ref<T>>(value_);
  }
  /** The object as a `T`; fails if it is another alternative. */
  template <class T>
  [[nodiscard]] Ref<T> as() const {
    const Ref<T>* alternative = std::get_if<Ref<T>>(&value_);
    if (alternative == nullptr) detail::wrongAlternative();
    return *alternative;
  }
  /** The object as a `T`, or empty if it is another alternative. */
  template <class T>
  [[nodiscard]] Opt<Ref<T>> tryAs() const noexcept {
    const Ref<T>* alternative = std::get_if<Ref<T>>(&value_);
    if (alternative == nullptr) return none;
    return *alternative;
  }
  /** Calls `f` with the reference to whichever alternative the object is. */
  template <class F>
  decltype(auto) visit(F&& f) const {
    return std::visit(std::forward<F>(f), value_);
  }

  [[nodiscard]] const void* identity() const noexcept {
    return std::visit([](const auto& alternative) { return alternative.identity(); }, value_);
  }
  [[nodiscard]] WeakToken weakToken() const noexcept {
    return std::visit([](const auto& alternative) { return WeakToken(alternative); }, value_);
  }
  [[nodiscard]] bool isNullHandle() const noexcept { return identity() == nullptr; }
  friend bool operator==(const Union& a, const Union& b) noexcept { return a.identity() == b.identity(); }
  template <class T>
    requires(std::same_as<T, Ts> || ...)
  friend bool operator==(const Union& a, const Ref<T>& b) noexcept {
    return a.identity() == b.identity();
  }

  /** Used by `base::fromJson`. */
  static Union fromJson(const Json& json, const std::string& where) {
    Union out;
    if constexpr ((detail::Tagged<Ts> && ...)) {
      if (!json.isObject()) detail::noAlternative(where, json);
      if ((readIfTagMatches<Ts>(json, where, out) || ...)) return out;
    } else {
      if ((readIfFits<Ts>(json, where, out) || ...)) return out;
    }
    detail::noAlternative(where, json);
  }

 private:
  template <class T>
  static bool readIfTagMatches(const Json& json, const std::string& where, Union& out) {
    const T probe{};
    const T* const kind = nullptr;
    if (!toJson(probe.*clTagMember(kind)).deepEquals(json[std::string(clTagName(kind))])) return false;
    out = Union(base::fromJson<Ref<T>>(json, where));
    return true;
  }
  template <class T>
  static bool readIfFits(const Json& json, const std::string& where, Union& out) {
    try {
      out = Union(base::fromJson<Ref<T>>(json, where));
      return true;
    } catch (const Error&) {
      return false;
    }
  }

  std::variant<Ref<Ts>...> value_;
};

template <class... Ts>
struct HandleTraits<Union<Ts...>> {
  static constexpr bool isHandle = true;
  static Union<Ts...> null() noexcept { return Union<Ts...>(detail::NullHandle{}); }
  static bool isNull(const Union<Ts...>& value) noexcept { return value.isNullHandle(); }
};

namespace detail {
template <class T>
struct IsUnion : std::false_type {};
template <class... Ts>
struct IsUnion<Union<Ts...>> : std::true_type {};
}  // namespace detail

}  // namespace cl::base

/** Declares the field that tells this alternative of a union apart; the field's default is its value. */
#define CL_TAG(Type, field)                                      \
  constexpr std::string_view clTagName(const Type* /*unused*/) { \
    return #field;                                               \
  }                                                              \
  constexpr auto clTagMember(const Type* /*unused*/) {           \
    return &Type::field;                                         \
  }                                                              \
  static_assert(true, "CL_TAG ends with a semicolon")

/** A field that every alternative of the union has, read without asking which alternative it is. */
#define CL_GET(value, field) ((value).visit([](const auto& clAlternative) { return clAlternative->field; }))
