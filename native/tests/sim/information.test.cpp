// Information tests: a team's view must contain nothing it cannot see, and no number from which that could be
// worked out. The strongest form used here is indistinguishability: two worlds that differ only in hidden state
// must produce byte-identical views for the team that cannot see the difference.
#include "base/test.h"
#include "sim/programs/blocking.h"
#include "sim/programs/scaling.h"
#include "sim/programs/uptime.h"
#include "sim/systems/drones.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Array<base::Ref<EntityView>> enemyOperatives(base::Ref<PlayerView> v);
static void assertSameView(base::Ref<Scene> x, base::Ref<Scene> y, double seat, std::string message);
static base::Ref<Scene> fogScene();

static base::Array<base::Ref<EntityView>> enemyOperatives(base::Ref<PlayerView> v) {
  return v->entities.filter(
      [&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && base::str(e->team) != base::str(v->team); });
}

static void assertSameView(base::Ref<Scene> x, base::Ref<Scene> y, double seat, std::string message) {
  test::equal(base::stringify(view(x, seat)), base::stringify(view(y, seat)), message);
}

/** Team A watches the lane from x = 30; everything beyond about x = 44 is fog. */
static base::Ref<Scene> fogScene() {
  const auto s = scene();
  place(s, operative(s, 0), 30, 22);
  place(s, operative(s, 1), 26, 18);
  place(s, operative(s, 3), 72, 22);
  return s;
}

CL_TEST("fog: an enemy out of vision range is not in the view, in range it is, with true values") {
  const auto s = fogScene();
  const auto enemy = operative(s, 2);
  place(s, enemy, 60, 22);
  test::equal(enemyOperatives(view(s, 0)).length(), 0);
  place(s, enemy, 42, 22);
  const auto seen = enemyOperatives(view(s, 0));
  test::equal(seen.length(), 1);
  test::deepEqual(base::Array<double>{seen[0]->x, seen[0]->y, seen[0]->integrity, seen[0]->seat}, base::Array<double>{42, 22, 600, 2});
  test::equal(seen[0]->id, aliasFor(s, 0, enemy));
  place(s, enemy, 60, 22);
  test::equal(enemyOperatives(view(s, 0)).length(), 0, "gone again when it leaves");
}

CL_TEST("fog: whatever an unseen enemy does or is, the view stays byte-identical") {
  const auto x = fogScene();
  const auto y = fogScene();
  place(x, operative(x, 2), 60, 22);
  place(y, operative(y, 2), 66, 17);
  operative(y, 2)->hp = 123;
  y->world->players[2]->credits = 4321;
  assertSameView(x, y, 0, "at the start");
  for (double w = 0; w < 40; w++) {
    // The hidden Operative walks around inside the fog in one world only.
    if (base::mod(w, 10) == 0) send(y, 2, base::make<CommandMove>({.x = 58 + base::mod(w, 20), .y = 16 + base::mod(w, 3) * 4}));
    run(x, 3);
    run(y, 3);
    assertSameView(x, y, 0, base::cat("window ", w, ", seat 0"));
    assertSameView(x, y, 1, base::cat("window ", w, ", seat 1"));
  }
  test::notEqual(base::stringify(view(x, 2)), base::stringify(view(y, 2)), "its own team does see the difference");
}

CL_TEST("cover: a unit in a cover patch is hidden from outside and seen from inside the same patch") {
  const auto s = fogScene();
  const auto enemy = operative(s, 2);
  place(s, operative(s, 0), 36, 22);
  place(s, enemy, 40, 24);
  test::equal(enemy->coverId, 0);
  test::equal(enemyOperatives(view(s, 0)).length(), 0, "four metres away with a clear line, yet hidden");
  test::equal(view(s, 2)->self->inCover, true);
  place(s, operative(s, 1), 41.5, 24.5);
  test::equal(enemyOperatives(view(s, 0)).length(), 1, "an ally inside the patch reveals it to the whole team");
  place(s, operative(s, 1), 26, 18);
  place(s, enemy, 40, 21.5);
  test::equal(enemyOperatives(view(s, 0)).length(), 1, "outside the patch it is visible");
}

CL_TEST("cover: position and Integrity inside cover do not show in the other team's view") {
  const auto x = fogScene();
  const auto y = fogScene();
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) place(s, operative(s, 0), 36, 22);
  place(x, operative(x, 2), 38.5, 24);
  place(y, operative(y, 2), 42, 24.8);
  operative(y, 2)->hp = 50;
  for (double w = 0; w < 10; w++) {
    run(x, 3);
    run(y, 3);
    assertSameView(x, y, 0, base::cat("window ", w));
  }
}

