#include "base/json.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "base/error.h"
#include "base/fspath.h"
#include "base/number.h"
#include "base/string.h"

namespace cl::base {

namespace {

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  Json parseDocument(int maxDepth) {
    skipSpace();
    Json value = parseValue(maxDepth);
    skipSpace();
    if (pos_ != text_.size()) error("unexpected text after the value");
    return value;
  }

 private:
  [[noreturn]] void error(const std::string& what) const { fail(cat("JSON: ", what, " at position ", static_cast<double>(pos_))); }

  void skipSpace() {
    while (pos_ < text_.size() && (text_[pos_] == ' ' || text_[pos_] == '\t' || text_[pos_] == '\n' || text_[pos_] == '\r')) ++pos_;
  }
  bool take(char c) {
    if (pos_ < text_.size() && text_[pos_] == c) {
      ++pos_;
      return true;
    }
    return false;
  }
  void expectWord(std::string_view word) {
    if (text_.substr(pos_, word.size()) != word) error("unexpected token");
    pos_ += word.size();
  }

  Json parseValue(int remaining) {
    if (pos_ >= text_.size()) error("unexpected end");
    switch (text_[pos_]) {
      case '{':
      case '[':
        if (remaining <= 0) throw JsonDepthError(cat("JSON: nested too deeply at position ", static_cast<double>(pos_)));
        return text_[pos_] == '{' ? parseObject(remaining - 1) : parseArray(remaining - 1);
      case '"':
        return Json(parseString());
      case 't':
        expectWord("true");
        return Json(true);
      case 'f':
        expectWord("false");
        return Json(false);
      case 'n':
        expectWord("null");
        return Json(nullptr);
      default:
        return Json(parseNumber());
    }
  }

  Json parseObject(int remaining) {
    ++pos_;
    const JsonObject object;
    skipSpace();
    if (!take('}')) {
      while (true) {
        skipSpace();
        if (pos_ >= text_.size() || text_[pos_] != '"') error("expected a property name");
        const std::string key = parseString();
        skipSpace();
        if (!take(':')) error("expected ':'");
        skipSpace();
        object.set(key, parseValue(remaining));
        skipSpace();
        if (take('}')) break;
        if (!take(',')) error("expected ',' or '}'");
      }
    }
    return Json(object);
  }

  Json parseArray(int remaining) {
    ++pos_;
    const JsonArray array;
    skipSpace();
    if (!take(']')) {
      while (true) {
        skipSpace();
        array.push(parseValue(remaining));
        skipSpace();
        if (take(']')) break;
        if (!take(',')) error("expected ',' or ']'");
      }
    }
    return Json(array);
  }

  std::uint32_t parseHex4() {
    if (pos_ + 4 > text_.size()) error("bad \\u escape");
    std::uint32_t unit = 0;
    const auto result = std::from_chars(text_.data() + pos_, text_.data() + pos_ + 4, unit, 16);
    if (result.ptr != text_.data() + pos_ + 4) error("bad \\u escape");
    pos_ += 4;
    return unit;
  }

  std::string parseString() {
    ++pos_;
    std::string out;
    std::u16string escaped;  // consecutive \u escapes, so that surrogate pairs join
    const auto flush = [&] {
      if (!escaped.empty()) out += fromUtf16(escaped);
      escaped.clear();
    };
    while (true) {
      if (pos_ >= text_.size()) error("unterminated string");
      const char c = text_[pos_++];
      if (c == '"') break;
      if (static_cast<unsigned char>(c) < 0x20) error("control character in a string");
      if (c != '\\') {
        flush();
        out += c;
        continue;
      }
      if (pos_ >= text_.size()) error("unterminated string");
      const char e = text_[pos_++];
      if (e == 'u') {
        escaped += static_cast<char16_t>(parseHex4());
        continue;
      }
      flush();
      switch (e) {
        case '"':
        case '\\':
        case '/':
          out += e;
          break;
        case 'b':
          out += '\b';
          break;
        case 'f':
          out += '\f';
          break;
        case 'n':
          out += '\n';
          break;
        case 'r':
          out += '\r';
          break;
        case 't':
          out += '\t';
          break;
        default:
          error("bad escape");
      }
    }
    flush();
    return out;
  }

