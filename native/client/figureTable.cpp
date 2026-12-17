// The Operative figures' display names (see figureTable.h).
#include "client/figureTable.h"

namespace cl::client {

static base::Json FIGURE_TABLE();

/** The table as it is on disk, read once. */
static base::Json FIGURE_TABLE() {
  static thread_local const base::Json value = base::readJsonFile(base::contentPath("figures.json"));
  return value;
}

std::string figureLabel(std::string id) {
  const base::Json label = FIGURE_TABLE()[id];
  if (label.isString()) return label.asString();
  return base::toUpperCase(id);
}

}  // namespace cl::client
