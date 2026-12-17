// The containers and references of native/base: reference semantics as in JavaScript, iteration order as in
// JavaScript (against Node's Map and Object.keys), and loud failures where JavaScript would hand out `undefined`.
#include <string>
#include <utility>

#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::vectors;

namespace {

struct Point {
  double x;
  double y;
};

class Counter : public base::Self {
 public:
  explicit Counter(double start) : value_(start) {}
  double next() { return ++value_; }
  base::Ref<Counter> me() { return base::self(this); }

 private:
  double value_;
};

struct Shape {
  virtual ~Shape() = default;
  double r = 0;
};
struct Disc : Shape {
  double x = 0;
};

}  // namespace

CL_TEST("ref: a copy is the same object, make copies the fields") {
  const auto a = base::make<Point>({.x = 1, .y = 2});
  const auto b = a;
  b->x = 5;
  test::equal(a->x, 5, "one object behind both references");
  test::ok(a == b);
  const auto c = base::make<Point>(*a);
  c->x = 9;
  test::equal(a->x, 5, "a spread copy is its own object");
  test::ok(!(a == c));
}

CL_TEST("ref: a null reference fails loudly when read") {
  const base::Ref<Point> nothing;
  test::ok(nothing == nullptr);
  test::throws([&] { static_cast<void>(nothing->x); }, "null reference");
}

CL_TEST("ref: classes, self, base classes and weak references") {
  const auto counter = base::create<Counter>(10);
  test::equal(counter->next(), 11);
  test::ok(counter->me() == counter);

  const base::Ref<Disc> disc = base::create<Disc>();
  const base::Ref<Shape> shape = disc;
  test::ok(shape == disc, "the same object through its base");
  test::ok(shape.is<Disc>());
  shape.as<Disc>()->x = 4;
  test::equal(disc->x, 4);

  base::WeakRef<Point> weak;
  {
    const auto p = base::make<Point>({.x = 1, .y = 1});
    weak = p;
    test::ok(weak.lock() == p);
  }
  test::ok(weak.lock() == nullptr, "the object is gone with its last reference");
}

CL_TEST("optional: values, handles and the two kinds of nothing") {
  base::Opt<double> n;
  test::ok(!n.has());
  test::equal(n.orElse(7), 7);
  test::throws([&] { static_cast<void>(*n); }, "empty optional");
  n = 0;
  test::ok(n.has(), "zero is a value");
  test::ok(n == 0);
  test::ok(!(n == base::none));

  base::Null<base::Ref<Point>> p;
  test::ok(!p);
  p = base::make<Point>({.x = 3, .y = 4});
  test::ok(static_cast<bool>(p));
  test::equal(p->y, 4, "members of the object through the optional");
  p = base::none;
  test::ok(p == nullptr);

  base::Opt<base::Array<double>> list;
  test::ok(!list.has());
  list = base::Array<double>{1};
  list->push(2);
  test::equal((*list).length(), 2);
}

CL_TEST("array: a reference to a shared list") {
  const base::Array<double> a{1, 2, 3};
  const base::Array<double> b = a;
  b.push(4);
  test::equal(a.length(), 4, "one list behind both");
  test::ok(a == b);
  const base::Array<double> c = a.slice();
  c.push(5);
  test::equal(a.length(), 4, "slice copies");
  test::ok(!(a == c));
}

CL_TEST("array: reading, writing and growing") {
  const base::Array<double> a{10, 20, 30};
  test::equal(a[1], 20);
  a.set(1, 21);
  test::equal(a[1], 21);
  a.set(3, 40);
  test::equal(a.length(), 4, "a write at the length appends");
  a.set(6, 70);
  test::deepEqual(a, base::Array<double>{10, 21, 30, 40, 0, 0, 70});
  test::throws([&] { static_cast<void>(a[7]); }, "outside a list of length 7");
  test::throws([&] { static_cast<void>(a[0.5]); });
  test::ok(!a.get(7).has());
  test::equal(*a.at(-1), 70);
  a.setLength(2);
  test::deepEqual(a, base::Array<double>{10, 21});
  test::equal(*a.pop(), 21);
  test::equal(*a.shift(), 10);
  test::ok(!a.pop().has(), "pop of an empty list is undefined");
  test::equal(base::Array<double>::filled(3, 7).join("-"), "7-7-7");
}