  double parseNumber() {
    const std::size_t start = pos_;
    const auto digits = [&] {
      const std::size_t before = pos_;
      while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
      return pos_ - before;
    };
    take('-');
    if (take('0')) {
      // A leading zero stands alone.
    } else if (digits() == 0) {
      error("unexpected token");
    }
    if (take('.') && digits() == 0) error("expected digits after '.'");
    if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
      ++pos_;
      if (!take('+')) take('-');
      if (digits() == 0) error("expected digits in the exponent");
    }
    return toNumber(text_.substr(start, pos_ - start));
  }

  std::string_view text_;
  std::size_t pos_ = 0;
};

/** As `str(x)`, or null for what JSON has no number for. Whole numbers need no search for the shortest digits. */
void writeNumber(std::string& out, double x) {
  if (!isFinite(x)) {
    out += "null";
    return;
  }
  if (x >= -999999999 && x <= 999999999) {
    const auto whole = static_cast<std::int64_t>(x);
    if (static_cast<double>(whole) == x) {
      std::array<char, 24> digits{};
      const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), whole);
      out.append(digits.data(), static_cast<std::size_t>(end.ptr - digits.data()));
      return;
    }
  }
  out += str(x);
}

void writeString(std::string& out, std::string_view text) {
  out += '"';
  // JSON.stringify escapes the quote, the backslash, control characters and lone surrogates; the rest stays.
  for (std::size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    const auto byte = static_cast<unsigned char>(c);
    switch (c) {
      case '"':
        out += "\\\"";
        continue;
      case '\\':
        out += "\\\\";
        continue;
      case '\b':
        out += "\\b";
        continue;
      case '\f':
        out += "\\f";
        continue;
      case '\n':
        out += "\\n";
        continue;
      case '\r':
        out += "\\r";
        continue;
      case '\t':
        out += "\\t";
        continue;
      default:
        break;
    }
    if (byte < 0x20) {
      std::array<char, 8> escape{};
      std::snprintf(escape.data(), escape.size(), "\\u%04x", static_cast<unsigned>(byte));
      out += escape.data();
    } else if (byte == 0xED && i + 2 < text.size() && static_cast<unsigned char>(text[i + 1]) >= 0xA0) {
      // A lone surrogate, kept in its three-byte form by fromUtf16.
      const unsigned unit =
          ((byte & 0x0FU) << 12U) | ((static_cast<unsigned char>(text[i + 1]) & 0x3FU) << 6U) | (static_cast<unsigned char>(text[i + 2]) & 0x3FU);
      std::array<char, 8> escape{};
      std::snprintf(escape.data(), escape.size(), "\\u%04x", unit);
      out += escape.data();
      i += 2;
    } else {
      out += c;
    }
  }
  out += '"';
}

void write(std::string& out, const Json& value, const std::string& indent, const std::string& current) {
  if (value.isNull() || value.isUndefined()) {
    out += "null";
  } else if (value.isBool()) {
    out += value.asBool() ? "true" : "false";
  } else if (const double* number = value.ifNumber()) {
    writeNumber(out, *number);
  } else if (const std::string* text = value.ifString()) {
    writeString(out, *text);
  } else if (const JsonArray* list = value.ifArray()) {
    const std::vector<Json>& elements = list->peek();
    if (elements.empty()) {
      out += "[]";
      return;
    }
    const std::string inner = indent.empty() ? std::string() : current + indent;
    out += '[';
    bool first = true;
    for (const Json& element : elements) {
      if (!first) out += ',';
      first = false;
      if (!indent.empty()) out += "\n" + inner;
      write(out, element, indent, inner);
    }
    if (!indent.empty()) out += "\n" + current;
    out += ']';
  } else {
    const std::string inner = indent.empty() ? std::string() : current + indent;
    out += '{';
    bool first = true;
    value.ifObject()->eachEntry([&](const std::string& key, const Json& member) {
      if (member.isUndefined()) return true;  // properties that are undefined are left out
      if (!first) out += ',';
      first = false;
      if (!indent.empty()) out += "\n" + inner;
      writeString(out, key);
      out += indent.empty() ? ":" : ": ";
      write(out, member, indent, inner);
      return true;
    });
    if (!first && !indent.empty()) out += "\n" + current;
    out += '}';
  }
}

