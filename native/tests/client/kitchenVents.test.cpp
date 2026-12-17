#include "client/world/kitchenVents.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/world/buildings/layout.h"

namespace cl::client {

CL_TEST("vapour follows the measured flue on the rotated cooking house and scales with the limiting plot axis") {
  const auto kitchen = base::make<BuildingPlace>(
      {{.x = 72, .y = 15, .yaw = base::inexact::PI / 2, .width = 10, .depth = .4873 * 4, .height = 5}, BuildingKind::bao_corner, .79});
  const auto bench = base::make<BuildingPlace>(*kitchen);
  bench->kind = BuildingKind::bench;
  const auto vents = kitchenVents({kitchen, bench});
  test::equal(vents.length(), 1);
  const auto socket = vents[0];
  test::ok(base::abs(socket->x - (72 + .0931 * 4)) < .001);
  test::ok(base::abs(socket->y - (.79 + .7822 * 4)) < .001);
  test::ok(base::abs(socket->z - (15 + .0613 * 4)) < .001);
  const auto bao = base::make<BuildingPlace>(*kitchen);
  bao->kind = BuildingKind::bao;
  test::notEqual(socket->channel, kitchenVents({bao})[0]->channel);
}

}  // namespace cl::client
