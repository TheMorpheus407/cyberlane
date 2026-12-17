#include "client/match/guides.h"

#include "base/inexact.h"
#include "client/game/guide/firstCastGuideModel.h"

namespace cl::client {

namespace {

using Json = base::Record<base::Json>;

Json mark(std::string id, std::string text, double slot, std::string key, base::Null<base::Ref<sim::Point>> ground,
          base::Null<base::Ref<sim::Point>> dir) {
  return Json{{"id", id},
              {"text", text},
              {"slot", slot},
              {"key", key},
              {"onGround", ground.has()},
              {"pos", Json{{"x", base::inexact::fround(ground ? ground->x : 0)}, {"y", base::inexact::fround(ground ? ground->y : 0)}}},
              {"dir", Json{{"x", base::inexact::fround(dir ? dir->x : 0)}, {"y", base::inexact::fround(dir ? dir->y : 0)}}}};
}

base::Ref<Walker> walker(base::Ref<sim::SelfView> self) {
  return base::make<Walker>({{.x = self->x, .y = self->y}, self->alive, self->inBase});
}

base::Ref<MoveViewSelf> mover(base::Ref<sim::SelfView> self) {
  return base::make<MoveViewSelf>(
      {.alive = self->alive, .attackMove = self->attackMove, .order = self->order, .route = self->route, .x = self->x, .y = self->y});
}

}  // namespace

Guides::Guides(base::Ref<sim::MapData> map, sim::TeamName team, base::Ref<Nav> nav, base::Ref<GuideProgress> moveProgress,
               base::Ref<GuideProgress> firstCastProgress, std::string shopKey)
    : laneGuide(map->id == "backstreet" ? base::Null<base::Ref<LaneGuideModel>>(base::create<LaneGuideModel>(map, team, nav)) : base::none),
      firstProgram(laneGuide ? base::Null<FirstProgramGuideState>(FirstProgramGuideState::waiting) : base::none),
      firstCastDone(firstCastProgress->completed()),
      firstCastGuide(laneGuide.has() && !firstCastDone),
      moveGuide(moveProgress->completed() ? base::none : base::Null<base::Ref<MoveGuideModel>>(base::create<MoveGuideModel>())),
      moveProgress(moveProgress),
      firstCastProgress(firstCastProgress),
      shopKey(shopKey) {}

void Guides::ack(double n, double applies, double seq) {
  if (moveGuide) moveGuide->ack(n, applies, seq);
}

void Guides::laneOrdered(base::Ref<sim::SelfView> self) {
  if (laneGuide) laneGuide->ordered(walker(self));
}

void Guides::moveOrdered(double n, base::Array<double> route) {
  if (moveGuide) moveGuide->ordered(n, route);
}

void Guides::onView(base::Null<base::Ref<sim::PlayerView>> previous, base::Ref<sim::PlayerView> view) {
  if (moveGuide) {
    const base::Opt<base::Ref<Point>> point =
        previous ? base::Opt<base::Ref<Point>>(base::make<Point>({.x = previous->self->x, .y = previous->self->y})) : base::none;
    const base::Opt<base::Ref<WalkedPrevious>> walkedFrom = previous ? base::Opt<base::Ref<WalkedPrevious>>(base::make<WalkedPrevious>(
                                                                           {{.x = previous->self->x, .y = previous->self->y}, previous->self->alive}))
                                                                     : base::none;
    const auto self = mover(view->self);
    if (moveGuide->observe(point, base::make<MoveView>({.tick = view->tick, .events = view->events, .self = self})) ||
        moveGuide->walked(walkedFrom, self)) {
      moveProgress->complete();
      moveGuide = base::none;
    }
  }
  if (firstProgram.has())
    firstProgram = firstProgramGuideState(*firstProgram, base::make<Shopper>({.inBase = view->self->inBase, .build = view->self->build}));
  if (laneGuide) laneGuide->observe(walker(view->self));
  if (laneGuide && laneGuide->finished) laneGuide = base::none;
}

void Guides::ownCast() {
  if (firstCastDone) return;
  firstCastDone = true;
  firstCastProgress->complete();
}

base::Array<base::Json> Guides::frame(base::Ref<sim::SelfView> self, base::Ref<Point> position, bool fieldOpen, base::Null<double> previewSlot,
                                      base::Fn<std::string(std::string action)> label) {
  const base::Array<base::Json> out{};
  if (firstProgram.has() && fieldOpen && *firstProgram == FirstProgramGuideState::available)
    out.push(mark("firstProgram", "Buy your first Program in base", -1, shopKey, base::none, base::none));
  if (moveGuide) {
    const auto anchor = moveGuideAnchor(base::make<MoveGuideAnchorSelf>({.alive = self->alive, .radius = self->radius}), position, fieldOpen);
    if (anchor)
      out.push(mark("move", "Right-click the ground to move", -1, "", base::make<sim::Point>({.x = anchor->x, .y = anchor->y}), base::none));
  }
  if (firstCastGuide) {
    const auto model = firstCastGuideModel(firstCastDone, previewSlot, [&](Action action) { return label(action); });
    if (model && previewSlot.has())
      out.push(mark("firstCast", base::cat("Release ", model->key, " to cast"), *previewSlot, model->key, base::none, base::none));
  }
  if (laneGuide && fieldOpen && self->alive && laneGuide->marks.length() > 0) {
    for (const auto& m : laneGuide->marks) out.push(mark("lane", "To lane", -1, "", base::make<sim::Point>({.x = m->x, .y = m->y}), m->direction));
    const std::string centerKey = label("cameraCenter");
    out.push(mark("lane", base::cat("Hold ", centerKey, " to follow the lane"), -1, centerKey, base::none, base::none));
  }
  return out;
}

}  // namespace cl::client
