// `Map`, `Set`, `WeakMap` and the plain object used as a dictionary (`Record<string, V>`), with the iteration order
// of JavaScript:
//   Map and Set   insertion order; an entry deleted during a walk is skipped, one added during a walk is visited.
//   Record        keys that are whole numbers first, ascending, then the other keys in insertion order
//                 (the order of `Object.keys` and `for ... in`).
// All of them are references to a shared table, as in JavaScript. Keys compare as in JavaScript: numbers and strings
// by value (NaN equals NaN, 0 equals -0), objects by identity.
#pragma once

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

#include "base/array.h"
#include "base/enum.h"
#include "base/error.h"
#include "base/number.h"
#include "base/optional.h"
#include "base/ref.h"
#include "base/string.h"

namespace cl::base {

namespace detail {

[[noreturn]] void missingKey(const std::string& key);

/** A type whose values refer to a shared object and can tell its address. */
template <class K>
concept Identified = requires(const K& key) {
  { key.identity() } -> std::convertible_to<const void*>;
};

template <class K>
struct KeyHash {
  std::size_t operator()(const K& key) const noexcept {
    if constexpr (std::floating_point<K>) {
      if (isNaN(key)) return 0x7ff8;
      return std::hash<K>()(key == 0 ? K{0} : key);  // 0 and -0 are one key
    } else if constexpr (Identified<K>) {
      return std::hash<const void*>()(key.identity());
    } else if constexpr (std::is_enum_v<K>) {
      return std::hash<std::underlying_type_t<K>>()(static_cast<std::underlying_type_t<K>>(key));
    } else {
      return std::hash<K>()(key);
    }
  }
};

template <class K>
struct KeyEqual {
  bool operator()(const K& a, const K& b) const noexcept { return sameValueZero(a, b); }
};

/** Insertion-ordered hash table behind Map and Set. Deleted entries stay as gaps while a walk is under way. */
template <class K, class V>
struct OrderedTable {
  struct Entry {
    K key;
    V value;
    bool live;
  };
  std::vector<Entry> entries;
  std::unordered_map<K, std::size_t, KeyHash<K>, KeyEqual<K>> index;
  std::size_t gaps = 0;
  std::size_t walks = 0;

  [[nodiscard]] std::size_t size() const noexcept { return index.size(); }

  Entry* find(const K& key) {
    const auto found = index.find(key);
    return found == index.end() ? nullptr : &entries[found->second];
  }
  void put(const K& key, const V& value) {
    if (Entry* entry = find(key)) {
      entry->value = value;
      return;
    }
    index.emplace(key, entries.size());
    entries.push_back(Entry{key, value, true});
  }
  bool erase(const K& key) {
    const auto found = index.find(key);
    if (found == index.end()) return false;
    Entry& entry = entries[found->second];
    entry.live = false;
    entry.value = V{};
    index.erase(found);
    ++gaps;
    compactIfIdle();
    return true;
  }
  void clear() {
    for (Entry& entry : entries) {
      if (entry.live) ++gaps;
      entry.live = false;
      entry.value = V{};
    }
    index.clear();
    compactIfIdle();
  }
  /** Closes the gaps, unless a walk holds positions into the entries. */
  void compactIfIdle() {
    if (walks != 0 || gaps < 16 || gaps < entries.size() / 2) return;
    std::vector<Entry> kept;
    kept.reserve(entries.size() - gaps);
    for (Entry& entry : entries) {
      if (!entry.live) continue;
      index[entry.key] = kept.size();
      kept.push_back(std::move(entry));
    }
    entries = std::move(kept);
    gaps = 0;
  }
};

/** A walk over a table that tolerates changes to it; `Project` picks what a step yields. */
template <class K, class V, class Project>
class TableWalk {
 public:
  class Iterator {
   public:
    explicit Iterator(Ref<OrderedTable<K, V>> table) : table_(std::move(table)) {
      ++table_->walks;
      skipGaps();
    }
    Iterator(const Iterator& other) : table_(other.table_), position_(other.position_) { ++table_->walks; }
    Iterator& operator=(const Iterator&) = delete;
    ~Iterator() {
      --table_->walks;
      table_->compactIfIdle();
    }
    auto operator*() const { return Project()(table_->entries[position_]); }
    Iterator& operator++() {
      ++position_;
      skipGaps();
      return *this;
    }
    /** Only ever compared with the end. */
    bool operator!=(const Iterator& /*end*/) const { return position_ < table_->entries.size(); }

   private:
    void skipGaps() {
      while (position_ < table_->entries.size() && !table_->entries[position_].live) ++position_;
    }
    Ref<OrderedTable<K, V>> table_;
    std::size_t position_ = 0;
  };

