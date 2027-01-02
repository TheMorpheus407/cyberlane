// `T[]` of TypeScript: `base::Array<T>`. An `Array` is a reference to a shared list, as in JavaScript: copying it
// copies the reference, a function that gets one changes the caller's list, `==` compares identity, and `slice()`
// makes a copy. Positions and lengths are numbers (`double`).
//
// Reading is `a[i]` and gives the element by value; writing is `a.set(i, value)`, which also grows the list as
// `a[a.length] = value` does. No element is handed out as a C++ reference, so nothing can dangle when the list grows;
// the one exception is `peek()`, for inner loops that change nothing. Reading outside the list fails loudly instead of
// giving `undefined`; where the TypeScript relies on `undefined` there, read with `a.get(i)`, which gives an `Opt<T>`.
#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "base/enum.h"
#include "base/error.h"
#include "base/number.h"
#include "base/optional.h"
#include "base/ref.h"
#include "base/sort.h"
#include "base/string.h"

namespace cl::base {

namespace detail {
[[noreturn]] void badLength(double length);

/** Calls a JavaScript-style callback with (element) or (element, index), whichever it takes. */
template <class F, class T>
decltype(auto) callWithIndex(F& f, const T& element, std::size_t index) {
  if constexpr (std::invocable<F&, const T&, double>) {
    return f(element, static_cast<double>(index));
  } else {
    return f(element);
  }
}

/** `===` on two values: identity for handles, value for the rest. */
template <class T>
bool strictEquals(const T& a, const T& b) {
  return a == b;
}
/** The equality of `includes`, `Set` and `Map`: as `===`, except that NaN equals NaN. */
template <class T>
bool sameValueZero(const T& a, const T& b) {
  if constexpr (std::floating_point<T>) {
    return a == b || (isNaN(a) && isNaN(b));
  } else {
    return a == b;
  }
}
}  // namespace detail

template <class T>
class Array {
  // std::vector<bool> hands out proxies; booleans are stored as bytes instead.
  using Stored = std::conditional_t<std::same_as<T, bool>, unsigned char, T>;
  struct Data {
    std::vector<Stored> items;
  };

 public:
  using Element = T;

  /** `[]`: a new empty list. */
  Array() : data_(create<Data>()) {}
  /** `[a, b, c]`. */
  Array(std::initializer_list<T> items) : Array() { data_->items.assign(items.begin(), items.end()); }
  explicit Array(detail::NullHandle /*unused*/) noexcept {}

  /** `new Array(n).fill(value)`. */
  static Array filled(double length, const T& value) {
    Array out;
    out.data_->items.assign(count(length), static_cast<Stored>(value));
    return out;
  }
  /** `Array.from(iterable)` and `[...iterable]`. */
  template <class Range>
  static Array from(const Range& range) {
    Array out;
    for (const auto& element : range) out.push(element);
    return out;
  }

  /** `a.length`. */
  [[nodiscard]] double length() const { return countOf(items().size()); }
  /** `a.length = n`. */
  void setLength(double length) const { items().resize(count(length)); }

  /** The elements in place, for an inner loop that copies none of them. Valid until the list changes. */
  [[nodiscard]] const std::vector<Stored>& peek() const { return items(); }

  /** `a[i]` read; fails outside the list. */
  T operator[](double index) const {
    const std::vector<Stored>& list = items();
    return static_cast<T>(list[checkedIndex(index, list.size())]);
  }
  /** `a[i]` read where the TypeScript expects `undefined` outside the list. */
  [[nodiscard]] Opt<T> get(double index) const {
    const std::vector<Stored>& list = items();
    if (!(index >= 0 && index < countOf(list.size())) || !isInteger(index)) return none;
    return static_cast<T>(list[static_cast<std::size_t>(index)]);
  }
  /** `a.at(i)`: negative positions count from the end. */
  [[nodiscard]] Opt<T> at(double index) const { return get(index < 0 ? length() + index : index); }
  /** `a[i] = value`; a position beyond the end grows the list, the gap filled with default values. */
  void set(double index, const T& value) const {
    std::vector<Stored>& list = items();
    if (!(index >= 0) || !isInteger(index)) detail::badIndex(index, list.size());
    const auto position = static_cast<std::size_t>(index);
    if (position >= list.size()) list.resize(position + 1);
    list[position] = static_cast<Stored>(value);
  }

