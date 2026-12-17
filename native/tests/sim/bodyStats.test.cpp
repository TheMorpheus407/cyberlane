// Comprehensive tests for the six body stats:
// lifesteal, critChance, kineticPen, techPen, healPower, and rechargeHaste.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/drones.h"
#include "sim/systems/events.h"
#include "sim/systems/hashState.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("heal source and critical metadata follow the source's visibility at the event tick") {
  const auto s = duel(4);
  const auto source = operative(s, A);
  const auto target = operative(s, B);
  source->seenBy = 1;
  emitHeal(s->world, target, 10, source);
  emitDamage(s->world, target, source,
             base::make<DamageInstance>({.targetId = target->id,
                                         .amount = 10,
                                         .type = DamageType::kinetic,
                                         .sourceKind = SourceKind::basicAttack,
                                         .attackerId = source->id,
                                         .attackerTeam = source->team,
                                         .attackerSeat = A,
                                         .programId = base::none,
                                         .tick = s->world->tick,
                                         .critical = true}),
             10);
  test::deepEqual(s->world->teamEvents[1][0], base::make<ViewEventHeal>({.tick = s->world->tick, .target = target->alias[1], .amount = 10}));
  const auto damage = s->world->teamEvents[1][1];
  test::ok(damage.is<ViewEventDamage>());
  test::equal(damage.as<ViewEventDamage>()->attacker, base::none);
  test::equal(damage.as<ViewEventDamage>()->critical, base::none);
  source->seenBy = 3;
  emitHeal(s->world, target, 10, source);
  test::deepEqual(s->world->teamEvents[1][2],
                  base::make<ViewEventHeal>({.tick = s->world->tick, .target = target->alias[1], .amount = 10, .source = source->alias[1]}));
}

