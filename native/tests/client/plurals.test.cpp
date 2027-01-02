// The reader of plural rules against numbers of nine languages (fixtures/plurals.json). The rules are data of the
// languages; what is held here is that the notation is read and reckoned rightly.
#include "client/words/plural.h"

#include <string>

#include "base/base.h"
#include "base/test.h"

namespace cl::client::words {

static base::Json samples() {
  static const base::Json all = base::readJsonFile(base::repoPath("native/tests/client/fixtures/plurals.json"));
  return all;
}

CL_TEST("plurals: every sample number of every language takes its form") {
  const base::JsonObject languages = samples()["languages"].asObject();
  test::ok(languages.keys().length() >= 9);
  for (const auto& name : languages.keys()) {
    Plurals plurals;
    const base::JsonObject rules = languages[name]["rules"].asObject();
    for (const auto& form : rules.keys()) test::ok(plurals.add(form, rules[form].asString()), base::cat(name, ": the rule of ", form, " is read"));
    test::equal(static_cast<double>(plurals.forms().size()), rules.keys().length() + 1, name);
    for (const auto& row : languages[name]["samples"].asArray()) {
      const std::string form = row[0].asString();
      for (const auto& shown : row.asArray().slice(1)) {
        const std::string text = shown.asString();
        const std::size_t point = text.find('.');
        const int decimals = point == std::string::npos ? 0 : static_cast<int>(text.size() - point - 1);
        test::equal(std::string(plurals.form(base::toNumber(text), decimals)), form, base::cat(name, ", ", text));
      }
    }
    base::Array<std::string> single;
    for (const std::string_view form : plurals.singles()) single.push(std::string(form));
    test::equal(base::Json(base::toJson(single)).stringify(), languages[name]["single"].stringify(), base::cat(name, ": the forms of one number"));
  }
}

CL_TEST("plurals: what is no rule is refused, and so is a form that does not exist or has a rule") {
  for (const auto& text : samples()["unreadable"].asArray())
    test::ok(!PluralRule::read(text.asString()).has_value(), base::cat("\"", text.asString(), "\""));
  std::string endless = "n = 1";
  while (endless.size() <= PLURAL_RULE_LENGTH) endless += " or n = 1";
  test::ok(!PluralRule::read(endless).has_value(), "a rule has a length");
  Plurals plurals;
  test::ok(!plurals.add("other", "n = 1"));
  test::ok(!plurals.add("some", "n = 1"));
  test::ok(plurals.add("one", "n = 1"));
  test::ok(!plurals.add("one", "n = 1"));
}

CL_TEST("plurals: a number counts as it is shown") {
  Plurals plurals;
  test::ok(plurals.add("one", "i = 1 and v = 0"));
  test::equal(std::string(plurals.form(-1, 0)), "one", "the sign does not matter");
  test::equal(std::string(plurals.form(0.96, 0)), "one", "0.96 without decimals is shown as 1");
  test::equal(std::string(plurals.form(1, 1)), "other", "1.0");
  test::equal(std::string(plurals.form(base::toNumber("x"), 0)), "other", "no number");
}

}  // namespace cl::client::words
