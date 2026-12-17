// Pure tests for Uplink channel duration lookup (straight from rules, never hard-coded) and
// UplinkTracker lifecycle (progress, anticipation, break, depart/arrive, enemy fog-vanish, death break).
#include "client/game/uplinkState.h"
#include "base/test.h"
#include "bots/builds.h"
#include "client/game/uplink.h"
#include "client/programs/model.h"
#include "sim/programs/types.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Ref<UplinkUnitSample> sample(base::JsonObject overrides = {}) {
  const base::JsonObject fields{
      {"id", 1}, {"figureId", "sudo"}, {"teamColor", 0xff4f9a}, {"enemy", false},       {"own", true}, {"alive", true}, {"x", 110},
      {"y", 26}, {"channeling", true}, {"totalSeconds", 5},     {"remainingSeconds", 5}};
  fields.assign(overrides);
  return base::castJson<base::Ref<UplinkUnitSample>>(fields);
}

CL_TEST("channelDurationSeconds reads exact rules channel length (never hard-coded)") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.uplink = true}));
  const auto book = base::create<ProgramBook>(s->ctx->balance);
  test::equal(channelDurationSeconds(book->uplink), 4);
  const auto fastRecall = base::deepClone(bots::UPLINK());
  fastRecall->id = "fast-recall";
  fastRecall->root.asObject().set("seconds", 2.5);
  test::equal(channelDurationSeconds(book->info(base::toJson(fastRecall))), 2.5);
  test::equal(channelDurationSeconds(base::none), 0);
}

CL_TEST("UplinkTracker: progress and anticipation follow rule duration, and teleport emits depart + arrive bursts") {
  const auto tr = base::create<UplinkTracker>();
  const auto t0 = tr->update(1.0, {sample({{"totalSeconds", 4}, {"remainingSeconds", 4}})});
  test::deepEqual(t0.map([&](base::Ref<UplinkTransition> e) { return base::str(e->kind); }), base::Array<std::string>{"start"});
  test::equal(tr->channels[0]->active, true);
  test::equal(tr->channels[0]->progress, 0);
  test::equal(tr->channels[0]->anticipation, 0);

  // Mid-channel: progress is exact fraction from rules.
  tr->update(3.0, {sample({{"totalSeconds", 4}, {"remainingSeconds", 2}})});
  test::ok(base::abs(tr->channels[0]->progress - 0.5) < 1e-6);
  test::equal(tr->channels[0]->anticipation, 0);

  // Final anticipation window before snap.
  const double win = uplinkAnticipationWindow(4);
  tr->update(4.8, {sample({{"totalSeconds", 4}, {"remainingSeconds", win * 0.5}})});
  test::ok(base::abs(tr->channels[0]->anticipation - 0.5) < 1e-6);

  // Completed teleport from lane (110, 26) to base (18, 75).
  const auto done = tr->update(5.0, {sample({{"x", 18}, {"y", 75}, {"channeling", false}, {"remainingSeconds", 0}})});
  test::deepEqual(done.map([&](base::Ref<UplinkTransition> e) { return base::JsonArray{base::str(e->kind), e->x, e->y}; }),
                  base::Array<base::JsonArray>{{"depart", 110, 26}, {"arrive", 18, 75}});
  test::equal(tr->channels[0]->active, false);
  const auto activeBursts =
      tr->bursts.filter([&](base::Ref<UplinkBurst> b) { return b->active; }).map([&](base::Ref<UplinkBurst> b) { return base::str(b->kind); }).sort();
  test::deepEqual(activeBursts, base::Array<std::string>{"arrive", "depart"});

  // Bursts expire cleanly with zero leaks.
  tr->update(6.0, {sample({{"x", 18}, {"y", 75}, {"channeling", false}})});
  test::equal(tr->bursts.filter([&](base::Ref<UplinkBurst> b) { return b->active; }).length(), 0);
}

CL_TEST("UplinkTracker: interrupt/cancel emits break burst; enemy fog vanish near completion emits depart only") {
  const auto tr = base::create<UplinkTracker>();
  // Own Uplink interrupted at 40% progress while still standing at lane spot.
  tr->update(1.0, {sample({{"remainingSeconds", 5}})});
  tr->update(3.0, {sample({{"remainingSeconds", 3}})});
  const auto brk = tr->update(3.1, {sample({{"channeling", false}, {"broken", true}, {"remainingSeconds", 2.9}})});
  test::deepEqual(brk.map([&](base::Ref<UplinkTransition> e) { return base::str(e->kind); }), base::Array<std::string>{"break"});
  const auto b0 = tr->bursts.find([&](base::Ref<UplinkBurst> b) { return b->active; });
  test::ok(b0 && (*b0)->kind == UplinkBurstKind::break_ && base::abs((*b0)->progressAtEnd - 0.4) < 1e-6);

  // Enemy completes Uplink and vanishes into fog of war near remainingSeconds = 0 -> depart burst where they stood, no arrive leak!
  tr->update(10.0, {sample({{"id", 9}, {"enemy", true}, {"own", false}, {"x", 130}, {"y", 26}, {"remainingSeconds", 5}})});
  tr->update(14.8, {sample({{"id", 9}, {"enemy", true}, {"own", false}, {"x", 130}, {"y", 26}, {"remainingSeconds", 0.15}})});
  const auto fogDepart = tr->update(15.0, {});
  test::deepEqual(fogDepart.map([&](base::Ref<UplinkTransition> e) { return base::JsonArray{base::str(e->kind), e->x, e->y}; }),
                  base::Array<base::JsonArray>{{"depart", 130, 26}});

  // Enemy lost to fog mid-channel (3.5 s left) does NOT falsely emit depart or break.
  tr->update(20.0, {sample({{"id", 10}, {"enemy", true}, {"own", false}, {"x", 135}, {"y", 26}, {"remainingSeconds", 3.5}})});
  test::deepEqual(tr->update(20.1, {}), base::Array<base::Ref<UplinkTransition>>{});

  // Enemy killed mid-channel (noteDeath) emits break at their spot.
  tr->update(25.0, {sample({{"id", 11}, {"enemy", true}, {"own", false}, {"x", 140}, {"y", 26}, {"remainingSeconds", 3.0}})});
  tr->noteDeath(11);
  test::deepEqual(tr->update(25.1, {}).map([&](base::Ref<UplinkTransition> e) { return base::str(e->kind); }), base::Array<std::string>{"break"});
}

}  // namespace cl::client