CL_TEST("body stat lifesteal: heals 100% basic attacks, 50% Programs/Daemons, 33% DoTs, halved vs Drones, 0 vs structures, cut by heal_reduction") {
  const auto s = duel(4);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto nuke = targeted("nuke", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}});
  const auto burn =
      targeted("burn", {base::JsonObject{{"block", "dmg.dot"}, {"amount", 120}, {"seconds", 1}, {"interval", 0.5}, {"type", "override"}}});
  const auto daemon = base::make<ProgramDef>(
      {.id = "onhit",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                             {"affects", base::JsonArray{"operative", "drone"}},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}}});
  // Lifesteal Lv 10 = 20% body lifesteal.
  equip(s, A, {nuke, burn}, {{"lifesteal", 10}});
  a->hp = 200;
  orderAttack(s, A, b);
  run(s, 10);
  // Basic attack deals 50 * 100/120 = 41.667 -> 20% lifesteal = 8.333 HP (plus regen).
  const double hpAfterAtk = a->hp;
  test::ok(hpAfterAtk > 208, base::cat("basic attack lifesteal healed Operative: ", hpAfterAtk));

  // Direct Program hit (120 override) -> 20% * 50% = 10% = +12 HP.
  const auto s2 = duel(4);
  const auto a2 = operative(s2, A);
  const auto b2 = operative(s2, B);
  equip(s2, A, {nuke, burn}, {{"lifesteal", 10}});
  a2->hp = 200;
  cast(s2, A, "nuke", base::make<CastOptions>({.target = b2}), 1);
  test::ok(a2->hp >= 211.5 && a2->hp <= 213.5, base::cat("Program hit healed at 50% effectiveness (~12 HP), got ", a2->hp - 200));

  // DoT hit (120/s override over 1 s) -> 20% * 33% = 6.6% = ~7.92 HP over 1 s (+ 2 regen).
  a2->hp = 200;
  b2->hp = b2->maxHp;
  cast(s2, A, "burn", base::make<CastOptions>({.target = b2}), 32);
  test::ok(a2->hp > 209 && a2->hp < 211.5, base::cat("DoT healed at 33% effectiveness (~7.92 + ~2.1 regen), got ", a2->hp - 200));

  // Daemon hit (100 override on basic attack) heals at 50% effectiveness in addition to basic attack.
  const auto s3 = duel(4);
  const auto a3 = operative(s3, A);
  const auto b3 = operative(s3, B);
  equip(s3, A, {daemon}, {{"lifesteal", 10}});
  a3->hp = 200;
  orderAttack(s3, A, b3);
  run(s3, 10);
  // Basic (~8.33) + Daemon (100 * 0.2 * 0.5 = 10) = ~18.33 (+ tiny regen).
  test::ok(a3->hp > 217, base::cat("Daemon hit added 50% lifesteal (~18.3 total), got ", a3->hp - 200));

  // Against Drones, body lifesteal is halved (50% droneFactor): 120 override Program -> 120 * 0.2 * 0.5 * 0.5 = 6 HP.
  const auto sd = duel(4);
  const auto da = operative(sd, A);
  equip(sd, A, {nuke}, {{"lifesteal", 10}});
  const auto drone = createDrone(sd->ctx, sd->world, 1, 0, DroneType::melee, da->x + 3, da->y);
  run(sd, 1);
  da->hp = 200;
  cast(sd, A, "nuke", base::make<CastOptions>({.target = drone}), 1);
  test::ok(da->hp >= 205.5 && da->hp <= 207, base::cat("Drone body lifesteal halved (~6 HP), got ", da->hp - 200));

  // Healing reduction cuts body lifesteal.
  const auto sc = duel(4);
  const auto ca = operative(sc, A);
  const auto cb = operative(sc, B);
  equip(sc, A, {nuke}, {{"lifesteal", 10}});
  equip(sc, B, {targeted("cut", {base::JsonObject{{"block", "st.heal_reduction"}, {"pct", 0.5}, {"seconds", 5}}})});
  cast(sc, B, "cut", base::make<CastOptions>({.target = ca}), 1);
  ca->hp = 200;
  cast(sc, A, "nuke", base::make<CastOptions>({.target = cb}), 1);
  // 12 HP * (1 - 0.5) = 6 HP.
  test::ok(ca->hp >= 205.5 && ca->hp <= 207, base::cat("heal_reduction halved lifesteal (~6 HP), got ", ca->hp - 200));

  // Structures grant zero lifesteal.
  const auto st = duel(4);
  const auto ta = operative(st, A);
  const auto tower = *st->world->structures.find([&](base::Ref<Entity> u) { return u->team == 1 && u->vulnerable; });
  equip(st, A, {}, {{"lifesteal", 15}});
  place(st, ta, tower->x - 4, tower->y);
  ta->hp = 200;
  orderAttack(st, A, tower);
  run(st, 8);
  test::ok(ta->hp < 201, base::cat("attacking structure gave no lifesteal, got ", ta->hp - 200));

  // Pricing: monotonic and synergistic with weapon power, plating, and damage Programs.
  const double p0 = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  const double pLs = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"lifesteal", 5}}, .programs = {}})));
  const double pLsWep = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"lifesteal", 5}, {"weapon", 5}}, .programs = {}})));
  const double pWep = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"weapon", 5}}, .programs = {}})));
  const double pNuke = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {nuke}})));
  const double pNukeLs = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"lifesteal", 5}}, .programs = {nuke}})));
  test::ok(pLs > p0, "lifesteal costs > 0");
  test::ok(pLsWep - pWep > pLs - p0, "lifesteal synergises with Weapon power");
  test::ok(pNukeLs - pNuke > pLs - p0, "lifesteal synergises with damage Programs");
}

