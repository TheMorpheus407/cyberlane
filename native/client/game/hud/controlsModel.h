#pragma once

#include <string>
#include "base/base.h"
#include "client/keybindings.h"

namespace cl::client {

base::Array<base::Array<std::string>> controlsModel(base::Fn<std::string(Action action)> label);

}  // namespace cl::client