  /** `a.push(value)`; gives the new length. */
  double push(const T& value) const {
    items().push_back(static_cast<Stored>(value));
    return length();
  }
  template <class... Rest>
  double push(const T& first, const T& second, const Rest&... rest) const {
    push(first);
    push(second);
    (push(rest), ...);
    return length();
  }
  /** `a.pop()`, empty for an empty list. */
  Opt<T> pop() const {
    std::vector<Stored>& list = items();
    if (list.empty()) return none;
    T last = static_cast<T>(std::move(list.back()));
    list.pop_back();
    return last;
  }
  /** `a.shift()`, empty for an empty list. */
  Opt<T> shift() const {
    std::vector<Stored>& list = items();
    if (list.empty()) return none;
    T first = static_cast<T>(std::move(list.front()));
    list.erase(list.begin());
    return first;
  }
  /** `a.unshift(value)`; gives the new length. */
  double unshift(const T& value) const {
    std::vector<Stored>& list = items();
    list.insert(list.begin(), static_cast<Stored>(value));
    return length();
  }

  /** `a.slice(start, end)`: a new list; negative positions count from the end. */
  [[nodiscard]] Array slice(double start = 0, double end = Infinity) const {
    const std::vector<Stored>& list = items();
    const std::size_t from = relative(start, list.size());
    const std::size_t to = relative(end, list.size());
    Array out;
    if (from < to) out.data_->items.assign(list.begin() + diff(from), list.begin() + diff(to));
    return out;
  }
  /** `a.splice(start, deleteCount, ...insert)`: removes and inserts in place; gives the removed elements. */
  Array splice(double start, double deleteCount = Infinity, std::initializer_list<T> insert = {}) const {
    std::vector<Stored>& list = items();
    const std::size_t from = relative(start, list.size());
    const double available = static_cast<double>(list.size() - from);
    const auto removedCount = static_cast<std::size_t>(min(max(deleteCount != deleteCount ? 0 : trunc(deleteCount), 0), available));
    Array removed;
    removed.data_->items.assign(list.begin() + diff(from), list.begin() + diff(from + removedCount));
    list.erase(list.begin() + diff(from), list.begin() + diff(from + removedCount));
    list.insert(list.begin() + diff(from), insert.begin(), insert.end());
    return removed;
  }
  /** `a.splice(start, deleteCount, ...other)`: the same, inserting the elements of another list. */
  Array splice(double start, double deleteCount, const Array& insert) const {
    const std::vector<Stored> inserted = insert.items();
    const Array removed = splice(start, deleteCount);
    items().insert(items().begin() + diff(relative(start, items().size())), inserted.begin(), inserted.end());
    return removed;
  }
  /** `a.concat(b)`: a new list. */
  [[nodiscard]] Array concat(const Array& other) const {
    Array out = slice();
    const std::vector<Stored> tail = other.items();
    out.data_->items.insert(out.data_->items.end(), tail.begin(), tail.end());
    return out;
  }
  /** `a.reverse()`: in place; gives the same list. */
  Array reverse() const {  // NOLINT(modernize-use-nodiscard)
    std::reverse(items().begin(), items().end());
    return *this;
  }
  /** `a.fill(value, start, end)`: in place; gives the same list. */
  Array fill(const T& value, double start = 0, double end = Infinity) const {  // NOLINT(modernize-use-nodiscard)
    std::vector<Stored>& list = items();
    const std::size_t to = relative(end, list.size());
    for (std::size_t i = relative(start, list.size()); i < to; ++i) list[i] = static_cast<Stored>(value);
    return *this;
  }

