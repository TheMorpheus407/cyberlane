// The queued cast (src/game/castQueue.ts): a targeted Program cast on a unit beyond its range walks into range
// and casts there; the player's own orders, the unit leaving sight or dying, and reasons walking does not cure end
// it. Pure logic, driven with made-up frames.
#include "client/game/castQueue.h"
#include "base/inexact.h"
#include "base/test.h"
#include "bots/builds.h"
#include "client/programs/model.h"
#include "league/content.h"

namespace cl::client {

namespace {
struct FrameO {
  double sx;
  base::Opt<base::Null<double>> tx = base::none;
  base::Opt<double> est = base::none;
  base::Opt<bool> alive = base::none;
  base::Null<base::Ref<QueueViewTarget>> target = base::none;
  base::Opt<bool> died = base::none;
  base::Opt<double> aheadTicks = base::none;
  base::Opt<base::Null<std::string>> reason = base::none;
};
CL_FIELDS(FrameO, sx, tx, est, alive, target, died, aheadTicks, reason);
}  // namespace

static base::Ref<ProgramInfo> program(std::string id);
static base::Ref<QueueView> frame(base::Ref<FrameO> o);

static base::Ref<ProgramBook> book() {
  static thread_local const auto value = base::create<ProgramBook>(league::loadContent("district", "4v4")->balance);
  return value;
}

static base::Ref<ProgramInfo> program(std::string id) {
  for (const auto& b : bots::BUILDS().values()) {
    for (const auto& s : b->opening) {
      if (const auto p = s.tryAs<bots::StepProgram>(); p && p->program->id == id) {
        return *book()->info(base::toJson(p->program));
      }
      if (const auto p = s.tryAs<bots::StepReplace>(); p && p->program->id == id) {
        return *book()->info(base::toJson(p->program));
      }
    }
  }
  throw base::Error(base::cat("no ", id));
}

static base::Ref<ProgramInfo> lock() {
  static thread_local const auto value = program("lock");
  return value;
}

/** A frame: the Operative at (sx, 50), the unit at (tx, 50); the quick-cast check says out of range beyond 8 m + radius. */
static base::Ref<QueueView> frame(base::Ref<FrameO> o) {
  const auto tx = o->tx.orElse(70);
  const double sx = o->sx;
  return base::make<QueueView>({
      .est = o->est.orElse(100),
      .alive = o->alive.orElse(true),
      .sx = sx,
      .sy = 50,
      .target = tx == base::none ? base::Null<base::Ref<QueueViewTarget>>{}
                : o->target      ? *o->target
                                 : base::make<QueueViewTarget>({.x = *tx, .y = 50, .radius = 0.5, .dx = 0, .dy = 0, .moveSpeed = 0}),
      .died = o->died.orElse(false),
      .castRange = 8,
      .aheadTicks = o->aheadTicks.orElse(7.5),
      .tickRate = 30,
      .check = [=](double x, double y) -> base::Null<std::string> {
        if (o->reason.has()) return *o->reason;
        if (base::inexact::hypot(x - sx, y - 50) > 8.5) return "outOfRange";
        return base::none;
      },
  });
}

CL_TEST("queued cast: out of range it walks towards the unit, and casts once it is inside the range") {
  const auto q = base::create<CastQueue>();
  q->queue(0, lock(), 9, 1);
  const auto first = q->step(frame(base::make<FrameO>({.sx = 50})));
  test::deepEqual(first, base::make<QueueStepMove>({.x = 70, .y = 50}), "a move order towards the unit");
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 52, .est = 101}))), base::make<QueueStepWait>({}),
                  "no new route while the unit stands where it was");
  // At 8.4 m centre to centre: inside the 8.5 m reach, but not by the safety margin yet.
  test::equal(CL_GET(q->step(frame(base::make<FrameO>({.sx = 61.6, .est = 110}))), kind), QueueStepTag::wait);
  const auto cast = q->step(frame(base::make<FrameO>({.sx = 70 - (8.5 - QUEUE_MARGIN) + 0.01, .est = 112})));
  test::equal(CL_GET(cast, kind), QueueStepTag::cast);
  test::ok(cast.is<QueueStepCast>() && cast.as<QueueStepCast>()->queued->info->id == "lock" && cast.as<QueueStepCast>()->queued->target == 9);
  test::equal(q->current, base::none, "done once cast");
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 62}))), base::make<QueueStepIdle>({}));
}

