// Which form of a text a number takes. The rule is the language's own, read from its language.json in the notation of
// the Unicode project's plural tables (CLDR), so that a rule can be copied from there and no language needs code:
//
//   "one": "v = 0 and i % 10 = 1 and i % 100 != 11"        Russian: 1, 21, 31, ... things
//   "few": "v = 0 and i % 10 = 2..4 and i % 100 != 12..14"
//
// A rule is relations joined by `and` and `or` (`and` binds closer). A relation is an operand, with or without `% number`,
// `=` or `!=`, and numbers or ranges with commas between them. The operands, of the number as it is shown:
//   n  the number itself        i  its whole part
//   v  how many decimals        f  the decimals as a whole number (w, t: the same two without zeros at the end)
//   e, c  always 0 here (CLDR's sign for numbers written short, such as 1M, which the game does not do)
#pragma once

#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cl::client::words {

/** The forms a language may tell apart besides `other`, which takes every number the rules leave. */
inline constexpr std::string_view PLURAL_FORMS[] = {"zero", "one", "two", "few", "many"};
inline constexpr std::string_view PLURAL_OTHER = "other";

/** A rule longer than this is refused (the longest of CLDR has 150 characters). */
inline constexpr std::size_t PLURAL_RULE_LENGTH = 400;

/** A number as it is shown, taken apart. */
struct PluralNumber {
  double n = 0;
  double i = 0;
  double v = 0;
  double w = 0;
  double f = 0;
  double t = 0;
};
PluralNumber pluralNumber(double value, int decimals);

class PluralRule {
 public:
  /** Reads a rule; nothing for a text that is none. */
  static std::optional<PluralRule> read(std::string_view text);
  [[nodiscard]] bool holds(const PluralNumber& number) const;

 private:
  struct Range {
    double from = 0;
    double to = 0;
  };
  struct Relation {
    char operand = 'n';
    double modulo = 0;  // 0: none
    bool equal = true;
    std::vector<Range> ranges;
  };
  /** Any of these, each of which is all of its relations. */
  std::vector<std::vector<Relation>> anyOf_;

  friend class PluralReader;
};

/** The forms of a language in the order of PLURAL_FORMS. Without a rule every number takes `other`. */
class Plurals {
 public:
  /** Adds the rule of a form; false for a form that does not exist, one that has a rule already, or a text that is no rule. */
  bool add(std::string_view form, std::string_view rule);
  /** The form of a number shown with so many decimals. */
  [[nodiscard]] std::string_view form(double value, int decimals) const;
  /** The forms a text with a number must have, `other` last. */
  [[nodiscard]] std::vector<std::string_view> forms() const;
  /**
   * The forms of one single number ("one" of German), whose texts may leave the number out. It tries more than a
   * thousand numbers: ask once for a language, not for each of its texts.
   */
  [[nodiscard]] std::vector<std::string_view> singles() const;

 private:
  std::optional<PluralRule> rules_[std::size(PLURAL_FORMS)];
};

}  // namespace cl::client::words
