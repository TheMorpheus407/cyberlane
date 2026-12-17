#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/sheetTypes.h"

namespace cl::client {

base::Array<base::Ref<ProgramStepRowViewScalingGroups>> scalingChoices(base::Array<base::Ref<ProgramStepRowView>> rows, std::string query);

}  // namespace cl::client
