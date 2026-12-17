#include "json.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
#include <stdexcept>

#include "hash.h"

namespace cl::oracle {

Value Value::boolean(bool b) {
  Value v;
  v.type_ = Type::Bool;
  v.bool_ = b;
  return v;
}

Value Value::number(double n) {
  Value v;
  v.type_ = Type::Number;
  v.number_ = n;
  return v;
}

Value Value::string(std::string s) {
  Value v;
  v.type_ = Type::String;
  v.string_ = std::move(s);
  return v;
}

Value Value::array(std::vector<Value> items) {
  Value v;
  v.type_ = Type::Array;
  v.items_ = std::move(items);
  return v;
}

Value Value::object(std::vector<std::pair<std::string, Value>> members) {
  Value v;
  v.type_ = Type::Object;
  v.members_ = std::move(members);
  return v;
}

const Value* Value::find(std::string_view key) const {
  if (type_ != Type::Object) return nullptr;
  // The last member of a name wins, as in JavaScript.
  for (auto it = members_.rbegin(); it != members_.rend(); ++it) {
    if (it->first == key) return &it->second;
  }
  return nullptr;
}

double Value::numberAt(std::string_view key, double fallback) const {
  const Value* v = find(key);
  return v != nullptr && v->type() == Type::Number ? v->asNumber() : fallback;
}

std::string Value::stringAt(std::string_view key, const std::string& fallback) const {
  const Value* v = find(key);
  return v != nullptr && v->type() == Type::String ? v->asString() : fallback;
}

// ---- UTF-8 and UTF-16 ------------------------------------------------------------------------------------------

static void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out.push_back(static_cast<char>(cp));
  } else if (cp < 0x800) {
    out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else if (cp < 0x10000) {
    out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  } else {
    out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
    out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
  }
}

std::u16string utf16(std::string_view s) {
  std::u16string out;
  out.reserve(s.size());
  size_t i = 0;
  while (i < s.size()) {
    const auto b0 = static_cast<unsigned char>(s[i]);
    uint32_t cp = 0xFFFD;
    size_t len = 1;
    if (b0 < 0x80) {
      cp = b0;
    } else if ((b0 & 0xE0) == 0xC0 && i + 1 < s.size()) {
      cp = (static_cast<uint32_t>(b0 & 0x1F) << 6) | (static_cast<unsigned char>(s[i + 1]) & 0x3F);
      len = 2;
    } else if ((b0 & 0xF0) == 0xE0 && i + 2 < s.size()) {
      cp = (static_cast<uint32_t>(b0 & 0x0F) << 12) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 6) |
           (static_cast<unsigned char>(s[i + 2]) & 0x3Fu);
      len = 3;
    } else if ((b0 & 0xF8) == 0xF0 && i + 3 < s.size()) {
      cp = (static_cast<uint32_t>(b0 & 0x07) << 18) | ((static_cast<unsigned char>(s[i + 1]) & 0x3Fu) << 12) |
           ((static_cast<unsigned char>(s[i + 2]) & 0x3Fu) << 6) | (static_cast<unsigned char>(s[i + 3]) & 0x3Fu);
      len = 4;
    }
    i += len;
    if (cp >= 0x10000) {
      cp -= 0x10000;
      out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
      out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
    } else {
      out.push_back(static_cast<char16_t>(cp));
    }
  }
  return out;
}

// ---- reading ---------------------------------------------------------------------------------------------------

namespace {

class Parser {
 public:
  explicit Parser(std::string_view text) : text_(text) {}

  Value document() {
    Value v = value(0);
    space();
    if (at_ != text_.size()) fail("text after the value");
    return v;
  }

 private:
  std::string_view text_;
  size_t at_ = 0;

  [[noreturn]] void fail(const char* what) const { throw std::runtime_error(std::string("JSON: ") + what + " at byte " + std::to_string(at_)); }

  void space() {
    while (at_ < text_.size() && (text_[at_] == ' ' || text_[at_] == '\n' || text_[at_] == '\t' || text_[at_] == '\r')) at_++;
  }

  bool take(std::string_view word) {
    if (text_.substr(at_, word.size()) != word) return false;
    at_ += word.size();
    return true;
  }

  uint32_t hex4() {
    if (at_ + 4 > text_.size()) fail("short \\u escape");
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
      const char c = text_[at_++];
      v <<= 4;
      if (c >= '0' && c <= '9')
        v |= static_cast<uint32_t>(c - '0');
      else if (c >= 'a' && c <= 'f')
        v |= static_cast<uint32_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F')
        v |= static_cast<uint32_t>(c - 'A' + 10);
      else
        fail("bad \\u escape");
    }
    return v;
  }

