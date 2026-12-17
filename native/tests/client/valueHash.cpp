// The oracle's value hash over a JSON value of native/base (see valueHash.h).
#include "tests/client/valueHash.h"

namespace cl::client {

// Tags of the value hash, as in port/oracle/lib/hash.ts.
constexpr double TAG_NULL = 0;
constexpr double TAG_FALSE = 1;
constexpr double TAG_TRUE = 2;
constexpr double TAG_NUMBER = 3;
constexpr double TAG_STRING = 4;
constexpr double TAG_ARRAY = 5;
constexpr double TAG_OBJECT = 6;

std::string valueHash(base::Json value) {
  base::StateHash h;
  base::Fn<void(base::Json)> feed;
  feed = [&](base::Json v) {
    if (v.isNullish()) {
      h.int32(TAG_NULL);
    } else if (v.isBool()) {
      h.int32(v.asBool() ? TAG_TRUE : TAG_FALSE);
    } else if (v.isNumber()) {
      if (!base::isFinite(v.asNumber())) {
        h.int32(TAG_NULL);
      } else {
        h.int32(TAG_NUMBER);
        h.num(v.asNumber());
      }
    } else if (v.isString()) {
      h.int32(TAG_STRING);
      h.str(v.asString());
    } else if (v.isArray()) {
      const base::JsonArray list = v.asArray();
      h.int32(TAG_ARRAY);
      h.int32(list.length());
      for (const auto& item : list) feed(item);
    } else {
      const base::JsonObject o = v.asObject();
      const base::Array<std::string> keys = o.keys().filter([&](std::string k) { return !o[k].isUndefined(); });
      keys.sort();
      h.int32(TAG_OBJECT);
      h.int32(keys.length());
      for (const auto& k : keys) {
        h.str(k);
        feed(o[k]);
      }
    }
  };
  feed(value);
  return h.digest();
}

std::string firstDifference(base::Json expected, base::Json actual, std::string path) {
  const auto leaf = [&] {
    return base::cat(path.empty() ? "(the value)" : path, ": expected ", expected.stringify(), ", got ", actual.stringify());
  };
  if (expected.isArray() && actual.isArray()) {
    const base::JsonArray a = expected.asArray();
    const base::JsonArray b = actual.asArray();
    for (double i = 0; i < base::min(a.length(), b.length()); i++) {
      const std::string found = firstDifference(a[i], b[i], base::cat(path, "[", i, "]"));
      if (!found.empty()) return found;
    }
    if (a.length() != b.length()) return base::cat(path, ": expected ", a.length(), " elements, got ", b.length());
    return "";
  }
  if (expected.isObject() && actual.isObject()) {
    const base::JsonObject a = expected.asObject();
    const base::JsonObject b = actual.asObject();
    for (const auto& k : a.keys()) {
      const std::string found = firstDifference(a[k], b.has(k) ? b[k] : base::Json(), path.empty() ? k : base::cat(path, ".", k));
      if (!found.empty()) return found;
    }
    for (const auto& k : b.keys()) {
      if (!a.has(k) && !b[k].isUndefined()) return base::cat(path.empty() ? k : base::cat(path, ".", k), ": not expected, got ", b[k].stringify());
    }
    return "";
  }
  if (expected.isNullish() && actual.isNullish()) return "";
  if (expected.isNumber() && actual.isNumber()) return expected.asNumber() == actual.asNumber() ? "" : leaf();
  if (expected.isString() && actual.isString()) return expected.asString() == actual.asString() ? "" : leaf();
  if (expected.isBool() && actual.isBool()) return expected.asBool() == actual.asBool() ? "" : leaf();
  return leaf();
}

}  // namespace cl::client
