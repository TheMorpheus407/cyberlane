// A record tells its fields once, right after its declaration:
//
//   struct Point {
//     double x;
//     double y;
//   };
//   CL_FIELDS(Point, x, y);
//
// From that list come reading from JSON (`base::fromJson<Point>(json)`), writing to JSON (`base::toJson(point)`),
// comparison by contents (`base::deepEqual`) and a deep copy (`base::deepClone`). The list is in declaration order
// and names every field; the name in JSON is the field's name, less one trailing underscore (which a field has
// when its TypeScript name is a C++ keyword).
//
// Reading is strict: a required field that is absent, a value of the wrong type and a key that the record does not
// declare are errors that name the place. A header that forgot a field of the TypeScript interface is found the
// first time a content file is read.
//
// A record with a base (`interface B extends A`) lists its own fields with CL_FIELDS_EXTENDS(B, A, ...).
// A discriminated union names its discriminant per alternative with CL_TAG (base/union.h).
#pragma once

#include <concepts>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "base/array.h"
#include "base/enum.h"
#include "base/error.h"
#include "base/json.h"
#include "base/macros.h"
#include "base/map.h"
#include "base/optional.h"
#include "base/ref.h"
#include "base/regex.h"
#include "base/string.h"
#include "base/typedArray.h"
#include "base/union.h"