  explicit TableWalk(Ref<OrderedTable<K, V>> table) : table_(std::move(table)) {}
  [[nodiscard]] Iterator begin() const { return Iterator(table_); }
  [[nodiscard]] Iterator end() const { return Iterator(table_); }
  /** `[...walk]` and `Array.from(walk)`. */
  [[nodiscard]] auto toArray() const {
    Array<decltype(*begin())> out;
    for (const auto& element : *this) out.push(element);
    return out;
  }

 private:
  Ref<OrderedTable<K, V>> table_;
};

struct ProjectKey {
  template <class Entry>
  auto operator()(const Entry& entry) const {
    return entry.key;
  }
};
struct ProjectValue {
  template <class Entry>
  auto operator()(const Entry& entry) const {
    return entry.value;
  }
};
struct ProjectPair {
  template <class Entry>
  auto operator()(const Entry& entry) const {
    return std::pair(entry.key, entry.value);
  }
};

}  // namespace detail

template <class K, class V>
class Map {
  using Table = detail::OrderedTable<K, V>;

 public:
  /** `new Map()`. */
  Map() : table_(create<Table>()) {}
  /** `new Map([[k1, v1], [k2, v2]])`. */
  Map(std::initializer_list<std::pair<K, V>> entries) : Map() {
    for (const auto& [key, value] : entries) set(key, value);
  }
  explicit Map(detail::NullHandle /*unused*/) noexcept {}

  /** `m.get(key)`, empty if absent. */
  [[nodiscard]] Opt<V> get(const K& key) const {
    const auto* entry = table_->find(key);
    if (entry == nullptr) return none;
    return entry->value;
  }
  /** `m.has(key)`. */
  [[nodiscard]] bool has(const K& key) const { return table_->find(key) != nullptr; }
  /** `m.set(key, value)`: a new key goes to the end, a known key keeps its place. */
  void set(const K& key, const V& value) const { table_->put(key, value); }
  /** `m.delete(key)`; true if the key was there. */
  bool del(const K& key) const { return table_->erase(key); }  // NOLINT(modernize-use-nodiscard)
  /** `m.clear()`. */
  void clear() const { table_->clear(); }
  /** `m.size`. */
  [[nodiscard]] double size() const { return countOf(table_->size()); }

  /** `m.keys()`, `m.values()`, `m.entries()`: live walks; `.toArray()` for `[...m.keys()]`. */
  [[nodiscard]] auto keys() const { return detail::TableWalk<K, V, detail::ProjectKey>(table_); }
  [[nodiscard]] auto values() const { return detail::TableWalk<K, V, detail::ProjectValue>(table_); }
  [[nodiscard]] auto entries() const { return detail::TableWalk<K, V, detail::ProjectPair>(table_); }
  /** `for (const [key, value] of m)`. */
  [[nodiscard]] auto begin() const { return entries().begin(); }
  [[nodiscard]] auto end() const { return entries().end(); }
  /** `m.forEach((value, key) => ...)`. */
  template <class F>
  void forEach(F&& f) const {
    for (const auto& [key, value] : *this) f(value, key);
  }

  friend bool operator==(const Map& a, const Map& b) noexcept { return a.table_ == b.table_; }
  [[nodiscard]] const void* identity() const noexcept { return table_.identity(); }
  [[nodiscard]] WeakToken weakToken() const noexcept { return WeakToken(table_); }
  [[nodiscard]] bool isNullHandle() const noexcept { return table_ == nullptr; }

 private:
  Ref<Table> table_;
};

template <class T>
class Set {
  using Table = detail::OrderedTable<T, std::monostate>;

 public:
  /** `new Set()`. */
  Set() : table_(create<Table>()) {}
  /** `new Set([a, b, c])`. */
  Set(std::initializer_list<T> values) : Set() {
    for (const T& value : values) add(value);
  }
  explicit Set(detail::NullHandle /*unused*/) noexcept {}
  /** `new Set(iterable)`. */
  template <class Range>
  static Set from(const Range& range) {
    Set out;
    for (const auto& value : range) out.add(value);
    return out;
  }

  /** `s.add(value)`. */
  void add(const T& value) const { table_->put(value, std::monostate{}); }
  /** `s.has(value)`. */
  [[nodiscard]] bool has(const T& value) const { return table_->find(value) != nullptr; }
  /** `s.delete(value)`; true if the value was there. */
  bool del(const T& value) const { return table_->erase(value); }  // NOLINT(modernize-use-nodiscard)
  /** `s.clear()`. */
  void clear() const { table_->clear(); }
  /** `s.size`. */
  [[nodiscard]] double size() const { return countOf(table_->size()); }

