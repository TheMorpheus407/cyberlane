#include "base/base.h"
#include "base/inexact.h"
#include "base/test.h"
#include "client/game/guide/laneGuideModel.h"
#include "client/game/guide/laneGuidePlacement.h"
#include "client/game/nav.h"
#include "league/content.h"
#include "sim/content/data.h"

namespace cl::client {

namespace {
struct SetupResult {
  base::Ref<LaneGuideModel> guide;
  base::Ref<Nav> nav;
  base::Ref<sim::MapBase> base_;
};
CL_FIELDS(SetupResult, guide, nav, base_);
}  // namespace

static base::Ref<SetupResult> setup(sim::TeamName team) {
  const auto loadContentResult = league::loadContent("backstreet", "1v1");
  const auto map = loadContentResult->map;
  const auto balance = loadContentResult->balance;
  const auto base_ = *map->bases.find([&](base::Ref<sim::MapBase> b) { return b->team == team; });
  const auto nav = base::create<Nav>(map, balance, team);
  return base::make<SetupResult>({.guide = base::create<LaneGuideModel>(map, team, nav), .nav = nav, .base_ = base_});
}

CL_TEST("the lane guide waits for a manual order and confirmed movement, then holds a stationary target") {
  const auto setupResult = setup(sim::TeamName::A);
  const auto guide = setupResult->guide;
  const auto base_ = setupResult->base_;
  const auto self = base::make<Walker>({*base_->spawns[0], true, true});
  guide->observe(self);
  test::deepEqual(guide->marks, base::Array<base::Ref<LaneMark>>{});
  guide->ordered(self);
  guide->observe(self);
  test::deepEqual(guide->marks, base::Array<base::Ref<LaneMark>>{});
  self->x += 0.1;
  guide->observe(self);
  test::ok(guide->marks.length());
  const auto initial = guide->marks;
  self->x += 2.9;
  for (double i = 0; i < 600; i++) guide->observe(self);
  test::equal(guide->marks, initial);
}

CL_TESTS() {
  for (const auto& team : base::Array<sim::TeamName>{sim::TeamName::A, sim::TeamName::B}) {
    test::add(base::cat("following ground marks reaches the actual lane from each Backstreet spawn on team ", base::str(team)), [=] {
      const auto base_ = setup(team)->base_;
      for (const auto& spawn : base_->spawns) {
        const auto setupResult = setup(team);
        const auto guide = setupResult->guide;
        const auto nav = setupResult->nav;
        const auto self = base::make<Walker>({*spawn, true, true});
        guide->ordered(self);
        self->x += team == sim::TeamName::A ? 0.5 : -0.5;
        guide->observe(self);
        for (double i = 0; self->inBase && i < 12; i++) {
          const auto next = guide->marks.get(0);
          test::ok(next);
          test::ok(nav->isOpen(next->x, next->y));
          test::ok(nav->path(self->x, self->y, next->x, next->y));
          test::ok(base::inexact::hypot(self->x - next->x, self->y - next->y) > 2);
          self->x = next->x;
          self->y = next->y;
          self->inBase = base::inexact::hypot(self->x - base_->x, self->y - base_->y) <= base_->r;
          guide->observe(self);
        }
        test::equal(self->inBase, false);
        test::deepEqual(guide->marks, base::Array<base::Ref<LaneMark>>{});
        self->x = spawn->x;
        self->y = spawn->y;
        self->inBase = true;
        guide->ordered(self);
        self->x++;
        guide->observe(self);
        test::deepEqual(guide->marks, base::Array<base::Ref<LaneMark>>{});
      }
    });
  }
}

CL_TEST("panning ahead offers visible route ground and keeps the marker clear of the player's bar") {
  const auto project = [](double x, double height, double y) {
    return base::make<ProjectResult>({{.x = x, .y = y - height * 35}, true});
  };
  const auto self = base::make<sim::Point>({.x = 300, .y = 370});
  const base::Array<base::Ref<LaneMark>> marks = {
      base::make<LaneMark>({{.x = -40, .y = 300}, base::make<sim::Point>({.x = 1, .y = 0})}),
      base::make<LaneMark>({{.x = 320, .y = 280}, base::make<sim::Point>({.x = 1, .y = 0})}),
      base::make<LaneMark>({{.x = 570, .y = 270}, base::make<sim::Point>({.x = 1, .y = 0})}),
  };
  test::deepEqual(laneGuidePlacement(marks, self, 1280, 720, project),
                  base::make<PlacementGround>({.kind = PlacementTag::ground, .x = 570, .y = 270, .angle = 0}));
  test::equal(CL_GET(laneGuidePlacement(marks.slice(0, 2), self, 1280, 720, project), kind), PlacementTag::follow);
}

}  // namespace cl::client