namespace cl::base {

/** A struct that declared its fields with CL_FIELDS. */
template <class T>
concept Reflected = requires(T& object) { clEachField(object, [](std::string_view, auto&) {}); };

namespace detail {
/** The JSON name of a field: its C++ name without one trailing underscore. */
constexpr std::string_view fieldName(std::string_view name) noexcept {
  return name.ends_with('_') ? name.substr(0, name.size() - 1) : name;
}
[[noreturn]] void jsonMismatch(const std::string& where, std::string_view wanted, const Json& got);
[[noreturn]] void jsonMissing(const std::string& where);
[[noreturn]] void jsonUnknownKey(const std::string& where, const std::string& key);
/** For each declared field its place in the JSON: those `order` names (a list with commas) first, then the others. */
std::vector<std::size_t> writingPlaces(const std::vector<std::string_view>& declared, std::string_view order);

template <class T>
struct IsRef : std::false_type {};
template <class T>
struct IsRef<Ref<T>> : std::true_type {
  using Target = T;
};
template <class T>
struct IsArray : std::false_type {};
template <class T>
struct IsArray<Array<T>> : std::true_type {};
template <class T>
struct IsTypedArray : std::false_type {};
template <class E>
struct IsTypedArray<TypedArray<E>> : std::true_type {};
template <class T>
struct IsRecord : std::false_type {};
template <class V, class K>
struct IsRecord<Record<V, K>> : std::true_type {};
template <class T>
struct IsTuple : std::false_type {};
template <class... Ts>
struct IsTuple<std::tuple<Ts...>> : std::true_type {};
template <class A, class B>
struct IsTuple<std::pair<A, B>> : std::true_type {};
template <class T>
struct IsVariant : std::false_type {};
template <class... Ts>
struct IsVariant<std::variant<Ts...>> : std::true_type {};
template <class T>
struct IsFn : std::false_type {};
template <class Signature>
struct IsFn<std::function<Signature>> : std::true_type {};
}  // namespace detail

/** Whether a type can be written to and read from JSON. */
template <class T>
struct HasJsonForm : std::bool_constant<std::same_as<T, Json> || std::same_as<T, bool> || std::same_as<T, double> || std::same_as<T, std::string> ||
                                        NamedEnum<T> || Reflected<T>> {};
template <class T, bool kWritesNull>
struct HasJsonForm<Maybe<T, kWritesNull>> : HasJsonForm<T> {};
template <class T>
struct HasJsonForm<Ref<T>> : std::bool_constant<Reflected<T>> {};
template <class T>
struct HasJsonForm<Array<T>> : HasJsonForm<T> {};
template <class E>
struct HasJsonForm<TypedArray<E>> : std::true_type {};
template <class V, class K>
struct HasJsonForm<Record<V, K>> : HasJsonForm<V> {};
template <class... Ts>
struct HasJsonForm<Union<Ts...>> : std::bool_constant<(Reflected<Ts> && ...)> {};
// `string | number` and the like: written as the alternative it holds, read by the kind of the JSON value.
template <class... Ts>
struct HasJsonForm<std::variant<Ts...>> : std::bool_constant<(HasJsonForm<Ts>::value && ...)> {};
// A function in a record: JSON.stringify leaves it out, JSON.parse never gives one.
template <class Signature>
struct HasJsonForm<std::function<Signature>> : std::true_type {};
template <class... Ts>
struct HasJsonForm<std::tuple<Ts...>> : std::bool_constant<(HasJsonForm<Ts>::value && ...)> {};
template <class A, class B>
struct HasJsonForm<std::pair<A, B>> : std::bool_constant<HasJsonForm<A>::value && HasJsonForm<B>::value> {};

// ---- writing -----------------------------------------------------------------------------------------------------

template <class T>
Json toJson(const T& value);

namespace detail {
// A record with an index signature (`interface PlainNode { block: string; [key: string]: unknown }`) is a struct
// that extends `base::Record<base::Json>`: the keys it does not declare live in the record, in their order.
template <class T>
concept OpenRecord = std::derived_from<T, Record<Json>>;

/** Writes the fields of a record into `out`, a new object. */
template <class T>
void writeFields(const JsonObject& out, const T& object) {
  if constexpr (OpenRecord<T>) {
    // A declared field the record part does not hold comes first, as an object literal names it first
    // (`{ block: "cnd.hp", who, below: 0.5 }`); then the keys in the order the object got them, a declared one with
    // the value its field has now.
    const Record<Json>& open = object;
    clEachField(object, [&](std::string_view name, const auto& field) {
      const Json member = toJson(field);
      if (!member.isUndefined() && !open.has(std::string(fieldName(name)))) out.set(std::string(fieldName(name)), member);
    });
    for (const std::string& key : open.keys()) out.set(key, open[key]);
    clEachField(object, [&](std::string_view name, const auto& field) {
      const Json member = toJson(field);
      if (!member.isUndefined()) {
        out.set(std::string(fieldName(name)), member);
      } else {
        out.del(std::string(fieldName(name)));
      }
    });
    return;
  }
  if constexpr (requires { clJsonOrder(static_cast<const T*>(nullptr)); }) {
    // First the keys CL_JSON_ORDER names, then the other fields in declaration order; those without a value are left out.
    static const std::vector<std::size_t> places = [&] {
      std::vector<std::string_view> declared;
      clEachField(object, [&](std::string_view name, const auto&) { declared.push_back(fieldName(name)); });
      return writingPlaces(declared, clJsonOrder(static_cast<const T*>(nullptr)));
    }();
    std::vector<std::pair<std::string_view, Json>> fields(places.size());
    std::size_t field = 0;
    clEachField(object, [&](std::string_view name, const auto& value) { fields[places[field++]] = {fieldName(name), toJson(value)}; });
    for (auto& [name, member] : fields)
      if (!member.isUndefined()) out.addField(name, std::move(member));
    return;
  }
  clEachField(object, [&](std::string_view name, const auto& field) {
    Json member = toJson(field);
    // An empty optional field is left out, as a property that is undefined.
    if (!member.isUndefined()) out.addField(fieldName(name), std::move(member));
  });
}
}  // namespace detail

/** The value as dynamic data, shaped as `JSON.stringify` would write the TypeScript value. */
template <class T>
Json toJson(const T& value) {
  if constexpr (std::same_as<T, Json>) {
    return value;
  } else if constexpr (std::same_as<T, bool> || std::same_as<T, double> || std::same_as<T, std::string>) {
    return Json(value);
  } else if constexpr (NamedEnum<T>) {
    return Json(str(value));
  } else if constexpr (IsMaybe<T>::value) {
    if (value.has()) return toJson(*value);
    return std::same_as<T, Null<typename T::Value>> ? Json(nullptr) : Json();
  } else if constexpr (detail::IsRef<T>::value) {
    const JsonObject out;
    detail::writeFields(out, *value);
    return Json(out);
  } else if constexpr (detail::IsUnion<T>::value) {
    return value.visit([](const auto& alternative) { return toJson(alternative); });
  } else if constexpr (detail::IsArray<T>::value || detail::IsTypedArray<T>::value) {
    const JsonArray out;
    for (const auto& element : value) {
      const Json member = toJson(element);
      out.push(member.isUndefined() ? Json(nullptr) : member);
    }
    return Json(out);
  } else if constexpr (detail::IsRecord<T>::value) {
    const JsonObject out;
    for (const auto& key : value.keys()) {
      const Json member = toJson(value[key]);
      if (!member.isUndefined()) out.set(detail::keyText(key), member);
    }
    return Json(out);
  } else if constexpr (detail::IsVariant<T>::value) {
    return std::visit([](const auto& alternative) { return toJson(alternative); }, value);
  } else if constexpr (detail::IsFn<T>::value) {
    return Json();  // a function is left out, as JSON.stringify leaves it out
  } else if constexpr (detail::IsTuple<T>::value) {
    const JsonArray out;
    std::apply([&](const auto&... parts) { (out.push(toJson(parts)), ...); }, value);
    return Json(out);
  } else if constexpr (Reflected<T>) {
    const JsonObject out;
    detail::writeFields(out, value);
    return Json(out);
  } else {
    static_assert(false, "toJson: this type has no JSON form; a record needs CL_FIELDS");
  }
}

/** `JSON.stringify(value)` for a typed value. */
template <class T>
std::string stringify(const T& value, double indent = 0) {
  return toJson(value).stringify(indent);
}

// ---- reading -----------------------------------------------------------------------------------------------------

template <class T>
T fromJson(const Json& json, const std::string& where);

namespace detail {
// Set while castJson reads: a key the record does not declare is passed over instead of refused.
inline thread_local bool passOverUnknownKeys = false;

template <class T>
void readFields(const JsonObject& object, T& out, const std::string& where, std::size_t& known) {
  clEachField(out, [&](std::string_view name, auto& field) {
    const std::string key(fieldName(name));
    const Opt<Json> member = object.get(key);
    if (member.has()) ++known;
    field = fromJson<std::remove_cvref_t<decltype(field)>>(member.has() ? *member : Json(), where + "." + key);
  });
}

template <class T>
T readRecord(const Json& json, const std::string& where) {
  if (!json.isObject()) jsonMismatch(where, "an object", json);
  const JsonObject object = json.asObject();
  T out{};
  std::size_t known = 0;
  readFields(object, out, where, known);
  if constexpr (OpenRecord<T>) {
    // Every key is kept in its order (the declared ones too, so that writing gives the object back as it was).
    Record<Json>& open = out;
    for (const std::string& key : object.keys()) open.set(key, object[key]);
    return out;
  }
  if (static_cast<double>(known) != object.size() && !passOverUnknownKeys) {
    // Name the first key the record does not declare.
    const JsonObject declared;
    clEachField(out, [&](std::string_view name, const auto&) { declared.set(std::string(fieldName(name)), Json(true)); });
    for (const std::string& key : object.keys()) {
      if (!declared.has(key)) jsonUnknownKey(where, key);
    }
  }
  return out;
}
}  // namespace detail

namespace detail {
// Whether a JSON value is of the kind a type is written as (a number for `double`, an object for a record, ...).
template <class T>
bool jsonKindFits(const Json& json) {
  if constexpr (std::same_as<T, Json>) {
    return true;
  } else if constexpr (std::same_as<T, bool>) {
    return json.isBool();
  } else if constexpr (std::same_as<T, double>) {
    return json.isNumber();
  } else if constexpr (std::same_as<T, std::string> || NamedEnum<T>) {
    return json.isString();
  } else if constexpr (IsArray<T>::value || IsTypedArray<T>::value || IsTuple<T>::value) {
    return json.isArray();
  } else {
    return json.isObject();
  }
}

// A `std::variant` from JSON: the first alternative whose kind the value has.
template <class V, std::size_t I = 0>
V readVariant(const Json& json, const std::string& where) {
  if constexpr (I == std::variant_size_v<V>) {
    jsonMismatch(where, "one of the alternatives of the union", json);
  } else {
    using Alternative = std::variant_alternative_t<I, V>;
    if (jsonKindFits<Alternative>(json)) return V(std::in_place_index<I>, fromJson<Alternative>(json, where));
    return readVariant<V, I + 1>(json, where);
  }
}
}  // namespace detail

/** Reads a typed value from dynamic data; `where` names the place in error messages. */
template <class T>
T fromJson(const Json& json, const std::string& where) {
  // Only `unknown`, optional fields and functions (which JSON never holds) may be absent.
  if constexpr (!std::same_as<T, Json> && !IsMaybe<T>::value && !detail::IsFn<T>::value) {
    if (json.isUndefined()) detail::jsonMissing(where);
  }
  if constexpr (std::same_as<T, Json>) {
    return json;
  } else if constexpr (std::same_as<T, bool>) {
    if (!json.isBool()) detail::jsonMismatch(where, "a boolean", json);
    return json.asBool();
  } else if constexpr (std::same_as<T, double>) {
    if (!json.isNumber()) detail::jsonMismatch(where, "a number", json);
    return json.asNumber();
  } else if constexpr (std::same_as<T, std::string>) {
    if (!json.isString()) detail::jsonMismatch(where, "a string", json);
    return json.asString();
  } else if constexpr (NamedEnum<T>) {
    if (!json.isString()) detail::jsonMismatch(where, "a string", json);
    const Opt<T> value = enumFrom<T>(json.asString());
    if (!value.has()) detail::jsonMismatch(where, "one of the declared literals", json);
    return *value;
  } else if constexpr (IsMaybe<T>::value) {
    if constexpr (IsMaybe<typename T::Value>::value) {
      // `x?: T | null`: absent, null and a value are three states; only an absent key is the empty optional.
      if (json.isUndefined()) return none;
      T out;
      out = fromJson<typename T::Value>(json, where);
      return out;
    }
    if (json.isNullish()) return none;
    return fromJson<typename T::Value>(json, where);
  } else if constexpr (detail::IsVariant<T>::value) {
    return detail::readVariant<T>(json, where);
  } else if constexpr (detail::IsFn<T>::value) {
    if (!json.isUndefined()) detail::jsonMismatch(where, "nothing (a function is not read from JSON)", json);
    return nullptr;
  } else if constexpr (detail::IsRef<T>::value) {
    return make<typename detail::IsRef<T>::Target>(detail::readRecord<typename detail::IsRef<T>::Target>(json, where));
  } else if constexpr (detail::IsUnion<T>::value) {
    return T::fromJson(json, where);
  } else if constexpr (detail::IsArray<T>::value) {
    if (!json.isArray()) detail::jsonMismatch(where, "a list", json);
    T out;
    double index = 0;
    for (const Json& element : json.asArray()) out.push(fromJson<typename T::Element>(element, cat(where, "[", index++, "]")));
    return out;
  } else if constexpr (detail::IsTypedArray<T>::value) {
    return T::from(fromJson<Array<double>>(json, where));
  } else if constexpr (detail::IsRecord<T>::value) {
    if (!json.isObject()) detail::jsonMismatch(where, "an object", json);
    T out;
    const JsonObject object = json.asObject();
    for (const std::string& key : object.keys()) {
      out.set(detail::keyFromText<typename T::Key>(key), fromJson<typename T::Value>(object[key], cat(where, ".", key)));
    }
    return out;
  } else if constexpr (detail::IsTuple<T>::value) {
    if (!json.isArray() || json.asArray().length() != static_cast<double>(std::tuple_size_v<T>)) {
      detail::jsonMismatch(where, cat("a list of ", static_cast<double>(std::tuple_size_v<T>)), json);
    }
    const JsonArray list = json.asArray();
    return [&]<std::size_t... I>(std::index_sequence<I...>) {
      return T{fromJson<std::tuple_element_t<I, T>>(list[static_cast<double>(I)], cat(where, "[", static_cast<double>(I), "]"))...};
    }(std::make_index_sequence<std::tuple_size_v<T>>());
  } else if constexpr (Reflected<T>) {
    return detail::readRecord<T>(json, where);
  } else {
    static_assert(false, "fromJson: this type has no JSON form; a record needs CL_FIELDS");
  }
}

/**
 * `x as T` on a value from outside that the source has checked with its own guard and then uses as `T`: the declared
 * fields are read, a key the type does not declare is passed over (in TypeScript it stays on the object, unseen).
 * A declared field of the wrong type is still an error: the guard of the source has to have checked it.
 */
template <class T>
T castJson(const Json& json) {
  const bool before = detail::passOverUnknownKeys;
  detail::passOverUnknownKeys = true;
  try {
    T out = fromJson<T>(json, "value");
    detail::passOverUnknownKeys = before;
    return out;
  } catch (...) {
    detail::passOverUnknownKeys = before;
    throw;
  }
}

/** `JSON.parse(text) as T`. */
template <class T>
T parse(std::string_view text) {
  return fromJson<T>(Json::parse(text));
}

// ---- fields by name ----------------------------------------------------------------------------------------------

namespace detail {
[[noreturn]] void noSuchField(std::string_view name);
}

/**
 * `object[name]` on a record, where the TypeScript picks a field by a computed key: the field called `name`, as an
 * `R`. Fails if the record has no such field or the field is not an `R`.
 */
template <class R, class T>
R field(const Ref<T>& object, std::string_view name) {
  Opt<R> found;
  clEachField(*object, [&](std::string_view fieldName, const auto& value) {
    if (detail::fieldName(fieldName) != name) return;
    if constexpr (std::convertible_to<decltype(value), R>) found = R(value);
  });
  if (!found.has()) detail::noSuchField(name);
  return *found;
}

/** `object[name] = value` on a record, where the TypeScript picks a field by a computed key. */
template <class T, class V>
void setField(const Ref<T>& object, std::string_view name, const V& value) {
  bool found = false;
  clEachField(*object, [&](std::string_view fieldName, auto& target) {
    if (detail::fieldName(fieldName) != name) return;
    if constexpr (std::assignable_from<decltype(target), const V&>) {
      target = value;
      found = true;
    }
  });
  if (!found) detail::noSuchField(name);
}

// ---- comparison and copies ---------------------------------------------------------------------------------------

/** Equal contents, as `assert.deepStrictEqual` sees it; any two values with a JSON form. */
template <class A, class B>
bool deepEqual(const A& a, const B& b) {
  return toJson(a).deepEquals(toJson(b));
}

/** A copy that shares nothing with the original (`structuredClone(x)`, `JSON.parse(JSON.stringify(x))`). */
template <class T>
T deepClone(const T& value) {
  return fromJson<T>(toJson(value).deepClone());
}

}  // namespace cl::base

