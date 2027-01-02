#include "base/string.h"

#include <cstdio>

#include <cmath>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <system_error>

#include "base/error.h"

namespace cl::base {

namespace {

bool isAscii(std::string_view s) noexcept {
  return std::all_of(s.begin(), s.end(), [](char c) { return static_cast<unsigned char>(c) < 0x80; });
}

/** Decodes one code point at `pos` and advances; malformed bytes are taken one by one as U+FFFD. */
char32_t decodeAt(std::string_view s, std::size_t& pos) noexcept {
  const auto byte = [&](std::size_t i) {
    return static_cast<unsigned char>(s[i]);
  };
  const unsigned char lead = byte(pos);
  std::size_t count = 0;
  char32_t cp = 0;
  if (lead < 0x80) {
    ++pos;
    return lead;
  }
  if ((lead & 0xE0) == 0xC0) {
    count = 1;
    cp = lead & 0x1FU;
  } else if ((lead & 0xF0) == 0xE0) {
    count = 2;
    cp = lead & 0x0FU;
  } else if ((lead & 0xF8) == 0xF0) {
    count = 3;
    cp = lead & 0x07U;
  } else {
    ++pos;
    return 0xFFFD;
  }
  for (std::size_t i = 1; i <= count; ++i) {
    if (pos + i >= s.size() || (byte(pos + i) & 0xC0) != 0x80) {
      ++pos;
      return 0xFFFD;
    }
    cp = (cp << 6U) | (byte(pos + i) & 0x3FU);
  }
  pos += count + 1;
  return cp;
}

void appendUtf8(std::string& out, char32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0U | (cp >> 6U));
    out += static_cast<char>(0x80U | (cp & 0x3FU));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0U | (cp >> 12U));
    out += static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
    out += static_cast<char>(0x80U | (cp & 0x3FU));
  } else {
    out += static_cast<char>(0xF0U | (cp >> 18U));
    out += static_cast<char>(0x80U | ((cp >> 12U) & 0x3FU));
    out += static_cast<char>(0x80U | ((cp >> 6U) & 0x3FU));
    out += static_cast<char>(0x80U | (cp & 0x3FU));
  }
}

/** Clamps a relative position (negative counts from the end) into 0 .. length, as `slice` does. */
std::size_t relativePosition(double position, std::size_t length) noexcept {
  const auto size = static_cast<double>(length);
  if (position != position) return 0;
  const double whole = trunc(position);
  if (whole < 0) return static_cast<std::size_t>(max(size + whole, 0));
  return static_cast<std::size_t>(min(whole, size));
}

/** Clamps a position into 0 .. length, as `substring` and `indexOf` do. */
std::size_t clampedPosition(double position, std::size_t length) noexcept {
  if (position != position) return 0;
  return static_cast<std::size_t>(min(max(trunc(position), 0), static_cast<double>(length)));
}

/** The code units from..to of `s` as UTF-8. */
std::string units(std::string_view s, std::size_t from, std::size_t to) {
  if (from >= to) return {};
  if (isAscii(s)) return std::string(s.substr(from, to - from));
  const std::u16string wide = toUtf16(s);
  return fromUtf16(std::u16string_view(wide).substr(from, to - from));
}

std::size_t unitCount(std::string_view s) noexcept {
  std::size_t count = 0;
  for (const char c : s) {
    const auto byte = static_cast<unsigned char>(c);
    if ((byte & 0xC0) != 0x80) ++count;  // one per code point
    if ((byte & 0xF8) == 0xF0) ++count;  // a second unit for code points beyond the basic plane
  }
  return count;
}

}  // namespace

bool isSpace(char32_t cp) noexcept {
  return cp == 0x20 || (cp >= 0x09 && cp <= 0x0D) || cp == 0xA0 || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200A) || cp == 0x2028 || cp == 0x2029 ||
         cp == 0x202F || cp == 0x205F || cp == 0x3000 || cp == 0xFEFF;
}

