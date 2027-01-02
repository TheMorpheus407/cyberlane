// Values whose shape is not known when the code is written: `unknown`, `any`, the result of `JSON.parse`, and the
// parameter bags of Programs. A `Json` is what a JavaScript variable is: a number, a string, a boolean, `null`,
// `undefined`, or a reference to a shared list or object. Lists are `Array<Json>` and objects `Record<Json>`, so
// dynamic data is walked with the same methods as typed data.
//
// Typed records are read from and written to JSON through base/reflect.h.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "base/array.h"
#include "base/error.h"
#include "base/map.h"
#include "base/optional.h"

namespace cl::base {

class JsonDepthError : public Error {
 public:
  using Error::Error;
};

class Json;
using JsonArray = Array<Json>;
using JsonObject = Record<Json>;

class Json {
 public:
  struct Undefined {
    friend bool operator==(Undefined /*a*/, Undefined /*b*/) noexcept { return true; }
  };

  /** `undefined`. */
  Json() noexcept = default;
  Json(None /*unused*/) noexcept {}                             // NOLINT(google-explicit-constructor)
  Json(std::nullptr_t value) : value_(value) {}                 // NOLINT(google-explicit-constructor): `null`
  Json(bool value) : value_(value) {}                           // NOLINT(google-explicit-constructor)
  Json(double value) : value_(value) {}                         // NOLINT(google-explicit-constructor)
  Json(int value) : value_(static_cast<double>(value)) {}       // NOLINT(google-explicit-constructor)
  Json(std::string value) : value_(std::move(value)) {}         // NOLINT(google-explicit-constructor)
  Json(const char* value) : value_(std::string(value)) {}       // NOLINT(google-explicit-constructor)
  Json(std::string_view value) : value_(std::string(value)) {}  // NOLINT(google-explicit-constructor)
  Json(JsonArray value) : value_(std::move(value)) {}           // NOLINT(google-explicit-constructor)
  Json(JsonObject value) : value_(std::move(value)) {}          // NOLINT(google-explicit-constructor)

  [[nodiscard]] bool isUndefined() const noexcept { return std::holds_alternative<Undefined>(value_); }
  [[nodiscard]] bool isNull() const noexcept { return std::holds_alternative<std::nullptr_t>(value_); }
  /** `x == null`: null or undefined. */
  [[nodiscard]] bool isNullish() const noexcept { return isUndefined() || isNull(); }
  [[nodiscard]] bool isBool() const noexcept { return std::holds_alternative<bool>(value_); }
  [[nodiscard]] bool isNumber() const noexcept { return std::holds_alternative<double>(value_); }
  [[nodiscard]] bool isString() const noexcept { return std::holds_alternative<std::string>(value_); }
  /** `Array.isArray(x)`. */
  [[nodiscard]] bool isArray() const noexcept { return std::holds_alternative<JsonArray>(value_); }
  /** A plain object: `typeof x === "object" && x !== null && !Array.isArray(x)`. */
  [[nodiscard]] bool isObject() const noexcept { return std::holds_alternative<JsonObject>(value_); }
  /** `typeof x`: "undefined", "object" (also for null and lists), "boolean", "number" or "string". */
  [[nodiscard]] std::string typeOf() const;
  /** What `if (x)` means. */
  [[nodiscard]] bool truthy() const;

  /** The value in place, or null if it is of another kind (nothing is copied). */
  [[nodiscard]] const double* ifNumber() const noexcept { return std::get_if<double>(&value_); }
  [[nodiscard]] const std::string* ifString() const noexcept { return std::get_if<std::string>(&value_); }
  [[nodiscard]] const JsonArray* ifArray() const noexcept { return std::get_if<JsonArray>(&value_); }
  [[nodiscard]] const JsonObject* ifObject() const noexcept { return std::get_if<JsonObject>(&value_); }

  /** The value as its type (`x as number`); fails if it is something else. */
  [[nodiscard]] bool asBool() const;
  [[nodiscard]] double asNumber() const;
  [[nodiscard]] std::string asString() const;
  [[nodiscard]] JsonArray asArray() const;
  [[nodiscard]] JsonObject asObject() const;

  /** `x[key]` on an object: the value, or undefined for an absent key. Fails if this is not an object. */
  Json operator[](const std::string& key) const;
  Json operator[](const char* key) const { return (*this)[std::string(key)]; }
  /** `x[i]` on a list: the value, or undefined outside the list. Fails if this is not a list. */
  Json operator[](double index) const;
  /** The same for a literal position (`x[0]` would otherwise also read as a null key). */
  Json operator[](int index) const { return (*this)[static_cast<double>(index)]; }

  /** `a === b`: numbers, strings and booleans by value, lists and objects by identity. */
  friend bool operator==(const Json& a, const Json& b) noexcept { return a.value_ == b.value_; }

  // Bound native recursion even for callers that request a larger limit.
  static constexpr int kMaxDepth = 128;
  /** Parse at most maxDepth nested arrays and objects. Scalars consume no depth. */
  static Json parse(std::string_view text, int maxDepth = kMaxDepth);
  /** `JSON.stringify(value)` and, with an indent, `JSON.stringify(value, null, indent)`. */
  [[nodiscard]] std::string stringify(double indent = 0) const;
  /** Appends `JSON.stringify(value)` to `out`. */
  void appendTo(std::string& out) const;
  /** Equal contents, as `assert.deepStrictEqual` sees it: lists and objects by what they contain, NaN equal to NaN. */
  [[nodiscard]] bool deepEquals(const Json& other) const;
  /** A copy that shares nothing with this value (`structuredClone`, `JSON.parse(JSON.stringify(x))`). */
  [[nodiscard]] Json deepClone() const;

 private:
  std::variant<Undefined, std::nullptr_t, bool, double, std::string, JsonArray, JsonObject> value_;
};

/** A `Json` inside a template literal and in `String(x)`. */
std::string str(const Json& value);

/** The text of a file as JSON; fails with the path if it cannot be read or parsed. */
Json readJsonFile(const std::string& path);

}  // namespace cl::base
