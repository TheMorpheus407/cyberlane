// Recharge sources, triggers, stacks, recharge boosts, conditions and world objects: rch.time, rch.hit,
// rch.last_hit, rch.takedown, rch.damage_taken, rch.distance, rch.still, rch.cover, rch.catch,
// trg.on_attack_hit, trg.periodic, stk.stack, cd.reduce, cnd.hp, cnd.time_in_state, wld.zone, wld.trap.
#include "base/test.h"
#include "sim/context.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/systems/drones.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static bool near(double a, double b, double eps = 1e-6);
static base::Json fedBy(base::JsonObject source, double max = 3);
static double ratePerMinute(base::JsonObject source, base::Record<double> augments = {});
static base::Ref<Entity> drone(base::Ref<Scene> s, double team, double x, double y, double hp = 300);
static base::Json DISC(double count, double seconds = 20);
static base::Json ON_HIT(base::JsonObject extra = {}, base::Opt<base::JsonArray> effects = base::none, double proc = 0);

static bool near(double a, double b, double eps) {
  return base::abs(a - b) <= eps;
}

/** A Program that recharges only through the given source (no time), to observe that source alone. */
static base::Json fedBy(base::JsonObject source, double max) {
  return base::JsonObject{
      {"id", "p"},
      {"root", base::JsonObject{
                   {"block", "act.active"},
                   {"charges", base::JsonObject{{"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{source}}}},
                   {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}}}}}};
}

static double ratePerMinute(base::JsonObject source, base::Record<double> augments) {
  return price({fedBy(source)}, augments)->programs[0]->usesPerMinute;
}

static base::Ref<Entity> drone(base::Ref<Scene> s, double team, double x, double y, double hp) {
  const auto d = createDrone(s->ctx, s->world, team, 0, DroneType::melee, x, y);
  d->baseSpeed = 0;
  d->speed = 0;
  d->atkDamage = 0;
  d->baseAtkDamage = 0;
  d->hp = hp;
  place(s, d, x, y);
  return d;
}

// ---- recharge sources -------------------------------------------------------------------------------------------

CL_TEST("rch.time resolver: a charge every so many seconds, also while dead") {
  const auto s = duel();
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(fedBy(base::JsonObject{{"block", "rch.time"}, {"seconds", 2}}))}, {}, false);
  const auto ps = programState(s, A, "p");
  run(s, 59);
  test::equal(ps->charges, 0);
  run(s, 2);
  test::equal(ps->charges, 1);
  hit(s, operative(s, A), 9999, operative(s, B));
  run(s, 60);
  test::equal(operative(s, A)->alive, false);
  test::equal(ps->charges, 2, "time runs on while dead");
}

CL_TEST("rch.time price: time is the most expensive source") {
  // The same nominal rate, one charge per 6 s, from different sources.
  const double time = ratePerMinute(base::JsonObject{{"block", "rch.time"}, {"seconds", 6}});
  test::equal(time, 10);
  const base::Array<double> others = {
      ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 6}, {"classes", base::JsonArray{"enemyOperative"}}}),
      ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 6}, {"classes", base::JsonArray{"enemyDrone"}}}),
      ratePerMinute(base::JsonObject{{"block", "rch.distance"}, {"metres", 30}}),
      ratePerMinute(base::JsonObject{{"block", "rch.still"}, {"seconds", 6}}),
      ratePerMinute(base::JsonObject{{"block", "rch.cover"}, {"seconds", 6}}),
  };
  for (const auto& r : others) test::ok(r < time, base::cat("every other source delivers less than time at the same nominal rate: ", r));
  test::ok(total({fedBy(base::JsonObject{{"block", "rch.time"}, {"seconds", 6}})}) >
           total({fedBy(base::JsonObject{{"block", "rch.still"}, {"seconds", 6}})}));
}

CL_TEST("rch.hit resolver: counts direct hits on the named classes, by attacks, Programs or both; pulses do not count") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto d = drone(s, 1, 39, 19);
  const auto own = drone(s, 0, 34, 19);
  const auto prog = [&](std::string id, base::JsonObject source, base::Json effect = HIT_50()) -> base::Json {
    return base::JsonObject{
        {"id", id},
        {"root", base::JsonObject{
                     {"block", "act.active"},
                     {"charges", base::JsonObject{{"block", "act.charges"}, {"max", 5}, {"sources", base::JsonArray{source}}}},
                     {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{effect}}}}}}}};
  };
  equip(s, A,
        {base::castJson<base::Ref<ProgramDef>>(prog("ops", base::JsonObject{{"block", "rch.hit"}, {"count", 2}})),
         base::castJson<base::Ref<ProgramDef>>(
             prog("drones",
                  base::JsonObject{{"block", "rch.hit"}, {"count", 1}, {"classes", base::JsonArray{"enemyDrone", "ownDrone"}}, {"with", "attack"}})),
         base::castJson<base::Ref<ProgramDef>>(prog("spell", base::JsonObject{{"block", "rch.hit"}, {"count", 1}, {"with", "program"}},
                                                    base::JsonObject{{"block", "dmg.dot"}, {"amount", 10}, {"seconds", 2}})),
         base::castJson<base::Ref<ProgramDef>>(prog("timed", base::JsonObject{{"block", "rch.time"}, {"seconds", 5}}))},
        {}, false);
  const auto state = [&](std::string id) {
    return programState(s, A, id)->charges + programState(s, A, id)->fill;
  };
  hit(s, b, 1, operative(s, A));
  test::deepEqual(base::Array<double>{state("ops"), state("drones"), state("spell")}, base::Array<double>{0.5, 0, 0},
                  "an attack on an Operative: half a charge for the first only");
  hit(s, d, 1, operative(s, A));
  hit(s, own, 1, operative(s, A));
  test::deepEqual(base::Array<double>{state("ops"), state("drones")}, base::Array<double>{0.5, 2}, "attacks on an enemy and on an own Drone");
  // Structural rule (Feedback): a Program that recharges from Program hits (`ops`) never recharges itself or another such Program (`spell`).
  programState(s, A, "ops")->charges = 1;
  programState(s, A, "ops")->fill = 0;
  cast(s, A, "ops", base::make<CastOptions>({.target = b}));
  test::deepEqual(base::Array<double>{state("ops"), state("spell")}, base::Array<double>{0, 0},
                  "rch.hit(any|program) hits do not self-recharge or ping-pong");
  // A normal time-recharged Program (`timed`) DOES recharge both `ops` (any) and `spell` (program); DoT pulses count for nothing.
  programState(s, A, "timed")->charges = 1;
  cast(s, A, "timed", base::make<CastOptions>({.target = b}));
  test::deepEqual(base::Array<double>{state("ops"), state("spell")}, base::Array<double>{0.5, 1},
                  "direct hit of a non-hit-recharging Program fills ops and spell");
  cast(s, A, "spell", base::make<CastOptions>({.target = b}), 80);
  test::deepEqual(base::Array<double>{state("ops"), state("spell")}, base::Array<double>{0.5, 0}, "the pulses of the damage over time were not hits");
}

