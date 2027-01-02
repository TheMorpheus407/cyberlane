// Whether a typed record still is what a JSON value says, found out without making JSON of it. The views keep the JSON
// object of a record that did not change since the window before (windowViews.cpp): nothing is built twice, and the delta
// sees at the first look that there is nothing to say.
#pragma once

#include <string_view>
#include <vector>

#include "base/base.h"

namespace cl::protocol {

template <class T>
bool sameAsJson(const T& value, const base::Json& json);

namespace detail {
/** Where each field of a record, in the order of its declaration, stands in its JSON. */
template <class T>
const std::vector<std::size_t>& placesOf(const T& object) {
  static const std::vector<std::size_t> places = [&] {
    std::vector<std::string_view> declared;
    clEachField(object, [&](std::string_view name, const auto&) { declared.push_back(base::detail::fieldName(name)); });
    if constexpr (requires { clJsonOrder(static_cast<const T*>(nullptr)); })
      return base::detail::writingPlaces(declared, clJsonOrder(static_cast<const T*>(nullptr)));
    else
      return base::detail::writingPlaces(declared, "");
  }();
  return places;
}
}  // namespace detail

/**
 * Whether `json` is what toJson(value) would make. False also where that is not known: for unions and dynamic data, and for
 * a record with an empty optional field, whose other fields then stand elsewhere.
 */
template <class T>
bool sameAsJson(const T& value, const base::Json& json) {
  if constexpr (std::same_as<T, double>) {
    const double* number = json.ifNumber();
    return number != nullptr && *number == value;
  } else if constexpr (std::same_as<T, bool>) {
    return json.isBool() && json.asBool() == value;
  } else if constexpr (std::same_as<T, std::string>) {
    const std::string* text = json.ifString();
    return text != nullptr && *text == value;
  } else if constexpr (base::NamedEnum<T>) {
    const std::string* text = json.ifString();
    return text != nullptr && *text == base::str(value);
  } else if constexpr (base::IsMaybe<T>::value) {
    if (value.has()) return sameAsJson(*value, json);
    // An optional field without a value is not written at all, and `json` is a value that was.
    return std::same_as<T, base::Null<typename T::Value>> && json.isNull();
  } else if constexpr (base::detail::IsArray<T>::value) {
    const auto* list = json.ifArray();
    if (list == nullptr || list->peek().size() != value.peek().size()) return false;
    for (std::size_t i = 0; i < value.peek().size(); ++i)
      if (!sameAsJson<typename T::Element>(value.peek()[i], list->peek()[i])) return false;
    return true;
  } else if constexpr (base::detail::IsRef<T>::value) {
    const auto* object = json.ifObject();
    if (object == nullptr) return false;
    const auto& places = detail::placesOf(*value);
    std::size_t field = 0;
    bool same = object->size() == static_cast<double>(places.size());
    clEachField(*value, [&](std::string_view name, const auto& member) {
      if (!same) return;
      const auto entry = object->namedAt(places[field++]);
      same = entry.name != nullptr && *entry.name == base::detail::fieldName(name) && sameAsJson(member, *entry.value);
    });
    return same;
  } else {
    return false;
  }
}

}  // namespace cl::protocol
