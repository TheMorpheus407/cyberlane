#include "base/regex.h"

#include <algorithm>
#include <concepts>
#include <iterator>
#include <regex>
#include <utility>

#include "base/error.h"
#include "base/string.h"

namespace cl::base {

namespace {
template <class Char>
using Text = std::basic_string<Char>;
template <class Char>
using View = std::basic_string_view<Char>;
template <class Char, class Traits>
using Iterator = std::regex_iterator<typename View<Char>::const_iterator, Char, Traits>;

/**
 * JavaScript's classes over code units: `\w`, `\d` and with them the word boundary `\b` know only ASCII (`\s` is
 * written out by translate()). The library's classes follow the C library's locale, which on Linux knows only ASCII
 * there; Windows' classifies Latin-1 letters as letters even in the "C" locale, and `\w` matched "ä".
 */
struct UnitTraits : std::regex_traits<wchar_t> {
  bool isctype(wchar_t c, char_class_type f) const { return c < 0x80 && std::regex_traits<wchar_t>::isctype(c, f); }
};
using UnitRegex = std::basic_regex<wchar_t, UnitTraits>;

bool isAscii(std::string_view s) noexcept {
  return std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

/** The UTF-16 code units of a UTF-8 text, one per element. */
std::wstring wide(std::string_view s) {
  std::wstring out;
  for (const char16_t unit : toUtf16(s)) out += static_cast<wchar_t>(unit);
  return out;
}

std::string utf8(std::string s) {
  return s;
}
std::string utf8(const std::wstring& s) {
  std::u16string units;
  units.reserve(s.size());
  for (const wchar_t unit : s) units += static_cast<char16_t>(unit);
  return fromUtf16(units);
}

template <class Char>
Text<Char> textOf(std::string_view s) {
  if constexpr (std::same_as<Char, char>) {
    return std::string(s);
  } else {
    return wide(s);
  }
}

// ---- the pattern as code units -----------------------------------------------------------------------------------

/** What `\s` matches beyond the white space of ASCII, as the inside of a bracket expression. */
constexpr std::wstring_view kSpace = L"\\s\u00a0\u1680\u2000-\u200a\u2028\u2029\u202f\u205f\u3000\ufeff";
#ifdef _WIN32
// Windows' library matches a negated class escape inside brackets (`[\S]`, so `[\s\S]`) only for code units
// below 256 (2026-11-25: `\S` matched U+222A, `[\S]` did not). Inside brackets the three are written out as the
// ranges JavaScript gives them: everything but white space, but word characters, but digits.
constexpr std::wstring_view kNotSpace =
    L"\\x00-\\x08\\x0e-\\x1f\\x21-\u009f\u00a1-\u167f\u1681-\u1fff\u200b-\u2027\u202a-\u202e\u2030-\u205e\u2060-\u2fff\u3001-\ufefe\uff00-\uffff";
constexpr std::wstring_view kNotWord = L"\\x00-\\x2f\\x3a-\\x40\\x5b-\\x5e\\x60\\x7b-\uffff";
constexpr std::wstring_view kNotDigit = L"\\x00-\\x2f\\x3a-\uffff";
#endif
/** `.`: every code unit but the four line terminators. */
constexpr std::wstring_view kAnyButLineEnd = L"[^\n\r\u2028\u2029]";

struct Translated {
  std::wstring pattern;
  /** No code unit beyond ASCII, written out or as an escape: the pattern means the same matched by byte. */
  bool ascii = true;
};

/** The code unit of the hexadecimal digits of `\uXXXX` and `\xXX`; empty if these are not `count` digits. */
Opt<wchar_t> hexUnit(std::u16string_view digits, std::size_t count) {
  if (digits.size() != count) return none;
  char32_t value = 0;
  for (const char16_t digit : digits) {
    if (digit >= u'0' && digit <= u'9') {
      value = value * 16 + (digit - u'0');
    } else if (digit >= u'a' && digit <= u'f') {
      value = value * 16 + 10 + (digit - u'a');
    } else if (digit >= u'A' && digit <= u'F') {
      value = value * 16 + 10 + (digit - u'A');
    } else {
      return none;
    }
  }
  return static_cast<wchar_t>(value);
}

/**
 * The pattern for a std::wregex that matches UTF-16 code units. An escape of a code unit beyond ASCII becomes the
 * unit itself (it has no meaning in the grammar, inside or outside brackets; escapes of ASCII stay escapes), and
 * `.`, `\s` and `\S` are written out as JavaScript defines them, because the library's own know only ASCII.
 */
Translated translate(std::string_view pattern) {
  const std::u16string source = toUtf16(pattern);
  const std::u16string_view view = source;
  Translated out;
  bool inClass = false;
  for (std::size_t i = 0; i < view.size(); ++i) {
    const char16_t c = view[i];
    if (c >= 0x80) out.ascii = false;
    if (c == u'\\' && i + 1 < view.size()) {
      const char16_t kind = view[i + 1];
      std::size_t digits = 0;
      if (kind == u'u') digits = 4;
      if (kind == u'x') digits = 2;
      const Opt<wchar_t> unit = digits > 0 ? hexUnit(view.substr(i + 2, digits), digits) : Opt<wchar_t>();
      if (unit.has() && *unit >= 0x80) {
        out.pattern += *unit;
        out.ascii = false;
        i += 1 + digits;
        continue;
      }
      ++i;
      if (kind == u's' && inClass) {
        out.pattern += kSpace;
      } else if (kind == u's') {
        out.pattern.append(L"[").append(kSpace).append(L"]");
      } else if (kind == u'S' && !inClass) {
        out.pattern.append(L"[^").append(kSpace).append(L"]");
#ifdef _WIN32
      } else if (inClass && (kind == u'S' || kind == u'W' || kind == u'D')) {
        out.pattern += kind == u'S' ? kNotSpace : kind == u'W' ? kNotWord : kNotDigit;
#endif
      } else {
        if (kind >= 0x80) out.ascii = false;
        out.pattern += L'\\';
        out.pattern += static_cast<wchar_t>(kind);
      }
      continue;
    }
    if (inClass) {
      if (c == u']') inClass = false;
    } else if (c == u'[') {
      inClass = true;
    } else if (c == u'.') {
      out.pattern += kAnyButLineEnd;
      continue;
    }
    out.pattern += static_cast<wchar_t>(c);
  }
  return out;
}

// ---- matching, over bytes or over code units ---------------------------------------------------------------------

template <class Match>
Array<Opt<std::string>> groupsOf(const Match& match) {
  Array<Opt<std::string>> out;
  for (const auto& group : match) out.push(group.matched ? Opt<std::string>(utf8(group.str())) : Opt<std::string>());
  return out;
}

template <class Char, class Traits>
bool testIn(const std::basic_regex<Char, Traits>& regex, View<Char> text) {
  return std::regex_search(text.begin(), text.end(), regex);
}

template <class Char, class Traits>
Opt<Array<Opt<std::string>>> execIn(const std::basic_regex<Char, Traits>& regex, View<Char> text) {
  std::match_results<typename View<Char>::const_iterator> match;
  if (!std::regex_search(text.begin(), text.end(), match, regex)) return none;
  return groupsOf(match);
}

template <class Char, class Traits>
std::string replaceIn(const std::basic_regex<Char, Traits>& regex, View<Char> text, std::string_view replacement, bool global) {
  const auto mode = global ? std::regex_constants::format_default : std::regex_constants::format_first_only;
  Text<Char> out;
  std::regex_replace(std::back_inserter(out), text.begin(), text.end(), regex, textOf<Char>(replacement), mode);
  return utf8(std::move(out));
}

template <class Char, class Traits>
std::string replaceIn(const std::basic_regex<Char, Traits>& regex, View<Char> text,
                      const Fn<std::string(const Array<Opt<std::string>>&)>& replacement, bool global) {
  Text<Char> out;
  auto rest = text.begin();
  for (Iterator<Char, Traits> it(text.begin(), text.end(), regex), end; it != end; ++it) {
    out.append(rest, (*it)[0].first);
    out += textOf<Char>(replacement(groupsOf(*it)));
    rest = (*it)[0].second;
    if (!global) break;
  }
  out.append(rest, text.end());
  return utf8(std::move(out));
}

template <class Char, class Traits>
Array<std::string> splitIn(const std::basic_regex<Char, Traits>& regex, View<Char> text) {
  Array<std::string> out;
  auto rest = text.begin();
  for (Iterator<Char, Traits> it(text.begin(), text.end(), regex), end; it != end; ++it) {
    if ((*it)[0].length() == 0) continue;
    out.push(utf8(Text<Char>(rest, (*it)[0].first)));
    rest = (*it)[0].second;
  }
  out.push(utf8(Text<Char>(rest, text.end())));
  return out;
}
}  // namespace

struct RegExp::Compiled {
  /** Over bytes: used when `plain` and the text is ASCII, where a byte is a code unit. */
  std::regex bytes;
  /** Over UTF-16 code units, for every other pattern and text. */
  UnitRegex units;
  bool plain = false;