CL_TEST("array: the methods of Array") {
  const base::Array<double> a{5, 1, 4, 2, 3};
  test::deepEqual(a.slice(1, 3), base::Array<double>{1, 4});
  test::deepEqual(a.slice(-2), base::Array<double>{2, 3});
  test::deepEqual(a.concat(base::Array<double>{9}), base::Array<double>{5, 1, 4, 2, 3, 9});
  test::equal(a.indexOf(4), 2);
  test::equal(a.indexOf(7), -1);
  test::equal(a.lastIndexOf(3), 4);
  test::ok(a.includes(2) && !a.includes(8));
  test::ok(base::Array<double>{base::NaN}.includes(base::NaN) && base::Array<double>{base::NaN}.indexOf(base::NaN) == -1);
  test::deepEqual(a.map([](double x) { return x * 2; }), base::Array<double>{10, 2, 8, 4, 6});
  test::deepEqual(a.map([](double x, double i) { return x + i; }), base::Array<double>{5, 2, 6, 5, 7});
  test::deepEqual(a.filter([](double x) { return x > 2; }), base::Array<double>{5, 4, 3});
  test::equal(*a.find([](double x) { return x < 3; }), 1);
  test::ok(!a.find([](double x) { return x > 9; }).has());
  test::equal(a.findIndex([](double x) { return x == 2; }), 3);
  test::ok(a.some([](double x) { return x == 4; }) && !a.every([](double x) { return x > 1; }));
  test::equal(a.reduce([](double sum, double x) { return sum + x; }, 0.0), 15);
  test::deepEqual(a.flatMap([](double x) { return base::Array<double>{x, x}; }).slice(0, 4), base::Array<double>{5, 5, 1, 1});
  const base::Array<double> removed = a.splice(1, 2, {7, 8, 9});
  test::deepEqual(removed, base::Array<double>{1, 4});
  test::deepEqual(a, base::Array<double>{5, 7, 8, 9, 2, 3});
  test::deepEqual(a.reverse(), base::Array<double>{3, 2, 9, 8, 7, 5});
  test::deepEqual(a.fill(0, 4), base::Array<double>{3, 2, 9, 8, 0, 0});
  test::equal(base::Array<std::string>{"a", "b"}.join(), "a,b");
  test::deepEqual(base::Array<bool>{true, false}.map([](bool x) { return !x; }), base::Array<bool>{false, true});
}

CL_TEST("array: a walk sees elements added while it runs, as in JavaScript") {
  const base::Array<double> a{1, 2, 3};
  double seen = 0;
  for (const double x : a) {
    if (x == 1) a.push(4);
    ++seen;
  }
  test::equal(seen, 4);
  double mapped = 0;
  a.forEach([&](double /*x*/) {
    a.push(0);
    ++mapped;
  });
  test::equal(mapped, 4, "forEach reads the length once");
}

CL_TEST("typed arrays: fixed length, zeros, and JavaScript's conversions on store") {
  const base::Int32Array ints(3);
  test::equal(ints.length(), 3);
  test::equal(ints[2], 0);
  ints.set(0, 4294967297.0);
  ints.set(1, -1.9);
  test::equal(ints[0], 1);
  test::equal(ints[1], -1);
  const base::Uint8Array bytes(2);
  bytes.set(0, 257);
  bytes.set(1, -1);
  test::equal(bytes[0], 1);
  test::equal(bytes[1], 255);
  const base::Uint8Array copy = base::Uint8Array::from(bytes);
  copy.set(0, 9);
  test::equal(bytes[0], 1, "a copy has its own buffer");
  const base::Uint8Array alias = bytes;
  alias.set(0, 8);
  test::equal(bytes[0], 8, "an assignment does not");
  test::equal(base::Int16Array(4).fill(-1)[3], -1);
  test::throws([&] { static_cast<void>(ints[3]); }, "outside a list of length 3");
  test::throws([&] { ints.set(3, 1); });
  const base::Float64Array doubles(1);
  doubles.set(0, 0.1);
  test::equal(doubles[0], 0.1);
}

CL_TEST("map and record: Node's order after random sets and deletes") {
  double cases = 0;
  for (const base::Json& c : vectors()["ordering"].asArray()) {
    const base::Map<std::string, double> map;
    const base::Record<double> object;
    for (const base::Json& op : c["ops"].asArray()) {
      const std::string& key = op["key"].asString();
      if (op["op"].asString() == "delete") {
        map.del(key);
        object.del(key);
      } else {
        map.set(key, op["value"].asNumber());
        object.set(key, op["value"].asNumber());
      }
    }
    const std::string at = base::cat("case ", cases);
    test::deepEqual(map.keys().toArray(), c["mapKeys"], "Map keys, " + at);
    test::deepEqual(map.values().toArray(), c["mapValues"], "Map values, " + at);
    test::deepEqual(object.keys(), c["objectKeys"], "Object.keys, " + at);
    test::deepEqual(object.values(), c["objectValues"], "Object.values, " + at);
    test::equal(map.size(), c["mapKeys"].asArray().length());
    ++cases;
  }
  test::equal(cases, 60);
}