#define CL_FIELD_VISIT(field) visit(#field, object.field);

#define CL_FIELDS(Type, ...)                              \
  template <class Visitor>                                \
  void clEachField(Type& object, Visitor&& visit) {       \
    CL_FOR_EACH(CL_FIELD_VISIT, __VA_ARGS__)              \
    static_cast<void>(object);                            \
    static_cast<void>(visit);                             \
  }                                                       \
  template <class Visitor>                                \
  void clEachField(const Type& object, Visitor&& visit) { \
    CL_FOR_EACH(CL_FIELD_VISIT, __VA_ARGS__)              \
    static_cast<void>(object);                            \
    static_cast<void>(visit);                             \
  }                                                       \
  static_assert(true, "CL_FIELDS ends with a semicolon")

// The order in which the source makes the keys of an object that goes on the wire, where it is not the order of the
// interface's fields (`{ buffs, expiresIn, id: e.id, ... }` for `interface EntityView { id; ...; buffs }`):
//   CL_JSON_ORDER(EntityView, buffs, expiresIn, detects, attackCharge, id);
// JSON is written with these keys first, in this order, then the other fields in declaration order. Reading,
// comparing and copying do not depend on it.
#define CL_JSON_ORDER(Type, ...)                                   \
  constexpr std::string_view clJsonOrder(const Type* /*unused*/) { \
    return #__VA_ARGS__;                                           \
  }                                                                \
  static_assert(true, "CL_JSON_ORDER ends with a semicolon")

#define CL_FIELDS_EXTENDS(Type, Base, ...)                \
  template <class Visitor>                                \
  void clEachField(Type& object, Visitor&& visit) {       \
    clEachField(static_cast<Base&>(object), visit);       \
    CL_FOR_EACH(CL_FIELD_VISIT, __VA_ARGS__)              \
  }                                                       \
  template <class Visitor>                                \
  void clEachField(const Type& object, Visitor&& visit) { \
    clEachField(static_cast<const Base&>(object), visit); \
    CL_FOR_EACH(CL_FIELD_VISIT, __VA_ARGS__)              \
  }                                                       \
  static_assert(true, "CL_FIELDS_EXTENDS ends with a semicolon")
