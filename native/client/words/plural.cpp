// The reader and the reckoning of plural rules (plural.h).
#include "client/words/plural.h"

#include <algorithm>
#include <cmath>

#include "base/string.h"

namespace cl::client::words {

namespace {
constexpr int MOST_DECIMALS = 9;
/** Beyond this no whole number is exact, and no rule of a language tells such numbers apart. */
constexpr double LARGEST = 1e15;
}  // namespace

PluralNumber pluralNumber(double value, int decimals) {
  PluralNumber out;
  if (!std::isfinite(value)) return out;
  // As it is shown: rounded to its decimals, without its sign.
  const int places = std::clamp(decimals, 0, MOST_DECIMALS);
  const std::string shown = base::toFixed(std::min(std::fabs(value), LARGEST), places);
  const std::size_t point = shown.find('.');
  std::string fraction = point == std::string::npos ? std::string() : shown.substr(point + 1);
  out.n = base::toNumber(shown);
  out.i = base::toNumber(shown.substr(0, point));
  out.v = static_cast<double>(fraction.size());
  out.f = fraction.empty() ? 0 : base::toNumber(fraction);
  while (!fraction.empty() && fraction.back() == '0') fraction.pop_back();
  out.w = static_cast<double>(fraction.size());
  out.t = fraction.empty() ? 0 : base::toNumber(fraction);
  return out;
}

/** Reads a rule from left to right; every step answers false when the text is not what it must be there. */
class PluralReader {
 public:
  explicit PluralReader(std::string_view text) : text_(text) {}

  bool rule(PluralRule& out) {
    do {
      std::vector<PluralRule::Relation> all;
      do {
        PluralRule::Relation relation;
        if (!read(relation)) return false;
        all.push_back(std::move(relation));
      } while (word("and"));
      out.anyOf_.push_back(std::move(all));
    } while (word("or"));
    skipSpace();
    return at_ == text_.size();
  }

 private:
  void skipSpace() {
    while (at_ < text_.size() && text_[at_] == ' ') ++at_;
  }

  /** Takes `sign` if it stands here. */
  bool sign(std::string_view sign) {
    skipSpace();
    if (text_.substr(at_, sign.size()) != sign) return false;
    at_ += sign.size();
    return true;
  }

  /** Takes a word if it stands here on its own. */
  bool word(std::string_view word) {
    skipSpace();
    const std::size_t end = at_ + word.size();
    if (text_.substr(at_, word.size()) != word || (end < text_.size() && text_[end] != ' ')) return false;
    at_ = end;
    return true;
  }

  bool number(double& out) {
    skipSpace();
    const std::size_t start = at_;
    while (at_ < text_.size() && text_[at_] >= '0' && text_[at_] <= '9') ++at_;
    if (at_ == start || at_ - start > 9) return false;
    out = base::toNumber(text_.substr(start, at_ - start));
    return true;
  }

  bool read(PluralRule::Relation& out) {
    skipSpace();
    if (at_ >= text_.size() || std::string_view("nivwftec").find(text_[at_]) == std::string_view::npos) return false;
    out.operand = text_[at_++];
    if (sign("%") && (!number(out.modulo) || out.modulo <= 0)) return false;
    if (sign("!=")) {
      out.equal = false;
    } else if (!sign("=")) {
      return false;
    }
    do {
      PluralRule::Range range;
      if (!number(range.from)) return false;
      range.to = range.from;
      if (sign("..") && (!number(range.to) || range.to < range.from)) return false;
      out.ranges.push_back(range);
    } while (sign(","));
    return true;
  }

  std::string_view text_;
  std::size_t at_ = 0;
};

std::optional<PluralRule> PluralRule::read(std::string_view text) {
  if (text.empty() || text.size() > PLURAL_RULE_LENGTH) return std::nullopt;
  PluralRule out;
  if (!PluralReader(text).rule(out)) return std::nullopt;
  return out;
}

bool PluralRule::holds(const PluralNumber& number) const {
  const auto value = [&](char operand) {
    switch (operand) {
      case 'n':
        return number.n;
      case 'i':
        return number.i;
      case 'v':
        return number.v;
      case 'w':
        return number.w;
      case 'f':
        return number.f;
      case 't':
        return number.t;
      default:
        return 0.0;
    }
  };
  const auto relation = [&](const Relation& r) {
    const double left = r.modulo > 0 ? std::fmod(value(r.operand), r.modulo) : value(r.operand);
    // A range holds the whole numbers in it: 1.5 is not in 1..2.
    const bool in = std::any_of(r.ranges.begin(), r.ranges.end(),
                                [&](const Range& range) { return left >= range.from && left <= range.to && std::floor(left) == left; });
    return in == r.equal;
  };
  return std::any_of(anyOf_.begin(), anyOf_.end(), [&](const std::vector<Relation>& all) { return std::all_of(all.begin(), all.end(), relation); });
}

bool Plurals::add(std::string_view form, std::string_view rule) {
  for (std::size_t k = 0; k < std::size(PLURAL_FORMS); ++k) {
    if (PLURAL_FORMS[k] != form) continue;
    if (rules_[k]) return false;
    rules_[k] = PluralRule::read(rule);
    return rules_[k].has_value();
  }
  return false;
}

std::string_view Plurals::form(double value, int decimals) const {
  const PluralNumber number = pluralNumber(value, decimals);
  for (std::size_t k = 0; k < std::size(PLURAL_FORMS); ++k) {
    if (rules_[k] && rules_[k]->holds(number)) return PLURAL_FORMS[k];
  }
  return PLURAL_OTHER;
}

std::vector<std::string_view> Plurals::forms() const {
  std::vector<std::string_view> out;
  for (std::size_t k = 0; k < std::size(PLURAL_FORMS); ++k) {
    if (rules_[k]) out.push_back(PLURAL_FORMS[k]);
  }
  out.push_back(PLURAL_OTHER);
  return out;
}

std::vector<std::string_view> Plurals::singles() const {
  int taken[std::size(PLURAL_FORMS)] = {};
  const auto count = [&](double value, int decimals) {
    const std::string_view takes = form(value, decimals);
    for (std::size_t k = 0; k < std::size(PLURAL_FORMS); ++k) taken[k] += PLURAL_FORMS[k] == takes ? 1 : 0;
  };
  // The rules of languages repeat after a hundred or a thousand, so that a form of one number shows itself below that.
  for (int whole = 0; whole <= 1200; ++whole) count(whole, 0);
  for (int tenth = 1; tenth <= 30; ++tenth) {
    if (tenth % 10 != 0) count(tenth / 10.0, 1);
  }
  std::vector<std::string_view> out;
  for (std::size_t k = 0; k < std::size(PLURAL_FORMS); ++k) {
    if (taken[k] == 1) out.push_back(PLURAL_FORMS[k]);
  }
  return out;
}

}  // namespace cl::client::words
