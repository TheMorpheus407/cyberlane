#include "client/world/exchangeGuides.h"

#include "base/inexact.h"

namespace cl::client {

base::Ref<GuideBox> GUIDE_BOX() {
  static thread_local const base::Ref<GuideBox> value = base::make<GuideBox>({.width = .44, .depth = .16, .height = .054, .bottom = .02});
  return value;
}

/** The lamps sit in the brass shoulder around the exchange mark, clear of its diamond and lettering. */
base::Array<base::Ref<ExchangeGuidesResult>> exchangeGuides(base::Array<base::Ref<WorldPlacement>> placements) {
  return placements.filter([&](base::Ref<WorldPlacement> p) { return p->part == "shop_mark"; }).flatMap([&](base::Ref<WorldPlacement> p) {
    const base::Array<base::Ref<ExchangeGuidesResult>> points{};
    for (const auto& side : base::Array<double>{-1, 1}) {
      for (const auto& along : base::Array<double>{-1.48, 1.94}) {
        points.push(base::make<ExchangeGuidesResult>({.x = p->x + side * 2.78 * p->sx, .y = p->y + along * p->sx, .yaw = base::inexact::PI / 2}));
      }
      for (const auto& across : base::Array<double>{-1.80, 1.80}) {
        points.push(base::make<ExchangeGuidesResult>({.x = p->x + across * p->sx, .y = p->y + (side < 0 ? -2.08 : 2.91) * p->sx, .yaw = 0}));
      }
    }
    return points;
  });
}

}  // namespace cl::client
