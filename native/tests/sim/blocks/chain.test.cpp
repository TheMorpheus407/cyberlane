// Tests for del.chain: bouncing delivery across nearby unhit targets, falloff, and charged arc combo pricing.
#include "base/test.h"
#include "sim/programs/types.h"
#include "sim/systems/drones.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<ProgramDef> chainCast(double jumps = 3, double jumpRange = 5, double falloff = 1, base::Json amount = 60);
static base::Ref<ProgramDef> chargedArc(double jumps = 3, double jumpRange = 5, double metres = 50, double hits = 6, double damage = 50);

static base::Ref<ProgramDef> chainCast(double jumps, double jumpRange, double falloff, base::Json amount) {
  return active(
      "arc",
      {base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 8},
          {"effects", base::JsonArray{base::JsonObject{
                          {"block", "del.chain"},
                          {"jumps", jumps},
                          {"jumpRange", jumpRange},
                          {"falloff", falloff},
                          {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "override"}, {"amount", amount}}}}}}}}});
}

static base::Ref<ProgramDef> chargedArc(double jumps, double jumpRange, double metres, double hits, double damage) {
  return base::make<ProgramDef>(
      {.id = "chargedarc",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"charges",
            base::JsonObject{{"block", "act.charges"},
                             {"max", 1},
                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"},
                                                                          {"count", hits},
                                                                          {"classes", base::JsonArray{"enemyOperative", "enemyDrone", "neutral"}},
                                                                          {"with", "attack"}},
                                                         base::JsonObject{{"block", "rch.distance"}, {"metres", metres}}}}}},
           {"trigger",
            base::JsonObject{{"block", "trg.on_attack_hit"},
                             {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.chain"},
                                             {"jumps", jumps},
                                             {"jumpRange", jumpRange},
                                             {"falloff", 1},
                                             {"effects", base::JsonArray{base::JsonObject{
                                                             {"block", "dmg.direct"},
                                                             {"type", "tech"},
                                                             {"amount", base::JsonObject{{"flat", damage}, {"weaponPower", 0.25}}}}}}}}}}}}});
}

CL_TEST("del.chain resolver: hits primary and jumps to nearest unhit targets within jumpRange with falloff") {
  const auto s = duel(6);
  const auto b = operative(s, B);
  const auto d1 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 3, b->y);
  const auto d2 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 6, b->y);
  const auto d3 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 15, b->y);
  for (const auto& d : base::Array<base::Ref<Entity>>{d1, d2, d3}) d->speed = 0;
  place(s, d1, b->x + 3, b->y);
  place(s, d2, b->x + 6, b->y);
  place(s, d3, b->x + 15, b->y);
  equip(s, A, {chainCast(3, 4, 0.5, 80)});
  b->baseRegen = 0;
  b->regen = 0;
  const double b0 = b->hp;
  const double h1 = d1->hp;
  const double h2 = d2->hp;
  const double h3 = d3->hp;
  test::equal(cast(s, A, "arc", base::make<CastOptions>({.target = b}))->reason, base::none);
  run(s, 3);
  test::ok(base::abs(b0 - b->hp - 80) < 1e-6, "primary takes full 80");
  test::ok(base::abs(h1 - d1->hp - 40) < 1e-6, "first jump takes 80 * 0.5 = 40");
  test::ok(base::abs(h2 - d2->hp - 20) < 1e-6, "second jump from d1 reaches d2 at 80 * 0.25 = 20");
  test::equal(d3->hp, h3, "target beyond jumpRange is untouched");

  // Charged arc builds charge from walking and attacks, then fires chain on the next basic attack.
  const auto s2 = duel(5);
  const auto a2 = operative(s2, A);
  const auto b2 = operative(s2, B);
  const auto w1 = createDrone(s2->ctx, s2->world, 1, 0, DroneType::melee, b2->x + 2.5, b2->y);
  w1->speed = 0;
  place(s2, w1, b2->x + 2.5, b2->y);
  equip(s2, A, {chargedArc(2, 4, 20, 4, 60)});
  const auto ps = programState(s2, A, "chargedarc");
  ps->charges = 0;
  ps->fill = 0;
  // Walk > 20 m on its own feet to build a full charge.
  send(s2, A, base::make<CommandMove>({.x = a2->x - 12, .y = a2->y}));
  run(s2, 80);
  send(s2, A, base::make<CommandMove>({.x = b2->x - 4, .y = b2->y}));
  run(s2, 100);
  test::equal(ps->charges, 1, "walking filled one charge");
  const double w0 = w1->hp;
  orderAttack(s2, A, b2);
  run(s2, 15);
  test::equal(ps->charges, 0, "basic attack spent the charge");
  test::ok(w0 - w1->hp > 50, base::cat("charged arc jumped to adjacent Drone: dealt ", w0 - w1->hp));
}

CL_TEST("del.chain price: grows with jumps, jumpRange, falloff and charge rate") {
  const double base_ = total({base::toJson(chainCast(2, 4, 0.6, 60))});
  test::ok(total({base::toJson(chainCast(4, 4, 0.6, 60))}) > base_, "more jumps costs more");
  test::ok(total({base::toJson(chainCast(2, 8, 0.6, 60))}) > base_, "wider jumpRange costs more");
  test::ok(total({base::toJson(chainCast(2, 4, 1.0, 60))}) > base_, "higher falloff costs more");
  test::ok(total({base::toJson(chainCast(3, 5, 1.0, 60))}, {}, base::make<PriceOptions>({.teamSize = 4})) >
               total({base::toJson(chainCast(3, 5, 1.0, 60))}, {}, base::make<PriceOptions>({.teamSize = 1})),
           "worth more in 4v4");
  const double slowArc = total({base::toJson(chargedArc(3, 5, 80, 8, 50))});
  const double fastArc = total({base::toJson(chargedArc(3, 5, 40, 4, 50))});
  test::ok(fastArc > slowArc + 30, base::cat("faster charge rate costs more: ", fastArc, " > ", slowArc));
}

}  // namespace cl::sim
