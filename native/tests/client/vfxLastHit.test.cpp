#include <tuple>

#include "base/test.h"
#include "client/game/vfxLastHitModel.h"
#include "sim/systems/events.h"

namespace cl::client {

CL_TEST("only confirmed paid Drone last hits have a HUD reward") {
  const auto hit = base::make<sim::ViewEventLastHit>({
      .type = sim::ViewEventTag::lastHit,
      .tick = 30,
      .target = 11,
      .kind = sim::ViewEventLastHitKind::drone,
      .subtype = "melee",
      .denied = false,
      .credits = 20,
  });
  test::equal(droneLastHitReward(hit), 20);

  const auto hiddenTarget = base::make<LastHit>(*hit);
  hiddenTarget->target = base::none;
  test::equal(droneLastHitReward(hiddenTarget), 20);

  const auto denied = base::make<LastHit>(*hit);
  denied->denied = true;
  test::equal(droneLastHitReward(denied), base::none);

  const auto unpaid = base::make<LastHit>(*hit);
  unpaid->credits = 0;
  test::equal(droneLastHitReward(unpaid), base::none);

  const auto neutral = base::make<LastHit>(*hit);
  neutral->kind = sim::ViewEventLastHitKind::neutral;
  test::equal(droneLastHitReward(neutral), base::none);
}

CL_TEST("a reward uses the full viewport bounds, including points the camera accepts beyond the edge") {
  for (const auto& [width, height] : base::Array<std::tuple<double, double>>{{1280, 720}, {1920, 1080}}) {
    const auto point = base::make<ScreenPoint>({.x = width - 1, .y = height - 1, .visible = true});
    test::equal(lastHitCreditDestination(point, width, height), LastHitCreditDestinationResult::world);

    const auto right = base::make<ScreenPoint>(*point);
    right->x = width;
    const auto bottom = base::make<ScreenPoint>(*point);
    bottom->y = height;
    const auto left = base::make<ScreenPoint>(*point);
    left->x = -1;
    const auto top = base::make<ScreenPoint>(*point);
    top->y = -1;
    const auto invisible = base::make<ScreenPoint>(*point);
    invisible->visible = false;
    for (const auto& offscreen : base::Array<base::Null<base::Ref<ScreenPoint>>>{right, bottom, left, top, invisible, base::none}) {
      test::equal(lastHitCreditDestination(offscreen, width, height), LastHitCreditDestinationResult::balance);
    }
  }
}

}  // namespace cl::client
