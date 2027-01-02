// The out-of-line parts of the header-only pieces of base: failure paths and the few functions with a body.
#include "base/base.h"

#include <algorithm>
#include <cmath>

namespace cl::base {

void fail(const std::string& message) {
  throw Error(message);
}

double round(double x) noexcept {
  // floor(x + 0.5) is wrong for 0.49999999999999994, whose sum rounds up to 1; compare the fraction instead.
  if (!std::isfinite(x)) return x;
  double whole = std::floor(x);
  if (x - whole >= 0.5) whole += 1;
  // -0.2 rounds to -0, as in JavaScript.
  return whole == 0 ? std::copysign(0.0, x) : whole;
}

std::int32_t toInt32Wrapped(double x) noexcept {
  if (!std::isfinite(x)) return 0;
  constexpr double kTwo32 = 4294967296.0;
  double wrapped = std::fmod(std::trunc(x), kTwo32);
  if (wrapped < 0) wrapped += kTwo32;
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(wrapped));
}

namespace detail {

void nullDereference() {
  fail("read through a null reference (`null` or `undefined` where an object was expected)");
}
void selfOutsideRef() {
  fail("base::self(this) on an object that base::create did not make, or inside its constructor");
}
void emptyOptional() {
  fail("read of an empty optional (`undefined` or `null` where a value was expected)");
}

void badIndex(double index, std::size_t length) {
  fail(cat("index ", index, " is outside a list of length ", static_cast<double>(length),
           "; where the TypeScript grows the list with a[i] = v use set(i, v), where it reads undefined use get(i)"));
}
void badLength(double length) {
  fail(cat("invalid length ", length));
}
void missingKey(const std::string& key) {
  fail(cat("no key \"", key, "\"; where the TypeScript reads undefined for an absent key use get(key)"));
}
void badEnumValue(std::size_t value, std::size_t count) {
  fail(cat("enum value ", static_cast<double>(value), " is outside its ", static_cast<double>(count), " literals"));
}
void wrongAlternative() {
  fail("as<T>() on a union that holds another alternative");
}
void noAlternative(const std::string& where, const Json& got) {
  fail(cat(where, ": no alternative of the union fits ", got.stringify()));
}

void jsonMismatch(const std::string& where, std::string_view wanted, const Json& got) {
  fail(cat(where, ": expected ", wanted, ", got ", got.stringify()));
}
void jsonMissing(const std::string& where) {
  fail(cat(where, ": missing"));
}
void noSuchField(std::string_view name) {
  fail(cat("the record has no field \"", name, "\" of the type asked for"));
}
void jsonUnknownKey(const std::string& where, const std::string& key) {
  fail(cat(where, ": key \"", key, "\" is not a field of the record (a field missing in the header?)"));
}

std::vector<std::size_t> writingPlaces(const std::vector<std::string_view>& declared, std::string_view order) {
  const std::size_t open = declared.size();
  std::vector<std::size_t> places(declared.size(), open);
  std::size_t next = 0;
  for (const std::string& part : split(std::string(order), ",")) {
    const std::string name(fieldName(trim(part)));
    const auto at = static_cast<std::size_t>(std::find(declared.begin(), declared.end(), name) - declared.begin());
    if (at < places.size() && places[at] == open) places[at] = next++;
  }
  for (std::size_t& place : places) {
    if (place == open) place = next++;
  }
  return places;
}

std::vector<std::string> enumNamesFromList(std::string_view list) {
  std::vector<std::string> names;
  std::size_t pos = 0;
  while (pos <= list.size()) {
    std::size_t comma = list.find(',', pos);
    if (comma == std::string_view::npos) comma = list.size();
    std::string name = trim(list.substr(pos, comma - pos));
    if (name.ends_with('_')) name.pop_back();
    if (!name.empty()) names.push_back(std::move(name));
    pos = comma + 1;
  }
  return names;
}

bool readIndexKey(std::string_view text, std::uint32_t& index) noexcept {
  if (text.empty() || text.size() > 10) return false;
  if (text.size() > 1 && text[0] == '0') return false;
  std::uint64_t value = 0;
  for (const char c : text) {
    if (c < '0' || c > '9') return false;
    value = value * 10 + static_cast<std::uint64_t>(c - '0');
  }
  if (value >= 4294967295ULL) return false;
  index = static_cast<std::uint32_t>(value);
  return true;
}

}  // namespace detail

}  // namespace cl::base
