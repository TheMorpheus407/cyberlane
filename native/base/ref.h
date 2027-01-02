// Shared objects with the semantics of a JavaScript object reference: copying a `Ref` copies the reference, `==`
// compares identity, and the object lives as long as someone holds it. Counting is not atomic: an object belongs to
// the thread that made it, exactly as in JavaScript, where workers share nothing.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <new>
#include <type_traits>
#include <utility>

#include "base/error.h"

namespace cl::base {

template <class T>
class Ref;
template <class T>
class WeakRef;
class WeakToken;

namespace detail {

/** Header of every shared object. `weak` counts the weak holders plus one for all strong holders together. */
struct Block {
  std::uint32_t strong = 1;
  std::uint32_t weak = 1;
  void (*destroy)(Block*) noexcept = nullptr;
  void (*release)(Block*) noexcept = nullptr;
};

template <class T>
struct Box : Block {
  union {
    T value;
  };
  Box() noexcept {}   // NOLINT: the value is constructed by the factory below
  ~Box() noexcept {}  // NOLINT: the value is destroyed through Block::destroy
  Box(const Box&) = delete;
  Box& operator=(const Box&) = delete;
};

[[noreturn]] void nullDereference();
[[noreturn]] void selfOutsideRef();

inline void retainStrong(Block* block) noexcept {
  if (block != nullptr) ++block->strong;
}
// GCC 16 (-O2) inlines these into the destructor of the std::variant inside base::Json and reports the decrement
// as an access through a null Block, on a path its threading makes up past the null check on the same line. An
// early return reads the same to it; only keeping both functions out of line silences it, at the price of a call
// for every released reference. The suppression covers these two functions and GCC only; Clang is clean here.
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Warray-bounds"
#endif
inline void releaseWeak(Block* block) noexcept {
  if (block != nullptr && --block->weak == 0) block->release(block);
}
inline void releaseStrong(Block* block) noexcept {
  if (block != nullptr && --block->strong == 0) {
    block->destroy(block);
    releaseWeak(block);
  }
}
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif

/** Marks the empty state of a handle type inside `Opt` and `Null` (base/optional.h). */
struct NullHandle {};

struct RefAccess;

}  // namespace detail

/**
 * Base of a class whose methods need a `Ref` to their own object: `base::self(this)`. Only objects made by
 * `base::create` have one, and not yet inside their constructor.
 */
class Self {
 public:
  Self(const Self&) noexcept {}
  Self& operator=(const Self&) noexcept { return *this; }  // NOLINT(bugprone-unhandled-self-assignment): the block is not copied

 protected:
  Self() noexcept = default;
  ~Self() = default;

 private:
  friend struct detail::RefAccess;
  detail::Block* selfBlock_ = nullptr;
};

template <class T>
class Ref {
 public:
  Ref() noexcept = default;
  Ref(std::nullptr_t) noexcept {}  // NOLINT(google-explicit-constructor): `nullptr` is the null reference
  Ref(const Ref& other) noexcept : object_(other.object_), block_(other.block_) { detail::retainStrong(block_); }
  Ref(Ref&& other) noexcept : object_(other.object_), block_(other.block_) {
    other.object_ = nullptr;
    other.block_ = nullptr;
  }
  /** A reference to a derived class is a reference to its base. */
  template <class U>
    requires(!std::same_as<U, T> && std::convertible_to<U*, T*>)
  Ref(const Ref<U>& other) noexcept  // NOLINT(google-explicit-constructor)
      : object_(other.object_), block_(other.block_) {
    detail::retainStrong(block_);
  }
  ~Ref() { detail::releaseStrong(block_); }

  Ref& operator=(const Ref& other) noexcept {
    Ref copy(other);
    swap(copy);
    return *this;
  }
  Ref& operator=(Ref&& other) noexcept {
    Ref moved(std::move(other));
    swap(moved);
    return *this;
  }

  void swap(Ref& other) noexcept {
    std::swap(object_, other.object_);
    std::swap(block_, other.block_);
  }

  T* operator->() const {
    if (object_ == nullptr) detail::nullDereference();
    return object_;
  }
  T& operator*() const
    requires(!std::is_void_v<T>)
  {
    if (object_ == nullptr) detail::nullDereference();
    return *object_;
  }
  explicit operator bool() const noexcept { return object_ != nullptr; }

  /** The address that stands for the object's identity, null for the null reference. */
  [[nodiscard]] const void* identity() const noexcept { return block_; }

  /** The same object as a `U`, or the null reference when it is not one (`instanceof` followed by a cast). */
  template <class U>
  [[nodiscard]] Ref<U> as() const noexcept {
    U* cast = dynamic_cast<U*>(object_);
    if (cast == nullptr) return Ref<U>();
    detail::retainStrong(block_);
    return Ref<U>(cast, block_);
  }
  /** `x instanceof U`. */
  template <class U>
  [[nodiscard]] bool is() const noexcept {
    return dynamic_cast<U*>(object_) != nullptr;
  }