CL_TEST("rch.hit price: the rate follows the purchased fire rate and how deniable the class is") {
  const double op =
      ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "attack"}});
  const double dr =
      ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyDrone"}}, {"with", "attack"}});
  const double both = ratePerMinute(
      base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}}, {"with", "attack"}});
  test::ok(op < dr && dr < both, "Drones are easier to find than Operatives; both are easier still");
  test::ok(
      near(ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative"}}, {"with", "attack"}},
                         {{"fireRate", 10}}),
           op * 2, 0.01),
      "twice the attacks, twice the charges");
  // Program hits count on top, at the most a build reaches per minute; they do not follow the fire rate.
  const double any = ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative"}}});
  test::ok(any > op && near(ratePerMinute(base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative"}}},
                                          {{"fireRate", 10}}) -
                                any,
                            op, 0.01));
}

CL_TEST("rch.last_hit resolver: killing blows on the named classes; a deny is a last hit on an own Drone") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  equip(s, A,
        {base::castJson<base::Ref<ProgramDef>>(
            fedBy(base::JsonObject{{"block", "rch.last_hit"}, {"count", 2}, {"classes", base::JsonArray{"enemyDrone"}}}))},
        {}, false);
  const auto ps = programState(s, A, "p");
  hit(s, drone(s, 1, 39, 19, 10), 50, a);
  run(s, 1);
  test::equal(ps->fill, 0.5);
  hit(s, drone(s, 0, 34, 19, 10), 50, a);
  run(s, 1);
  test::equal(ps->fill, 0.5, "an own Drone is another class");
  hit(s, drone(s, 1, 39, 19, 10), 50, a);
  run(s, 1);
  test::equal(ps->charges, 1);
}

CL_TEST("rch.last_hit price: the rate is bounded by the Drones a lane delivers") {
  // 6 Drones per wave and a siege Drone every third wave, every 30 s: 12.67 per minute; 70 % can be had
  // (measured: 8.7 last hits per minute at the 90th percentile on a solo lane).
  test::ok(near(ratePerMinute(base::JsonObject{{"block", "rch.last_hit"}, {"count", 1}, {"classes", base::JsonArray{"enemyDrone"}}}), 12.6667 * 0.7,
                0.01));
  test::ok(ratePerMinute(base::JsonObject{{"block", "rch.last_hit"}, {"count", 1}, {"classes", base::JsonArray{"enemyOperative"}}}) < 1);
}

CL_TEST("rch.takedown resolver: kills and assists on enemy Operatives") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(fedBy(base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}))}, {}, false);
  equip(s, 1, {base::castJson<base::Ref<ProgramDef>>(fedBy(base::JsonObject{{"block", "rch.takedown"}, {"count", 2}}))}, {}, false);
  hit(s, b, 10, operative(s, 1));
  hit(s, b, 9999, operative(s, A));
  run(s, 1);
  test::equal(programState(s, A, "p")->charges, 1, "the kill");
  test::equal(programState(s, 1, "p")->fill, 0.5, "the assist counts as well");
}

CL_TEST("rch.takedown price: takedowns are rare and deniable, so the source is cheap") {
  test::ok(ratePerMinute(base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}) < 1);
  test::ok(total({fedBy(base::JsonObject{{"block", "rch.takedown"}, {"count", 1}})}) <
           total({fedBy(base::JsonObject{{"block", "rch.time"}, {"seconds", 30}})}));
}

CL_TEST("rch.damage_taken resolver: actual Integrity lost to the named classes (excludes shield absorption)") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  equip(s, A,
        {base::castJson<base::Ref<ProgramDef>>(
            fedBy(base::JsonObject{{"block", "rch.damage_taken"}, {"amount", 200}, {"classes", base::JsonArray{"enemyOperative"}}}))},
        {}, false);
  const auto ps = programState(s, A, "p");
  hit(s, a, 100, operative(s, B));
  test::equal(ps->fill, 0.5);
  hit(s, a, 100, drone(s, 1, 38, 19));
  test::equal(ps->fill, 0.5, "a Drone is another class");
  hit(s, a, 120, operative(s, B), DamageType::kinetic);
  test::equal(ps->charges, 1, "100 after Plating: the charge is complete");
}

CL_TEST("rch.damage_taken price: the rate follows the Integrity the build can lose") {
  const double base_ = ratePerMinute(base::JsonObject{{"block", "rch.damage_taken"}, {"amount", 300}});
  test::ok(near(ratePerMinute(base::JsonObject{{"block", "rch.damage_taken"}, {"amount", 300}}, {{"integrity", 4}}), base_ * 2, 0.01));
}