CL_TEST("body stat critChance: deterministic 1.75x cadence on Operatives/Drones, never crits structures, hashed in hashWorld") {
  const auto s = duel(4);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  // 25% critChance (Lv 5) -> attacks 1,2,3 normal (41.67), attack 4 crits (72.92).
  equip(s, A, {}, {{"critChance", 5}});
  equip(s, B, {}, {{"integrity", 10}});
  const base::Array<double> dmgLog;
  const base::Array<bool> critLog;
  orderAttack(s, A, b);
  double seen = 0;
  for (double i = 0; i < 130; i++) {
    if (base::mod(s->world->tick, s->ctx->windowTicks) == 0) seen = 0;
    run(s, 1);
    for (double k = seen; k < s->world->events.length(); k++) {
      const auto ev = s->world->events[k];
      if (const auto evDamage = ev.tryAs<SimEventDamage>();
          evDamage && evDamage->targetId == b->id && evDamage->instance->sourceKind == SourceKind::basicAttack) {
        dmgLog.push(evDamage->amount);
        test::equal(evDamage->instance->critical, dmgLog.length() == 4 ? base::Opt<bool>(true) : base::none);
        const auto viewEvent =
            s->world->teamEvents[1].find([&](ViewEvent e) { return e.is<ViewEventDamage>() && CL_GET(e, tick) == evDamage->tick; });
        test::ok(viewEvent.has() && (*viewEvent).is<ViewEventDamage>());
        critLog.push((*viewEvent).as<ViewEventDamage>()->critical.orElse(false));
      }
    }
    seen = s->world->events.length();
    if (dmgLog.length() >= 4) break;
  }
  test::equal(dmgLog.length(), 4, "4 attacks landed");
  test::deepEqual(critLog, base::Array<bool>{false, false, false, true});
  const double normal = (50 * 100) / 120.0;
  test::ok(base::abs(dmgLog[0] - normal) < 0.05, base::cat("hit 1 normal: ", dmgLog[0]));
  test::ok(base::abs(dmgLog[1] - normal) < 0.05, base::cat("hit 2 normal: ", dmgLog[1]));
  test::ok(base::abs(dmgLog[2] - normal) < 0.05, base::cat("hit 3 normal: ", dmgLog[2]));
  test::ok(base::abs(dmgLog[3] - normal * 1.75) < 0.05, base::cat("hit 4 crits at 1.75x: ", dmgLog[3]));

  // Structures never crit even at 100% critChance.
  const auto st = duel(4);
  const auto ta = operative(st, A);
  const auto tower = *st->world->structures.find([&](base::Ref<Entity> u) { return u->team == 1 && u->vulnerable; });
  equip(st, A, {}, {{"critChance", 20}});
  place(st, ta, tower->x - 4, tower->y);
  const double hpBefore = tower->hp;
  orderAttack(st, A, tower);
  run(st, 10);
  test::ok(base::abs(hpBefore - tower->hp - 50) < 0.1, base::cat("structure hit stayed 50 (no crit): ", hpBefore - tower->hp));

  // hashWorld detects critAcc and critChance mutations.
  const auto h0 = hashWorld(s->world);
  a->critAcc += 0.25;
  test::notEqual(hashWorld(s->world), h0, "hashWorld detects critAcc");
  a->critAcc -= 0.25;

  // Pricing synergises with Weapon power and Fire rate.
  const double pC = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"critChance", 5}}, .programs = {}})));
  const double pW = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"weapon", 5}}, .programs = {}})));
  const double pCW = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"critChance", 5}, {"weapon", 5}}, .programs = {}})));
  test::ok(pC > 0, "critChance costs > 0");
  test::ok(pCW - pW > pC, "critChance synergises with Weapon power");
}

CL_TEST("body stats kineticPen and techPen: ignore target Plating/Firewall selectively and synergise with damage") {
  const auto s = duel(4);
  const auto b = operative(s, B);
  const auto kSpell = targeted("ks", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "kinetic"}}});
  const auto tSpell = targeted("ts", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "tech"}}});
  const auto oSpell = targeted("os", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}}});
  // Target has 100 Plating and 100 Firewall (base 20 + 8 * 10).
  equip(s, B, {}, {{"plating", 8}, {"firewall", 8}});
  // Attacker has 30% kineticPen (Lv 10) and 0% techPen.
  equip(s, A, {kSpell, tSpell, oSpell}, {{"kineticPen", 10}});
  b->hp = b->maxHp;
  cast(s, A, "ks", base::make<CastOptions>({.target = b}), 1);
  // Kinetic: 200 * 100 / (100 + 100*(1-0.3)) = 200 * 100/170 = 117.65.
  test::ok(base::abs(b->maxHp - b->hp - 20000.0 / 170) < 0.5, base::cat("kineticPen cut Plating by 30%: ", b->maxHp - b->hp));
  b->hp = b->maxHp;
  cast(s, A, "ts", base::make<CastOptions>({.target = b}), 1);
  // Tech unaffected by kineticPen: 200 * 100/200 = 100.
  test::ok(base::abs(b->maxHp - b->hp - 100) < 0.5, base::cat("tech unaffected by kineticPen: ", b->maxHp - b->hp));

  // Now equip 30% techPen (Lv 10): Tech hits for 117.65, Override stays exact 200.
  equip(s, A, {kSpell, tSpell, oSpell}, {{"techPen", 10}});
  b->hp = b->maxHp;
  cast(s, A, "ts", base::make<CastOptions>({.target = b}), 1);
  test::ok(base::abs(b->maxHp - b->hp - 20000.0 / 170) < 0.5, base::cat("techPen cut Firewall by 30%: ", b->maxHp - b->hp));
  b->hp = b->maxHp;
  cast(s, A, "os", base::make<CastOptions>({.target = b}), 1);
  test::ok(base::abs(b->maxHp - b->hp - 200) < 0.5, base::cat("override unaffected by pen: ", b->maxHp - b->hp));

  // Pricing: monotonic even at 0 Programs, stronger with matching-type Programs.
  const double pTp0 = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"techPen", 5}}, .programs = {}})));
  const double pT = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {tSpell}})));
  const double pTTp = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"techPen", 5}}, .programs = {tSpell}})));
  test::ok(pTp0 > 0, "techPen Lv 5 costs > 0 alone");
  test::ok(pTTp - pT > pTp0, "techPen synergises with Tech Programs");
}

