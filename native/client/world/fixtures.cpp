#include "client/world/fixtures.h"

#include "base/inexact.h"

namespace cl::client {

/** Spacing in metres keeps fixture density consistent around curved yards. */
base::Map<base::Ref<WorldPlacement>, Fixture> fixturePlan(base::Array<base::Ref<WorldPlacement>> placements) {
  const base::Map<base::Ref<WorldPlacement>, Fixture> result{};
  base::Opt<base::Ref<WorldPlacement>> last = base::none;
  for (const auto& p : placements) {
    if (p->part != "wall_2m" && p->part != "wall_4m") continue;
    const double length = p->sx * (p->part == "wall_4m" ? 4 : 2);
    if (length < 0.38 || (last && base::inexact::hypot(p->x - last->x, p->y - last->y) < 3.7)) continue;
    result.set(p, base::mod(base::floor(p->x * 0.2 + p->y * 0.3), 4) == 0 ? Fixture::blue : Fixture::amber);
    last = p;
  }
  return result;
}

}  // namespace cl::client