namespace {

/** Length in bytes of the white space at the start of `s`. */
std::size_t leadingSpace(std::string_view s) noexcept {
  std::size_t pos = 0;
  while (pos < s.size()) {
    std::size_t next = pos;
    if (!isSpace(decodeAt(s, next))) break;
    pos = next;
  }
  return pos;
}

bool isDigit(char c) noexcept {
  return c >= '0' && c <= '9';
}

/**
 * Length of the longest prefix of `s` that is a decimal literal of JavaScript (`12`, `1.5`, `.5`, `5.`, `1e-3`,
 * with an optional sign), 0 if there is none. `Infinity` is handled by the callers.
 */
std::size_t decimalPrefix(std::string_view s) noexcept {
  std::size_t i = 0;
  if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
  std::size_t digits = 0;
  while (i < s.size() && isDigit(s[i])) {
    ++i;
    ++digits;
  }
  if (i < s.size() && s[i] == '.') {
    std::size_t fraction = 0;
    while (i + 1 + fraction < s.size() && isDigit(s[i + 1 + fraction])) ++fraction;
    if (digits == 0 && fraction == 0) return 0;
    i += 1 + fraction;
    digits += fraction;
  }
  if (digits == 0) return 0;
  if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
    std::size_t j = i + 1;
    if (j < s.size() && (s[j] == '+' || s[j] == '-')) ++j;
    std::size_t exponent = 0;
    while (j + exponent < s.size() && isDigit(s[j + exponent])) ++exponent;
    if (exponent > 0) i = j + exponent;
  }
  return i;
}

/** Value of a text that `decimalPrefix` accepted in full. */
double decimalValue(std::string_view s) noexcept {
  bool negative = false;
  if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
    negative = s[0] == '-';
    s.remove_prefix(1);
  }
  // std::from_chars wants a digit before the point.
  std::string text;
  if (!s.empty() && s[0] == '.') text = "0";
  text += s;
  double value = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
  if (result.ec == std::errc::result_out_of_range) {
    // Overflow gives infinity and underflow zero, as in JavaScript; the exponent's sign tells which.
    const std::size_t e = text.find_first_of("eE");
    const bool small = e != std::string::npos && e + 1 < text.size() && text[e + 1] == '-';
    value = small ? 0.0 : Infinity;
  }
  return negative ? -value : value;
}

int digitValue(char c) noexcept {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'z') return c - 'a' + 10;
  if (c >= 'A' && c <= 'Z') return c - 'A' + 10;
  return 99;
}

/** The digits of a whole number in `radix`, 0 for a text without a valid digit. */
double radixValue(std::string_view digits, int radix, std::size_t& used) noexcept {
  used = 0;
  while (used < digits.size() && digitValue(digits[used]) < radix) ++used;
  if (radix == 10) return used == 0 ? 0 : decimalValue(digits.substr(0, used));
  // As V8 does it: parts that fit 32 bits are exact, the parts are joined in doubles. Up to 2^53 that is exact; beyond,
  // it rounds as V8 rounds for radices that are no power of two (for those that are, the last bit may differ).
  constexpr std::uint32_t kMaximumMultiplier = 0xffffffffU / 36;
  const auto unsignedRadix = static_cast<std::uint32_t>(radix);
  double value = 0;
  std::size_t pos = 0;
  while (pos < used) {
    std::uint32_t part = 0;
    std::uint32_t multiplier = 1;
    while (pos < used && multiplier * unsignedRadix <= kMaximumMultiplier) {
      part = part * unsignedRadix + static_cast<std::uint32_t>(digitValue(digits[pos]));
      multiplier *= unsignedRadix;
      ++pos;
    }
    value = value * multiplier + part;
  }
  return value;
}

// Order of the printable ASCII characters under `localeCompare` (root collation), computed by Node 22 with
// `chars.sort((a, b) => a.localeCompare(b))`; upper-case letters share the place of their lower-case forms and
// follow them when everything else is equal. The test checks this table against values from Node.
constexpr std::string_view kCollationOrder = "_-,;:!?.'\"()[]{}@*/\\&#%`^+<=>|~$0123456789abcdefghijklmnopqrstuvwxyz";

struct CollationKey {
  int primary;
  int tertiary;
};