CL_TEST("rch.distance resolver: metres walked on its own feet; a dash does not count") {
  const auto s = duel(8);
  equip(s, A,
        {base::castJson<base::Ref<ProgramDef>>(fedBy(base::JsonObject{{"block", "rch.distance"}, {"metres", 10}})),
         active("dash", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 8}}})},
        {}, false);
  const auto ps = programState(s, A, "p");
  send(s, A, base::make<CommandMove>({.x = 48, .y = 17}));
  run(s, 3 + 36);
  test::ok(near(ps->fill, 0.6, 0.03), base::cat("6 m at 5 m/s: ", ps->fill));
  send(s, A, base::make<CommandStop>({}));
  run(s, 6);
  const double before = ps->fill;
  programState(s, A, "dash")->charges = 1;
  cast(s, A, "dash", base::make<CastOptions>({.x = 20, .y = 17}), 12);
  test::equal(ps->fill, before, "the dash moved it 8 m and counted for nothing");
}

CL_TEST("rch.distance price: the rate follows the purchased speed") {
  const double base_ = ratePerMinute(base::JsonObject{{"block", "rch.distance"}, {"metres", 50}});
  test::ok(near(base_, (5 * 60 * 0.8) / 50, 0.01));
  test::ok(ratePerMinute(base::JsonObject{{"block", "rch.distance"}, {"metres", 50}}, {{"mobility", 4}}) > base_ * 1.15);
}

CL_TEST("rch.still resolver: seconds without moving; moving stops the clock") {
  const auto s = duel(8);
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(fedBy(base::JsonObject{{"block", "rch.still"}, {"seconds", 2}}))}, {}, false);
  const auto ps = programState(s, A, "p");
  run(s, 30);
  test::ok(near(ps->fill, 0.5, 0.02));
  send(s, A, base::make<CommandMove>({.x = 46, .y = 17}));
  run(s, 3);
  const double fill = ps->fill;
  run(s, 20);
  test::ok(near(ps->fill, fill, 0.02), "no progress while walking");
}

CL_TEST("rch.still price: standing still is dangerous and deniable, so it is cheap") {
  test::ok(near(ratePerMinute(base::JsonObject{{"block", "rch.still"}, {"seconds", 6}}), 10 * 0.45, 0.01));
}

CL_TEST("rch.cover resolver: seconds spent inside a cover patch") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(fedBy(base::JsonObject{{"block", "rch.cover"}, {"seconds", 2}}))}, {}, false);
  const auto ps = programState(s, A, "p");
  run(s, 30);
  test::equal(ps->fill, 0, "in the open");
  place(s, a, 40, 24);
  run(s, 30);
  test::ok(near(ps->fill, 0.5, 0.02), "in cover");
}

CL_TEST("rch.cover price: cover is scarce, so the source is the cheapest of the timed ones") {
  test::ok(ratePerMinute(base::JsonObject{{"block", "rch.cover"}, {"seconds", 6}}) <
           ratePerMinute(base::JsonObject{{"block", "rch.still"}, {"seconds", 6}}));
}

static base::Json DISC(double count, double seconds) {
  return base::JsonObject{
      {"id", "p"},
      {"root",
       base::JsonObject{{"block", "act.active"},
                        {"charges", base::JsonObject{{"block", "act.charges"},
                                                     {"max", 1},
                                                     {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}},
                                                                                 base::JsonObject{{"block", "rch.catch"}, {"count", count}}}}}},
                        {"do", base::JsonArray{base::JsonObject{{"block", "del.line"},
                                                                {"range", 8},
                                                                {"width", 1},
                                                                {"speed", 20},
                                                                {"hit", base::JsonObject{{"block", "hit.return"}}},
                                                                {"onHit", base::JsonArray{HIT_50()}}}}}}}};
}

CL_TEST("rch.catch resolver: catching the own returning shot recharges; a shot whose owner died is lost") {
  const auto s = duel(6);
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(DISC(2))});
  const auto ps = programState(s, A, "p");
  cast(s, A, "p", base::make<CastOptions>({.x = 60, .y = 17}), 40);
  test::ok(ps->fill >= 0.5 && ps->fill < 0.6, base::cat("half a charge from the catch, a little from time: ", ps->fill));
  recharge(s, A);
  cast(s, A, "p", base::make<CastOptions>({.x = 60, .y = 17}), 5);
  hit(s, operative(s, A), 9999, operative(s, B));
  run(s, 40);
  test::ok(ps->fill < 0.1, "no catch");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile; }).length(), 0);
  test::match(errorsOf(fedBy(base::JsonObject{{"block", "rch.catch"}})).join("\n"), "never gets its first charge|no returning shot");
}

CL_TEST("rch.catch price: catching feeds on the Program's own uses and raises its rate, up to one use per round trip") {
  const auto root = DISC(1)["root"].asObject().clone();
  root.set("charges",
           base::JsonObject{{"block", "act.charges"}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}}});
  const double plain = price({base::JsonObject{{"id", "p"}, {"root", root}}})->programs[0]->usesPerMinute;
  const double two = price({DISC(2)})->programs[0]->usesPerMinute;
  const double one = price({DISC(1)})->programs[0]->usesPerMinute;
  test::equal(plain, 3);
  test::ok(near(two, 3 / (1 - 0.4), 0.01), "every use brings back 0.8 / 2 of a charge");
  // Count 1: 0.8 of a charge per use; five times the rate, still far below the cap of one use per round trip.
  test::ok(near(one, 15, 0.01) && one < 60 / (2 * 8 / 20.0 + 0.1));
}

// ---- triggers ---------------------------------------------------------------------------------------------------