  /** `a.indexOf(value, from)`, -1 if absent. NaN is never found, as in JavaScript. */
  [[nodiscard]] double indexOf(const T& value, double from = 0) const {
    const std::vector<Stored>& list = items();
    for (std::size_t i = relative(from, list.size()); i < list.size(); ++i) {
      if (detail::strictEquals(static_cast<T>(list[i]), value)) return static_cast<double>(i);
    }
    return -1;
  }
  /** `a.lastIndexOf(value)`, -1 if absent. */
  [[nodiscard]] double lastIndexOf(const T& value) const {
    const std::vector<Stored>& list = items();
    for (std::size_t i = list.size(); i > 0; --i) {
      if (detail::strictEquals(static_cast<T>(list[i - 1]), value)) return static_cast<double>(i - 1);
    }
    return -1;
  }
  /** `a.includes(value)`; finds NaN. */
  [[nodiscard]] bool includes(const T& value) const {
    const std::vector<Stored>& list = items();
    return std::any_of(list.begin(), list.end(), [&](const Stored& item) { return detail::sameValueZero(static_cast<T>(item), value); });
  }
  /** `a.join(separator)`. */
  [[nodiscard]] std::string join(std::string_view separator = ",") const {
    const std::vector<Stored>& list = items();
    std::string out;
    for (std::size_t i = 0; i < list.size(); ++i) {
      if (i > 0) out += separator;
      out += str(static_cast<T>(list[i]));
    }
    return out;
  }

  // The callbacks take (element) or (element, index). As in JavaScript, the length is read once at the start and
  // elements that disappear during the walk are skipped.

  /** `a.map(f)`. */
  template <class F>
  [[nodiscard]] auto map(F&& f) const {
    using R = std::remove_cvref_t<decltype(detail::callWithIndex(f, std::declval<const T&>(), std::size_t{}))>;
    Array<R> out;
    walk([&](const T& element, std::size_t index) {
      out.push(detail::callWithIndex(f, element, index));
      return true;
    });
    return out;
  }
  /** `a.filter(f)`. */
  template <class F>
  [[nodiscard]] Array filter(F&& f) const {
    Array out;
    walk([&](const T& element, std::size_t index) {
      if (detail::callWithIndex(f, element, index)) out.push(element);
      return true;
    });
    return out;
  }
  /** `a.find(f)`, empty if no element matches. */
  template <class F>
  [[nodiscard]] Opt<T> find(F&& f) const {
    Opt<T> found;
    walk([&](const T& element, std::size_t index) {
      if (!detail::callWithIndex(f, element, index)) return true;
      found = element;
      return false;
    });
    return found;
  }
  /** `a.findIndex(f)`, -1 if no element matches. */
  template <class F>
  [[nodiscard]] double findIndex(F&& f) const {
    double found = -1;
    walk([&](const T& element, std::size_t index) {
      if (!detail::callWithIndex(f, element, index)) return true;
      found = static_cast<double>(index);
      return false;
    });
    return found;
  }
  /** `a.some(f)`. */
  template <class F>
  [[nodiscard]] bool some(F&& f) const {
    return findIndex(std::forward<F>(f)) >= 0;
  }
  /** `a.every(f)`. */
  template <class F>
  [[nodiscard]] bool every(F&& f) const {
    bool all = true;
    walk([&](const T& element, std::size_t index) {
      all = static_cast<bool>(detail::callWithIndex(f, element, index));
      return all;
    });
    return all;
  }
  /** `a.forEach(f)`. */
  template <class F>
  void forEach(F&& f) const {
    walk([&](const T& element, std::size_t index) {
      detail::callWithIndex(f, element, index);
      return true;
    });
  }
  /** `a.reduce(f, initial)`; `f` takes (accumulator, element) or (accumulator, element, index). */
  template <class F, class R>
  [[nodiscard]] R reduce(F&& f, R initial) const {
    walk([&](const T& element, std::size_t index) {
      if constexpr (std::invocable<F&, R, const T&, double>) {
        initial = f(std::move(initial), element, static_cast<double>(index));
      } else {
        initial = f(std::move(initial), element);
      }
      return true;
    });
    return initial;
  }
  /** `a.flatMap(f)` for an `f` that gives a list. */
  template <class F>
  [[nodiscard]] auto flatMap(F&& f) const {
    using Inner = std::remove_cvref_t<decltype(detail::callWithIndex(f, std::declval<const T&>(), std::size_t{}))>;
    Array<typename Inner::Element> out;
    walk([&](const T& element, std::size_t index) {
      for (const auto& inner : detail::callWithIndex(f, element, index)) out.push(inner);
      return true;
    });
    return out;
  }

