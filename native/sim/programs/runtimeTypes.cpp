// Runtime execution, status, world-object, and pricing interfaces for the Program system.
#include "sim/programs/runtimeTypes.h"

namespace cl::sim {

base::Ref<FxCtx> childCtx(base::Ref<FxCtx> c) {
  return base::make<FxCtx>({
      .targetId = c->targetId,
      .x = c->x,
      .y = c->y,
      .sx = c->sx,
      .sy = c->sy,
      .ax = c->ax,
      .ay = c->ay,
      .dx = c->dx,
      .dy = c->dy,
      .aimId = c->aimId,
      .dist = c->dist,
      .stacks = c->stacks,
      .mul = c->mul,
      .self = c->self,
      .hold = c->hold,
  });
}

base::Ref<FxCtx> blankCtx(double x, double y) {
  return base::make<FxCtx>({
      .targetId = 0,
      .x = x,
      .y = y,
      .sx = x,
      .sy = y,
      .ax = x,
      .ay = y,
      .dx = 1,
      .dy = 0,
      .aimId = 0,
      .dist = 0,
      .stacks = 0,
      .mul = 1,
      .self = false,
      .hold = false,
  });
}

}  // namespace cl::sim
