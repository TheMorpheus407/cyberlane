// base::StateHash against the hasher of the TypeScript rules core (packages/sim/src/math/hash.ts), digest for digest.
#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::fromBits;
using cl::basetest::vectors;

CL_TEST("hash: the digest of an empty hasher") {
  test::equal(base::StateHash().digest(), vectors()["hashing"][0]["digest"].asString());
  test::equal(vectors()["hashing"][0]["ops"].asArray().length(), 0);
}

CL_TEST("hash: sequences of numbers, integers, booleans and strings give Node's digests") {
  double cases = 0;
  for (const base::Json& c : vectors()["hashing"].asArray()) {
    base::StateHash h;
    for (const base::Json& op : c["ops"].asArray()) {
      const std::string& kind = op["op"].asString();
      if (kind == "num") {
        h.num(fromBits(op["x"]));
      } else if (kind == "int") {
        h.int32(fromBits(op["x"]));
      } else if (kind == "bool") {
        h.boolean(op["b"].asBool());
      } else {
        h.str(op["s"].asString());
      }
    }
    test::equal(h.digest(), c["digest"].asString(), base::cat("case ", cases));
    ++cases;
  }
  test::equal(cases, 40);
}

CL_TEST("hash: -0 hashes as 0") {
  base::StateHash zero;
  base::StateHash minusZero;
  zero.num(0);
  minusZero.num(-0.0);
  test::equal(zero.digest(), minusZero.digest());
}