CL_TEST("walls: an enemy behind a wall is hidden even at short distance") {
  const auto s = fogScene();
  const auto enemy = operative(s, 2);
  place(s, operative(s, 0), 40, 16);
  place(s, enemy, 40, 6);
  test::equal(enemyOperatives(view(s, 0)).length(), 0, "ten metres away, wall in between");
  place(s, operative(s, 0), 34.5, 6.5);
  test::equal(enemyOperatives(view(s, 0)).length(), 1, "with a clear line it is seen");
  const auto x = fogScene();
  const auto y = fogScene();
  for (const auto& t : base::Array<base::Ref<Scene>>{x, y}) place(t, operative(t, 0), 40, 16);
  place(x, operative(x, 2), 38, 6);
  place(y, operative(y, 2), 43, 5.5);
  assertSameView(x, y, 0, "where exactly it stands behind the wall does not show");
}

CL_TEST("projectile from the fog: the shot and the damage are perceived, the shooter is not") {
  const auto s = fogScene();
  const auto victim = operative(s, 0);
  const auto shooter = operative(s, 2);
  // Out of the victim's sight (14 m) and inside its own bought reach (15 m). Cover would not do since 2026-11-23:
  // an attack from cover shows the attacker for a while (concealment.test.ts).
  equip(s, 2, {}, {{"attackRange", 18}});
  place(s, victim, 40, 19.5);
  place(s, shooter, 54.8, 19.5);
  test::equal(enemyOperatives(view(s, 0)).length(), 0, "the shooter stands in the fog");
  send(s, 2, base::make<CommandAttack>({.target = aliasFor(s, 2, victim)}));
  const auto shooterAlias = aliasFor(s, 0, shooter);
  const base::Array<ViewEvent> events{};
  bool sawProjectile = false;
  for (double w = 0; w < 12; w++) {
    run(s, 3);
    const auto v = view(s, 0);
    for (const auto& e : v->events) events.push(e);
    test::equal(enemyOperatives(v).length(), 0, "the shooter never appears");
    for (const auto& e : v->entities) {
      if (e->kind != EntityViewKind::projectile) continue;
      sawProjectile = true;
      test::equal(e->sourceId, base::none, "a visible projectile does not name an unseen shooter");
      test::equal(e->targetId, v->self->id);
    }
    for (const auto& t : v->structures) test::notEqual(t->targetId, shooterAlias);
  }
  test::ok(sawProjectile, "the projectile is visible once it is inside the team's vision");
  const auto damage = events.filter([&](ViewEvent e) { return e.is<ViewEventDamage>(); });
  test::ok(damage.length() >= 1, "the hit is perceived");
  for (const auto& d : damage) {
    test::ok(d.is<ViewEventDamage>() && d.as<ViewEventDamage>()->attacker == base::none, "without the attacker");
    test::ok(d.is<ViewEventDamage>() && d.as<ViewEventDamage>()->sourceKind == SourceKind::basicAttack && d.as<ViewEventDamage>()->amount > 0);
  }
  test::equal(events.filter([&](ViewEvent e) { return e.is<ViewEventAttack>(); }).length(), 0, "the launch itself was not seen");
  test::ok(view(s, 2)->events.length() >= 0 && victim->hp < 600);
}

CL_TEST("projectile from the fog: the shooter's hidden state does not change what the victim's team sees") {
  const auto build = [&](double shooterHp) {
    const auto s = fogScene();
    equip(s, 2, {}, {{"attackRange", 18}});
    place(s, operative(s, 0), 40, 19.5);
    place(s, operative(s, 2), 54.8, 19.5);
    operative(s, 2)->hp = shooterHp;
    operative(s, 2)->maxHp = 2000;
    send(s, 2, base::make<CommandAttack>({.target = aliasFor(s, 2, operative(s, 0))}));
    return s;
  };
  const auto x = build(2000);
  const auto y = build(77);
  for (double w = 0; w < 15; w++) {
    run(x, 3);
    run(y, 3);
    assertSameView(x, y, 0, base::cat("window ", w));
  }
}

CL_TEST("handles: activity in the fog does not shift the numbers a team is given") {
  const auto build = [&](bool hiddenFight) {
    const auto s = fogScene();
    run(s, 30 * 30 + 1);
    const auto hidden = operative(s, 2);
    place(s, hidden, 37, 6);
    if (hiddenFight) {
      // The enemy clears the camp in the alley: projectiles are created and die, out of team A's sight.
      const auto camp = *getEntity(s->world, s->world->camps[0]->members[0]);
      send(s, 2, base::make<CommandAttack>({.target = aliasFor(s, 2, camp)}));
    }
    run(s, 10 * 30);
    return s;
  };
  const auto x = build(true);
  const auto y = build(false);
  test::ok(x->world->nextId > y->world->nextId, "the hidden fight did consume entity ids");
  assertSameView(x, y, 0, "team A notices nothing of it");
  // Now something new comes into view in both worlds: it must get the same handle in both.
  const auto dx = createDrone(x->ctx, x->world, 1, 0, DroneType::melee, 38, 22);
  const auto dy = createDrone(y->ctx, y->world, 1, 0, DroneType::melee, 38, 22);
  for (const auto& [s, d] : base::Array<std::tuple<base::Ref<Scene>, base::Ref<Entity>>>{{x, dx}, {y, dy}}) {
    d->speed = 0;
    place(s, d, 38, 22);
  }
  test::notEqual(dx->id, dy->id);
  test::equal(aliasFor(x, 0, dx), aliasFor(y, 0, dy));
  assertSameView(x, y, 0, "identical views although the real ids differ");
  test::ok(view(x, 0)->entities.some([&](base::Ref<EntityView> e) { return e->id == aliasFor(x, 0, dx) && e->kind == EntityViewKind::drone; }));
}

