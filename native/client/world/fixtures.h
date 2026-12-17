#pragma once

#include "base/base.h"
#include "client/world/placements.h"

namespace cl::client {

CL_ENUM(Fixture, amber, blue);

/** Spacing in metres keeps fixture density consistent around curved yards. */
base::Map<base::Ref<WorldPlacement>, Fixture> fixturePlan(base::Array<base::Ref<WorldPlacement>> placements);

}  // namespace cl::client
