// Public entry point for the unified shop catalogue (data + pure functions).
#include "sim/shop/index.h"

namespace cl::sim {

base::Ref<CatalogueData> DEFAULT_CATALOGUE() {
  static thread_local const auto value = base::fromJson<base::Ref<CatalogueData>>(base::readJsonFile(base::contentPath("catalogue.json")));
  return value;
}

}  // namespace cl::sim
