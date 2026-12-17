// Array::sort against Node's Array.prototype.sort. A consistent comparator shows stability; an inconsistent one and
// a pseudo-random one show that the comparator is asked the same questions in the same order as in V8, because any
// other sequence of comparisons would end in another order.
#include <utility>

#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::Mulberry;
using cl::basetest::vectors;

namespace {

struct Item {
  double key;
  double serial;
};

/** The keys of a case, made from its seed exactly as the generator of vectors.json makes them. */
base::Array<base::Ref<Item>> makeItems(double n, const std::string& shape, double keySeed) {
  Mulberry g(keySeed);
  base::Array<base::Ref<Item>> items;
  for (double i = 0; i < n; ++i) {
    double key = 0;
    if (shape == "random") {
      key = g.integer(n + 1);
    } else if (shape == "few") {
      key = g.integer(4);
    } else if (shape == "ascending") {
      key = g.integer(20) == 0 ? i - g.integer(10) : i;
    } else if (shape == "descending") {
      key = g.integer(20) == 0 ? n - i + g.integer(10) : n - i;
    } else {
      key = base::mod(base::floor(i / 37), 2) == 0 ? i : n - i;
    }
    items.push(base::make<Item>({.key = key, .serial = i}));
  }
  return items;
}

}  // namespace

CL_TEST("sort: the same order as Node for consistent, inconsistent and random comparators") {
  double cases = 0;
  for (const base::Json& c : vectors()["sorting"].asArray()) {
    const double n = c["n"].asNumber();
    const std::string& shape = c["shape"].asString();
    const std::string& comparator = c["comparator"].asString();
    const auto items = makeItems(n, shape, c["keySeed"].asNumber());
    Mulberry noise(c["seed"].asNumber());
    if (comparator == "numeric") {
      items.sort([](const base::Ref<Item>& a, const base::Ref<Item>& b) { return a->key - b->key; });
    } else if (comparator == "neverEqual") {
      items.sort([](const base::Ref<Item>& a, const base::Ref<Item>& b) { return a->key < b->key ? -1 : 1; });
    } else {
      items.sort([&](const base::Ref<Item>& /*a*/, const base::Ref<Item>& /*b*/) { return noise.integer(3) - 1; });
    }
    base::StateHash order;
    for (const auto& item : items) order.int32(item->serial);
    const std::string at = base::cat(n, " elements, ", shape, ", ", comparator);
    if (c["order"].isArray()) test::deepEqual(items.map([](const base::Ref<Item>& item) { return item->serial; }), c["order"], at);
    test::equal(order.digest(), c["digest"].asString(), at);
    ++cases;
  }
  test::equal(cases, 345);
}

CL_TEST("sort: without a comparator elements are ordered by their text, also numbers") {
  const base::Json& c = vectors()["defaultSort"];
  const auto numbers = base::fromJson<base::Array<double>>(c["numbers"]);
  test::deepEqual(numbers.sort(), c["numbersSorted"]);
  const auto strings = base::fromJson<base::Array<std::string>>(c["strings"]);
  test::deepEqual(strings.sort(), c["stringsSorted"]);
}

CL_TEST("sort: sorts in place and gives the same list") {
  const base::Array<double> list{3, 1, 2};
  const base::Array<double> same = list.sort([](double a, double b) { return a - b; });
  test::ok(same == list, "the list itself, not a copy");
  test::deepEqual(list, base::Array<double>{1, 2, 3});
}
