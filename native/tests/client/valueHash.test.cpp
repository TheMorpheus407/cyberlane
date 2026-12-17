// The value hash of the tape here against the TypeScript oracle's (port/oracle/lib/hash.ts): the hashes below were
// computed there for the same texts.
#include "tests/client/valueHash.h"
#include "base/test.h"

namespace cl::client {

CL_TEST("value hash: the same digits as the oracle's for the same JSON") {
  test::equal(valueHash(base::Json::parse(R"({"b":1,"a":[true,false,null,"xé",-0,1.5,1e300]})")), "2528b18ed1d5330c");
  test::equal(valueHash(base::Json::parse("[]")), "536a33c0ec64001e");
  test::equal(valueHash(base::Json::parse(R"({"pos":{"x":47.09623718261719,"y":-3},"list":[{"id":7},{"id":8}],"text":"Tape"})")), "0f1f17c35c59be10");
  test::equal(valueHash(base::Json::parse("null")), "050c5d1ffe3f7cb9");
  test::equal(valueHash(base::Json::parse(R"("a")")), "8a1448d53400a71e");
}

CL_TEST("value hash: key order plays no part, and the first difference is named") {
  const base::Json a = base::Json::parse(R"({"x":1,"y":{"list":[1,2,3]}})");
  const base::Json b = base::Json::parse(R"({"y":{"list":[1,2,3]},"x":1})");
  const base::Json c = base::Json::parse(R"({"y":{"list":[1,5,3]},"x":1})");
  test::equal(valueHash(a), valueHash(b));
  test::notEqual(valueHash(a), valueHash(c));
  test::equal(firstDifference(a, b), "");
  test::equal(firstDifference(a, c), "y.list[1]: expected 2, got 5");
}

}  // namespace cl::client