CL_TEST("queued cast: a unit that walks is taken ahead along its way, and followed with new routes") {
  const auto q = base::create<CastQueue>();
  q->queue(0, lock(), 9, 1);
  const auto walking = base::make<QueueViewTarget>({.x = 70, .y = 50, .radius = 0.5, .dx = 1, .dy = 0, .moveSpeed = 4});
  // 7.5 ticks of render delay plus window at 4 m/s: 1 m ahead of where it is drawn.
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 50, .target = walking}))), base::make<QueueStepMove>({.x = 71, .y = 50}));
  const auto second = base::make<QueueViewTarget>(*walking);
  second->x = 71;
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 51, .est = 103, .target = second}))), base::make<QueueStepWait>({}),
                  "replans at most every 6 ticks");
  const auto third = base::make<QueueViewTarget>(*walking);
  third->x = 71;
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 52, .est = 106, .target = third}))), base::make<QueueStepMove>({.x = 72, .y = 50}));
  // The drawn unit is in range, the expected one is not: it walks on.
  const auto fourth = base::make<QueueViewTarget>(*walking);
  fourth->x = 71.5;
  test::equal(CL_GET(q->step(frame(base::make<FrameO>({.sx = 63.6, .est = 107, .target = fourth}))), kind), QueueStepTag::wait);
}

CL_TEST("queued cast: the unit leaving sight ends it with a message, its death with another; offline ends it quietly") {
  const auto q = base::create<CastQueue>();
  q->queue(0, lock(), 9, 1);
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 50, .tx = base::Null<double>{}}))),
                  base::make<QueueStepCancel>({.reason = "Lock: target out of sight"}));
  test::equal(q->current, base::none);
  q->queue(0, lock(), 9, 1);
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 50, .tx = base::Null<double>{}, .died = true}))),
                  base::make<QueueStepCancel>({.reason = "Lock: target gone"}));
  q->queue(0, lock(), 9, 1);
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 50, .alive = false}))), base::make<QueueStepCancel>({.reason = base::none}));
}

CL_TEST("queued cast: reasons walking does not cure end it; a wind-up or a stun only makes it wait") {
  const auto q = base::create<CastQueue>();
  q->queue(0, lock(), 9, 1);
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 50, .reason = "noBandwidth"}))),
                  base::make<QueueStepCancel>({.reason = "Lock: Not enough Bandwidth"}));
  q->queue(0, lock(), 9, 1);
  test::equal(CL_GET(q->step(frame(base::make<FrameO>({.sx = 65, .reason = "busy"}))), kind), QueueStepTag::move, "busy: walks on and waits");
  test::equal(CL_GET(q->step(frame(base::make<FrameO>({.sx = 65, .est = 101, .reason = "disabled"}))), kind), QueueStepTag::wait);
  test::ok(q->current != base::none);
}

CL_TEST("queued cast: an order of the player's own ends it; a refusal for range queues it again only without one") {
  const auto q = base::create<CastQueue>();
  const auto first = q->queue(0, lock(), 9, 4);
  q->cancel();
  test::equal(q->current, base::none);
  test::deepEqual(q->step(frame(base::make<FrameO>({.sx = 50}))), base::make<QueueStepIdle>({}));
  // The core refused the cast as out of range (the unit walked on): again, as long as the player gave no order.
  test::equal(q->requeue(first, 5), false, "the player gave an order since (count 4 -> 5)");
  test::equal(q->requeue(first, 4), true);
  const auto again = q->current;
  test::ok(again);
  test::equal(again->retries, 1);
  q->cancel();
  const auto copy = base::make<QueuedCast>(**again);
  copy->retries = 2;
  test::equal(q->requeue(copy, 4), false, "at most twice");
}

}  // namespace cl::client
