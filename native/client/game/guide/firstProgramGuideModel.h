#pragma once

#include "base/base.h"
#include "sim/view/types.h"

namespace cl::client {

CL_ENUM(FirstProgramGuideState, waiting, available, finished);

struct Shopper {
  bool inBase;
  base::Ref<sim::BuildView> build;
};
CL_FIELDS(Shopper, inBase, build);

FirstProgramGuideState firstProgramGuideState(FirstProgramGuideState state, base::Ref<Shopper> self);

}  // namespace cl::client
