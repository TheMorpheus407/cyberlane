// Tests for protocol v5 attack visual signals: attack.extraTargets (split volley), EntityView.attackCharge
// (charged passives / empowered attacks), and attackArc (ordered del.chain release), including strict fog filtering.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/drones.h"
#include "sim/systems/events.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Map<double, base::Array<ViewEvent>> attackAndCollect(base::Ref<Scene> s, double attackerSeat, base::Ref<Entity> target,
                                                                  base::Array<double> watchSeats, double windows = 2, bool allowOwn = false);
static base::Opt<base::Ref<EntityView>> entityOf(base::Ref<PlayerView> v, double seat);

static base::Ref<ProgramDef> SPLIT_FIRE() {
  static thread_local const auto value = base::make<ProgramDef>(
      {.id = "splitfire",
       .proc = 0.25,
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.on_attack_hit"},
                             {"chain", 0},
                             {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.split"},
                                             {"count", 2},
                                             {"spread", 5},
                                             {"share", 0.4},
                                             {"speed", 25},
                                             {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                                          {"type", "kinetic"},
                                                                                          {"amount", base::JsonObject{{"weaponPower", 1}}}}}}}}}}}}});
  return value;
}

static base::Ref<ProgramDef> CHARGED_ARC() {
  static thread_local const auto value = base::make<ProgramDef>(
      {.id = "chargedarc",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"charges",
            base::JsonObject{{"block", "act.charges"},
                             {"max", 1},
                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"},
                                                                          {"count", 4},
                                                                          {"classes", base::JsonArray{"enemyOperative", "enemyDrone", "neutral"}},
                                                                          {"with", "attack"}},
                                                         base::JsonObject{{"block", "rch.distance"}, {"metres", 20}}}}}},
           {"trigger",
            base::JsonObject{
                {"block", "trg.on_attack_hit"},
                {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "del.chain"},
                                {"jumps", 3},
                                {"jumpRange", 5},
                                {"falloff", 1},
                                {"delay", 0.2},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "tech"}, {"amount", 45}}}}}}}}}}});
  return value;
}

