// native/base/string.h against Node: numbers as text, text as numbers, and the methods of String on texts with
// characters of one, two and three bytes and beyond the basic plane.
#include "tests/base/vectors.h"

namespace test = cl::test;
namespace base = cl::base;
using cl::basetest::bitsOf;
using cl::basetest::expectedBits;
using cl::basetest::fromBits;
using cl::basetest::vectors;

CL_TEST("string: a number as text is Node's String(x)") {
  for (const base::Json& c : vectors()["unary"].asArray()) {
    test::equal(base::str(fromBits(c["x"])), c["str"].asString(), "bits " + c["x"].asString());
  }
  test::equal(base::cat("leg ", 1.5, " of ", 3, ": ", true), "leg 1.5 of 3: true");
}

CL_TEST("string: toFixed rounds halves away from zero on the exact value") {
  double checked = 0;
  for (const base::Json& c : vectors()["toFixed"].asArray()) {
    const double x = fromBits(c["x"]);
    test::equal(base::toFixed(x, c["digits"].asNumber()), c["text"].asString(), base::cat(x, " to ", c["digits"].asNumber(), " digits"));
    ++checked;
  }
  test::ok(checked > 2000);
  test::equal(base::toFixed(0.5, 0), "1");
  test::equal(base::toFixed(2.5, 0), "3");
  test::equal(base::toFixed(1.005, 2), "1.00");
  test::equal(base::toFixed(-1.5, 0), "-2");
}

CL_TEST("string: whole numbers in another radix") {
  for (const base::Json& c : vectors()["toRadix"].asArray()) {
    test::equal(base::toString(c["x"].asNumber(), c["radix"].asNumber()), c["text"].asString());
  }
}

CL_TEST("string: text as a number") {
  for (const base::Json& c : vectors()["parsing"].asArray()) {
    const std::string& text = c["text"].asString();
    test::equal(bitsOf(base::toNumber(text)), expectedBits(c["number"]), "Number(\"" + text + "\")");
    test::equal(bitsOf(base::parseFloat(text)), expectedBits(c["parseFloat"]), "parseFloat(\"" + text + "\")");
    test::equal(bitsOf(base::parseInt(text)), expectedBits(c["parseInt"]), "parseInt(\"" + text + "\")");
    test::equal(bitsOf(base::parseInt(text, 16)), expectedBits(c["parseInt16"]), "parseInt(\"" + text + "\", 16)");
    test::equal(bitsOf(base::parseInt(text, 36)), expectedBits(c["parseInt36"]), "parseInt(\"" + text + "\", 36)");
  }
}

CL_TEST("string: lengths and positions count UTF-16 code units") {
  for (const base::Json& c : vectors()["strings"].asArray()) {
    const std::string& s = c["s"].asString();
    const double from = c["from"].asNumber();
    const double to = c["to"].asNumber();
    const std::string at = "\"" + s + "\"";
    test::equal(base::length(s), c["length"].asNumber(), "length of " + at);
    const base::JsonArray codes = c["codes"].asArray();
    for (double i = -1; i <= base::length(s); ++i) {
      test::equal(bitsOf(base::charCodeAt(s, i)), expectedBits(codes[i + 1]), base::cat("charCodeAt(", i, ") of ", at));
    }
    test::equal(base::slice(s, from, to), c["slice"].asString(), base::cat("slice(", from, ", ", to, ") of ", at));
    test::equal(base::slice(s, from), c["sliceFrom"].asString(), base::cat("slice(", from, ") of ", at));
    test::equal(base::substring(s, from, to), c["substring"].asString(), base::cat("substring(", from, ", ", to, ") of ", at));
    test::equal(base::charAt(s, base::max(0, from)), c["charAt"].asString(), "charAt of " + at);
    test::equal(base::padStart(s, to + 6, "ab"), c["padStart"].asString(), "padStart of " + at);
    test::equal(base::padEnd(s, to + 6), c["padEnd"].asString(), "padEnd of " + at);
    test::equal(base::trim(s), c["trim"].asString(), "trim of " + at);
    test::equal(base::indexOf(s, "a", base::max(0, from)), c["indexOf"].asNumber(), "indexOf of " + at);
    test::equal(base::lastIndexOf(s, "a"), c["lastIndexOf"].asNumber(), "lastIndexOf of " + at);
    test::equal(base::repeat(s, 2), c["repeat"].asString(), "repeat of " + at);
    test::equal(base::Json(s).stringify(), c["json"].asString(), "JSON.stringify of " + at);
    test::equal(base::fromUtf16(base::toUtf16(s)), s, "UTF-16 and back, " + at);
  }
}

CL_TEST("string: order is by UTF-16 code unit") {
  for (const base::Json& c : vectors()["comparisons"].asArray()) {
    const std::string& a = c["a"].asString();
    const std::string& b = c["b"].asString();
    test::equal(base::compare(a, b), c["order"].asNumber(), base::cat("\"", a, "\" against \"", b, "\""));
    test::equal(base::less(a, b), c["order"].asNumber() < 0);
  }
}

CL_TEST("string: localeCompare orders ASCII as Node does") {
  const std::string& order = vectors()["collationOrder"].asString();
  for (std::size_t i = 0; i < order.size(); ++i) {
    for (std::size_t j = 0; j < order.size(); ++j) {
      // An upper-case letter follows its lower-case form; every other character has a place of its own.
      const double expected = i < j ? -1 : i > j ? 1 : 0;
      test::equal(base::localeCompare(order.substr(i, 1), order.substr(j, 1)), expected,
                  base::cat("'", order.substr(i, 1), "' against '", order.substr(j, 1), "'"));
    }
  }
  for (const base::Json& c : vectors()["collation"].asArray()) {
    const std::string& a = c["a"].asString();
    const std::string& b = c["b"].asString();
    test::equal(base::localeCompare(a, b), c["order"].asNumber(), base::cat("\"", a, "\" against \"", b, "\""));
  }
}

CL_TEST("string: the remaining methods") {
  test::equal(base::toLowerCase("A.Mid-Outer 9"), "a.mid-outer 9");
  test::equal(base::toUpperCase("gate_a"), "GATE_A");
  test::ok(base::startsWith("A.core", "A.") && !base::startsWith("A.core", "B."));
  test::ok(base::endsWith("A.core", "core") && base::includes("A.core", ".c"));
  test::equal(base::replace("a_b_c", "_", " "), "a b_c");
  test::equal(base::replaceAll("a_b_c", "_", " "), "a b c");
  test::equal(base::fromCharCode(65), "A");
  test::equal(base::split("a,b,,c", ",").join("|"), "a|b||c");
  test::equal(base::split("héé", "").length(), 3);
  test::equal(base::RegExp("([a-z])([A-Z])", "g").replace("attackDamagePerHit", "$1 $2"), "attack Damage Per Hit");
  test::ok(base::RegExp("^[a-z0-9][a-z0-9_-]{0,31}$").test("gate_a-1") && !base::RegExp("^[a-z0-9][a-z0-9_-]{0,31}$").test("Gate"));
  const auto groups = base::RegExp("^([A-Za-z_][A-Za-z0-9_]*)(?:\\[(\\d+)\\])?$").exec("slot[12]");
  test::ok(groups.has());
  test::equal(*(*groups)[1], "slot");
  test::equal(base::toNumber(*(*groups)[2]), 12);
  test::ok(!(*base::RegExp("^(a)(b)?$").exec("a"))[2].has(), "a group that did not take part is undefined");
}
