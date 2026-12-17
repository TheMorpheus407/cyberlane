// The test of the oracle's JSON reader and value hash.
//   json_test                 its own cases; exit 0 if all hold
//   json_test --hashes FILE   FILE holds lines "<hash> <json>" (the output of port/oracle/hashcases.ts); prints the
//                             same lines with the hash computed here, so that a plain file comparison says whether
//                             TypeScript and C++ hash every value alike
#include <cstdio>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#include "json.h"

using namespace cl::oracle;

static int failures = 0;

static void check(bool ok, const std::string& what) {
  if (ok) return;
  failures++;
  std::cout << "FAILED: " << what << "\n";
}

static bool throws(const std::string& text) {
  try {
    parseJson(text);
  } catch (const std::runtime_error&) {
    return true;
  }
  return false;
}

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--hashes") {
    std::ifstream in(argv[2]);
    std::string line;
    while (std::getline(in, line)) {
      const size_t sp = line.find(' ');
      if (sp == std::string::npos) continue;
      const std::string json = line.substr(sp + 1);
      std::cout << valueHash(parseJson(json)) << " " << json << "\n";
    }
    return 0;
  }

  const Value v = parseJson(R"( {"a": [1, 2.5, -3e2, true, false, null], "s": "x\"y\\z\né😀", "o": {"k": {}}, "a2": []} )");
  check(v.type() == Value::Type::Object && v.members().size() == 4, "an object with four members");
  check(v.find("a")->items().size() == 6, "a list of six");
  check(v.find("a")->items()[2].asNumber() == -300, "-3e2 is -300");
  check(v.find("s")->asString() == "x\"y\\z\n\xC3\xA9\xF0\x9F\x98\x80", "escapes, a two-byte letter and a surrogate pair");
  check(utf16(v.find("s")->asString()).size() == 9, "nine UTF-16 code units");
  check(v.find("missing") == nullptr && v.numberAt("missing", 7) == 7 && v.stringAt("s", "").size() == 12, "lookups with fallbacks");
  check(writeJson(parseJson("[0.1,1e21,-0,123456789.12345679,5e-324]")) == "[0.1,1e+21,-0,123456789.12345679,5e-324]",
        "numbers written so that they read back the same");
  check(parseJson(writeJson(v)).members().size() == 4 && valueHash(parseJson(writeJson(v))) == valueHash(v), "write then read gives the same value");
  check(valueHash(parseJson(R"({"a":1,"b":2})")) == valueHash(parseJson(R"({"b":2,"a":1})")), "the order of keys does not change the hash");
  check(valueHash(parseJson("[0]")) == valueHash(parseJson("[-0]")), "-0 hashes as 0");
  check(valueHash(parseJson("[1]")) != valueHash(parseJson("[\"1\"]")), "a number and its text hash differently");
  check(valueHash(parseJson("[[],[]]")) != valueHash(parseJson("[[[]]]")), "structure enters the hash");

  check(!firstDifference(parseJson(R"({"a":[1,{"b":2}]})"), parseJson(R"({"a":[1,{"b":2}]})")).differs, "equal values have no difference");
  Difference d = firstDifference(parseJson(R"({"self":{"hp":10,"build":{"programs":[{"id":"a"},{"id":"b"}]}}})"),
                                 parseJson(R"({"self":{"build":{"programs":[{"id":"a"},{"id":"c"}]},"hp":10}})"));
  check(d.differs && d.path == "self.build.programs[1].id" && d.expected == "\"b\"" && d.actual == "\"c\"",
        "the path of a difference deep inside: " + d.path);
  d = firstDifference(parseJson("[1,2,3]"), parseJson("[1,2]"));
  check(d.differs && d.path == ".length" && d.expected == "3" && d.actual == "2", "lists of different length");
  d = firstDifference(parseJson(R"({"a":1})"), parseJson(R"({"a":1,"extra":null})"));
  check(d.differs && d.path == "extra" && d.expected == "(no such member)", "a member that is null is not a member that is missing");
  d = firstDifference(parseJson(R"({"a":1})"), parseJson(R"({"a":1,"extra":0})"));
  check(d.differs && d.path == "extra", "a member only one side has");

  check(throws("") && throws("{") && throws("[1,]") && throws("{\"a\"}") && throws("tru") && throws("1 2") && throws("\"abc") && throws("01x"),
        "texts that are not JSON are refused");

  if (failures == 0) std::cout << "json_test: all cases hold\n";
  return failures == 0 ? 0 : 1;
}
