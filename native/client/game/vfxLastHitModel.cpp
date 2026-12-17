#include "client/game/vfxLastHitModel.h"

namespace cl::client {

base::Null<double> droneLastHitReward(base::Ref<LastHit> event) {
  return event->kind == sim::ViewEventLastHitKind::drone && !event->denied && event->credits > 0 ? base::Null<double>(event->credits) : base::none;
}

LastHitCreditDestinationResult lastHitCreditDestination(base::Null<base::Ref<ScreenPoint>> point, double width, double height) {
  return point && point->visible && point->x >= 0 && point->x < width && point->y >= 0 && point->y < height ? LastHitCreditDestinationResult::world
                                                                                                            : LastHitCreditDestinationResult::balance;
}

}  // namespace cl::client
