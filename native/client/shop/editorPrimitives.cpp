#include "client/shop/editorPrimitives.h"

namespace cl::client {

bool isObject(base::Json v) {
  return v.typeOf() == "object" && !v.isNull() && !v.isArray();
}

bool isNode(base::Json v) {
  return isObject(v) && v["block"].isString();
}

bool own(base::Record<base::Json> o, std::string key) {
  return o.has(key);
}

bool isFiniteNumber(base::Json v) {
  return v.isNumber() && base::isFinite(v.asNumber());
}

}  // namespace cl::client