CollationKey collationKey(char c) noexcept {
  const bool upper = c >= 'A' && c <= 'Z';
  const char folded = upper ? static_cast<char>(c - 'A' + 'a') : c;
  if (folded == ' ') return {0, 0};
  const std::size_t at = kCollationOrder.find(folded);
  if (at == std::string_view::npos) return {1000 + static_cast<unsigned char>(c), 0};
  return {static_cast<int>(at) + 1, upper ? 1 : 0};
}

}  // namespace

// ---- numbers to text and back ------------------------------------------------------------------------------------

std::string detail::joined(std::initializer_list<std::string_view> texts) {
  std::size_t length = 0;
  for (const std::string_view text : texts) length += text.size();
  std::string out;
  out.reserve(length);
  for (const std::string_view text : texts) out += text;
  return out;
}

std::string str(double x) {
  if (x != x) return "NaN";
  if (x == 0) return "0";
  if (!std::isfinite(x)) return x > 0 ? "Infinity" : "-Infinity";

  // Shortest digits that read back as x, in the form d.ddde+XX.
  std::array<char, 40> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), std::fabs(x), std::chars_format::scientific);
  const std::string_view text(buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data()));
  const std::size_t e = text.find('e');
  std::string digits;
  for (const char c : text.substr(0, e)) {
    if (c != '.') digits += c;
  }
  int exponent = 0;
  const std::string_view exponentText = text.substr(e + 1);
  std::from_chars(exponentText.data() + (exponentText[0] == '+' ? 1 : 0), exponentText.data() + exponentText.size(), exponent);

  const int k = static_cast<int>(digits.size());
  const int n = exponent + 1;
  std::string out = x < 0 ? "-" : "";
  if (k <= n && n <= 21) {
    out += digits;
    out.append(static_cast<std::size_t>(n - k), '0');
  } else if (0 < n && n <= 21) {
    out += digits.substr(0, static_cast<std::size_t>(n));
    out += '.';
    out += digits.substr(static_cast<std::size_t>(n));
  } else if (-6 < n && n <= 0) {
    out += "0.";
    out.append(static_cast<std::size_t>(-n), '0');
    out += digits;
  } else {
    out += digits[0];
    if (k > 1) {
      out += '.';
      out += digits.substr(1);
    }
    out += 'e';
    out += n - 1 < 0 ? '-' : '+';
    out += std::to_string(n - 1 < 0 ? 1 - n : n - 1);
  }
  return out;
}

std::string toString(double x, double radix) {
  if (radix == 10) return str(x);
  if (!isInteger(radix) || radix < 2 || radix > 36) fail("toString: radix must be a whole number from 2 to 36");
  if (!isInteger(x)) fail("toString with a radix is supported for whole numbers only");
  constexpr std::string_view kDigits = "0123456789abcdefghijklmnopqrstuvwxyz";
  double rest = std::fabs(x);
  std::string out;
  do {
    out += kDigits[static_cast<std::size_t>(std::fmod(rest, radix))];
    rest = std::floor(rest / radix);
  } while (rest > 0);
  if (x < 0) out += '-';
  std::reverse(out.begin(), out.end());
  return out;
}

std::string toFixed(double x, double digits) {
  if (!isInteger(digits) || digits < 0 || digits > 100) fail("toFixed: digits must be a whole number from 0 to 100");
  if (x != x) return "NaN";
  if (std::fabs(x) >= 1e21) return str(x);
  const auto places = static_cast<std::size_t>(digits);

  // The exact decimal expansion of |x| (a double has at most 1074 fractional digits), rounded by hand: halves go
  // away from zero on the exact value.
  constexpr int kExact = 1074;
  std::array<char, 1200> buffer{};
  const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), std::fabs(x), std::chars_format::fixed, kExact);
  std::string text(buffer.data(), static_cast<std::size_t>(result.ptr - buffer.data()));
  const std::size_t point = text.find('.');
  std::string whole = text.substr(0, point);
  std::string fraction = text.substr(point + 1);
  const bool up = fraction[places] >= '5';
  fraction.resize(places);
  if (up) {
    std::string all = whole + fraction;
    std::size_t i = all.size();
    while (i > 0) {
      --i;
      if (all[i] == '9') {
        all[i] = '0';
        if (i == 0) all.insert(all.begin(), '1');
      } else {
        ++all[i];
        break;
      }
    }
    whole = all.substr(0, all.size() - places);
    fraction = all.substr(all.size() - places);
  }
  std::string out = x < 0 ? "-" : "";
  out += whole;
  if (places > 0) {
    out += '.';
    out += fraction;
  }
  return out;
}

