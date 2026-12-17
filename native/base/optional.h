// `T | undefined` and optional fields are `Opt<T>`; `T | null` is `Null<T>`. Both behave alike in code and differ in
// JSON: an empty `Opt` is left out of an object, an empty `Null` is written as `null`.
//
// For values (numbers, booleans, strings, enums) there is deliberately no conversion to `bool`: `if (x)` on an
// optional number means "present and not zero" in JavaScript and would mean "present" here. Write `x.has()`.
// For objects and containers (handles) `if (x)` is the JavaScript meaning and is allowed.
#pragma once

#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>

#include "base/error.h"
#include "base/ref.h"

namespace cl::base {

/** The empty optional: `undefined` or `null`, whichever the declared type says. */
struct None {};
inline constexpr None none{};

/**
 * Describes a handle type: a type whose values refer to a shared object and that has an empty state of its own.
 * Specialised for `Ref` here and for the containers in their headers.
 */
template <class T>
struct HandleTraits {
  static constexpr bool isHandle = false;
};

template <class T>
struct HandleTraits<Ref<T>> {
  static constexpr bool isHandle = true;
  static Ref<T> null() noexcept { return Ref<T>(); }
  static bool isNull(const Ref<T>& ref) noexcept { return ref == nullptr; }
};

template <class T>
concept Handle = HandleTraits<T>::isHandle;

namespace detail {
[[noreturn]] void emptyOptional();
}

template <class T, bool kWritesNull>
class Maybe;

template <class T>
struct IsMaybe : std::false_type {};
template <class T, bool kWritesNull>
struct IsMaybe<Maybe<T, kWritesNull>> : std::true_type {};

/** Optional value: storage is a `std::optional`. */
template <class T, bool kWritesNull>
  requires(!Handle<T>)
class Maybe<T, kWritesNull> {
 public:
  using Value = T;

  Maybe() noexcept = default;
  Maybe(None) noexcept {}  // NOLINT(google-explicit-constructor)
  template <class U = T>
    requires(std::constructible_from<T, U&&> && !std::same_as<std::remove_cvref_t<U>, Maybe> && !std::same_as<std::remove_cvref_t<U>, None>)
  Maybe(U&& value)  // NOLINT(google-explicit-constructor): a value is an optional that has it
      : value_(std::in_place, std::forward<U>(value)) {}
  Maybe(const Maybe<T, !kWritesNull>& other)  // NOLINT(google-explicit-constructor)
      : value_(other.has() ? std::optional<T>(*other) : std::nullopt) {}

  [[nodiscard]] bool has() const noexcept { return value_.has_value(); }
  /** The value (`x!`), as a copy: no C++ reference into the optional gets out. Fails if empty. */
  T operator*() const {
    if (!value_) detail::emptyOptional();
    return *value_;
  }
  const T* operator->() const {
    if (!value_) detail::emptyOptional();
    return &*value_;
  }
  /** `x ?? fallback`, for a fallback without side effects. */
  [[nodiscard]] T orElse(T fallback) const { return value_ ? *value_ : std::move(fallback); }

  friend bool operator==(const Maybe& a, const Maybe& b) { return a.value_ == b.value_; }
  friend bool operator==(const Maybe& a, None) noexcept { return !a.has(); }
  /** `x === value`: false for an empty optional. */
  template <class U>
    requires(!IsMaybe<U>::value && !std::same_as<U, None> && std::convertible_to<const U&, T>)
  friend bool operator==(const Maybe& a, const U& b) {
    return a.has() && *a == static_cast<T>(b);
  }

 private:
  std::optional<T> value_;
};

/** Optional handle: storage is the handle itself, empty is its null state. */
template <class T, bool kWritesNull>
  requires Handle<T>
class Maybe<T, kWritesNull> {
 public:
  using Value = T;

  Maybe() noexcept : value_(HandleTraits<T>::null()) {}
  Maybe(None) noexcept : Maybe() {}            // NOLINT(google-explicit-constructor)
  Maybe(std::nullptr_t) noexcept : Maybe() {}  // NOLINT(google-explicit-constructor)
  template <class U = T>
    requires(std::constructible_from<T, U&&> && !std::same_as<std::remove_cvref_t<U>, Maybe> && !std::same_as<std::remove_cvref_t<U>, None> &&
             !std::same_as<std::remove_cvref_t<U>, std::nullptr_t>)
  Maybe(U&& value)  // NOLINT(google-explicit-constructor)
      : value_(std::forward<U>(value)) {}
  Maybe(const Maybe<T, !kWritesNull>& other)  // NOLINT(google-explicit-constructor)
      : value_(other.has() ? *other : HandleTraits<T>::null()) {}

  [[nodiscard]] bool has() const noexcept { return !HandleTraits<T>::isNull(value_); }
  explicit operator bool() const noexcept { return has(); }
  /** The handle (`x!`). Fails if empty. */
  T operator*() const {
    if (!has()) detail::emptyOptional();
    return value_;
  }
  /** Members of the object behind the handle: `x->field` for a `Ref`, `x->push(v)` for a container. */
  decltype(auto) operator->() const {
    if (!has()) detail::emptyOptional();
    if constexpr (requires { value_.operator->(); }) {
      return (value_);
    } else {
      return &value_;
    }
  }
  [[nodiscard]] T orElse(T fallback) const { return has() ? value_ : std::move(fallback); }

  /** Identity, as `===` on two object references. */
  friend bool operator==(const Maybe& a, const Maybe& b) noexcept {
    if (!a.has() || !b.has()) return a.has() == b.has();
    return a.value_ == b.value_;
  }
  friend bool operator==(const Maybe& a, None) noexcept { return !a.has(); }
  friend bool operator==(const Maybe& a, std::nullptr_t) noexcept { return !a.has(); }
  friend bool operator==(const Maybe& a, const T& b) noexcept { return a.has() && a.value_ == b; }

 private:
  T value_;
};

template <class T>
using Opt = Maybe<T, false>;
template <class T>
using Null = Maybe<T, true>;

}  // namespace cl::base