static base::Json ON_HIT(base::JsonObject extra, base::Opt<base::JsonArray> effects, double proc) {
  if (!effects.has()) effects = base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}};
  const auto trigger = base::JsonObject{{"block", "trg.on_attack_hit"}, {"effects", *effects}};
  trigger.assign(extra);
  return base::JsonObject{{"id", "spark"}, {"proc", proc}, {"root", base::JsonObject{{"block", "act.passive"}, {"trigger", trigger}}}};
}

CL_TEST("trg.on_attack_hit resolver: fires when a basic attack lands, on every n-th hit if asked, without any dice") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(ON_HIT(base::JsonObject{{"every", 3}}))});
  double procs = 0;
  for (double i = 0; i < 9; i++) {
    hit(s, b, 1, a);
    procs +=
        runLog(s, 2).filter([&](SimEvent e) { return e.is<SimEventDamage>() && e.as<SimEventDamage>()->instance->programId == "spark"; }).length();
  }
  test::equal(procs, 3, "exactly every third hit");
  // The effect resolves in the Program phase of the tick after the hit, as a Daemon's damage.
  hit(s, b, 1, a);
  hit(s, b, 1, a);
  hit(s, b, 1, a);
  const auto log = runLog(s, 2).filter([&](SimEvent e) { return e.is<SimEventDamage>() && e.as<SimEventDamage>()->instance->programId == "spark"; });
  test::equal(log.length(), 1);
  test::equal(log[0].is<SimEventDamage>() ? base::Json(base::str(log[0].as<SimEventDamage>()->instance->sourceKind)) : base::Json(false),
              base::Json("daemon"));
}

CL_TEST("trg.on_attack_hit resolver: Program hits trigger it in proportion to their proc coefficient; a self-trigger needs a finite chain") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto spark = ON_HIT();
  const auto zap = [&](double proc) {
    const auto result =
        base::make<ProgramDef>(*targeted("zap", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 1}, {"type", "override"}}}));
    result->proc = proc;
    return base::toJson(result);
  };
  const auto procs = [&](double proc, double casts) {
    equip(s, A, {base::castJson<base::Ref<ProgramDef>>(spark), base::castJson<base::Ref<ProgramDef>>(zap(proc))});
    double n = 0;
    for (double i = 0; i < casts; i++) {
      recharge(s, A);
      n += cast(s, A, "zap", base::make<CastOptions>({.target = b}), 2)
               ->log.filter([&](SimEvent e) { return e.is<SimEventDamage>() && e.as<SimEventDamage>()->instance->programId == "spark"; })
               .length();
    }
    return n;
  };
  test::equal(procs(0, 4), 0, "proc 0: never");
  test::equal(procs(1, 4), 4, "proc 1: every hit");
  test::equal(procs(0.5, 6), 3, "proc 0.5: every second hit, exactly");
  // A Daemon whose own damage carries a proc coefficient can trigger itself. The cycle is a matter of the
  // build, so it is the transaction that refuses it.
  const auto loop = ON_HIT({}, base::none, 1);
  test::deepEqual(errorsOf(loop), base::Array<std::string>{}, "the Program alone is well-formed");
  const auto s2 = scene();
  const auto q = commitBuild(s2->ctx, s2->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{loop}}});
  test::equal(q->reason, "invalidProgram");
  test::match(q->errors.join("\n"), R"(can trigger itself.*finite "chain" count)");
  // With chain 2 it is legal and re-enters exactly twice per causal chain.
  const auto s3 = duel(5);
  equip(s3, A, {base::castJson<base::Ref<ProgramDef>>(ON_HIT(base::JsonObject{{"chain", 2}}, base::none, 1))});
  hit(s3, operative(s3, B), 1, operative(s3, A));
  const auto chained =
      runLog(s3, 10).filter([&](SimEvent e) { return e.is<SimEventDamage>() && e.as<SimEventDamage>()->instance->programId == "spark"; });
  test::equal(chained.length(), 3, "the first firing and two re-entries, then the chain ends");
}

CL_TEST("trg.on_attack_hit price: follows the purchased fire rate; Program hits with a proc coefficient cost extra") {
  const double base_ = total({ON_HIT()});
  test::ok(total({ON_HIT()}, {{"fireRate", 10}}) - total({}, {{"fireRate", 10}}) > base_ * 1.8, "twice the attacks, twice the Daemon");
  test::ok(total({ON_HIT(base::JsonObject{{"every", 3}})}) < base_ * 0.5);
  const auto zap = [&](double proc) {
    const auto result = base::make<ProgramDef>(*targeted("zap", {HIT_50()}));
    result->proc = proc;
    return base::toJson(result);
  };
  // Compared before the burst term: both Programs deal damage on Operatives, and the burst term reads their sum
  // squared, so together they cost more than apart whatever the proc coefficient.
  const double apartOne = withoutBurst({ON_HIT()}) + withoutBurst({zap(1)});
  const double apartZero = withoutBurst({ON_HIT()}) + withoutBurst({zap(0)});
  test::ok(withoutBurst({ON_HIT(), zap(1)}) > apartOne + 20, "on-hit synergy");
  test::ok(base::abs(withoutBurst({ON_HIT(), zap(0)}) - apartZero) <= 1, "proc 0: no synergy, no extra");
}

