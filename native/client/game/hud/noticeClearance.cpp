#include "client/game/hud/noticeClearance.h"

namespace cl::client {

// World labels end at their anchor. Keep their full box below the scoreboard and its notice stack.
double clearHeader(double x, double y, double halfWidth, double height, base::Null<base::Ref<ScreenBounds>> bounds) {
  if (!bounds || y < 0 || x + halfWidth < bounds->left || x - halfWidth > bounds->right) return y;
  return base::max(y, bounds->bottom + height + 6);
}

}  // namespace cl::client
