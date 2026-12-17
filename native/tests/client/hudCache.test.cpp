#include "base/test.h"
#include "client/game/fog.h"
#include "client/game/nav.h"
#include "league/content.h"
#include "sim/view/types.h"

namespace cl::client {

[[maybe_unused]] static constexpr char suiteName[] = "FogField revision tracking";

CL_TEST("increments version only when ease() changes visibility bytes") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto nav = base::create<Nav>(content->map, content->balance, sim::TeamName::A);
  const auto fog = base::create<FogField>(nav, content->map->width, content->map->height);
  test::equal(fog->version, 0);

  const auto spawnA = content->map->bases[0]->spawns[0];
  const auto spawnB = content->map->bases[1]->spawns[0];
  const auto view = base::make<sim::PlayerView>({});
  const auto entity = base::make<sim::EntityView>({});
  entity->x = spawnA->x;
  entity->y = spawnA->y;
  entity->vision = 12;
  entity->kind = sim::EntityViewKind::operative;
  entity->detects = false;
  view->entities = {entity};
  view->structures = {};
  view->team = sim::TeamName::A;
  view->objectives = {};

  fog->compute(view);
  fog->ease(1, true);
  const auto settledVersion = fog->version;
  test::ok(settledVersion > 0);

  // Further ease() steps with no target change leave version untouched so minimap skips re-rasterizing fog.
  fog->ease(0.016, false);
  fog->ease(0.016, false);
  test::equal(fog->version, settledVersion);

  // Moving the vision source bumps version again.
  view->entities[0]->x = spawnB->x;
  view->entities[0]->y = spawnB->y;
  fog->compute(view);
  fog->ease(1, true);
  test::ok(fog->version > settledVersion);
}

}  // namespace cl::client
