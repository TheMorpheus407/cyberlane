// The table behind Map, Set and Record around the size at which it gets a hash index (32 entries): against a plain
// model, a list of entries that is only ever searched from the front.
#include <string>
#include <utility>
#include <vector>

#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::Mulberry;

namespace {

bool sameKey(double a, double b) {
  return a == b || (base::isNaN(a) && base::isNaN(b));
}
bool sameKey(const std::string& a, const std::string& b) {
  return a == b;
}

/** What a JavaScript Map does, written down as simply as possible: nothing is ever moved, a deleted entry stays dead. */
template <class K>
class Model {
 public:
  struct Entry {
    K key;
    double value;
    bool live;
  };
  std::vector<Entry> entries;

  Entry* find(const K& key) {
    for (Entry& entry : entries) {
      if (entry.live && sameKey(entry.key, key)) return &entry;
    }
    return nullptr;
  }
  void set(const K& key, double value) {
    if (Entry* entry = find(key)) {
      entry->value = value;
    } else {
      entries.push_back({key, value, true});
    }
  }
  bool del(const K& key) {
    Entry* entry = find(key);
    if (entry != nullptr) entry->live = false;
    return entry != nullptr;
  }
  void clear() {
    for (Entry& entry : entries) entry.live = false;
  }
  std::string text() const {
    std::string out;
    for (const Entry& entry : entries) {
      if (entry.live) out += base::cat(entry.key, "=", entry.value, " ");
    }
    return out;
  }
};

template <class K>
std::string textOf(const base::Map<K, double>& map) {
  std::string out;
  for (const auto& [key, value] : map) out += base::cat(key, "=", value, " ");
  return out;
}

double keyOf(double number, double /*kind*/) {
  // Among the numbers the two that compare in a way of their own.
  return number == 0 ? -0.0 : number == 1 ? base::NaN : number;
}
std::string keyOf(double number, const std::string& /*kind*/) {
  return base::cat("a key long enough not to fit into the string object itself ", number);
}

/** Random operations on `keys` different keys; every answer and, now and then, the whole content are compared. */
template <class K>
void playAgainstModel(double seed, double keys, double operations) {
  Mulberry random(seed);
  const base::Map<K, double> map;
  Model<K> model;
  const auto change = [&] {
    const K key = keyOf(random.integer(keys), K{});
    const double what = random.next();
    if (what < 0.55) {
      const double value = random.integer(1000);
      map.set(key, value);
      model.set(key, value);
    } else if (what < 0.998) {
      test::equal(map.del(key), model.del(key));
    } else {
      map.clear();
      model.clear();
    }
  };
  for (double i = 0; i < operations; i++) {
    change();
    const K asked = keyOf(random.integer(keys), K{});
    const auto* expected = model.find(asked);
    test::equal(map.has(asked), expected != nullptr);
    test::equal(map.get(asked).orElse(-1), expected != nullptr ? expected->value : -1);
    if (base::mod(i, 50) != 0) continue;
    test::equal(textOf(map), model.text());
    // A walk during which the map changes: what is deleted ahead of it is skipped, what is added is visited.
    std::size_t at = 0;
    double steps = 0;
    for (const auto& [key, value] : map) {
      while (!model.entries[at].live) at++;
      test::equal(base::cat(key, "=", value), base::cat(model.entries[at].key, "=", model.entries[at].value));
      at++;
      if (++steps > 200) break;
      change();
    }
    if (steps <= 200) {
      while (at < model.entries.size() && !model.entries[at].live) at++;
      test::ok(at == model.entries.size(), "the walk visits every entry");
    }
    test::equal(textOf(map), model.text());
  }
}

std::string name(double i) {
  return base::cat("k", i);
}

}  // namespace

CL_TEST("table: random changes, lookups and walks behave as a plain list, below, around and above the index") {
  for (const auto& keys : base::Array<double>{5, 20, 31, 32, 33, 34, 48, 200}) {
    playAgainstModel<double>(keys, keys, 6000);
    playAgainstModel<std::string>(keys + 1000, keys, 6000);
  }
}

CL_TEST("table: every size from 30 to 36 finds all its keys, keeps their order and has each once") {
  for (double size = 30; size <= 36; size++) {
    const base::Map<std::string, double> map;
    for (double i = 0; i < size; i++) map.set(name(i), i);
    for (double i = 0; i < size; i++) {
      test::equal(*map.get(name(i)), i);
      map.set(name(i), i + 1);  // known: no second entry
    }
    test::equal(map.size(), size);
    test::ok(!map.has(name(size)));
    double next = 0;
    for (const auto& [key, value] : map) {
      test::equal(key, name(next));
      test::equal(value, ++next);
    }
    test::equal(next, size);
  }
}

CL_TEST("table: the entry that brings the index comes after deletions, and dead entries stay dead") {
  const base::Set<double> set;
  for (double i = 0; i < 32; i++) set.add(i);
  for (double i = 0; i < 10; i++) test::ok(set.del(i));
  test::ok(!set.del(3), "deleted once");
  set.add(3);  // the 33rd entry, the 23rd that lives
  test::equal(set.size(), 23);
  test::ok(set.has(3) && !set.has(4) && set.has(31));
  test::equal(set.values().toArray().join(), "10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31,3");
  set.clear();
  test::equal(set.size(), 0);
  set.add(5);
  test::equal(set.values().toArray().join(), "5");
}

