// Hash JSON values with sorted UTF-16 keys. Omit undefined members and treat non-finite numbers as null.
#pragma once

#include <string>

#include "sim/math/hash.h"

namespace cl::protocol {

static void feed(base::Ref<sim::Hasher> h, base::Json v) {
  if (v.isNullish()) {
    h->int_(0);
  } else if (v.isBool()) {
    h->int_(v.asBool() ? 2 : 1);
  } else if (v.isNumber()) {
    if (!base::isFinite(v.asNumber())) {
      h->int_(0);
    } else {
      h->int_(3);
      h->num(v.asNumber());
    }
  } else if (v.isString()) {
    h->int_(4);
    h->str(v.asString());
  } else if (v.isArray()) {
    h->int_(5);
    h->int_(v.asArray().length());
    for (const auto& item : v.asArray()) feed(h, item);
  } else {
    const auto keys = v.asObject().keys().filter([&](std::string k) { return !v[k].isUndefined(); }).sort();
    h->int_(6);
    h->int_(keys.length());
    for (const auto& k : keys) {
      h->str(k);
      feed(h, v[k]);
    }
  }
}

static std::string valueHash(base::Json v) {
  const auto h = sim::createHasher();
  feed(h, v);
  return h->digest();
}

}  // namespace cl::protocol