  template <class U>
  friend bool operator==(const Ref& a, const Ref<U>& b) noexcept {
    return a.identity() == b.identity();
  }
  friend bool operator==(const Ref& a, std::nullptr_t) noexcept { return a.object_ == nullptr; }

 private:
  template <class U>
  friend class Ref;
  template <class U>
  friend class WeakRef;
  friend class WeakToken;
  friend struct detail::RefAccess;

  /** Adopts one strong count. */
  Ref(T* object, detail::Block* block) noexcept : object_(object), block_(block) {}

  T* object_ = nullptr;
  detail::Block* block_ = nullptr;
};

/** Keeps the identity of an object without keeping the object alive; what the keys of a `WeakMap` are made of. */
class WeakToken {
 public:
  WeakToken() noexcept = default;
  template <class T>
  explicit WeakToken(const Ref<T>& ref) noexcept : block_(ref.block_) {
    if (block_ != nullptr) ++block_->weak;
  }
  WeakToken(const WeakToken& other) noexcept : block_(other.block_) {
    if (block_ != nullptr) ++block_->weak;
  }
  WeakToken(WeakToken&& other) noexcept : block_(other.block_) { other.block_ = nullptr; }
  ~WeakToken() { detail::releaseWeak(block_); }
  WeakToken& operator=(WeakToken other) noexcept {
    std::swap(block_, other.block_);
    return *this;
  }

  [[nodiscard]] bool alive() const noexcept { return block_ != nullptr && block_->strong > 0; }
  [[nodiscard]] const void* identity() const noexcept { return block_; }

 private:
  template <class T>
  friend class WeakRef;
  detail::Block* block_ = nullptr;
};

/** A reference that does not keep its object alive (`WeakRef` in JavaScript). `lock` gives the object or null. */
template <class T>
class WeakRef {
 public:
  WeakRef() noexcept = default;
  WeakRef(const Ref<T>& ref) noexcept  // NOLINT(google-explicit-constructor)
      : object_(ref.object_), token_(ref) {}

  [[nodiscard]] Ref<T> lock() const noexcept {
    if (!token_.alive()) return Ref<T>();
    detail::retainStrong(token_.block_);
    return Ref<T>(object_, token_.block_);
  }
  [[nodiscard]] bool alive() const noexcept { return token_.alive(); }

 private:
  T* object_ = nullptr;
  WeakToken token_;
};

namespace detail {

struct RefAccess {
  /** The same object behind another type: to keep it without its type, and back to the type it is known to have. */
  template <class To, class From>
  static Ref<To> recast(const Ref<From>& object) noexcept {
    retainStrong(object.block_);
    return Ref<To>(reinterpret_cast<To*>(object.object_), object.block_);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  }

  template <class T, class... Args>
  static Ref<T> construct(Args&&... args) {
    // The one place that owns raw memory: the block lives until its last strong and weak holder are gone.
    // NOLINTBEGIN(cppcoreguidelines-owning-memory)
    auto* box = new Box<T>();
    try {
      ::new (static_cast<void*>(std::addressof(box->value))) T(std::forward<Args>(args)...);
    } catch (...) {
      delete box;
      throw;
    }
    box->destroy = [](Block* block) noexcept {
      static_cast<Box<T>*>(block)->value.~T();
    };
    box->release = [](Block* block) noexcept {
      delete static_cast<Box<T>*>(block);
    };
    // NOLINTEND(cppcoreguidelines-owning-memory)
    if constexpr (std::derived_from<T, Self>) static_cast<Self&>(box->value).selfBlock_ = box;
    return Ref<T>(std::addressof(box->value), box);
  }

  template <class T>
  static Ref<T> self(T* object) {
    Block* block = static_cast<Self*>(object)->selfBlock_;
    if (block == nullptr || block->strong == 0) selfOutsideRef();
    ++block->strong;
    return Ref<T>(object, block);
  }
};

}  // namespace detail

/** A new shared record from a value: `{ x: 1, y: 2 }` is `base::make<Point>({.x = 1, .y = 2})`. */
template <class T>
[[nodiscard]] Ref<T> make(T&& value) {
  return detail::RefAccess::construct<T>(std::move(value));  // NOLINT(bugprone-move-forwarding-reference): T is given, not deduced
}
/** A new shared record that copies the fields of another one: `{ ...p }` is `base::make<Point>(*p)`. */
template <class T>
[[nodiscard]] Ref<T> make(const T& value) {
  return detail::RefAccess::construct<T>(value);
}
/** A new object of a class through its constructor: `new Thing(a, b)` is `base::create<Thing>(a, b)`. */
template <class T, class... Args>
[[nodiscard]] Ref<T> create(Args&&... args) {
  return detail::RefAccess::construct<T>(std::forward<Args>(args)...);
}

/** Inside a method of a class derived from `Self`: the reference to `this`. */
template <std::derived_from<Self> T>
[[nodiscard]] Ref<T> self(T* object) {
  return detail::RefAccess::self(object);
}

}  // namespace cl::base