CL_TEST("handles: an old handle cannot be used to probe whether an unseen unit still lives") {
  const auto s = fogScene();
  const auto a = operative(s, 0);
  const auto alive = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 40, 22);
  const auto doomed = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 41, 21);
  for (const auto& d : base::Array<base::Ref<Entity>>{alive, doomed}) {
    d->speed = 0;
    d->atkDamage = 0;
  }
  place(s, alive, 40, 22);
  place(s, doomed, 41, 21);
  const auto aliasAlive = aliasFor(s, 0, alive);
  const auto aliasDoomed = aliasFor(s, 0, doomed);
  test::ok(aliasAlive > 0 && aliasDoomed > 0, "both were seen once");
  // Both leave team A's sight; one of them then dies there.
  place(s, alive, 62, 22);
  place(s, doomed, 63, 21);
  hit(s, doomed, 9999, operative(s, 3));
  run(s, 1);
  test::equal(getEntity(s->world, doomed->id), base::none);
  const base::Array<base::Json> reasons{};
  for (const auto& target : base::Array<double>{aliasAlive, aliasDoomed, 424242}) {
    send(s, 0, base::make<CommandAttack>({.target = target}));
    runUntilApplied(s);
    reasons.push(privateEvents(s, 0, "rejected")[0]["reason"]);
    test::equal(a->order, 0);
  }
  test::deepEqual(reasons, base::Array<std::string>{"notVisible", "notVisible", "notVisible"});
}

CL_TEST("structures: public state is always present, Integrity only while the structure is seen") {
  const auto x = fogScene();
  const auto y = fogScene();
  const auto gate = structure(y, "B.mid.gate");
  const auto outer = structure(y, "B.mid.outer");
  outer->hp = 17;
  gate->hp = 1;
  assertSameView(x, y, 0, "damage to unseen enemy structures does not show");
  const auto v = view(y, 0);
  const auto seenOuter = v->structures.find([&](base::Ref<StructureView> t) { return t->mapId == "B.mid.outer"; });
  test::ok(seenOuter);
  test::deepEqual(
      base::Array<base::Json>{seenOuter->visible, base::toJson(seenOuter->integrity), base::str(seenOuter->status), seenOuter->vulnerable},
      base::Array<base::Json>{false, nullptr, "up", true});
  const auto own = v->structures.find([&](base::Ref<StructureView> t) { return t->mapId == "A.mid.outer"; });
  test::deepEqual(base::Array<base::Json>{own ? base::Json(own->visible) : base::Json{}, own ? base::toJson(own->integrity) : base::Json{}},
                  base::Array<base::Json>{true, 2500});
  place(y, operative(y, 0), 40, 22);
  const auto close = view(y, 0)->structures.find([&](base::Ref<StructureView> t) { return t->mapId == "B.mid.outer"; });
  test::equal(close ? close->integrity : base::Null<double>{base::none}, 17, "seen from close by");
  // Destruction is public, with or without vision.
  place(y, operative(y, 0), 30, 22);
  hit(y, outer, 9999, operative(y, 3));
  run(y, 1);
  const auto after = view(y, 0);
  const auto destroyed = after->structures.find([&](base::Ref<StructureView> t) { return t->mapId == "B.mid.outer"; });
  test::equal(destroyed ? base::Opt<StructureViewStatus>{destroyed->status} : base::none, StructureViewStatus::destroyed);
  test::ok(after->events.some(
      [&](ViewEvent e) { return e.is<ViewEventStructure>() && e.as<ViewEventStructure>()->change == StructureChange::destroyed; }));
}