CL_TEST("map: a walk skips what was deleted and visits what was added") {
  const base::Map<double, std::string> map{{1, "a"}, {2, "b"}, {3, "c"}, {4, "d"}};
  const base::Array<double> seen;
  for (const auto& [key, value] : map) {
    seen.push(key);
    if (key == 1) map.del(2);
    if (key == 3) map.set(5, "e");
    if (key == 4) map.set(1, "again");
    if (seen.length() > 20) break;
  }
  test::deepEqual(seen, vectors()["liveWalk"]["seen"]);
  test::deepEqual(map.keys().toArray(), vectors()["liveWalk"]["keys"]);
}

CL_TEST("map: keys compare as in JavaScript") {
  const base::Map<double, double> numbers;
  numbers.set(0, 1);
  numbers.set(-0.0, 2);
  numbers.set(base::NaN, 3);
  numbers.set(base::NaN, 4);
  test::equal(numbers.size(), 2, "0 and -0 are one key, NaN is one key");
  test::equal(*numbers.get(base::NaN), 4);
  test::ok(!numbers.get(7).has());

  const auto p = base::make<Point>({.x = 1, .y = 1});
  const auto q = base::make<Point>({.x = 1, .y = 1});
  const base::Map<base::Ref<Point>, double> byObject;
  byObject.set(p, 1);
  test::ok(byObject.has(p) && !byObject.has(q), "objects are keys by identity");

  const base::Map<double, double> many;
  for (double i = 0; i < 1000; ++i) many.set(i, i);
  for (double i = 0; i < 1000; i += 2) many.del(i);
  test::equal(many.size(), 500);
  test::equal(many.keys().toArray()[0], 1);
  test::equal(many.keys().toArray()[499], 999);
  many.clear();
  test::equal(many.size(), 0);
}

CL_TEST("set: insertion order and membership") {
  const base::Set<std::string> set{"b", "a"};
  set.add("b");
  set.add("c");
  test::deepEqual(set.values().toArray(), base::Array<std::string>{"b", "a", "c"});
  test::ok(set.has("a") && set.del("a") && !set.has("a"));
  test::equal(base::Set<double>::from(base::Array<double>{3, 3, 1}).size(), 2);
}

CL_TEST("record: reads, copies and keys of other types") {
  const base::Record<double> object{{"b", 1}, {"a", 2}};
  test::equal(object["a"], 2);
  test::throws([&] { static_cast<void>(object["zz"]); }, "no key \"zz\"");
  test::ok(!object.get("zz").has() && object.has("b"));
  const base::Record<double> copy = object.clone();
  copy.assign(base::Record<double>{{"c", 3}, {"a", 9}});
  test::deepEqual(copy.keys(), base::Array<std::string>{"b", "a", "c"});
  test::equal(copy["a"], 9);
  test::equal(object["a"], 2, "the original is untouched");
  const base::Record<std::string, double> byNumber;
  byNumber.set(10, "ten");
  byNumber.set(2, "two");
  test::deepEqual(byNumber.keys(), base::Array<double>{2, 10});
  double sum = 0;
  for (const auto& [key, value] : object) sum += value;
  test::equal(sum, 3);
}

CL_TEST("weak map: an entry lives as long as its key") {
  const base::WeakMap<base::Ref<Point>, double> cache;
  const auto kept = base::make<Point>({.x = 0, .y = 0});
  cache.set(kept, 1);
  {
    const auto dropped = base::make<Point>({.x = 0, .y = 0});
    cache.set(dropped, 2);
    test::equal(*cache.get(dropped), 2);
  }
  // Many short-lived keys: none of them may be mistaken for another, and the table must not keep them.
  for (double i = 0; i < 1000; ++i) {
    const auto fresh = base::make<Point>({.x = i, .y = 0});
    test::ok(!cache.has(fresh), "a new object is a new key");
    cache.set(fresh, i);
  }
  test::equal(*cache.get(kept), 1);
  const base::WeakMap<base::Record<double>, double> byRecord;
  const base::Record<double> key;
  byRecord.set(key, 5);
  test::equal(*byRecord.get(key), 5);
}

CL_TEST("closures: a cell is one variable for all who hold it") {
  const base::Cell<double> count(0);
  const base::Fn<double()> next = [=] {
    count.set(count.get() + 1);
    return count.get();
  };
  next();
  test::equal(next(), 2);
  test::equal(count.get(), 2);
  base::Opt<base::Fn<double()>> maybe;
  test::ok(!maybe.has());
  maybe = next;
  test::equal((*maybe)(), 3);
}
