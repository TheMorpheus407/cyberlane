// The typed arrays of JavaScript: fixed length, zero-filled, elements of one machine type. Like `Array` they are
// references to a shared buffer. Reading `a[i]` gives a number (`double`); writing is `a.set(i, value)` and converts
// the number as JavaScript does (an Int32Array wraps into 32 bits, a Uint8Array into 8). Reading or writing outside
// the array fails loudly.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "base/array.h"
#include "base/number.h"
#include "base/optional.h"
#include "base/ref.h"

namespace cl::base {

template <class E>
class TypedArray {
  struct Data {
    std::vector<E> items;
  };

 public:
  /** An empty array; a field of this type is given its real array by assignment. */
  TypedArray() : data_(create<Data>()) {}
  /** `new Int32Array(n)`: n zeros. */
  explicit TypedArray(double length) : TypedArray() {
    if (!(length >= 0) || !isInteger(length)) detail::badLength(length);
    data_->items.assign(static_cast<std::size_t>(length), E{});
  }
  explicit TypedArray(detail::NullHandle /*unused*/) noexcept {}

  /** `new Uint8Array(other)`: a copy with its own buffer. */
  static TypedArray from(const TypedArray& other) {
    TypedArray out;
    out.data_->items = other.data_->items;
    return out;
  }
  /** `new Float64Array(list)` and `Float64Array.from(list)`. */
  static TypedArray from(const Array<double>& list) {
    TypedArray out(list.length());
    double index = 0;
    for (const double value : list) out.set(index++, value);
    return out;
  }

  /** `a.length`. */
  [[nodiscard]] double length() const { return countOf(data_->items.size()); }

  /** The numbers in place, for the inner loop of a search: unchecked. Valid as long as the array (its length is fixed). */
  [[nodiscard]] E* data() const noexcept { return data_->items.data(); }

  /** `a[i]` read. */
  double operator[](double index) const {
    const std::vector<E>& items = data_->items;
    return static_cast<double>(items[checkedIndex(index, items.size())]);
  }
  /** `a[i] = value`. */
  void set(double index, double value) const {
    std::vector<E>& items = data_->items;
    items[checkedIndex(index, items.size())] = convert(value);
  }
  /** `a.fill(value, start, end)`: in place; gives the same array. */
  TypedArray fill(double value, double start = 0, double end = Infinity) const {  // NOLINT(modernize-use-nodiscard)
    std::vector<E>& items = data_->items;
    const E element = convert(value);
    const std::size_t to = relative(end, items.size());
    for (std::size_t i = relative(start, items.size()); i < to; ++i) items[i] = element;
    return *this;
  }
  /** `a.slice(start, end)`: a copy with its own buffer. */
  [[nodiscard]] TypedArray slice(double start = 0, double end = Infinity) const {
    const std::vector<E>& items = data_->items;
    const std::size_t from = relative(start, items.size());
    const std::size_t to = relative(end, items.size());
    TypedArray out;
    if (from < to) out.data_->items.assign(items.begin() + static_cast<std::ptrdiff_t>(from), items.begin() + static_cast<std::ptrdiff_t>(to));
    return out;
  }
  /** `a.indexOf(value)`, -1 if absent. */
  [[nodiscard]] double indexOf(double value) const {
    const std::vector<E>& items = data_->items;
    for (std::size_t i = 0; i < items.size(); ++i) {
      if (static_cast<double>(items[i]) == value) return static_cast<double>(i);
    }
    return -1;
  }

  friend bool operator==(const TypedArray& a, const TypedArray& b) noexcept { return a.data_ == b.data_; }
  [[nodiscard]] const void* identity() const noexcept { return data_.identity(); }
  [[nodiscard]] WeakToken weakToken() const noexcept { return WeakToken(data_); }
  [[nodiscard]] bool isNullHandle() const noexcept { return data_ == nullptr; }

  /** `for (const x of a)`. */
  class Iterator {
   public:
    Iterator(const TypedArray& array, std::size_t position) : array_(array), position_(position) {}
    double operator*() const { return static_cast<double>(array_.data_->items[position_]); }
    Iterator& operator++() {
      ++position_;
      return *this;
    }
    bool operator!=(const Iterator& /*end*/) const { return position_ < array_.data_->items.size(); }

   private:
    TypedArray array_;
    std::size_t position_;
  };
  [[nodiscard]] Iterator begin() const { return Iterator(*this, 0); }
  [[nodiscard]] Iterator end() const { return Iterator(*this, 0); }

 private:
  /** The conversion a store into a typed array performs. */
  static E convert(double value) noexcept {
    if constexpr (std::floating_point<E>) {
      return static_cast<E>(value);
    } else {
      // Wrap into 32 bits, then keep the low bits of the element type (modular in C++20).
      return static_cast<E>(toUint32(value));
    }
  }
  static std::size_t relative(double position, std::size_t size) {
    const auto length = static_cast<double>(size);
    if (position != position) return 0;
    const double whole = trunc(position);
    if (whole < 0) return static_cast<std::size_t>(max(length + whole, 0));
    return static_cast<std::size_t>(min(whole, length));
  }

  Ref<Data> data_;
};

template <class E>
struct HandleTraits<TypedArray<E>> {
  static constexpr bool isHandle = true;
  static TypedArray<E> null() noexcept { return TypedArray<E>(detail::NullHandle{}); }
  static bool isNull(const TypedArray<E>& array) noexcept { return array.isNullHandle(); }
};

using Int8Array = TypedArray<std::int8_t>;
using Uint8Array = TypedArray<std::uint8_t>;
using Int16Array = TypedArray<std::int16_t>;
using Uint16Array = TypedArray<std::uint16_t>;
using Int32Array = TypedArray<std::int32_t>;
using Uint32Array = TypedArray<std::uint32_t>;
using Float32Array = TypedArray<float>;
using Float64Array = TypedArray<double>;

}  // namespace cl::base