static base::Ref<ProgramDef> SHARPSHOT() {
  static thread_local const auto value = base::make<ProgramDef>(
      {.id = "sharpshot",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                             {"every", 4},
                                                             {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", 40}}}}}}}});
  return value;
}

static base::Ref<ProgramDef> CHANCE_STRIKE() {
  static thread_local const auto value = base::make<ProgramDef>(
      {.id = "chancestrike",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.chance"},
                                                             {"on", "attack"},
                                                             {"pct", 0.25},
                                                             {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", 30}}}}}}}});
  return value;
}

/** Sends an attack order and collects every window's events for `seats` across `windows` command windows. */
static base::Map<double, base::Array<ViewEvent>> attackAndCollect(base::Ref<Scene> s, double attackerSeat, base::Ref<Entity> target,
                                                                  base::Array<double> watchSeats, double windows, bool allowOwn) {
  const base::Map<double, base::Array<ViewEvent>> out;
  for (const auto& seat : watchSeats) out.set(seat, {});
  const auto cmd = allowOwn ? base::make<CommandAttack>({.target = aliasFor(s, attackerSeat, target), .allowOwn = true})
                            : base::make<CommandAttack>({.target = aliasFor(s, attackerSeat, target)});
  test::equal(send(s, attackerSeat, cmd), true, "attack command accepted");
  for (double w = 0; w < windows; w++) {
    run(s, s->ctx->windowTicks);
    for (const auto& seat : watchSeats) {
      const auto events = view(s, seat)->events;
      for (const auto& e : events) (*out.get(seat)).push(e);
    }
  }
  return out;
}

static base::Opt<base::Ref<EntityView>> entityOf(base::Ref<PlayerView> v, double seat) {
  return v->entities.find([&](base::Ref<EntityView> e) { return e->seat == seat; });
}

CL_TEST("attack.extraTargets: emits nearest secondary split targets on launch and omits when inactive, denied, or broken") {
  const auto s = duel(5);
  const auto b = operative(s, B);
  const auto d1 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 1.5, b->y);
  const auto d2 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 3.2, b->y);
  const auto d3 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 4.4, b->y);
  const auto ally = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, b->x - 1.5, b->y);
  for (const auto& d : base::Array<base::Ref<Entity>>{d1, d2, d3, ally}) {
    d->speed = 0;
    d->atkDamage = 0;
  }
  ally->hp = 10;
  place(s, d1, b->x + 1.5, b->y);
  place(s, d2, b->x + 3.2, b->y);
  place(s, d3, b->x + 4.4, b->y);
  place(s, ally, b->x - 1.5, b->y);

  // Without Split Fire, attack events carry no extraTargets.
  const auto plainEvs = *attackAndCollect(s, A, b, {A}, 2).get(A);
  const auto plainAtk = plainEvs.find([&](ViewEvent e) { return e.is<ViewEventAttack>(); });
  test::ok(plainAtk && (*plainAtk).is<ViewEventAttack>());
  test::equal((*plainAtk).as<ViewEventAttack>()->extraTargets, base::none, "no extraTargets without del.split");

  // With Split Fire, attack event reports the 2 nearest secondary enemies in distance order.
  equip(s, A, {SPLIT_FIRE()});
  operative(s, A)->atkReadyTick = s->world->tick;
  const auto splitEvs = *attackAndCollect(s, A, b, {A}, 2).get(A);
  const auto splitAtk = splitEvs.find([&](ViewEvent e) { return e.is<ViewEventAttack>(); });
  test::ok(splitAtk && (*splitAtk).is<ViewEventAttack>());
  test::deepEqual((*splitAtk).as<ViewEventAttack>()->extraTargets, base::Array<double>{aliasFor(s, A, d1), aliasFor(s, A, d2)});

  // Copy immutability: mutating extraTargets on a view does not alter the next view of the same window.
  const auto snap = view(s, A);
  const auto ev = snap->events.find([&](ViewEvent e) { return e.is<ViewEventAttack>() && e.as<ViewEventAttack>()->extraTargets.has(); });
  if (ev && (*ev).is<ViewEventAttack>() && (*ev).as<ViewEventAttack>()->extraTargets) {
    (*(*ev).as<ViewEventAttack>()->extraTargets).push(99999);
    const auto again = view(s, A)->events.find([&](ViewEvent e) { return e.is<ViewEventAttack>() && e.as<ViewEventAttack>()->extraTargets.has(); });
    test::ok(again && (*again).is<ViewEventAttack>());
    const auto extraTargets = (*again).as<ViewEventAttack>()->extraTargets;
    test::ok(!(extraTargets && (*extraTargets).includes(99999)));
  }

  // Denying an ally Drone does not trigger Split Fire extraTargets.
  send(s, A, base::make<CommandStop>({}));
  run(s, s->ctx->windowTicks);
  operative(s, A)->atkReadyTick = s->world->tick;
  const auto denyAtk = (*attackAndCollect(s, A, ally, {A}, 2, true).get(A)).find([&](ViewEvent e) {
    return e.is<ViewEventAttack>() && e.as<ViewEventAttack>()->target == aliasFor(s, A, ally);
  });
  test::ok(denyAtk && (*denyAtk).is<ViewEventAttack>());
  test::equal((*denyAtk).as<ViewEventAttack>()->extraTargets, base::none, "deny does not emit split targets");

  // While passive is suppressed by cc.break, extraTargets is omitted.
  equip(s, B,
        {active("brk", {base::JsonObject{{"block", "del.target_enemy"},
                                         {"range", 10},
                                         {"effects", base::JsonArray{base::JsonObject{{"block", "cc.break"}, {"seconds", 3}}}}}})});
  test::equal(cast(s, B, "brk", base::make<CastOptions>({.target = operative(s, A)}))->reason, base::none);
  run(s, 1);
  operative(s, A)->atkReadyTick = s->world->tick;
  const auto brokenAtk = (*attackAndCollect(s, A, b, {A}, 2).get(A)).find([&](ViewEvent e) { return e.is<ViewEventAttack>(); });
  test::ok(brokenAtk && (*brokenAtk).is<ViewEventAttack>());
  test::equal((*brokenAtk).as<ViewEventAttack>()->extraTargets, base::none, "cc.break suppresses split volley");

  // Empowered attack (del.attack) carrying del.split also reports extraTargets and primes attackCharge.
  const auto s2 = duel(5);
  const auto b2 = operative(s2, B);
  const auto e1 = createDrone(s2->ctx, s2->world, 1, 0, DroneType::melee, b2->x + 1.5, b2->y);
  e1->speed = 0;
  e1->atkDamage = 0;
  place(s2, e1, b2->x + 1.5, b2->y);
  equip(s2, A,
        {active("empsplit", {base::JsonObject{{"block", "del.attack"},
                                              {"count", 1},
                                              {"window", 5},
                                              {"onHit", base::JsonArray{base::JsonObject{
                                                            {"block", "del.split"},
                                                            {"count", 2},
                                                            {"spread", 4},
                                                            {"share", 0.5},
                                                            {"speed", 0},
                                                            {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                            {"effects", base::JsonArray{base::JsonObject{
                                                                            {"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", 20}}}}}}}}})});
  test::equal(cast(s2, A, "empsplit")->reason, base::none);
  run(s2, 1);
  test::equal((*entityOf(view(s2, A), A))->attackCharge, 1, "del.attack primes attackCharge to 1");
  const auto empAtk = (*attackAndCollect(s2, A, b2, {A}, 2).get(A)).find([&](ViewEvent e) { return e.is<ViewEventAttack>(); });
  test::ok(empAtk && (*empAtk).is<ViewEventAttack>());
  test::deepEqual((*empAtk).as<ViewEventAttack>()->extraTargets, base::Array<double>{aliasFor(s2, A, e1)});
  test::equal((*entityOf(view(s2, A), A))->attackCharge, 0, "attackCharge clears once empower is consumed");
}

CL_TEST("attack.extraTargets fog: unseen secondary targets are filtered out and hidden attackers emit no attack event") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto b = operative(s, 2);
  place(s, a, 35, 22);
  place(s, operative(s, 1), 20, 18);
  place(s, operative(s, 3), 72, 22);
  // Primary target stands outside cover; secondary enemy stands inside cover at (40, 24) (coverId = 0, within 4 m).
  place(s, b, 39, 21.5);
  const auto hidden = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 40, 24);
  const auto visible = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 41, 21.5);
  for (const auto& d : base::Array<base::Ref<Entity>>{hidden, visible}) {
    d->speed = 0;
    d->atkDamage = 0;
  }
  place(s, hidden, 40, 24);
  place(s, visible, 41, 21.5);
  test::equal(hidden->coverId, 0, "hidden drone sits in cover");
  test::equal(view(s, 0)->entities.some([&](base::Ref<EntityView> e) { return e->id == aliasFor(s, 0, hidden); }), false,
              "team A does not see hidden drone");

  equip(s, 0, {SPLIT_FIRE()});
  const auto evMap = attackAndCollect(s, 0, b, {0, 2}, 2);
  const auto evA = (*evMap.get(0)).find([&](ViewEvent e) { return e.is<ViewEventAttack>(); });
  const auto evB = (*evMap.get(2)).find([&](ViewEvent e) { return e.is<ViewEventAttack>(); });
  test::ok(evA && (*evA).is<ViewEventAttack>());
  test::ok(evB && (*evB).is<ViewEventAttack>());
  // Automatic split targeting only selects visible units (invariant g): hidden drone is untouched by either side.
  test::deepEqual((*evA).as<ViewEventAttack>()->extraTargets, base::Array<double>{aliasFor(s, 0, visible)},
                  "team A never targets or learns the hidden drone alias");
  test::deepEqual((*evB).as<ViewEventAttack>()->extraTargets, base::Array<double>{aliasFor(s, 2, visible)},
                  "split volley never launches at unseen cover-hidden drone");
  test::equal(hidden->hp, hidden->maxHp, "cover-hidden drone takes zero split damage");
}