  /** `s.values()`: a live walk; `.toArray()` for `[...s]`. */
  [[nodiscard]] auto values() const { return detail::TableWalk<T, std::monostate, detail::ProjectKey>(table_); }
  /** `for (const value of s)`. */
  [[nodiscard]] auto begin() const { return values().begin(); }
  [[nodiscard]] auto end() const { return values().end(); }
  /** `s.forEach(f)`. */
  template <class F>
  void forEach(F&& f) const {
    for (const auto& value : *this) f(value);
  }

  friend bool operator==(const Set& a, const Set& b) noexcept { return a.table_ == b.table_; }
  [[nodiscard]] const void* identity() const noexcept { return table_.identity(); }
  [[nodiscard]] WeakToken weakToken() const noexcept { return WeakToken(table_); }
  [[nodiscard]] bool isNullHandle() const noexcept { return table_ == nullptr; }

 private:
  Ref<Table> table_;
};

namespace detail {

/** The text of a Record key, as the property name JavaScript would use. */
template <class K>
std::string keyText(const K& key) {
  if constexpr (std::convertible_to<const K&, std::string_view>) {
    return std::string(std::string_view(key));
  } else {
    return str(key);
  }
}
/** The key of a Record from its property name. */
template <class K>
K keyFromText(const std::string& text) {
  if constexpr (std::same_as<K, std::string>) {
    return text;
  } else if constexpr (std::floating_point<K>) {
    return static_cast<K>(toNumber(text));
  } else {
    const Opt<K> value = enumFrom<K>(text);
    if (!value.has()) missingKey(text);
    return *value;
  }
}
/** Whether a property name is an array index ("0", "17": no sign, no leading zero, below 2^32 - 1). */
bool isIndexKey(std::string_view text, std::uint32_t& index) noexcept;

}  // namespace detail

/**
 * A plain object used as a dictionary: `Record<string, V>` is `Record<V>`, `Record<DamageType, V>` is
 * `Record<V, DamageType>` and `Record<number, V>` is `Record<V, double>`.
 */
template <class V, class K = std::string>
class Record {
  struct Data {
    std::map<std::uint32_t, V> indexed;
    detail::OrderedTable<std::string, V> named;
  };

 public:
  using Key = K;
  using Value = V;

  /** `{}`. */
  Record() : data_(create<Data>()) {}
  /** `{ a: 1, b: 2 }` is `Record<double>{{"a", 1}, {"b", 2}}`. */
  Record(std::initializer_list<std::pair<K, V>> entries) : Record() {
    for (const auto& [key, value] : entries) set(key, value);
  }
  explicit Record(detail::NullHandle /*unused*/) noexcept {}

  /** `o[key]` read; fails for an absent key. */
  V operator[](const K& key) const {
    const V* value = find(detail::keyText(key));
    if (value == nullptr) detail::missingKey(detail::keyText(key));
    return *value;
  }
  /** `o[key]` read where the TypeScript expects `undefined` for an absent key. */
  [[nodiscard]] Opt<V> get(const K& key) const {
    const V* value = find(detail::keyText(key));
    if (value == nullptr) return none;
    return *value;
  }
  /** `o[key] = value`. */
  void set(const K& key, const V& value) const {
    const std::string text = detail::keyText(key);
    std::uint32_t index = 0;
    if (detail::isIndexKey(text, index)) {
      data_->indexed.insert_or_assign(index, value);
    } else {
      data_->named.put(text, value);
    }
  }
  /** `key in o` and `Object.prototype.hasOwnProperty.call(o, key)`. */
  [[nodiscard]] bool has(const K& key) const { return find(detail::keyText(key)) != nullptr; }
  /** `delete o[key]`. */
  void del(const K& key) const {
    const std::string text = detail::keyText(key);
    std::uint32_t index = 0;
    if (detail::isIndexKey(text, index)) {
      data_->indexed.erase(index);
    } else {
      data_->named.erase(text);
    }
  }
  /** `{ ...o }`: a new object with the same keys and values. */
  [[nodiscard]] Record clone() const {
    Record out;
    out.assign(*this);
    return out;
  }
  /** `Object.assign(o, other)`; `{ ...a, ...b }` is `a.clone()` followed by `assign(b)`. */
  void assign(const Record& other) const {
    for (const K& key : other.keys()) set(key, other[key]);
  }
  /** Number of keys: `Object.keys(o).length`. */
  [[nodiscard]] double size() const { return countOf(data_->indexed.size() + data_->named.size()); }

