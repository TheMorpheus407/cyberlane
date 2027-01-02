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
#include <cstdint>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>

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

/** What a union keeps its object as; never defined. */
struct AnyObject;

template <class T>
concept Tagged = requires(const T* alternative) { clTagName(alternative); };
}  // namespace detail

/**
 * The object without its type and the position of its type among the alternatives. Every alternative is the same kind
 * of reference, so copying and destroying a union is one function for all of them; a `std::variant` of the references
 * makes a table of functions for each of its operations, in every file that reads the header of a union.
 */
template <class... Ts>
class Union {
  template <class T>
  static constexpr bool kHolds = (std::same_as<T, Ts> || ...);

 public:
  Union() noexcept = default;
  explicit Union(detail::NullHandle /*unused*/) noexcept {}
  template <class T>
    requires(kHolds<T>)
  Union(const Ref<T>& alternative)  // NOLINT(google-explicit-constructor)
      : object_(detail::RefAccess::recast<detail::AnyObject>(alternative)), index_(indexOf<T>()) {}

  /** Whether the object is a `T`. */
  template <class T>
    requires(kHolds<T>)
  [[nodiscard]] bool is() const noexcept {
    return index_ == indexOf<T>();
  }
  /** The object as a `T`; fails if it is another alternative. */
  template <class T>
    requires(kHolds<T>)
  [[nodiscard]] Ref<T> as() const {
    if (!is<T>()) detail::wrongAlternative();
    return detail::RefAccess::recast<T>(object_);
  }
  /** The object as a `T`, or empty if it is another alternative. */
  template <class T>
    requires(kHolds<T>)
  [[nodiscard]] Opt<Ref<T>> tryAs() const noexcept {
    if (!is<T>()) return none;
    return detail::RefAccess::recast<T>(object_);
  }
  /** Calls `f` with the reference to whichever alternative the object is. */
  template <class F>
  decltype(auto) visit(F&& f) const {
    return visitFrom<0, Ts...>(f);
  }

  [[nodiscard]] const void* identity() const noexcept { return object_.identity(); }
  [[nodiscard]] WeakToken weakToken() const noexcept { return WeakToken(object_); }
  [[nodiscard]] bool isNullHandle() const noexcept { return identity() == nullptr; }
  friend bool operator==(const Union& a, const Union& b) noexcept { return a.identity() == b.identity(); }
  template <class T>
    requires(kHolds<T>)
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

  template <class T>
  static constexpr std::uint8_t indexOf() noexcept {
    std::uint8_t index = 0;
    static_cast<void>(((std::same_as<T, Ts> || (++index, false)) || ...));
    return index;
  }

  /** Calls `f` if the object is the alternative at `I`, the first of `T, Rest...`, else tries those behind it. */
  template <std::size_t I, class T, class... Rest, class F>
  decltype(auto) visitFrom(F& f) const {
    if constexpr (sizeof...(Rest) > 0) {
      using Next = std::tuple_element_t<0, std::tuple<Rest...>>;
      static_assert(std::same_as<std::invoke_result_t<F&, const Ref<T>&>, std::invoke_result_t<F&, const Ref<Next>&>>,
                    "a visitor gives the same type for every alternative");
      if (index_ != I) return visitFrom<I + 1, Rest...>(f);
    }
    const Ref<T> alternative = detail::RefAccess::recast<T>(object_);
    return f(alternative);
  }

  Ref<detail::AnyObject> object_;
  std::uint8_t index_ = 0;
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