CL_TEST("EntityView.attackCharge: tracks Charged Arc, Sharp Shot, trg.chance, disguise hiding, and fog indistinguishability") {
  // 1. Charged Arc builds from 0 -> (0,1) -> 1 -> 0 upon release.
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {CHARGED_ARC()});
  const auto ps = programState(s, A, "chargedarc");
  ps->charges = 0;
  ps->fill = 0;
  test::equal((*entityOf(view(s, A), A))->attackCharge, 0);
  // Walk ~6 m (staying inside enemy vision, partial fill) -> own team sees partial charge, visible enemy sees 0.
  send(s, A, base::make<CommandMove>({.x = a->x - 6, .y = a->y}));
  run(s, 45);
  const auto midEntity = entityOf(view(s, A), A);
  const double mid = midEntity ? (*midEntity)->attackCharge : 0;
  test::ok(mid > 0.15 && mid < 0.95, base::cat("partial charge while walking: ", mid));
  test::equal((*entityOf(view(s, B), A))->attackCharge, 0, "enemy never sees private partial recharge fill");
  // Walk further and back to finish charge -> primed at 1.
  send(s, A, base::make<CommandMove>({.x = a->x - 10, .y = a->y}));
  run(s, 60);
  send(s, A, base::make<CommandMove>({.x = b->x - 4, .y = b->y}));
  run(s, 120);
  test::equal((*entityOf(view(s, A), A))->attackCharge, 1, "primed charge reads 1");
  test::equal((*entityOf(view(s, B), A))->attackCharge, 1, "visible enemy sees primed weapon glow");
  // Fire basic attack -> discharges Charged Arc and clears charge.
  attackAndCollect(s, A, b, {A}, 6);
  const auto discharged = entityOf(view(s, A), A);
  test::ok((discharged ? (*discharged)->attackCharge : 1) < 0.5, "attackCharge resets after discharge");

  // 2. Sharp Shot (every: 4): 0 -> 1/3 -> 2/3 -> 1 -> 0 across 4 melee hits.
  const auto s2 = duel(4);
  const auto a2 = operative(s2, A);
  const auto b2 = operative(s2, B);
  equip(s2, A, {SHARPSHOT()});
  b2->maxHp = 5000;
  b2->hp = 5000;
  a2->projSpeed = 0;
  const auto initial2 = entityOf(view(s2, A), A);
  const base::Array<double> seenSharp{initial2 ? (*initial2)->attackCharge : -1};
  for (double i = 0; i < 4; i++) {
    a2->atkReadyTick = s2->world->tick;
    attackAndCollect(s2, A, b2, {A}, 2);
    send(s2, A, base::make<CommandStop>({}));
    run(s2, s2->ctx->windowTicks);
    const auto entity = entityOf(view(s2, A), A);
    seenSharp.push(entity ? (*entity)->attackCharge : -1);
  }
  test::equal(seenSharp[0], 0);
  test::ok(base::abs(seenSharp[1] - 1.0 / 3) < 0.02, base::cat("1/3: ", seenSharp[1]));
  test::ok(base::abs(seenSharp[2] - 2.0 / 3) < 0.02, base::cat("2/3: ", seenSharp[2]));
  test::equal(seenSharp[3], 1, "3rd hit primes 4th");
  test::equal(seenSharp[4], 0, "4th hit resets");

  // 3. trg.chance (on: "attack", pct: 0.25): 0 -> 1/3 -> 2/3 -> 1 -> 0 across 4 melee hits.
  const auto s3 = duel(4);
  const auto a3 = operative(s3, A);
  const auto b3 = operative(s3, B);
  equip(s3, A, {CHANCE_STRIKE()});
  b3->maxHp = 5000;
  b3->hp = 5000;
  a3->projSpeed = 0;
  const auto initial3 = entityOf(view(s3, A), A);
  const base::Array<double> seenChance{initial3 ? (*initial3)->attackCharge : -1};
  for (double i = 0; i < 4; i++) {
    a3->atkReadyTick = s3->world->tick;
    attackAndCollect(s3, A, b3, {A}, 2);
    send(s3, A, base::make<CommandStop>({}));
    run(s3, s3->ctx->windowTicks);
    const auto entity = entityOf(view(s3, A), A);
    seenChance.push(entity ? (*entity)->attackCharge : -1);
  }
  test::equal(seenChance[0], 0);
  test::ok(base::abs(seenChance[1] - 1.0 / 3) < 0.02);
  test::ok(base::abs(seenChance[2] - 2.0 / 3) < 0.02);
  test::equal(seenChance[3], 1);
  test::equal(seenChance[4], 0);

  // 4. Disguised enemy hides attackCharge as 0.
  const auto s4 = duel(6);
  equip(s4, A, {CHARGED_ARC(), active("mask", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 4}}})});
  programState(s4, A, "chargedarc")->charges = 1;
  test::equal(cast(s4, A, "mask")->reason, base::none);
  run(s4, 1);
  test::equal((*entityOf(view(s4, A), A))->attackCharge, 1, "own team still sees primed charge");
  const auto maskedForB =
      view(s4, B)->entities.find([&](base::Ref<EntityView> e) { return e->team == ViewTeam::A && e->kind == EntityViewKind::drone; });
  test::ok(maskedForB && (*maskedForB)->kind == EntityViewKind::drone);
  test::notEqual((*maskedForB)->id, aliasFor(s4, B, operative(s4, A)), "disguised enemy uses a fresh Drone alias");
  test::equal((*maskedForB)->attackCharge, 0, "disguised enemy does not expose attackCharge");

  // 5. Fog indistinguishability: unseen enemy's attackCharge does not alter opposing team's view.
  const auto makeFog = [&](bool charged) {
    const auto sc = scene();
    place(sc, operative(sc, 0), 30, 22);
    place(sc, operative(sc, 1), 26, 18);
    place(sc, operative(sc, 2), 62, 22);
    place(sc, operative(sc, 3), 72, 22);
    equip(sc, 2, {CHARGED_ARC()});
    programState(sc, 2, "chargedarc")->charges = charged ? 1 : 0;
    programState(sc, 2, "chargedarc")->fill = charged ? 0 : 0.4;
    return sc;
  };
  const std::string unchargedView = base::stringify(view(makeFog(false), 0));
  const std::string chargedView = base::stringify(view(makeFog(true), 0));
  test::equal(unchargedView, chargedView);
}

