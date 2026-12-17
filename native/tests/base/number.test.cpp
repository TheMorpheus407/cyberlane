// native/base/number.h against Node: every function on special values, random bit patterns and ordinary numbers.
#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::bitsOf;
using cl::basetest::expectedBits;
using cl::basetest::fromBits;
using cl::basetest::vectors;

CL_TEST("number: one-argument functions give Node's bits") {
  double checked = 0;
  for (const base::Json& c : vectors()["unary"].asArray()) {
    const double x = fromBits(c["x"]);
    const std::string at = base::cat("x = ", c["x"].asString(), " (", x, ")");
    test::equal(bitsOf(base::round(x)), expectedBits(c["round"]), "round, " + at);
    test::equal(bitsOf(base::floor(x)), expectedBits(c["floor"]), "floor, " + at);
    test::equal(bitsOf(base::ceil(x)), expectedBits(c["ceil"]), "ceil, " + at);
    test::equal(bitsOf(base::trunc(x)), expectedBits(c["trunc"]), "trunc, " + at);
    test::equal(bitsOf(base::abs(x)), expectedBits(c["abs"]), "abs, " + at);
    test::equal(bitsOf(base::sqrt(x)), expectedBits(c["sqrt"]), "sqrt, " + at);
    test::equal(bitsOf(base::sign(x)), expectedBits(c["sign"]), "sign, " + at);
    test::equal(static_cast<double>(base::toInt32(x)), c["toInt32"].asNumber(), "x | 0, " + at);
    test::equal(static_cast<double>(base::toUint32(x)), c["toUint32"].asNumber(), "x >>> 0, " + at);
    test::equal(base::bitNot(x), c["bitNot"].asNumber(), "~x, " + at);
    test::equal(base::isInteger(x), c["isInteger"].asBool(), "isInteger, " + at);
    test::equal(base::isSafeInteger(x), c["isSafeInteger"].asBool(), "isSafeInteger, " + at);
    test::equal(base::truthy(x), c["truthy"].asBool(), "truthy, " + at);
    ++checked;
  }
  test::ok(checked > 800, "the vector file has the cases");
}

CL_TEST("number: two-argument functions give Node's bits") {
  double checked = 0;
  for (const base::Json& c : vectors()["binary"].asArray()) {
    const double a = fromBits(c["a"]);
    const double b = fromBits(c["b"]);
    const std::string at = base::cat("a = ", a, ", b = ", b);
    test::equal(bitsOf(base::max(a, b)), expectedBits(c["max"]), "max, " + at);
    test::equal(bitsOf(base::min(a, b)), expectedBits(c["min"]), "min, " + at);
    test::equal(bitsOf(base::mod(a, b)), expectedBits(c["mod"]), "a % b, " + at);
    test::equal(base::imul(a, b), c["imul"].asNumber(), "imul, " + at);
    test::equal(base::bitAnd(a, b), c["and"].asNumber(), "a & b, " + at);
    test::equal(base::bitOr(a, b), c["or"].asNumber(), "a | b, " + at);
    test::equal(base::bitXor(a, b), c["xor"].asNumber(), "a ^ b, " + at);
    test::equal(base::shl(a, b), c["shl"].asNumber(), "a << b, " + at);
    test::equal(base::shr(a, b), c["shr"].asNumber(), "a >> b, " + at);
    test::equal(base::ushr(a, b), c["ushr"].asNumber(), "a >>> b, " + at);
    ++checked;
  }
  test::equal(checked, 1500);
}

CL_TEST("number: max and min of several values and of a list") {
  test::equal(base::max(1, 5, 3), 5);
  test::equal(base::min(4, 2, 8, 6), 2);
  test::equal(base::max(base::Array<double>{}), -base::Infinity);
  test::equal(base::min(base::Array<double>{3, 1, 2}), 1);
  test::ok(base::isNaN(base::max(1, base::NaN, 3)));
}

CL_TEST("number: a position must be a whole number inside the list") {
  test::equal(static_cast<double>(base::checkedIndex(3, 4)), 3);
  test::throws([] { base::checkedIndex(4, 4); }, "outside a list of length 4");
  test::throws([] { base::checkedIndex(-1, 4); });
  test::throws([] { base::checkedIndex(1.5, 4); });
  test::throws([] { base::checkedIndex(base::NaN, 4); });
}
