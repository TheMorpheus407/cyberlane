// native/base/regex.h against Node: patterns and texts beyond ASCII, which JavaScript (without the `u` flag) matches
// by UTF-16 code unit. Every expected value is what Node 22 gives for the same pattern and text.
#include <string>

#include "base/base.h"
#include "base/test.h"

namespace test = cl::test;
namespace base = cl::base;

namespace {
/** UNPRINTABLE of packages/protocol/src/validate.ts, as its `source`. */
const char* const kUnprintable = "[\\u0000-\\u001f\\u007f-\\u009f\\u200b-\\u200f\\u2028-\\u202e\\u2060-\\u206f\\ufeff-\\ufeff\\ufffd-\\ufffd]";
}  // namespace

CL_TEST("regex: a class of code unit ranges finds control and formatting characters") {
  const base::RegExp unprintable(kUnprintable);
  test::equal(unprintable.test("a\u200bb"), true, "zero-width space");
  test::equal(unprintable.test("abc"), false);
  test::equal(unprintable.test("a\ab"), true, "U+0007");
  test::equal(unprintable.test("hi 😀"), false, "a surrogate pair");
  test::equal(unprintable.test("Grüße aus Köln"), false);
  test::equal(unprintable.test("x\ufeffy"), true, "byte order mark");
  test::equal(unprintable.test("a\u00a0b"), false, "no-break space");
}

CL_TEST("regex: replace removes those characters and leaves the rest of the text whole") {
  test::equal(base::RegExp(kUnprintable, "g").replace("a\u200bb\ac\u202ed 😀 Grüße\ufeff", ""), "abcd 😀 Grüße");
  test::equal(base::RegExp(kUnprintable).replace("a\u200bb\u200bc", ""), "ab\u200bc", "without g: the first only");
  const std::string cleaned = base::RegExp(kUnprintable, "g").replace(" Zoë\u00a0\u2003 Müller\u200b ", "");
  test::equal(base::trim(base::RegExp("\\s+", "g").replace(cleaned, " ")), "Zoë Müller", "\\s is JavaScript's white space");
}

CL_TEST("regex: the dot is one code unit") {
  test::equal(base::RegExp("^.$").test("ä"), true);
  test::equal(base::RegExp("^.$").test("😀"), false, "two code units");
  test::equal(base::RegExp("^..$").test("😀"), true);
  test::equal(base::RegExp("^.$").test("\u2028"), false, "a line terminator");
  test::equal(base::RegExp(".", "g").replace("ä😀b", "x"), "xxxx");
  test::equal(base::RegExp("^[^a-z]$").test("ö"), true);
  test::equal(base::RegExp("^[^a-z]{2}$").test("😀"), true);
  test::equal(base::RegExp("^[a-z]+$").test("köln"), false);
}

CL_TEST("regex: escapes of code units, surrogates and classes") {
  test::equal(base::RegExp("^\\xe4\\u00f6$").test("äö"), true);
  test::equal(base::RegExp("[\\ud800-\\udfff]", "g").replace("a😀b", "?"), "a??b");
  test::equal(base::RegExp("[😀]", "g").replace("a😀b", "?"), "a??b", "a pair in a class is two members");
  test::equal(base::RegExp("😀+", "g").replace("a😀b😀", "?"), "a?b?");
  test::equal(base::RegExp("\\S", "g").replace("a\u00a0b", "x"), "x\u00a0x");
  test::equal(base::RegExp("\\W", "g").replace("aäb", "_"), "a_b", "\\w is ASCII");
  // `\b` beyond ASCII: a word ends before "ü". (The empty match at the very end of the text is found by libstdc++ and
  // not by the engine's libc++, so the comparison leaves the last character out; no pattern of the game replaces at
  // word boundaries. A deliberate difference.)
  test::equal(base::slice(base::RegExp("\\b", "g").replace("über uns", "|"), 0, 11), "ü|ber| |uns");
  test::equal(base::RegExp("^grÜsse$", "i").test("GRÜSSE"), true);
}

CL_TEST("regex: split") {
  test::deepEqual(base::RegExp("\\s*,\\s*").split("Äpfel, Öl,Übung ,😀"), base::Array<std::string>{"Äpfel", "Öl", "Übung", "😀"});
  test::deepEqual(base::RegExp("\\s+").split("a\u00a0b\u3000c d"), base::Array<std::string>{"a", "b", "c", "d"});
}

CL_TEST("regex: exec and replacements give groups as text") {
  const auto groups = base::RegExp("^(\\w+)-([^-]+)-(.)(x)?").exec("gate-Größe 😀-é!");
  test::ok(groups.has());
  test::equal((*groups).length(), 5);
  test::equal(*(*groups)[0], "gate-Größe 😀-é");
  test::equal(*(*groups)[1], "gate");
  test::equal(*(*groups)[2], "Größe 😀");
  test::equal(*(*groups)[3], "é");
  test::ok(!(*groups)[4].has(), "a group that did not take part is undefined");
  const auto umlauts = base::RegExp("(ö+)(.)").exec("Kööln");
  test::equal(*(*umlauts)[0], "ööl");
  test::equal(*(*umlauts)[1], "öö");
  test::equal(*(*umlauts)[2], "l");
  test::ok(!base::RegExp("(ö+)(.)").exec("Koeln").has());
  test::equal(base::RegExp("([öÖ])(.)", "g").replace("Köln Öl", "<$2$1|$&>"), "K<lö|öl>n <lÖ|Öl>");
  const auto counted = base::RegExp("[^\\u0000-\\u007f]", "g").replace("Köln 😀 Öl", [](const base::Array<base::Opt<std::string>>& match) {
    return base::cat("[", base::length(*match[0]), "]");
  });
  test::equal(counted, "K[1]ln [1][1] [1]l", "the callback gets one code unit at a time");
}

CL_TEST("regex: a pattern and a text of ASCII work as before") {
  test::equal(base::RegExp("([a-z])([A-Z])", "g").replace("attackDamagePerHit", "$1 $2"), "attack Damage Per Hit");
  test::equal(base::RegExp("^[a-z0-9_]{1,24}$").test("gate_a1"), true);
  test::equal(base::RegExp("^[a-z0-9_]{1,24}$").test("Gate"), false);
  test::equal(base::RegExp("^gate$", "i").test("GATE"), true);
  test::deepEqual(base::RegExp("\\s*;\\s*").split("a ; b;c"), base::Array<std::string>{"a", "b", "c"});
  test::equal(base::RegExp("a.c").test("a\nc"), false);
}