CL_TEST("table: a walk that lets the table grow past the index visits every new entry") {
  const base::Map<double, double> map;
  map.set(0, 0);
  double visited = 0;
  for (const auto& [key, value] : map) {
    test::equal(key, visited++);
    if (key < 99) map.set(key + 1, value);
    if (base::mod(key, 3) == 1) map.del(key);
  }
  test::equal(visited, 100);
  test::equal(map.size(), 67);
}

CL_TEST("table: 0 and -0 are one key and NaN equals itself, with and without the index") {
  for (const auto& size : base::Array<double>{3, 60}) {
    const base::Map<double, double> map;
    for (double i = 1; i < size; i++) map.set(i, i);
    map.set(-0.0, 100);
    map.set(0, 101);
    map.set(base::NaN, 200);
    map.set(base::NaN, 201);
    test::equal(map.size(), size + 1);
    test::equal(*map.get(-0.0), 101);
    test::equal(*map.get(base::NaN), 201);
    test::ok(map.del(base::NaN) && !map.has(base::NaN) && !map.del(base::NaN));
  }
}

CL_TEST("table: a value may be an entry of the same table") {
  // `set` is handed a reference into storage that moves while it adds the new entry.
  const base::Record<std::string> record;
  record.set("first", "a text long enough not to fit into the string object itself");
  for (double i = 0; i < 100; i++) record.set(name(i), *record.peek("first"));
  test::equal(record[name(99)], record["first"]);
}

CL_TEST("record: copies and merges keep the order of the keys, whatever was deleted before") {
  for (double size = 30; size <= 36; size++) {
    const base::Record<double> source;
    source.set("7", 7);
    for (double i = 0; i < size; i++) source.set(name(i), i);
    source.set("3", 3);
    const auto whole = source.clone();
    test::deepEqual(whole.keys(), source.keys());
    test::equal(whole.keys().slice(0, 3).join(), "3,7,k0", "array indices first, ascending");
    source.del(name(4));
    source.del("3");
    source.set(name(4), 40);
    const auto copy = source.clone();
    test::deepEqual(copy.keys(), source.keys());
    test::deepEqual(copy.values(), source.values());
    test::equal(copy.keys()[copy.keys().length() - 1], name(4), "added again, so last");
    test::equal(whole[name(4)], 4, "the first copy is an object of its own");
    whole.assign(source);
    test::equal(whole[name(4)], 40);
    test::equal(whole.size(), size + 2, "a merge adds no key twice");
    copy.set(name(size), 1);
    test::ok(!source.has(name(size)));
  }
}

CL_TEST("record: reading in place says what keys() and get() say") {
  Mulberry random(3);
  for (double round = 0; round < 300; round++) {
    const base::Record<double> record;
    for (double i = 0; i < 45; i++) {
      const std::string key = random.next() < 0.2 ? base::str(random.integer(20)) : name(random.integer(40));
      if (random.next() < 0.7)
        record.set(key, i);
      else
        record.del(key);
    }
    const base::Array<std::string> keys;
    record.eachEntry([&](const std::string& key, const double& value) {
      keys.push(key);
      test::ok(record.peek(key) == &value);
      return true;
    });
    test::deepEqual(keys, record.keys());
    const auto named = keys.filter([](const std::string& key) { return key[0] == 'k'; });
    test::equal(record.hasIndexed(), named.length() < keys.length());
    std::size_t position = 0;
    for (const auto& key : named) {
      const auto entry = record.nextNamed(position);
      test::ok(entry.name != nullptr && *entry.name == key && *entry.value == record[key]);
    }
    test::ok(record.nextNamed(position).name == nullptr);
    test::ok(record.nextNamed(position).name == nullptr, "and stays at the end");
    test::ok(record.peek("nothing") == nullptr);
  }
}

CL_TEST("json: numbers are written as String(number) writes them, whole ones by a shorter way") {
  Mulberry random(9);
  const auto check = [](double value) {
    test::equal(base::stringify(base::Json(value)), base::str(value == 0 ? 0 : value));
  };
  for (const auto& value : base::Array<double>{0,
                                               -0.0,
                                               1,
                                               -1,
                                               0.5,
                                               1e15,
                                               -1e15,
                                               999999999999999,
                                               1e16,
                                               9007199254740991,
                                               9007199254740994,
                                               1e20,
                                               1e21,
                                               1e22,
                                               1e-7,
                                               5e-324,
                                               1.7976931348623157e308,
                                               4294967295,
                                               4294967296,
                                               0.1,
                                               1.005,
                                               123456789.125})
    check(value);
  const base::Array<double> scales{10, 1000, 1e6, 1e9, 1e10, 1e12, 1e15, 1e17, 1e19};
  for (double i = 0; i < 20000; i++) {
    const double whole = base::floor((random.next() - 0.5) * scales[random.integer(scales.length())]);
    check(whole);
    check(whole / 100);
  }
  test::equal(base::stringify(base::JsonArray{base::NaN, base::Infinity, -base::Infinity}), "[null,null,null]");
}