  /** `Object.keys(o)`: a new list. */
  [[nodiscard]] Array<K> keys() const {
    Array<K> out;
    for (const auto& [index, value] : data_->indexed) out.push(detail::keyFromText<K>(str(static_cast<double>(index))));
    for (const auto& entry : data_->named.entries) {
      if (entry.live) out.push(detail::keyFromText<K>(entry.key));
    }
    return out;
  }
  /** `Object.values(o)`: a new list. */
  [[nodiscard]] Array<V> values() const {
    Array<V> out;
    for (const auto& [index, value] : data_->indexed) out.push(value);
    for (const auto& entry : data_->named.entries) {
      if (entry.live) out.push(entry.value);
    }
    return out;
  }
  /** `Object.entries(o)`: a new list of pairs. */
  [[nodiscard]] Array<std::pair<K, V>> entries() const {
    Array<std::pair<K, V>> out;
    for (const K& key : keys()) out.push(std::pair(key, (*this)[key]));
    return out;
  }
  /** `for (const [key, value] of Object.entries(o))`; for `for (const key in o)` walk `o.keys()`. */
  [[nodiscard]] auto begin() const { return entries().begin(); }
  [[nodiscard]] auto end() const { return entries().end(); }

  friend bool operator==(const Record& a, const Record& b) noexcept { return a.data_ == b.data_; }
  [[nodiscard]] const void* identity() const noexcept { return data_.identity(); }
  [[nodiscard]] WeakToken weakToken() const noexcept { return WeakToken(data_); }
  [[nodiscard]] bool isNullHandle() const noexcept { return data_ == nullptr; }

 private:
  const V* find(const std::string& text) const {
    std::uint32_t index = 0;
    if (detail::isIndexKey(text, index)) {
      const auto found = data_->indexed.find(index);
      return found == data_->indexed.end() ? nullptr : &found->second;
    }
    const auto* entry = data_->named.find(text);
    return entry == nullptr ? nullptr : &entry->value;
  }

  Ref<Data> data_;
};

/**
 * `WeakMap<K, V>`: keyed by the identity of an object without keeping it alive; an entry disappears with its key.
 * `K` is a `Ref` or a container.
 */
template <class K, class V>
class WeakMap {
  struct Entry {
    WeakToken key;
    V value;
  };
  struct Data {
    std::unordered_map<const void*, Entry> entries;
    std::size_t sweepAt = 64;
  };

 public:
  WeakMap() : data_(create<Data>()) {}
  explicit WeakMap(detail::NullHandle /*unused*/) noexcept {}

  /** `m.get(key)`, empty if absent. */
  [[nodiscard]] Opt<V> get(const K& key) const {
    const auto found = data_->entries.find(key.identity());
    if (found == data_->entries.end()) return none;
    return found->second.value;
  }
  /** `m.has(key)`. */
  [[nodiscard]] bool has(const K& key) const { return data_->entries.contains(key.identity()); }
  /** `m.set(key, value)`. */
  void set(const K& key, const V& value) const {
    // The token keeps the key's address from being reused while the entry exists, so a dead entry is never
    // mistaken for a new object; dead entries are swept when the table has doubled.
    if (data_->entries.size() >= data_->sweepAt) {
      std::erase_if(data_->entries, [](const auto& item) { return !item.second.key.alive(); });
      data_->sweepAt = data_->entries.size() * 2 + 64;
    }
    data_->entries.insert_or_assign(key.identity(), Entry{weakTokenOf(key), value});
  }
  /** `m.delete(key)`. */
  bool del(const K& key) const { return data_->entries.erase(key.identity()) > 0; }  // NOLINT(modernize-use-nodiscard)

  [[nodiscard]] bool isNullHandle() const noexcept { return data_ == nullptr; }
  friend bool operator==(const WeakMap& a, const WeakMap& b) noexcept { return a.data_ == b.data_; }

 private:
  static WeakToken weakTokenOf(const K& key) {
    if constexpr (requires { key.weakToken(); }) {
      return key.weakToken();
    } else {
      return WeakToken(key);
    }
  }

  Ref<Data> data_;
};

template <class K, class V>
struct HandleTraits<Map<K, V>> {
  static constexpr bool isHandle = true;
  static Map<K, V> null() noexcept { return Map<K, V>(detail::NullHandle{}); }
  static bool isNull(const Map<K, V>& map) noexcept { return map.isNullHandle(); }
};
template <class T>
struct HandleTraits<Set<T>> {
  static constexpr bool isHandle = true;
  static Set<T> null() noexcept { return Set<T>(detail::NullHandle{}); }
  static bool isNull(const Set<T>& set) noexcept { return set.isNullHandle(); }
};
template <class V, class K>
struct HandleTraits<Record<V, K>> {
  static constexpr bool isHandle = true;
  static Record<V, K> null() noexcept { return Record<V, K>(detail::NullHandle{}); }
  static bool isNull(const Record<V, K>& record) noexcept { return record.isNullHandle(); }
};
template <class K, class V>
struct HandleTraits<WeakMap<K, V>> {
  static constexpr bool isHandle = true;
  static WeakMap<K, V> null() noexcept { return WeakMap<K, V>(detail::NullHandle{}); }
  static bool isNull(const WeakMap<K, V>& map) noexcept { return map.isNullHandle(); }
};

}  // namespace cl::base