  /** `run(regex, text)` with the regex and the form of the text that fit each other. */
  template <class Run>
  auto match(std::string_view text, const Run& run) const {
    if (plain && isAscii(text)) return run(bytes, text);
    const std::wstring unitsOfText = wide(text);
    return run(units, std::wstring_view(unitsOfText));
  }
};

RegExp::RegExp(std::string_view pattern, std::string_view flags) {
  auto options = std::regex::ECMAScript;
  for (const char flag : flags) {
    if (flag == 'g') {
      global_ = true;
    } else if (flag == 'i') {
      options |= std::regex::icase;
    } else {
      fail(cat("RegExp: flag '", std::string(1, flag), "' is not supported"));
    }
  }
  try {
    const Translated translated = translate(pattern);
    Compiled compiled;
    compiled.units = UnitRegex(translated.pattern, options);
    compiled.plain = translated.ascii;
    if (compiled.plain) compiled.bytes = std::regex(pattern.begin(), pattern.end(), options);
    compiled_ = make<Compiled>(std::move(compiled));
  } catch (const std::regex_error& error) {
    fail(cat("RegExp: /", pattern, "/ is not supported: ", error.what()));
  }
}

bool RegExp::test(std::string_view text) const {
  return compiled_->match(text, [](const auto& regex, auto view) { return testIn(regex, view); });
}

Opt<Array<Opt<std::string>>> RegExp::exec(std::string_view text) const {
  return compiled_->match(text, [](const auto& regex, auto view) { return execIn(regex, view); });
}

std::string RegExp::replace(std::string_view text, std::string_view replacement) const {
  return compiled_->match(text, [&](const auto& regex, auto view) { return replaceIn(regex, view, replacement, global_); });
}

std::string RegExp::replace(std::string_view text, const Fn<std::string(const Array<Opt<std::string>>&)>& replacement) const {
  return compiled_->match(text, [&](const auto& regex, auto view) { return replaceIn(regex, view, replacement, global_); });
}

Array<std::string> RegExp::split(std::string_view text) const {
  return compiled_->match(text, [](const auto& regex, auto view) { return splitIn(regex, view); });
}

Array<std::string> split(std::string_view text, std::string_view separator) {
  Array<std::string> out;
  if (separator.empty()) {
    const double count = length(text);
    for (double i = 0; i < count; ++i) out.push(charAt(text, i));
    return out;
  }
  std::size_t pos = 0;
  while (true) {
    const std::size_t at = text.find(separator, pos);
    if (at == std::string_view::npos) break;
    out.push(std::string(text.substr(pos, at - pos)));
    pos = at + separator.size();
  }
  out.push(std::string(text.substr(pos)));
  return out;
}

}  // namespace cl::base