CL_TEST("players: enemy Credits, last hits and life state are private; own team's are shared") {
  const auto s = fogScene();
  const auto v = view(s, 0);
  for (const auto& p : v->players) {
    if (p->team == TeamName::A) {
      test::equal(p->credits, 1100);
      test::equal(p->alive, true);
      test::equal(p->lastHits, 0);
    } else {
      test::deepEqual(
          base::Array<base::Json>{base::toJson(p->credits), base::toJson(p->lastHits), base::toJson(p->alive), base::toJson(p->respawnTick)},
          base::Array<base::Json>{nullptr, nullptr, nullptr, nullptr});
    }
    test::deepEqual(p->build->augments.keys().sort(),
                    base::Array<std::string>{"attackRange",    "bandwidth",   "bandwidthRegen", "chassis",  "compute",   "critChance",
                                             "energy",         "energyRegen", "fireRate",       "firewall", "healPower", "integrity",
                                             "integrityRegen", "kineticPen",  "lifesteal",      "mobility", "plating",   "projectileSpeed",
                                             "rechargeHaste",  "resilience",  "techPen",        "vision",   "weapon"},
                    "builds are public");
  }
  test::equal(v->self->credits, 1100);
}

CL_TEST("players: rival Credits and last hits become public when the match ends") {
  const auto s = fogScene();
  const auto rival = s->world->players[2];
  rival->credits = 4321;
  rival->lastHits = 17;
  const auto before = view(s, 0)->players[2];
  test::equal(before->credits, base::none);
  test::equal(before->lastHits, base::none);

  s->world->winner = 0;
  const auto after = view(s, 0)->players[2];
  test::equal(after->credits, rival->credits);
  test::equal(after->lastHits, rival->lastHits);
  test::equal(after->alive, base::none);
  test::equal(after->respawnTick, base::none);
  test::equal(after->programs, base::none);
}

CL_TEST("events: unseen deaths and damage stay unseen; the kill feed is public but carries no position") {
  const auto s = fogScene();
  const auto enemyDrone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 66, 22);
  enemyDrone->speed = 0;
  place(s, enemyDrone, 66, 22);
  hit(s, enemyDrone, 100, operative(s, 3));
  hit(s, enemyDrone, 9999, operative(s, 3));
  place(s, operative(s, 2), 64, 20);
  hit(s, operative(s, 2), 9999, operative(s, 1));
  run(s, 1);
  const auto v = view(s, 0);
  test::equal(v->events.filter([&](ViewEvent e) { return e.is<ViewEventDamage>() || e.is<ViewEventDeath>(); }).length(), 0);
  const auto kill = v->events.find([&](ViewEvent e) { return e.is<ViewEventKill>(); });
  test::deepEqual(kill, base::make<ViewEventKill>({.tick = s->world->tick - 1, .victimSeat = 2, .killerSeat = 1, .assistSeats = {}}));
  // Credits earned are told to the earner only.
  test::ok(view(s, 1)->events.some([&](ViewEvent e) { return e.is<ViewEventCredits>() && e.as<ViewEventCredits>()->reason == "kill"; }));
  test::ok(!v->events.some([&](ViewEvent e) { return e.is<ViewEventCredits>(); }));
}

CL_TEST("views: dead units are not shown, and a view shares nothing with the world or with other views") {
  const auto s = fogScene();
  const auto enemy = operative(s, 2);
  place(s, enemy, 40, 22);
  hit(s, enemy, 9999, operative(s, 0));
  run(s, 1);
  test::equal(enemyOperatives(view(s, 0)).length(), 0);
  test::equal(view(s, 2)->self->alive, false);
  test::ok(view(s, 2)->self->respawnIn > 0);

  const auto v = view(s, 0);
  const auto pristine = base::stringify(view(s, 0));
  v->self->x = -1;
  v->entities.setLength(0);
  v->players[0]->build->augments.set("weapon", 99);
  for (const auto& e : v->events) e.visit([](const auto& event) { event->tick = -5; });
  v->structures[0]->x = 12345;
  test::equal(base::stringify(view(s, 0)), pristine, "tampering with a view changes nothing");
  test::equal(s->world->players[0]->build->augments["weapon"], 0);
}

CL_TEST("views: the team view is the player view without the private part") {
  const auto s = fogScene();
  run(s, 3);
  const auto team = buildTeamView(s->ctx, s->world, 0);
  const auto player = view(s, 0);
  test::deepEqual(team->entities, player->entities);
  test::deepEqual(team->structures, player->structures);
  test::ok(!base::toJson(team).asObject().has("self"));
  // An attack order on something the team cannot see is refused; a visible target is accepted.
  send(s, 0, base::make<CommandAttack>({.target = aliasFor(s, 0, structure(s, "B.mid.outer"))}));
  runUntilApplied(s);
  test::equal(view(s, 0)->self->order, SelfViewOrder::none);
  place(s, operative(s, 2), 34, 22);
  orderAttack(s, 0, operative(s, 2));
  const auto mine = view(s, 0)->self;
  test::deepEqual(base::Array<base::Json>{base::str(mine->order), base::toJson(mine->targetId)},
                  base::Array<base::Json>{"attack", aliasFor(s, 0, operative(s, 2))});
}

}  // namespace cl::sim