double toNumber(std::string_view text) {
  const std::string trimmed = trim(text);
  std::string_view s = trimmed;
  if (s.empty()) return 0;
  if (s.size() > 2 && s[0] == '0') {
    const char kind = s[1];
    const int radix = (kind == 'x' || kind == 'X') ? 16 : (kind == 'o' || kind == 'O') ? 8 : (kind == 'b' || kind == 'B') ? 2 : 0;
    if (radix != 0) {
      std::size_t used = 0;
      const double value = radixValue(s.substr(2), radix, used);
      return used == s.size() - 2 ? value : NaN;
    }
  }
  if (s == "Infinity" || s == "+Infinity") return Infinity;
  if (s == "-Infinity") return -Infinity;
  if (decimalPrefix(s) != s.size()) return NaN;
  return decimalValue(s);
}

double parseFloat(std::string_view text) {
  std::string_view s = text.substr(leadingSpace(text));
  for (const std::string_view word : {std::string_view("Infinity"), std::string_view("+Infinity")}) {
    if (s.substr(0, word.size()) == word) return Infinity;
  }
  if (s.substr(0, 9) == "-Infinity") return -Infinity;
  const std::size_t used = decimalPrefix(s);
  if (used == 0) return NaN;
  return decimalValue(s.substr(0, used));
}

double parseInt(std::string_view text, double radixArg) {
  std::string_view s = text.substr(leadingSpace(text));
  bool negative = false;
  if (!s.empty() && (s[0] == '+' || s[0] == '-')) {
    negative = s[0] == '-';
    s.remove_prefix(1);
  }
  int radix = toInt32(radixArg);
  const bool hexPrefix = s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
  if (radix == 0) radix = hexPrefix ? 16 : 10;
  if (radix < 2 || radix > 36) return NaN;
  if (radix == 16 && hexPrefix) s.remove_prefix(2);
  std::size_t used = 0;
  const double value = radixValue(s, radix, used);
  if (used == 0) return NaN;
  return negative ? -value : value;
}

// ---- comparison --------------------------------------------------------------------------------------------------

double compare(std::string_view a, std::string_view b) noexcept {
  const std::size_t shared = std::min(a.size(), b.size());
  std::size_t i = 0;
  while (i < shared && a[i] == b[i]) ++i;
  if (i == shared) return a.size() == b.size() ? 0 : a.size() < b.size() ? -1 : 1;
  const auto byteA = static_cast<unsigned char>(a[i]);
  const auto byteB = static_cast<unsigned char>(b[i]);
  if (byteA < 0x80 || byteB < 0x80) return byteA < byteB ? -1 : 1;
  // Both differ inside a multi-byte character: go back to its start and compare what UTF-16 would compare. A code
  // point beyond the basic plane starts with a surrogate (0xD800..0xDBFF), which sorts below U+E000..U+FFFF.
  while (i > 0 && (static_cast<unsigned char>(a[i]) & 0xC0) == 0x80) --i;
  std::size_t posA = i;
  std::size_t posB = i;
  const char32_t cpA = decodeAt(a, posA);
  const char32_t cpB = decodeAt(b, posB);
  const char32_t unitA = cpA >= 0x10000 ? 0xD800 + ((cpA - 0x10000) >> 10U) : cpA;
  const char32_t unitB = cpB >= 0x10000 ? 0xD800 + ((cpB - 0x10000) >> 10U) : cpB;
  if (unitA != unitB) return unitA < unitB ? -1 : 1;
  return cpA < cpB ? -1 : 1;
}

