#pragma once

#include <string>
#include "base/base.h"
#include "client/keybindings.h"

namespace cl::client {

struct FirstCastGuideModel {
  double column;
  std::string key;
};
CL_FIELDS(FirstCastGuideModel, column, key);

base::Null<base::Ref<FirstCastGuideModel>> firstCastGuideModel(bool completed, base::Null<double> previewSlot,
                                                               base::Fn<std::string(Action action)> label);

}  // namespace cl::client
