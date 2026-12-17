#pragma once

#include "base/base.h"
#include "client/world/placements.h"

namespace cl::client {

struct GuideBox {
  double width;
  double depth;
  double height;
  double bottom;
};
CL_FIELDS(GuideBox, width, depth, height, bottom);

/** The inset beacon's box: flush in the brass shoulder, two centimetres above the floor. */
base::Ref<GuideBox> GUIDE_BOX();

struct ExchangeGuidesResult {
  double x;
  double y;
  double yaw;
};
CL_FIELDS(ExchangeGuidesResult, x, y, yaw);

/** The lamps sit in the brass shoulder around the exchange mark, clear of its diamond and lettering. */
base::Array<base::Ref<ExchangeGuidesResult>> exchangeGuides(base::Array<base::Ref<WorldPlacement>> placements);

}  // namespace cl::client