  std::string string() {
    at_++;  // the opening quote
    std::string out;
    for (;;) {
      if (at_ >= text_.size()) fail("string without an end");
      const char c = text_[at_++];
      if (c == '"') return out;
      if (c != '\\') {
        out.push_back(c);
        continue;
      }
      if (at_ >= text_.size()) fail("string without an end");
      const char e = text_[at_++];
      switch (e) {
        case '"':
          out.push_back('"');
          break;
        case '\\':
          out.push_back('\\');
          break;
        case '/':
          out.push_back('/');
          break;
        case 'b':
          out.push_back('\b');
          break;
        case 'f':
          out.push_back('\f');
          break;
        case 'n':
          out.push_back('\n');
          break;
        case 'r':
          out.push_back('\r');
          break;
        case 't':
          out.push_back('\t');
          break;
        case 'u': {
          uint32_t cp = hex4();
          if (cp >= 0xD800 && cp < 0xDC00 && text_.substr(at_, 2) == "\\u") {
            const size_t back = at_;
            at_ += 2;
            const uint32_t low = hex4();
            if (low >= 0xDC00 && low < 0xE000)
              cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
            else
              at_ = back;
          }
          appendUtf8(out, cp);
          break;
        }
        default:
          fail("unknown escape");
      }
    }
  }

  Value number() {
    const size_t start = at_;
    if (at_ < text_.size() && text_[at_] == '-') at_++;
    while (at_ < text_.size() && ((text_[at_] >= '0' && text_[at_] <= '9') || text_[at_] == '.' || text_[at_] == 'e' || text_[at_] == 'E' ||
                                  text_[at_] == '+' || text_[at_] == '-'))
      at_++;
    double v = 0;
    const auto r = std::from_chars(text_.data() + start, text_.data() + at_, v);
    if (r.ec != std::errc() || r.ptr != text_.data() + at_) {
      at_ = start;
      fail("bad number");
    }
    return Value::number(v);
  }

  Value value(int depth) {
    if (depth > 200) fail("nested too deep");
    space();
    if (at_ >= text_.size()) fail("no value");
    const char c = text_[at_];
    if (c == '{') {
      at_++;
      std::vector<std::pair<std::string, Value>> members;
      space();
      if (at_ < text_.size() && text_[at_] == '}') {
        at_++;
        return Value::object(std::move(members));
      }
      for (;;) {
        space();
        if (at_ >= text_.size() || text_[at_] != '"') fail("member name expected");
        std::string key = string();
        space();
        if (at_ >= text_.size() || text_[at_] != ':') fail("':' expected");
        at_++;
        members.emplace_back(std::move(key), value(depth + 1));
        space();
        if (at_ < text_.size() && text_[at_] == ',') {
          at_++;
          continue;
        }
        if (at_ < text_.size() && text_[at_] == '}') {
          at_++;
          return Value::object(std::move(members));
        }
        fail("',' or '}' expected");
      }
    }
    if (c == '[') {
      at_++;
      std::vector<Value> items;
      space();
      if (at_ < text_.size() && text_[at_] == ']') {
        at_++;
        return Value::array(std::move(items));
      }
      for (;;) {
        items.push_back(value(depth + 1));
        space();
        if (at_ < text_.size() && text_[at_] == ',') {
          at_++;
          continue;
        }
        if (at_ < text_.size() && text_[at_] == ']') {
          at_++;
          return Value::array(std::move(items));
        }
        fail("',' or ']' expected");
      }
    }
    if (c == '"') return Value::string(string());
    if (take("true")) return Value::boolean(true);
    if (take("false")) return Value::boolean(false);
    if (take("null")) return Value();
    if (c == '-' || (c >= '0' && c <= '9')) return number();
    fail("unexpected character");
  }
};

void writeString(std::string& out, const std::string& s) {
  out.push_back('"');
  for (const char ch : s) {
    const auto c = static_cast<unsigned char>(ch);
    if (ch == '"')
      out += "\\\"";
    else if (ch == '\\')
      out += "\\\\";
    else if (ch == '\n')
      out += "\\n";
    else if (ch == '\r')
      out += "\\r";
    else if (ch == '\t')
      out += "\\t";
    else if (c < 0x20) {
      static const char* digits = "0123456789abcdef";
      out += "\\u00";
      out.push_back(digits[c >> 4]);
      out.push_back(digits[c & 15]);
    } else {
      out.push_back(ch);
    }
  }
  out.push_back('"');
}

void write(std::string& out, const Value& v) {
  switch (v.type()) {
    case Value::Type::Null:
      out += "null";
      break;
    case Value::Type::Bool:
      out += v.asBool() ? "true" : "false";
      break;
    case Value::Type::Number: {
      if (!std::isfinite(v.asNumber())) {
        out += "null";
        break;
      }
      char buf[40];
      const auto r = std::to_chars(buf, buf + sizeof buf, v.asNumber());
      out.append(buf, r.ptr);
      break;
    }
    case Value::Type::String:
      writeString(out, v.asString());
      break;
    case Value::Type::Array: {
      out.push_back('[');
      bool first = true;
      for (const Value& item : v.items()) {
        if (!first) out.push_back(',');
        first = false;
        write(out, item);
      }
      out.push_back(']');
      break;
    }
    case Value::Type::Object: {
      out.push_back('{');
      bool first = true;
      for (const auto& m : v.members()) {
        if (!first) out.push_back(',');
        first = false;
        writeString(out, m.first);
        out.push_back(':');
        write(out, m.second);
      }
      out.push_back('}');
      break;
    }
  }
}