CL_TEST("trg.periodic resolver: fires on its interval while the owner lives") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const base::Json pulse = base::JsonObject{
      {"id", "pulse"},
      {"root",
       base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{
                {"block", "trg.periodic"},
                {"seconds", 1},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "del.nova"},
                                {"radius", 8},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}}}}}}}};
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(pulse)});
  test::equal(totalDamage(runLog(s, 95), b), 30, "three pulses in three seconds");
  hit(s, operative(s, A), 9999, b);
  test::equal(totalDamage(runLog(s, 90), b), 0, "not while dead");
  test::match(
      errorsOf(base::JsonObject{{"id", "x"},
                                {"root", base::JsonObject{{"block", "act.passive"},
                                                          {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                                                                       {"seconds", 1},
                                                                                       {"effects", base::JsonArray{base::JsonObject{
                                                                                                       {"block", "del.line"},
                                                                                                       {"range", 5},
                                                                                                       {"width", 1},
                                                                                                       {"speed", 10},
                                                                                                       {"onHit", base::JsonArray{HIT_50()}}}}}}}}}})
          .join("\n"),
      "needs an aim");
}

CL_TEST("trg.periodic price: a shorter interval costs more") {
  const auto pulse = [&](double seconds) -> base::Json {
    return base::JsonObject{
        {"id", "pulse"},
        {"root",
         base::JsonObject{
             {"block", "act.passive"},
             {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                          {"seconds", seconds},
                                          {"effects", base::JsonArray{base::JsonObject{
                                                          {"block", "del.nova"}, {"radius", 4}, {"effects", base::JsonArray{HIT_50()}}}}}}}}}};
  };
  // Twice the pulses, twice the plain value; the burst term on top grows with the square of the damage per fight.
  test::ok(near(withoutBurst({pulse(2)}) / withoutBurst({pulse(4)}), 2, 0.05));
  test::ok(total({pulse(2)}) > 2 * total({pulse(4)}));
}

// ---- stacks -----------------------------------------------------------------------------------------------------

CL_TEST("stk.stack resolver: stacks add up, decay, reach a threshold, and can be consumed by another Program") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto mark =
      targeted("mark", base::JsonArray{base::JsonObject{
                           {"block", "stk.stack"},
                           {"key", "bolt"},
                           {"seconds", 3},
                           {"threshold", 3},
                           {"onThreshold", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}});
  const auto spear = targeted("spear", base::JsonArray{base::JsonObject{{"block", "stk.stack"}, {"key", "spear"}, {"seconds", 3}, {"max", 5}}});
  const auto rend = targeted(
      "rend", base::JsonArray{base::JsonObject{
                  {"block", "stk.stack"},
                  {"key", "spear"},
                  {"op", "consume"},
                  {"max", 3},
                  {"onConsume", base::JsonArray{base::JsonObject{
                                    {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 10}, {"perStack", 20}}}, {"type", "override"}}}}}});
  equip(s, A, {mark, spear, rend});
  const auto use = [&](std::string id) {
    recharge(s, A);
    return totalDamage(cast(s, A, id, base::make<CastOptions>({.target = b}))->log, b);
  };
  test::deepEqual(base::Array<double>{use("mark"), use("mark"), use("mark")}, base::Array<double>{0, 0, 100},
                  "the third stack reaches the threshold");
  test::equal(b->statusCount, 0, "and the stacks are consumed");
  use("mark");
  run(s, 100);
  test::equal(use("mark"), 0);
  test::equal(use("mark"), 0, "the first stack had decayed: this was the second, not the third");
  test::equal(use("rend"), 0, "nothing to consume: nothing happens");
  for (double i = 0; i < 5; i++) use("spear");
  test::equal(use("rend"), 10 + 3 * 20, "five spears, but the consumer cashes in at most three");
  test::equal(use("rend"), 0, "they are gone");
}

CL_TEST("stk.stack price: a threshold divides the price by the hits it takes; a consumer pays for its cap") {
  const auto payoff = base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}};
  // Compared before the burst term, which grows with the square of the damage per fight.
  const auto at = [&](double threshold) {
    return withoutBurst({base::toJson(
        targeted("m", base::JsonArray{base::JsonObject{
                          {"block", "stk.stack"}, {"key", "k"}, {"threshold", threshold}, {"onThreshold", base::JsonArray{payoff}}}}))});
  };
  test::ok(near(at(3) / at(1), 1.0 / 3, 0.03), "a third of the hits pay off");
  const auto rend = [&](double max) {
    return total({base::toJson(
        targeted("r", base::JsonArray{base::JsonObject{
                          {"block", "stk.stack"},
                          {"key", "k"},
                          {"op", "consume"},
                          {"max", max},
                          {"onConsume", base::JsonArray{base::JsonObject{
                                            {"block", "dmg.direct"}, {"amount", base::JsonObject{{"perStack", 20}}}, {"type", "override"}}}}}}))});
  };
  test::ok(rend(2) < rend(4) && rend(4) < rend(20), "a higher cap costs more");
}

CL_TEST("cd.reduce resolver: adds a share of a charge or seconds of time recharge to the Programs in scope") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto slow = [&](std::string id) -> base::Json {
    return base::JsonObject{
        {"id", id},
        {"root",
         base::JsonObject{
             {"block", "act.active"},
             {"charges",
              base::JsonObject{{"block", "act.charges"}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 100}}}}}},
             {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}}}}}};
  };
  const auto tick =
      active("tick",
             base::JsonArray{base::JsonObject{
                 {"block", "del.target_enemy"},
                 {"range", 10},
                 {"effects", base::JsonArray{HIT_50(), base::JsonObject{{"block", "cd.reduce"}, {"scope", "others"}, {"seconds", 25}},
                                             base::JsonObject{{"block", "cd.reduce"}, {"scope", "self"}, {"fill", 0.5}}}}}},
             base::JsonObject{{"charges", base::JsonObject{{"block", "act.charges"},
                                                           {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"}, {"count", 100}}}}}}});
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(slow("big")), tick}, {}, false);
  programState(s, A, "tick")->charges = 1;
  cast(s, A, "tick", base::make<CastOptions>({.target = b}), 1);
  test::ok(near(programState(s, A, "big")->fill, 0.25, 0.01), "25 of 100 seconds");
  test::ok(near(programState(s, A, "tick")->fill, 0.5, 0.001), "half a charge for itself (own hit never self-recharges rch.hit)");
}

CL_TEST("cd.reduce price: worth the extra uses of the Programs it reaches") {
  const base::Json big = base::JsonObject{
      {"id", "big"},
      {"root",
       base::JsonObject{
           {"block", "act.active"},
           {"charges",
            base::JsonObject{{"block", "act.charges"}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 60}}}}}},
           {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 10},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 400}}}}}}}}}};
  const auto poke = [&](bool reduce) {
    return base::toJson(
        targeted("poke", reduce ? base::JsonArray{HIT_50(), base::JsonObject{{"block", "cd.reduce"}, {"scope", "others"}, {"seconds", 5}}}
                                : base::JsonArray{HIT_50()}));
  };
  const double aloneExtra = total({poke(true)}) - total({poke(false)});
  const double pairedExtra = total({big, poke(true)}) - total({big, poke(false)});
  test::ok(aloneExtra > 0, "alone it still pays its baseline fee (accelerates innate Uplink)");
  test::ok(pairedExtra > aloneExtra + 50, "next to a strong Program it pays cross-Program synergy on top");
}

