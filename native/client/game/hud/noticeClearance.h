#pragma once

#include "base/base.h"
#include "client/game/hud/transientLayoutModel.h"

namespace cl::client {

// World labels end at their anchor. Keep their full box below the scoreboard and its notice stack.
double clearHeader(double x, double y, double halfWidth, double height, base::Null<base::Ref<ScreenBounds>> bounds);

}  // namespace cl::client