[[noreturn]] void wrongType(const Json& value, std::string_view wanted) {
  fail(cat("expected ", wanted, ", got ", value.isNull() ? "null" : value.isArray() ? "a list" : value.typeOf()));
}

}  // namespace

std::string Json::typeOf() const {
  if (isUndefined()) return "undefined";
  if (isBool()) return "boolean";
  if (isNumber()) return "number";
  if (isString()) return "string";
  return "object";
}

bool Json::truthy() const {
  if (isNullish()) return false;
  if (isBool()) return std::get<bool>(value_);
  if (isNumber()) return base::truthy(std::get<double>(value_));
  if (isString()) return !std::get<std::string>(value_).empty();
  return true;
}

bool Json::asBool() const {
  if (!isBool()) wrongType(*this, "a boolean");
  return std::get<bool>(value_);
}
double Json::asNumber() const {
  if (!isNumber()) wrongType(*this, "a number");
  return std::get<double>(value_);
}
std::string Json::asString() const {
  if (!isString()) wrongType(*this, "a string");
  return std::get<std::string>(value_);
}
JsonArray Json::asArray() const {
  if (!isArray()) wrongType(*this, "a list");
  return std::get<JsonArray>(value_);
}
JsonObject Json::asObject() const {
  if (!isObject()) wrongType(*this, "an object");
  return std::get<JsonObject>(value_);
}

Json Json::operator[](const std::string& key) const {
  const Opt<Json> member = asObject().get(key);
  return member.has() ? *member : Json();
}
Json Json::operator[](double index) const {
  const Opt<Json> element = asArray().get(index);
  return element.has() ? *element : Json();
}

Json Json::parse(std::string_view text, int maxDepth) {
  return Parser(text).parseDocument(std::min(maxDepth, kMaxDepth));
}

void Json::appendTo(std::string& out) const {
  write(out, *this, "", "");
}

std::string Json::stringify(double indent) const {
  std::string out;
  // JSON.stringify(undefined) is undefined; as text that is the word, which no caller should meet.
  if (isUndefined()) return "undefined";
  write(out, *this, std::string(static_cast<std::size_t>(min(max(indent, 0), 10)), ' '), "");
  return out;
}

bool Json::deepEquals(const Json& other) const {
  if (value_.index() != other.value_.index()) return false;
  if (isNumber()) {
    const double a = asNumber();
    const double b = other.asNumber();
    // Object.is: NaN equals NaN and 0 differs from -0.
    return (a != a && b != b) || (a == b && std::signbit(a) == std::signbit(b));
  }
  if (isArray()) {
    const JsonArray a = asArray();
    const JsonArray b = other.asArray();
    if (a.length() != b.length()) return false;
    for (double i = 0; i < a.length(); ++i) {
      if (!a[i].deepEquals(b[i])) return false;
    }
    return true;
  }
  if (isObject()) {
    const JsonObject a = asObject();
    const JsonObject b = other.asObject();
    if (a.size() != b.size()) return false;
    for (const std::string& key : a.keys()) {
      if (!b.has(key) || !a[key].deepEquals(b[key])) return false;
    }
    return true;
  }
  return value_ == other.value_;
}

Json Json::deepClone() const {
  if (isArray()) {
    const JsonArray out;
    for (const Json& element : asArray()) out.push(element.deepClone());
    return Json(out);
  }
  if (isObject()) {
    const JsonObject source = asObject();
    const JsonObject out;
    for (const std::string& key : source.keys()) out.set(key, source[key].deepClone());
    return Json(out);
  }
  return *this;
}

std::string str(const Json& value) {
  if (value.isUndefined()) return "undefined";
  if (value.isNull()) return "null";
  if (value.isBool()) return str(value.asBool());
  if (value.isNumber()) return str(value.asNumber());
  if (value.isString()) return value.asString();
  if (value.isArray()) return value.asArray().join(",");
  return "[object Object]";
}

Json readJsonFile(const std::string& path) {
  std::ifstream file(fsPath(path), std::ios::binary);
  if (!file) fail(cat("cannot read ", path));
  std::ostringstream text;
  text << file.rdbuf();
  try {
    return Json::parse(text.str());
  } catch (const Error& error) {
    fail(cat(path, ": ", error.message()));
  }
}

}  // namespace cl::base