CL_TEST("attackArc: emits ordered chain targets even with jump delay, and enforces strict fog filtering") {
  // Ordered jump chain with delay: 0.2 s across primary -> d1 -> d2.
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto d1 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 2.5, b->y);
  const auto d2 = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, b->x + 5.2, b->y);
  for (const auto& d : base::Array<base::Ref<Entity>>{d1, d2}) {
    d->speed = 0;
    d->atkDamage = 0;
  }
  place(s, d1, b->x + 2.5, b->y);
  place(s, d2, b->x + 5.2, b->y);
  equip(s, A, {CHARGED_ARC()});
  programState(s, A, "chargedarc")->charges = 1;
  a->projSpeed = 0;
  const auto evs = *attackAndCollect(s, A, b, {A}, 2).get(A);
  const auto arc = evs.find([&](ViewEvent e) { return e.is<ViewEventAttackArc>(); });
  test::ok(arc && (*arc).is<ViewEventAttackArc>(), "attackArc emitted on release");
  test::equal((*arc).as<ViewEventAttackArc>()->attacker, aliasFor(s, A, a));
  test::equal((*arc).as<ViewEventAttackArc>()->program, "chargedarc");
  test::deepEqual((*arc).as<ViewEventAttackArc>()->targets, base::Array<double>{aliasFor(s, A, b), aliasFor(s, A, d1), aliasFor(s, A, d2)});

  // Fog filtering: an attacker in the fog (out of the victims' sight, inside its bought reach) fires Charged Arc onto
  // a visible enemy cluster; victims see jump targets in exact order, with attacker: null and program: null. Cover
  // would not do since 2026-11-23: an attack from cover shows the attacker (concealment.test.ts).
  const auto sf = scene();
  const auto shooter = operative(sf, 2);
  const auto v1 = operative(sf, 0);
  const auto v2 = operative(sf, 1);
  place(sf, shooter, 54, 20.5);  // 15 m from v1: out of its 14 m sight
  place(sf, v1, 39, 20.5);
  place(sf, v2, 36.5, 20.5);
  place(sf, operative(sf, 3), 72, 22);
  // Its own team sees both victims (20 m of bought vision); the victims' 14 m do not reach it.
  equip(sf, 2, {CHARGED_ARC()}, {{"attackRange", 18}, {"vision", 6}});
  place(sf, shooter, 54, 20.5);
  test::equal(view(sf, 0)->entities.some([&](base::Ref<EntityView> e) { return e->seat == 2; }), false, "shooter hidden in the fog");
  programState(sf, 2, "chargedarc")->charges = 1;
  shooter->projSpeed = 0;
  const auto fogMap = attackAndCollect(sf, 2, v1, {0, 2}, 2);
  const auto arcA = (*fogMap.get(0)).find([&](ViewEvent e) { return e.is<ViewEventAttackArc>(); });
  const auto arcB = (*fogMap.get(2)).find([&](ViewEvent e) { return e.is<ViewEventAttackArc>(); });
  test::ok(arcA && (*arcA).is<ViewEventAttackArc>(), "team A sees the arc on its own visible units");
  test::equal((*arcA).as<ViewEventAttackArc>()->attacker, base::none, "hidden attacker is null");
  test::equal((*arcA).as<ViewEventAttackArc>()->program, base::none, "program id hidden when attacker is unseen");
  test::deepEqual((*arcA).as<ViewEventAttackArc>()->targets, base::Array<double>{aliasFor(sf, 0, v1), aliasFor(sf, 0, v2)});
  test::ok(arcB && (*arcB).is<ViewEventAttackArc>());
  test::equal((*arcB).as<ViewEventAttackArc>()->attacker, aliasFor(sf, 2, shooter));
  test::equal((*arcB).as<ViewEventAttackArc>()->program, "chargedarc");

  // Fog filtering: automatic chain targeting skips unseen cover-hidden units (invariant g) and jumps only to visible enemies.
  const auto sh = scene();
  const auto attacker = operative(sh, 0);
  const auto t1 = operative(sh, 2);
  place(sh, attacker, 35, 21.5);
  place(sh, operative(sh, 1), 20, 18);
  place(sh, operative(sh, 3), 72, 22);
  place(sh, t1, 38.5, 21.5);
  const auto midHidden = createDrone(sh->ctx, sh->world, 1, 0, DroneType::melee, 40, 24);
  const auto endVis = createDrone(sh->ctx, sh->world, 1, 0, DroneType::melee, 42, 21.5);
  for (const auto& d : base::Array<base::Ref<Entity>>{midHidden, endVis}) {
    d->speed = 0;
    d->atkDamage = 0;
  }
  place(sh, midHidden, 40, 24);
  place(sh, endVis, 42, 21.5);
  test::equal(midHidden->coverId, 0);
  equip(sh, 0, {CHARGED_ARC()});
  programState(sh, 0, "chargedarc")->charges = 1;
  attacker->projSpeed = 0;
  const auto midMap = attackAndCollect(sh, 0, t1, {0, 2}, 2);
  const auto visArcA = (*midMap.get(0)).find([&](ViewEvent e) { return e.is<ViewEventAttackArc>(); });
  const auto visArcB = (*midMap.get(2)).find([&](ViewEvent e) { return e.is<ViewEventAttackArc>(); });
  test::ok(visArcA && (*visArcA).is<ViewEventAttackArc>());
  test::ok(visArcB && (*visArcB).is<ViewEventAttackArc>());
  test::deepEqual((*visArcA).as<ViewEventAttackArc>()->targets, base::Array<double>{aliasFor(sh, 0, t1), aliasFor(sh, 0, endVis)},
                  "team A jumps only across visible units");
  test::deepEqual((*visArcB).as<ViewEventAttackArc>()->targets, base::Array<double>{aliasFor(sh, 2, t1), aliasFor(sh, 2, endVis)},
                  "cover-hidden drone is skipped by automatic chain");
  test::equal(midHidden->hp, midHidden->maxHp, "cover-hidden drone takes zero chain damage");

  // Fog indistinguishability: chain occurring wholly in fog emits no attackArc to team A.
  const auto makeHiddenChain = [&](bool fire) {
    const auto sc = scene();
    place(sc, operative(sc, 0), 30, 22);
    place(sc, operative(sc, 1), 26, 18);
    place(sc, operative(sc, 2), 62, 22);
    place(sc, operative(sc, 3), 72, 22);
    const auto neutral = createDrone(sc->ctx, sc->world, 0, 0, DroneType::melee, 65, 22);
    neutral->kind = EntityKind::neutral;
    neutral->team = 2;
    neutral->speed = 0;
    neutral->atkDamage = 0;
    place(sc, neutral, 65, 22);
    equip(sc, 2, {CHARGED_ARC()});
    programState(sc, 2, "chargedarc")->charges = 1;
    operative(sc, 2)->projSpeed = 0;
    if (fire)
      attackAndCollect(sc, 2, neutral, {0}, 2);
    else
      run(sc, sc->ctx->windowTicks * 2);
    return sc;
  };
  const auto hFired = makeHiddenChain(true);
  const auto hIdle = makeHiddenChain(false);
  test::equal(view(hFired, 0)->events.filter([&](ViewEvent e) { return e.is<ViewEventAttackArc>(); }).length(), 0);
  test::equal(base::stringify(view(hFired, 0)), base::stringify(view(hIdle, 0)));
}

}  // namespace cl::sim