// ---- conditions -------------------------------------------------------------------------------------------------

CL_TEST("cnd.hp resolver: checked when it resolves, on the target or on the owner") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto finisher = targeted(
      "fin",
      base::JsonArray{base::JsonObject{{"block", "cnd.hp"},
                                       {"below", 0.5},
                                       {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}},
                                       {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}});
  const auto rage = targeted(
      "rage",
      base::JsonArray{base::JsonObject{{"block", "cnd.hp"},
                                       {"who", "self"},
                                       {"below", 0.3},
                                       {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 77}, {"type", "override"}}}}}});
  equip(s, A, {finisher, rage});
  test::equal(totalDamage(cast(s, A, "fin", base::make<CastOptions>({.target = b}))->log, b), 10);
  b->hp = 290;
  recharge(s, A);
  test::equal(totalDamage(cast(s, A, "fin", base::make<CastOptions>({.target = b}))->log, b), 100);
  test::equal(totalDamage(cast(s, A, "rage", base::make<CastOptions>({.target = b}))->log, b), 0);
  a->hp = 100;
  recharge(s, A);
  test::equal(totalDamage(cast(s, A, "rage", base::make<CastOptions>({.target = b}))->log, b), 77);
  test::match(
      errorsOf(base::toJson(targeted("x", base::JsonArray{base::JsonObject{{"block", "cnd.hp"}, {"then", base::JsonArray{HIT_50()}}}}))).join("\n"),
      R"(exactly one of "below" and "above")");
}

CL_TEST("cnd.hp price: a hit kept for a low target pays the threshold plus the execute share of the rest") {
  // Compared before the burst term and excluding the per-Program base fee (25).
  const double always = withoutBurst({base::toJson(targeted("z", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}))}) - 25;
  const double low =
      withoutBurst({base::toJson(targeted(
          "z", base::JsonArray{base::JsonObject{
                   {"block", "cnd.hp"}, {"below", 0.3}, {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}))}) -
      25;
  const double lower =
      withoutBurst({base::toJson(targeted(
          "z", base::JsonArray{base::JsonObject{
                   {"block", "cnd.hp"}, {"below", 0.25}, {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}))}) -
      25;
  // Balance round 3: perfect play waits for the threshold, and what lands then decides a kill.
  const double execute = DEFAULT_PRICING()->coefficients["executeShare"]->value;
  test::ok(near(low / always, 0.3 + execute * 0.7, 0.03), base::cat(low, " against ", always));
  test::ok(lower < low && low < always, "a step of the threshold still moves the price");
  // The owner's own Integrity is no execute: the condition holds as seldom as it says.
  const double self =
      withoutBurst({base::toJson(
          targeted("z", base::JsonArray{base::JsonObject{{"block", "cnd.hp"},
                                                         {"who", "self"},
                                                         {"below", 0.3},
                                                         {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}))}) -
      25;
  test::ok(near(self / always, 0.3, 0.03), base::cat(self, " against ", always));
}

CL_TEST("cnd.time_in_state resolver: true after the owner has gone undamaged, stood still or sat in cover for long enough") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto calm = [&](std::string state) {
    return targeted(
        base::toLowerCase(state),
        base::JsonArray{base::JsonObject{{"block", "cnd.time_in_state"},
                                         {"state", state},
                                         {"seconds", 2},
                                         {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}},
                                         {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 1}, {"type", "override"}}}}}});
  };
  equip(s, A, {calm("undamaged"), calm("still")});
  run(s, 70);
  test::equal(totalDamage(cast(s, A, "undamaged", base::make<CastOptions>({.target = b}))->log, b), 100);
  test::equal(totalDamage(cast(s, A, "still", base::make<CastOptions>({.target = b}))->log, b), 100);
  hit(s, a, 5, b);
  place(s, a, 37, 17);
  send(s, A, base::make<CommandMove>({.x = 36, .y = 17}));
  run(s, 12);
  recharge(s, A);
  test::equal(totalDamage(cast(s, A, "undamaged", base::make<CastOptions>({.target = b}))->log, b), 1, "hurt a moment ago");
  test::equal(totalDamage(cast(s, A, "still", base::make<CastOptions>({.target = b}))->log, b), 1, "walked a moment ago");
}

CL_TEST("cnd.time_in_state price: priced by how often the state holds") {
  const auto p = [&](std::string state) {
    return total({base::toJson(
        targeted("z", base::JsonArray{base::JsonObject{{"block", "cnd.time_in_state"},
                                                       {"state", state},
                                                       {"seconds", 2},
                                                       {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}}}}))});
  };
  test::ok(p("undamaged") > p("still") && p("still") > p("inCover"));
}