double localeCompare(std::string_view a, std::string_view b) noexcept {
  if (!isAscii(a) || !isAscii(b)) return compare(a, b);
  const std::size_t shared = std::min(a.size(), b.size());
  for (std::size_t i = 0; i < shared; ++i) {
    const int keyA = collationKey(a[i]).primary;
    const int keyB = collationKey(b[i]).primary;
    if (keyA != keyB) return keyA < keyB ? -1 : 1;
  }
  if (a.size() != b.size()) return a.size() < b.size() ? -1 : 1;
  for (std::size_t i = 0; i < shared; ++i) {
    const int keyA = collationKey(a[i]).tertiary;
    const int keyB = collationKey(b[i]).tertiary;
    if (keyA != keyB) return keyA < keyB ? -1 : 1;
  }
  return 0;
}

// ---- the methods of String ---------------------------------------------------------------------------------------

double length(std::string_view s) noexcept {
  return static_cast<double>(unitCount(s));
}

double charCodeAt(std::string_view s, double index) noexcept {
  const double whole = index != index ? 0 : trunc(index);
  if (isAscii(s)) {
    if (whole < 0 || whole >= static_cast<double>(s.size())) return NaN;
    return static_cast<unsigned char>(s[static_cast<std::size_t>(whole)]);
  }
  const std::u16string wide = toUtf16(s);
  if (whole < 0 || whole >= static_cast<double>(wide.size())) return NaN;
  return wide[static_cast<std::size_t>(whole)];
}

std::string charAt(std::string_view s, double index) {
  const double whole = index != index ? 0 : trunc(index);
  if (whole < 0 || whole >= length(s)) return {};
  const auto at = static_cast<std::size_t>(whole);
  return units(s, at, at + 1);
}

std::string fromCharCode(double code) {
  const auto unit = static_cast<char16_t>(toUint32(code) & 0xFFFFU);
  return fromUtf16(std::u16string_view(&unit, 1));
}

std::string slice(std::string_view s, double start, double end) {
  const std::size_t count = unitCount(s);
  return units(s, relativePosition(start, count), relativePosition(end, count));
}

std::string substring(std::string_view s, double start, double end) {
  const std::size_t count = unitCount(s);
  const std::size_t a = clampedPosition(start, count);
  const std::size_t b = clampedPosition(end, count);
  return units(s, std::min(a, b), std::max(a, b));
}

double indexOf(std::string_view s, std::string_view needle, double from) noexcept {
  if (isAscii(s)) {
    const std::size_t at = s.find(needle, clampedPosition(from, s.size()));
    return at == std::string_view::npos ? -1 : static_cast<double>(at);
  }
  const std::u16string wide = toUtf16(s);
  const std::size_t at = wide.find(toUtf16(needle), clampedPosition(from, wide.size()));
  return at == std::u16string::npos ? -1 : static_cast<double>(at);
}

double lastIndexOf(std::string_view s, std::string_view needle) noexcept {
  if (isAscii(s)) {
    const std::size_t at = s.rfind(needle);
    return at == std::string_view::npos ? -1 : static_cast<double>(at);
  }
  const std::u16string wide = toUtf16(s);
  const std::size_t at = wide.rfind(toUtf16(needle));
  return at == std::u16string::npos ? -1 : static_cast<double>(at);
}

bool includes(std::string_view s, std::string_view needle) noexcept {
  return s.find(needle) != std::string_view::npos;
}
bool startsWith(std::string_view s, std::string_view prefix) noexcept {
  return s.starts_with(prefix);
}
bool endsWith(std::string_view s, std::string_view suffix) noexcept {
  return s.ends_with(suffix);
}

namespace {
/** The filler of padStart and padEnd: `fill` repeated and cut to `count` code units. */
std::string padding(std::string_view fill, std::size_t count) {
  std::string out;
  const std::size_t fillUnits = unitCount(fill);
  for (std::size_t done = 0; done < count; done += fillUnits) {
    out += done + fillUnits <= count ? std::string(fill) : units(fill, 0, count - done);
  }
  return out;
}
}  // namespace

