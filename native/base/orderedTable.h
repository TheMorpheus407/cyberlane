// The table behind `Map`, `Set` and `Record` (base/map.h): entries in the order of their insertion, and walks over them
// that tolerate changes as JavaScript's do. Nothing else includes this file.
#pragma once

#include <concepts>
#include <cstddef>
#include <functional>
#include <memory>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "base/array.h"
#include "base/number.h"
#include "base/ref.h"

namespace cl::base::detail {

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

/**
 * Insertion-ordered table behind Map, Set and Record. Deleted entries stay as gaps while a walk is under way. Most
 * tables are the small objects of JSON: up to `kSmall` entries (gaps counted) are searched one by one, which costs
 * less than hashing the key and needs no memory of its own. The entry after that brings a hash index, which stays.
 */
template <class K, class V>
struct OrderedTable {
  struct Entry {
    K key;
    V value;
    bool live;
  };
  using Index = std::unordered_map<K, std::size_t, KeyHash<K>, KeyEqual<K>>;
  static constexpr std::size_t kSmall = 32;

  std::vector<Entry> entries;
  std::unique_ptr<Index> index;
  std::size_t gaps = 0;
  std::size_t walks = 0;

  [[nodiscard]] std::size_t size() const noexcept { return entries.size() - gaps; }

  Entry* find(const K& key) {
    if (index) {
      const auto found = index->find(key);
      return found == index->end() ? nullptr : &entries[found->second];
    }
    for (Entry& entry : entries) {
      if (sameValueZero(entry.key, key) && entry.live) return &entry;
    }
    return nullptr;
  }
  void put(const K& key, const V& value) {
    if (Entry* entry = find(key)) {
      entry->value = value;
      return;
    }
    add(key, value);
  }
  /** `put` for a key the caller knows the table does not hold: nothing looks for it. */
  void add(K key, V value) {
    if (!index && entries.size() == kSmall) index = indexOfEntries();
    if (index) index->emplace(key, entries.size());
    if (entries.capacity() == 0) entries.reserve(4);
    entries.push_back(Entry{std::move(key), std::move(value), true});
  }
  bool erase(const K& key) {
    Entry* entry = find(key);
    if (entry == nullptr) return false;
    if (index) index->erase(entry->key);
    entry->live = false;
    entry->value = V{};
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
    if (index) index->clear();
    compactIfIdle();
  }
  /** Closes the gaps, unless a walk holds positions into the entries. */
  void compactIfIdle() {
    if (walks != 0 || gaps < 16 || gaps < entries.size() / 2) return;
    std::vector<Entry> kept;
    kept.reserve(entries.size() - gaps);
    for (Entry& entry : entries) {
      if (!entry.live) continue;
      if (index) (*index)[entry.key] = kept.size();
      kept.push_back(std::move(entry));
    }
    entries = std::move(kept);
    gaps = 0;
  }

 private:
  [[nodiscard]] std::unique_ptr<Index> indexOfEntries() const {
    auto made = std::make_unique<Index>();
    for (std::size_t i = 0; i < entries.size(); ++i) {
      if (entries[i].live) made->emplace(entries[i].key, i);
    }
    return made;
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

}  // namespace cl::base::detail