// ---- world objects ----------------------------------------------------------------------------------------------

CL_TEST("wld.zone resolver: pulses on the units inside for its lifetime; as an aura it follows its owner") {
  const auto s = duel(8);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto pool = active(
      "pool", base::JsonArray{base::JsonObject{
                  {"block", "del.circle"},
                  {"range", 10},
                  {"radius", 1},
                  {"atPoint", base::JsonArray{base::JsonObject{
                                  {"block", "wld.zone"},
                                  {"radius", 2},
                                  {"seconds", 2},
                                  {"interval", 0.5},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}}}}});
  const auto aura =
      active("aura", base::JsonArray{base::JsonObject{
                         {"block", "wld.zone"},
                         {"radius", 3},
                         {"seconds", 4},
                         {"interval", 0.5},
                         {"follow", true},
                         {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}, {"type", "override"}}}}}});
  equip(s, A, {pool, aura});
  const auto c = cast(s, A, "pool", base::make<CastOptions>({.x = 44, .y = 17}), 100);
  test::equal(totalDamage(c->log, b), 40, "pulses at 0, 0.5, 1.0 and 1.5 s; the zone is gone at 2 s");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }).length(), 0);
  // The aura is cast 8 m away and carried to the target.
  test::equal(totalDamage(cast(s, A, "aura", base::make<CastOptions>({}), 2)->log, b), 0, "out of reach at first");
  place(s, a, 42, 17);
  test::ok(totalDamage(runLog(s, 30), b) >= 10, "it came with its owner");
  hit(s, a, 9999, b);
  run(s, 2);
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }).length(), 0, "an aura ends with its owner");
}

CL_TEST("wld.zone price: what a unit can walk out of is priced for the time it needs to do so; the ground it takes is priced on its own") {
  const auto zone = [&](base::JsonObject o, base::Ref<PriceOptions> opts = base::make<PriceOptions>({})) {
    const auto patch = base::JsonObject{{"block", "wld.zone"},
                                        {"radius", 3},
                                        {"seconds", 4},
                                        {"interval", 0.5},
                                        {"affects", base::JsonArray{"operative"}},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}};
    patch.assign(o);
    return price({base::toJson(active("z", base::JsonArray{base::JsonObject{
                                               {"block", "del.circle"}, {"range", 10}, {"radius", 1}, {"atPoint", base::JsonArray{patch}}}}))},
                 {}, opts);
  };
  const auto value = [&](base::Ref<PriceBreakdown> b) {
    return termCredits(b, "value");
  };
  const auto waves = [&](base::Ref<PriceBreakdown> b) {
    return termCredits(b, "on Drones and camps");
  };
  const auto ground = [&](base::Ref<PriceBreakdown> b) {
    return termCredits(b, "ground denied to Operatives");
  };
  // The pulses on Operatives: a unit walks out, so twice the lifetime is far from twice their value.
  test::ok(value(zone(base::JsonObject{{"seconds", 8}})) < value(zone({})) * 1.6,
           "against Operatives twice the lifetime is far from twice the pulses' value");
  // The place the zone takes from whoever leaves grows with the lifetime (balance round 1).
  test::ok(ground(zone({})) > 0 && ground(zone(base::JsonObject{{"seconds", 8}})) >= 2 * ground(zone({})), "the ground grows with the lifetime");
  test::ok(zone(base::JsonObject{{"radius", 6}})->total > zone({})->total, "a larger zone takes longer to leave");
  // Drones do not walk out: on a wave the zone pulses for its whole lifetime, so that part doubles with it.
  const auto both = base::JsonObject{{"affects", base::JsonArray{"operative", "drone"}}};
  const auto longer = both.clone();
  longer.set("seconds", 8);
  test::ok(near(waves(zone(longer)), 2 * waves(zone(both))), "on waves the part doubles with the lifetime");
  // As shipped one pulse deals one Drone's worth on a wave (areaDroneHits 1); with the wave rules off it is priced
  // for the Drones its area covers.
  const auto rulesOff = base::make<PriceOptions>({.balance = base::JsonObject{{"waveRules", base::JsonObject{{"areaDroneHits", 0}}}}});
  test::ok(waves(zone(both, rulesOff)) > waves(zone(both)) * 1.5, base::cat(waves(zone(both, rulesOff)), " against ", waves(zone(both))));
  const double aura = total({base::toJson(
      active("z", base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                                   {"radius", 3},
                                                   {"seconds", 4},
                                                   {"interval", 0.5},
                                                   {"follow", true},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}}}))});
  test::ok(aura > 100);
}

CL_TEST("wld.trap resolver: armed after a moment, goes off on the first enemy that touches it; the oldest goes when there are too many") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  const auto mine =
      active("mine", base::JsonArray{base::JsonObject{
                         {"block", "wld.trap"},
                         {"range", 12},
                         {"radius", 1.5},
                         {"arm", 1},
                         {"seconds", 60},
                         {"revealRange", 3},
                         {"maxActive", 2},
                         {"onTrigger", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}});
  equip(s, A, {mine});
  place(s, b, 60, 17);
  cast(s, A, "mine", base::make<CastOptions>({.x = 42, .y = 17}), 3);
  const auto trap = s->world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "trap"; });
  test::ok(trap && near(trap->x, 42) && near(trap->y, 17));
  place(s, b, 47, 17);
  run(s, 2);
  test::ok(!seenByTeam(*trap, 1), "5 m away: hidden beyond its reveal range of 3 m");
  place(s, b, 44.5, 17);
  run(s, 2);
  test::ok(seenByTeam(*trap, 1), "2.5 m away: seen");
  place(s, b, 42.5, 17);
  test::equal(totalDamage(runLog(s, 10), b), 0, "not armed yet");
  test::equal(totalDamage(runLog(s, 30), b), 80, "armed after a second: it goes off");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }).length(), 0);
  place(s, b, 60, 17);
  for (const auto& x : base::Array<double>{40, 42, 44}) {
    recharge(s, A);
    cast(s, A, "mine", base::make<CastOptions>({.x = x, .y = 17}), 1);
  }
  const auto live =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }).map([&](base::Ref<Entity> e) { return e->x; });
  test::deepEqual(live, base::Array<double>{42, 44}, "the oldest of three was replaced");
}