  /**
   * `a.sort(compare)`: in place and stable; gives the same list. `compare(x, y)` answers a number: negative if x
   * comes first, positive if y does. The comparator is called exactly as Node calls it (base/sort.h).
   */
  template <class Compare>
  Array sort(Compare&& compare) const {  // NOLINT(modernize-use-nodiscard)
    std::vector<T> work(items().begin(), items().end());
    detail::timSort(work, compare);
    items().assign(work.begin(), work.end());
    return *this;
  }
  /** `a.sort()` without a comparator: by the text of the elements in code-unit order, also for numbers. */
  Array sort() const {  // NOLINT(modernize-use-nodiscard)
    return sort([](const T& x, const T& y) { return compare(str(x), str(y)); });
  }

  /** `a === b`: the same list, not equal contents. */
  friend bool operator==(const Array& a, const Array& b) noexcept { return a.data_ == b.data_; }
  [[nodiscard]] const void* identity() const noexcept { return data_.identity(); }
  [[nodiscard]] WeakToken weakToken() const noexcept { return WeakToken(data_); }
  [[nodiscard]] bool isNullHandle() const noexcept { return data_ == nullptr; }

  /** `for (const x of a)`: walks by position and reads the length anew at every step, as JavaScript does. */
  class Iterator {
   public:
    Iterator(const Array& array, std::size_t position) : array_(array), position_(position) {}
    T operator*() const { return static_cast<T>(array_.items()[position_]); }
    Iterator& operator++() {
      ++position_;
      return *this;
    }
    /** Only ever compared with the end. */
    bool operator!=(const Iterator& /*end*/) const { return position_ < array_.items().size(); }

   private:
    Array array_;
    std::size_t position_;
  };
  [[nodiscard]] Iterator begin() const { return Iterator(*this, 0); }
  [[nodiscard]] Iterator end() const { return Iterator(*this, 0); }

 private:
  template <class U>
  friend class Array;

  std::vector<Stored>& items() const { return data_->items; }

  static std::ptrdiff_t diff(std::size_t value) { return static_cast<std::ptrdiff_t>(value); }
  static std::size_t count(double length) {
    if (!(length >= 0 && length <= 4294967295.0) || !isInteger(length)) detail::badLength(length);
    return static_cast<std::size_t>(length);
  }
  /** Clamps a relative position (negative counts from the end) into 0 .. size. */
  static std::size_t relative(double position, std::size_t size) {
    const auto length = static_cast<double>(size);
    if (position != position) return 0;
    const double whole = trunc(position);
    if (whole < 0) return static_cast<std::size_t>(max(length + whole, 0));
    return static_cast<std::size_t>(min(whole, length));
  }
  /** Calls `visit(element, index)` for the elements present at the start, until it answers false. */
  template <class Visit>
  void walk(Visit&& visit) const {
    const std::size_t length = items().size();
    for (std::size_t i = 0; i < length && i < items().size(); ++i) {
      const T element = static_cast<T>(items()[i]);
      if (!visit(element, i)) return;
    }
  }

  Ref<Data> data_;
};

template <class T>
struct HandleTraits<Array<T>> {
  static constexpr bool isHandle = true;
  static Array<T> null() noexcept { return Array<T>(detail::NullHandle{}); }
  static bool isNull(const Array<T>& array) noexcept { return array.isNullHandle(); }
};

/** `Math.max(...list)`: minus infinity for an empty list. */
inline double max(const Array<double>& list) {
  double out = -Infinity;
  for (const double value : list) out = max(out, value);
  return out;
}
/** `Math.min(...list)`: plus infinity for an empty list. */
inline double min(const Array<double>& list) {
  double out = Infinity;
  for (const double value : list) out = min(out, value);
  return out;
}

}  // namespace cl::base
