// Function values and variables that closures share.
//
//   (x: number) => boolean                  base::Fn<bool(double)>
//
// A closure that escapes the function that made it (it is returned or stored) must not capture by C++ reference:
// it captures by value (`[=]`), which for objects and containers is the JavaScript meaning, since they are
// references. A local number, boolean or string that such a closure changes, or that is changed after the closure
// was made, lives in a `base::Cell` so that both sides see the same variable:
//
//   let count = 0;                           const base::Cell<double> count(0);
//   return () => ++count;                    return [=] { count.set(count.get() + 1); return count.get(); };
//
// A local helper function that does not escape captures by reference (`[&]`) and needs none of this.
#pragma once

#include <functional>
#include <utility>

#include "base/optional.h"
#include "base/ref.h"

namespace cl::base {

template <class Signature>
using Fn = std::function<Signature>;

template <class Signature>
struct HandleTraits<std::function<Signature>> {
  static constexpr bool isHandle = true;
  static std::function<Signature> null() noexcept { return nullptr; }
  static bool isNull(const std::function<Signature>& fn) noexcept { return fn == nullptr; }
};

/** One variable shared by everyone who holds the cell. */
template <class T>
class Cell {
 public:
  explicit Cell(T initial = T{}) : value_(make<T>(std::move(initial))) {}
  [[nodiscard]] T get() const { return *value_; }
  void set(T value) const { *value_ = std::move(value); }

 private:
  Ref<T> value_;
};

}  // namespace cl::base