std::string padStart(std::string_view s, double length, std::string_view fill) {
  const std::size_t have = unitCount(s);
  if (!(length > static_cast<double>(have)) || fill.empty()) return std::string(s);
  return padding(fill, static_cast<std::size_t>(trunc(length)) - have) + std::string(s);
}

std::string padEnd(std::string_view s, double length, std::string_view fill) {
  const std::size_t have = unitCount(s);
  if (!(length > static_cast<double>(have)) || fill.empty()) return std::string(s);
  return std::string(s) + padding(fill, static_cast<std::size_t>(trunc(length)) - have);
}

std::string repeat(std::string_view s, double count) {
  if (!(count >= 0) || !std::isfinite(count)) fail("repeat: count must be a finite number that is not negative");
  std::string out;
  const auto times = static_cast<std::size_t>(trunc(count));
  out.reserve(s.size() * times);
  for (std::size_t i = 0; i < times; ++i) out += s;
  return out;
}

std::string trim(std::string_view s) {
  s.remove_prefix(leadingSpace(s));
  // From the end: step back over whole characters while they are white space.
  std::size_t end = s.size();
  while (end > 0) {
    std::size_t start = end - 1;
    while (start > 0 && (static_cast<unsigned char>(s[start]) & 0xC0) == 0x80) --start;
    std::size_t pos = start;
    if (!isSpace(decodeAt(s, pos)) || pos != end) break;
    end = start;
  }
  return std::string(s.substr(0, end));
}

std::string toLowerCase(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return out;
}

std::string toUpperCase(std::string_view s) {
  std::string out(s);
  for (char& c : out) {
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
  }
  return out;
}

std::string replace(std::string_view s, std::string_view from, std::string_view to) {
  const std::size_t at = s.find(from);
  if (at == std::string_view::npos) return std::string(s);
  std::string out(s.substr(0, at));
  out += to;
  out += s.substr(at + from.size());
  return out;
}

std::string replaceAll(std::string_view s, std::string_view from, std::string_view to) {
  if (from.empty()) fail("replaceAll: an empty pattern is not supported");
  std::string out;
  std::size_t pos = 0;
  while (true) {
    const std::size_t at = s.find(from, pos);
    if (at == std::string_view::npos) break;
    out += s.substr(pos, at - pos);
    out += to;
    pos = at + from.size();
  }
  out += s.substr(pos);
  return out;
}

// ---- UTF-16 ------------------------------------------------------------------------------------------------------

std::u16string toUtf16(std::string_view s) {
  std::u16string out;
  out.reserve(s.size());
  std::size_t pos = 0;
  while (pos < s.size()) {
    const char32_t cp = decodeAt(s, pos);
    if (cp >= 0x10000) {
      out += static_cast<char16_t>(0xD800 + ((cp - 0x10000) >> 10U));
      out += static_cast<char16_t>(0xDC00 + ((cp - 0x10000) & 0x3FFU));
    } else {
      out += static_cast<char16_t>(cp);
    }
  }
  return out;
}

std::string fromUtf16(std::u16string_view s) {
  std::string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size(); ++i) {
    char32_t cp = s[i];
    const bool pair = cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF;
    if (pair) {
      cp = 0x10000 + ((cp - 0xD800) << 10U) + (s[i + 1] - 0xDC00);
      ++i;
    }
    appendUtf8(out, cp);
  }
  return out;
}

std::string toExponential(double x, double digits) {
  if (x != x) return "NaN";
  if (x == HUGE_VAL) return "Infinity";
  if (x == -HUGE_VAL) return "-Infinity";
  char buffer[64];
  std::snprintf(buffer, sizeof buffer, "%.*e", static_cast<int>(digits), x);
  // C writes the exponent with at least two digits (`e+05`), JavaScript with as many as it has (`e+5`).
  std::string text = buffer;
  const std::size_t e = text.find('e');
  std::string exponent = text.substr(e + 2);
  while (exponent.size() > 1 && exponent[0] == '0') exponent.erase(0, 1);
  return text.substr(0, e + 2) + exponent;
}

}  // namespace cl::base