CL_TEST("wld.trap price: a hidden trap costs more than a visible one, both less than the direct effect") {
  const auto trap = [&](double revealRange) {
    return total({base::toJson(
        active("z", base::JsonArray{base::JsonObject{{"block", "wld.trap"},
                                                     {"radius", 1.5},
                                                     {"revealRange", revealRange},
                                                     {"onTrigger", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}))});
  };
  const double direct = total({base::toJson(targeted("z", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}, 5))});
  test::ok(trap(0) < trap(3) && trap(3) < direct);
}

CL_TEST("stk.stack onAdd + perStack: ramps fire rate on self and shreds plating on target, priced by cap and perStack") {
  const auto ramp = [&](double max = 5, double perStack = 0.1) -> base::Json {
    return base::JsonObject{
        {"id", "ramp"},
        {"root", base::JsonObject{{"block", "act.passive"},
                                  {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                               {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                               {"effects", base::JsonArray{base::JsonObject{
                                                                               {"block", "stk.stack"},
                                                                               {"key", "tempo"},
                                                                               {"on", "self"},
                                                                               {"op", "add"},
                                                                               {"add", 1},
                                                                               {"max", max},
                                                                               {"seconds", 4},
                                                                               {"onAdd", base::JsonArray{base::JsonObject{{"block", "st.buff"},
                                                                                                                          {"stat", "fireRate"},
                                                                                                                          {"amount", 0},
                                                                                                                          {"perStack", perStack},
                                                                                                                          {"seconds", 4}}}}}}}}}}}};
  };
  const auto shred = [&](double max = 5, double perStack = 6) -> base::Json {
    return base::JsonObject{
        {"id", "shred"},
        {"root", base::JsonObject{{"block", "act.passive"},
                                  {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                               {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                               {"effects", base::JsonArray{base::JsonObject{
                                                                               {"block", "stk.stack"},
                                                                               {"key", "crack"},
                                                                               {"on", "target"},
                                                                               {"op", "add"},
                                                                               {"add", 1},
                                                                               {"max", max},
                                                                               {"seconds", 4},
                                                                               {"onAdd", base::JsonArray{base::JsonObject{{"block", "st.debuff"},
                                                                                                                          {"stat", "plating"},
                                                                                                                          {"amount", 0},
                                                                                                                          {"perStack", perStack},
                                                                                                                          {"seconds", 4}}}}}}}}}}}};
  };
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {base::castJson<base::Ref<ProgramDef>>(ramp(4, 0.25)), base::castJson<base::Ref<ProgramDef>>(shred(4, 5))});
  const double baseCd = a->atkCooldown;
  const double basePlating = b->plating;
  for (double i = 0; i < 4; i++) {
    hit(s, b, 1, a);
    run(s, 2);
  }
  // 4 stacks * 0.25 = +1.0 aps -> 2.0 aps -> 15 ticks cooldown (down from 30).
  test::equal(a->atkCooldown, 15, base::cat("expected 15 tick cooldown from 2.0 aps, got ", a->atkCooldown, " (base ", baseCd, ")"));
  // 4 stacks * 5 = -20 plating (from 20 down to 0).
  test::equal(b->plating, basePlating - 20, base::cat("expected plating ", basePlating - 20, ", got ", b->plating));
  // Pricing grows with cap and perStack.
  test::ok(total({ramp(6, 0.1)}) > total({ramp(3, 0.1)}), "higher ramp cap costs more");
  test::ok(total({ramp(5, 0.15)}) > total({ramp(5, 0.08)}), "larger perStack buff costs more");
  test::ok(total({shred(6, 6)}) > total({shred(3, 6)}), "higher shred cap costs more");
  test::ok(total({shred(5, 10)}) > total({shred(5, 4)}), "larger perStack shred costs more");
}

CL_TEST("amount scaling: plating and firewall parts resolve from live stats and price with their Augments") {
  const auto slam = targeted(
      "slam", base::JsonArray{base::JsonObject{
                  {"block", "dmg.direct"}, {"type", "override"}, {"amount", base::JsonObject{{"flat", 10}, {"plating", 1}, {"firewall", 0.5}}}}});
  const auto s = duel(5);
  const auto b = operative(s, B);
  equip(s, A, {slam});
  b->baseRegen = 0;
  b->regen = 0;
  // Regulation stats: 20 plating, 20 firewall -> 10 + 20 + 10 = 40 Override damage.
  const double b0 = b->hp;
  test::equal(cast(s, A, "slam", base::make<CastOptions>({.target = b}))->reason, base::none);
  run(s, 2);
  test::ok(near(b0 - b->hp, 40, 1e-4), base::cat("expected 40, dealt ", b0 - b->hp));
  // Price synergy with Plating and Firewall Augments.
  const double crossP = total({base::toJson(slam)}, {{"plating", 5}}) - total({}, {{"plating", 5}}) - total({base::toJson(slam)});
  const double crossF = total({base::toJson(slam)}, {{"firewall", 5}}) - total({}, {{"firewall", 5}}) - total({base::toJson(slam)});
  test::ok(crossP > 30 && crossF > 15, base::cat("cross terms: plating ", crossP, ", firewall ", crossF));
}

}  // namespace cl::sim
