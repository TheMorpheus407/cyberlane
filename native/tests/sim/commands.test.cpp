#include "sim/systems/commands.h"
#include "base/test.h"
#include "sim/systems/events.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

CL_TEST("commands: buffered on arrival, applied together at the next window boundary") {
  const auto s = scene(base::make<SceneOptions>({.windowTicks = 3}));
  const auto a = operative(s, 0);
  place(s, a, 20, 24);
  run(s, 1);
  send(s, 0, base::make<CommandMove>({.x = 40, .y = 24}));
  test::equal(s->world->commandBuffer.length(), 1);
  run(s, 2);
  test::equal(a->order, 0, "ticks 1 and 2: still buffered");
  test::equal(a->x, 20);
  run(s, 1);
  test::equal(a->order, 1, "applied at the boundary at tick 3");
  test::ok(a->x > 20);
  test::equal(s->world->commandBuffer.length(), 0);
}

CL_TEST("commands: the window length comes from the mode") {
  const auto s = scene(base::make<SceneOptions>({.windowTicks = 8}));
  const auto a = operative(s, 0);
  place(s, a, 20, 24);
  send(s, 0, base::make<CommandMove>({.x = 40, .y = 24}));
  run(s, 8);
  test::equal(a->x, 20, "a command of window 0 waits for the boundary at tick 8");
  run(s, 1);
  test::ok(a->x > 20);
  test::equal(currentWindow(s->ctx, s->world), 1);
}

CL_TEST("commands: envelopes carry seat, sequence number and window") {
  const auto s = scene();
  const auto first = submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "stop"}});
  const auto second = submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 2}});
  run(s, 4);
  const auto third = submitCommand(s->ctx, s->world, 2, base::JsonObject{{"type", "stop"}});
  test::deepEqual(first, base::make<CommandEnvelope>({.seat = 2, .seq = 0, .window = 0, .cmd = base::make<CommandStop>({})}));
  test::equal(second ? base::Json(second->seq) : base::Json{}, 1);
  test::deepEqual(base::JsonArray{third ? base::Json(third->seq) : base::Json{}, third ? base::Json(third->window) : base::Json{}},
                  base::Array<double>{2, 1});
}

CL_TEST("commands: one movement and one action per player and window, the later one replaces the earlier") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto enemy = operative(s, 2);
  place(s, a, 30, 24);
  place(s, enemy, 34, 24);
  send(s, 0, base::make<CommandMove>({.x = 20, .y = 24}));
  send(s, 0, base::make<CommandMove>({.x = 44, .y = 24}));
  runUntilApplied(s);
  run(s, 10);
  test::ok(a->x > 30, "the second move replaced the first");

  // A movement command and an action in the same window: both take effect, the action last.
  send(s, 0, base::make<CommandAttack>({.target = aliasFor(s, 0, enemy)}));
  send(s, 0, base::make<CommandMove>({.x = 20, .y = 24}));
  runUntilApplied(s);
  test::equal(a->order, 2);
  test::equal(a->targetId, enemy->id);
}

CL_TEST("commands: applied in seat order, whatever order they arrived in") {
  const auto s = scene();
  send(s, 3, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  send(s, 1, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  send(s, 2, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  send(s, 0, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  runUntilApplied(s);
  const auto seats = s->world->events.filter([&](SimEvent e) { return e.is<SimEventPurchase>(); }).map([&](SimEvent e) {
    return e.is<SimEventPurchase>() ? e.as<SimEventPurchase>()->seat : -1;
  });
  test::deepEqual(seats, base::Array<double>{0, 1, 2, 3});
}

CL_TEST("commands: malformed input is dropped and reported to the sender only") {
  const auto s = scene();
  test::equal(isWellFormed(base::JsonObject{{"type", "move"}, {"x", 1}, {"y", 2}}), true);
  for (const auto& bad :
       base::JsonArray{nullptr, 5, "move", base::JsonObject{}, base::JsonObject{{"type", "fly"}},
                       base::JsonObject{{"type", "move"}, {"x", "1"}, {"y", 2}}, base::JsonObject{{"type", "move"}, {"x", base::NaN}, {"y", 0}},
                       base::JsonObject{{"type", "move"}, {"x", base::Infinity}, {"y", 0}}, base::JsonObject{{"type", "attack"}},
                       base::JsonObject{{"type", "attack"}, {"target", 3}, {"allowOwn", "yes"}}, base::JsonObject{{"type", "commit"}}}) {
    test::equal(isWellFormed(bad), false, base::stringify(bad));
    test::equal(submitCommand(s->ctx, s->world, 0, bad), base::none);
  }
  test::equal(s->world->commandBuffer.length(), 0);
  test::ok(privateEvents(s, 0, "rejected").every([&](base::Record<base::Json> e) { return e["reason"] == "malformed"; }));
  test::equal(privateEvents(s, 1, "rejected").length(), 0);
  test::equal(submitCommand(s->ctx, s->world, 9, base::JsonObject{{"type", "stop"}}), base::none, "unknown seat");
}

CL_TEST("commands: a seat cannot flood the buffer") {
  const auto s = scene();
  double accepted = 0;
  for (double i = 0; i < 100; i++) {
    if (send(s, 0, base::make<CommandStop>({}))) accepted++;
  }
  test::equal(accepted, 16);
  test::equal(send(s, 1, base::make<CommandStop>({})), true, "other seats are unaffected");
}

CL_TEST("commands: rule checks happen when a command is applied") {
  const auto s = scene();
  const auto a = operative(s, 0);
  place(s, a, 40, 20);
  send(s, 0, base::make<CommandMove>({.x = 5, .y = 38}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "unreachable");
  send(s, 0, base::make<CommandAttack>({.target = 9999}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "notVisible");
  hit(s, a, 9999, operative(s, 2));
  run(s, 1);
  send(s, 0, base::make<CommandStop>({}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "dead");
}

CL_TEST("commands: stop ends the current order") {
  const auto s = scene();
  const auto a = operative(s, 0);
  place(s, a, 20, 24);
  send(s, 0, base::make<CommandMove>({.x = 60, .y = 24}));
  runUntilApplied(s);
  run(s, 20);
  send(s, 0, base::make<CommandStop>({}));
  runUntilApplied(s);
  const double x = a->x;
  run(s, 30);
  test::equal(a->x, x);
  test::equal(a->order, 0);
}

CL_TEST("commands: a recorded envelope can be fed back in its window, and only there") {
  const auto s = scene();
  const auto env = submitCommand(s->ctx, s->world, 1, base::JsonObject{{"type", "move"}, {"x", 30}, {"y", 22}});
  test::ok(env);
  const auto t = scene();
  resubmitEnvelope(t->ctx, t->world, *env);
  test::deepEqual(t->world->commandBuffer, base::Array<base::Ref<CommandEnvelope>>{*env});
  test::equal(t->world->players[1]->nextSeq, 1);
  run(t, 3);
  test::throws([&] { resubmitEnvelope(t->ctx, t->world, *env); }, "offered in window 1");
}

}  // namespace cl::sim
