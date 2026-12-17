// JSON as the oracle needs it: read a text into a value, write a value back, hash it, find the first difference.
//
// The oracle has its own reader on purpose. It compares what the core under test hands out with what the TypeScript
// game recorded, so it must not share the JSON code of native/base with the core: an error there would be on both
// sides of the comparison and cancel out.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace cl::oracle {

class Value {
 public:
  enum class Type { Null, Bool, Number, String, Array, Object };

  Value() = default;
  static Value boolean(bool b);
  static Value number(double n);
  static Value string(std::string s);
  static Value array(std::vector<Value> items);
  static Value object(std::vector<std::pair<std::string, Value>> members);

  Type type() const { return type_; }
  bool isNull() const { return type_ == Type::Null; }
  bool asBool() const { return bool_; }
  double asNumber() const { return number_; }
  const std::string& asString() const { return string_; }
  const std::vector<Value>& items() const { return items_; }
  /** Members in the order of the text. */
  const std::vector<std::pair<std::string, Value>>& members() const { return members_; }
  /** The member called `key`, or null if the value is not an object or has none. */
  const Value* find(std::string_view key) const;
  /** Shorthands for headers: the member as a number or a string, or the fallback. */
  double numberAt(std::string_view key, double fallback) const;
  std::string stringAt(std::string_view key, const std::string& fallback) const;

 private:
  Type type_ = Type::Null;
  bool bool_ = false;
  double number_ = 0;
  std::string string_;
  std::vector<Value> items_;
  std::vector<std::pair<std::string, Value>> members_;
};

/** Parses one JSON text. Throws std::runtime_error with the byte offset when the text is not JSON. */
Value parseJson(std::string_view text);

/** Writes a value as JSON in one line. Numbers are written so that reading them gives the same double. */
std::string writeJson(const Value& value);

/**
 * 16 hex digits over a value; the same function as valueHash in port/oracle/lib/hash.ts. Numbers enter with their
 * bits (-0 as 0), strings as UTF-16 code units, object members in the order of their keys' UTF-16 code units; a
 * number that is not finite counts as null.
 */
std::string valueHash(const Value& value);

struct Difference {
  bool differs = false;
  /** A path like `self.build.programs[2].id`. */
  std::string path;
  std::string expected;
  std::string actual;
};

/** First place where two values differ, in the order of sorted keys. */
Difference firstDifference(const Value& expected, const Value& actual);

/** The UTF-16 code units of a UTF-8 text (what JavaScript's charCodeAt gives). Bytes that are not UTF-8 become U+FFFD. */
std::u16string utf16(std::string_view utf8);

}  // namespace cl::oracle