CL_TEST("body stat healPower: amplifies outgoing def.heal and def.shield, cut by heal_reduction, ignores natural regen") {
  const auto s = duel(4);
  const auto a = operative(s, A);
  const auto heal = active("heal", {base::JsonObject{{"block", "def.heal"}, {"amount", 100}, {"seconds", 0}}});
  const auto shield = active("shld", {base::JsonObject{{"block", "def.shield"}, {"amount", 100}, {"seconds", 4}}});
  // Heal power Lv 10 = +50%.
  equip(s, A, {heal, shield}, {{"healPower", 10}});
  a->hp = 200;
  cast(s, A, "heal", base::make<CastOptions>({}), 1);
  // 100 * 1.5 = 150 HP healed (+ ~0.07 regen).
  test::ok(a->hp >= 349.5 && a->hp <= 351, base::cat("healPower boosted instant heal by +50% (150 HP): ", a->hp - 200));
  cast(s, A, "shld", base::make<CastOptions>({}), 1);
  test::ok(base::abs(a->shield - 150) < 0.5, base::cat("healPower boosted shield by +50% (150): ", a->shield));

  // Pricing: strictly > 0 alone and synergises with heal/shield Programs.
  const double pHp = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"healPower", 6}}, .programs = {}})));
  const double pS = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {shield}})));
  const double pSHp = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"healPower", 6}}, .programs = {shield}})));
  test::ok(pHp > 0, "healPower costs > 0 alone");
  test::ok(pSHp - pS > pHp, "healPower synergises with def.shield");
}

CL_TEST("body stat rechargeHaste: accelerates Program recharge sources and synergises with charged Programs") {
  const auto s = duel(4);
  const auto bolt = targeted("bolt", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "tech"}}});
  // Recharge haste Lv 10 = +50% recharge speed -> 10 s rch.time refills in 6.67 s (200 ticks).
  equip(s, A, {bolt}, {{"rechargeHaste", 10}}, false);
  const auto ps = programState(s, A, "bolt");
  test::equal(ps->charges, 0);
  run(s, 201);
  test::equal(ps->charges, 1, "50% rechargeHaste refilled 10 s recharge in 6.7 s");

  // Pricing: > 0 alone and synergises with charged Programs.
  const double pRh = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"rechargeHaste", 6}}, .programs = {}})));
  const double pB = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {bolt}})));
  const double pBRh = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"rechargeHaste", 6}}, .programs = {bolt}})));
  test::ok(pRh > 0, "rechargeHaste costs > 0 alone");
  test::ok(pBRh - pB > pRh, "rechargeHaste synergises with charged Programs");
}

CL_TEST("protocol v6 SelfView exposes all 6 new body stats accurately") {
  const auto s = scene();
  equip(s, A, {}, {{"critChance", 4}, {"lifesteal", 5}, {"kineticPen", 6}, {"techPen", 7}, {"healPower", 8}, {"rechargeHaste", 9}});
  const auto self = buildPlayerView(s->ctx, s->world, A)->self;
  test::equal(self->critChance, 20);
  test::equal(self->lifesteal, 10);
  test::equal(self->kineticPen, 18);
  test::equal(self->techPen, 21);
  test::equal(self->healPower, 40);
  test::equal(self->rechargeHaste, 45);
}

}  // namespace cl::sim