/** The members of an object by key in UTF-16 order, the last of a repeated name only. */
std::vector<std::pair<std::u16string, const std::pair<std::string, Value>*>> sortedMembers(const Value& v) {
  std::vector<std::pair<std::u16string, const std::pair<std::string, Value>*>> out;
  const auto& members = v.members();
  for (size_t i = 0; i < members.size(); i++) {
    bool repeated = false;
    for (size_t j = i + 1; j < members.size() && !repeated; j++) repeated = members[j].first == members[i].first;
    if (!repeated) out.emplace_back(utf16(members[i].first), &members[i]);
  }
  std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
  return out;
}

void feed(WordHasher& h, const Value& v) {
  switch (v.type()) {
    case Value::Type::Null:
      h.word(0);
      break;
    case Value::Type::Bool:
      h.word(v.asBool() ? 2 : 1);
      break;
    case Value::Type::Number:
      if (!std::isfinite(v.asNumber())) {
        h.word(0);
      } else {
        h.word(3);
        h.num(v.asNumber());
      }
      break;
    case Value::Type::String:
      h.word(4);
      h.str(utf16(v.asString()));
      break;
    case Value::Type::Array:
      h.word(5);
      h.word(static_cast<uint32_t>(v.items().size()));
      for (const Value& item : v.items()) feed(h, item);
      break;
    case Value::Type::Object: {
      const auto members = sortedMembers(v);
      h.word(6);
      h.word(static_cast<uint32_t>(members.size()));
      for (const auto& m : members) {
        h.str(m.first);
        feed(h, m.second->second);
      }
      break;
    }
  }
}

bool isNullLike(const Value& v) {
  return v.isNull() || (v.type() == Value::Type::Number && !std::isfinite(v.asNumber()));
}

Difference differ(const std::string& path, const Value& e, const Value& a) {
  Difference d;
  d.differs = true;
  d.path = path.empty() ? "(the value itself)" : path;
  d.expected = writeJson(e);
  d.actual = writeJson(a);
  if (d.expected.size() > 200) d.expected = d.expected.substr(0, 200) + "...";
  if (d.actual.size() > 200) d.actual = d.actual.substr(0, 200) + "...";
  return d;
}

Difference compare(const std::string& path, const Value& e, const Value& a) {
  if (isNullLike(e) && isNullLike(a)) return {};
  if (e.type() != a.type() || isNullLike(e) || isNullLike(a)) return differ(path, e, a);
  switch (e.type()) {
    case Value::Type::Null:
      return {};
    case Value::Type::Bool:
      return e.asBool() == a.asBool() ? Difference{} : differ(path, e, a);
    case Value::Type::Number: {
      // Bits, with -0 equal to 0: what the hash compares.
      const double x = e.asNumber() == 0 ? 0 : e.asNumber();
      const double y = a.asNumber() == 0 ? 0 : a.asNumber();
      return std::memcmp(&x, &y, sizeof x) == 0 ? Difference{} : differ(path, e, a);
    }
    case Value::Type::String:
      return e.asString() == a.asString() ? Difference{} : differ(path, e, a);
    case Value::Type::Array: {
      const size_t n = std::min(e.items().size(), a.items().size());
      for (size_t i = 0; i < n; i++) {
        Difference d = compare(path + "[" + std::to_string(i) + "]", e.items()[i], a.items()[i]);
        if (d.differs) return d;
      }
      if (e.items().size() == a.items().size()) return {};
      Difference d;
      d.differs = true;
      d.path = path + ".length";
      d.expected = std::to_string(e.items().size());
      d.actual = std::to_string(a.items().size());
      return d;
    }
    case Value::Type::Object: {
      const auto em = sortedMembers(e);
      const auto am = sortedMembers(a);
      size_t i = 0;
      size_t j = 0;
      const Value none;
      while (i < em.size() || j < am.size()) {
        const bool onlyE = j >= am.size() || (i < em.size() && em[i].first < am[j].first);
        const bool onlyA = i >= em.size() || (j < am.size() && am[j].first < em[i].first);
        const std::string& key = onlyA ? am[j].second->first : em[i].second->first;
        const std::string sub = path.empty() ? key : path + "." + key;
        if (onlyE || onlyA) {
          // A member that only one side has is a difference even if its value is null: the hash counts members.
          Difference d = differ(sub, onlyA ? none : em[i].second->second, onlyE ? none : am[j].second->second);
          (onlyA ? d.expected : d.actual) = "(no such member)";
          return d;
        }
        Difference d = compare(sub, em[i].second->second, am[j].second->second);
        if (d.differs) return d;
        if (!onlyA) i++;
        if (!onlyE) j++;
      }
      return {};
    }
  }
  return {};
}

}  // namespace

Value parseJson(std::string_view text) {
  return Parser(text).document();
}

std::string writeJson(const Value& value) {
  std::string out;
  write(out, value);
  return out;
}

std::string valueHash(const Value& value) {
  WordHasher h;
  feed(h, value);
  return h.digest();
}

Difference firstDifference(const Value& expected, const Value& actual) {
  return compare("", expected, actual);
}

}  // namespace cl::oracle
