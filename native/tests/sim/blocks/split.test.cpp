// Tests for del.split: extra homing bolts around the primary hit target, proc coefficient rule and pricing.
#include "base/test.h"
#include "sim/programs/types.h"
#include "sim/systems/drones.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Ref<ProgramDef> splitFire(double count = 2, double spread = 4, double share = 0.5, double proc = 0, base::Record<base::Json> extra = {});

static base::Ref<ProgramDef> splitFire(double count, double spread, double share, double proc, base::Record<base::Json> extra) {
  const base::JsonObject split{
      {"block", "del.split"},
      {"count", count},
      {"spread", spread},
      {"share", share},
      {"speed", 0},
      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", base::JsonObject{{"weaponPower", 1}}}}}}};
  split.assign(extra);
  return base::make<ProgramDef>({.id = "split",
                                 .proc = proc,
                                 .root = base::JsonObject{{"block", "act.passive"},
                                                          {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                                                       {"chain", 0},
                                                                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                                       {"effects", base::JsonArray{split}}}}}});
}

CL_TEST("del.split resolver: sends bolts to up to count nearest enemies within spread at share damage and respects proc") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto near1 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 2, b->y);
  const auto near2 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 3.5, b->y);
  const auto far = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 8, b->y);
  for (const auto& d : base::Array<base::Ref<Entity>>{near1, near2, far}) d->speed = 0;
  place(s, near1, b->x + 2, b->y);
  place(s, near2, b->x + 3.5, b->y);
  place(s, far, b->x + 8, b->y);
  const auto bonus = base::make<ProgramDef>(
      {.id = "onhit",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                             {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"type", "override"}, {"amount", 10}}}}}}}});
  // proc = 0.5 means every second split bolt triggers the other on-hit Daemon once; chain = 0 prevents self-reentry.
  equip(s, A, {splitFire(2, 4, 0.5, 0.5), bonus});
  const double hp1 = near1->hp;
  const double hp2 = near2->hp;
  const double hpFar = far->hp;
  orderAttack(s, A, b);
  run(s, 15);
  // Primary took basic attack + 10 Override from bonus. Near1 and Near2 each took 50% of 50 = 25 Kinetic (0 plating on Drones).
  // One of the two split bolts reached procAcc = 1.0 (0.5 + 0.5) and added +10 Override from bonus.
  const double dmg1 = hp1 - near1->hp;
  const double dmg2 = hp2 - near2->hp;
  test::ok(dmg1 > 20 && dmg2 > 20, base::cat("both nearby targets hit: ", dmg1, ", ", dmg2));
  test::ok(base::abs(dmg1 + dmg2 - 60) < 1e-6, base::cat("25 + 25 + 10 proc damage = 60, got ", dmg1 + dmg2));
  test::equal(far->hp, hpFar, "enemy outside spread is untouched");

  // Count = 1 hits only the nearest secondary target.
  const auto s2 = duel(5);
  const auto b2 = operative(s2, B);
  const auto close = createDrone(s2->ctx, s2->world, 1, 0, DroneType::melee, b2->x + 1.5, b2->y);
  const auto further = createDrone(s2->ctx, s2->world, 1, 0, DroneType::melee, b2->x + 3, b2->y);
  close->speed = 0;
  further->speed = 0;
  place(s2, close, b2->x + 1.5, b2->y);
  place(s2, further, b2->x + 3, b2->y);
  equip(s2, A, {splitFire(1, 4, 0.4, 0, {{"speed", 25}})});
  const double c0 = close->hp;
  const double f0 = further->hp;
  orderAttack(s2, A, b2);
  run(s2, 25);
  test::ok(c0 - close->hp > 15, "homing split bolt reaches nearest enemy");
  test::equal(further->hp, f0, "second enemy untouched when count is 1");
}

CL_TEST("del.split price: grows with count, spread, share, team size, weapon power and on-hit proc synergy") {
  const double base_ = total({base::toJson(splitFire(1, 3, 0.3, 0))});
  test::ok(total({base::toJson(splitFire(2, 3, 0.3, 0))}) > base_, "more targets costs more");
  test::ok(total({base::toJson(splitFire(1, 6, 0.3, 0))}) > base_, "wider spread costs more");
  test::ok(total({base::toJson(splitFire(1, 3, 0.6, 0))}) > base_, "larger damage share costs more");
  test::ok(
      total({base::toJson(splitFire(2, 4, 0.4, 0))}, {{"weapon", 5}}) - total({}, {{"weapon", 5}}) > total({base::toJson(splitFire(2, 4, 0.4, 0))}),
      "scales with Weapon Power");
  test::ok(total({base::toJson(splitFire(2, 4, 0.4, 0))}, {}, base::make<PriceOptions>({.teamSize = 4})) >
               total({base::toJson(splitFire(2, 4, 0.4, 0))}, {}, base::make<PriceOptions>({.teamSize = 1})),
           "worth more in 4v4 than 1v1");
  // Proc synergy with another on-hit Daemon costs extra in team fights.
  const base::JsonObject other{
      {"id", "burn"},
      {"root",
       base::JsonObject{{"block", "act.passive"},
                        {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}}}}}}};
  const double noProc = total({base::toJson(splitFire(2, 4, 0.4, 0)), other}, {}, base::make<PriceOptions>({.teamSize = 4}));
  const double withProc = total({base::toJson(splitFire(2, 4, 0.4, 0.5)), other}, {}, base::make<PriceOptions>({.teamSize = 4}));
  test::ok(withProc > noProc, base::cat("proc synergy raises price: ", withProc, " > ", noProc));
}

}  // namespace cl::sim
