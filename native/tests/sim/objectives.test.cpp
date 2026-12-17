// Neutral objectives (M5): camp buffs as granted Programs, pickups, theft and the holder's death, the Relay and
// the Wrecker. The information tests at the end compare two worlds that differ only in what one team cannot see.
#include "sim/systems/objectives.h"
#include "base/test.h"
#include "sim/programs/registry.h"
#include "sim/systems/drones.h"
#include "sim/systems/hashState.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim::objectives_tests {

static base::Ref<Scene> district(bool fast = true, base::Record<base::Json> balance = {});
static void give(base::Ref<Scene> s, double seat, std::string name, double seconds = 120);
static base::Array<base::Ref<Entity>> pickups(base::Ref<Scene> s);
static base::Array<base::Ref<Entity>> sensors(base::Ref<Scene> s, double team);
static base::Ref<Entity> relayMast(base::Ref<Scene> s);
static base::Ref<Entity> wrecker(base::Ref<Scene> s);
static base::Array<std::string> statusKinds(base::Ref<Scene> s, base::Ref<Entity> e);
static void sameTeamView(base::Ref<Scene> x, base::Ref<Scene> y, double team, std::string message);

constexpr double A = 0;
constexpr double A2 = 1;
constexpr double B = 4;
constexpr double B2 = 5;
/** The Relay and the Wrecker on District, and open ground on the top lane. */
static base::Ref<Point> RELAY() {
  static thread_local const auto value = base::make<Point>({.x = 120, .y = 47});
  return value;
}
static base::Ref<Point> PIT() {
  static thread_local const auto value = base::make<Point>({.x = 120, .y = 103});
  return value;
}

/** District with eight seats. `fast` puts both objectives in play from the first second. */
static base::Ref<Scene> district(bool fast, base::Record<base::Json> balance) {
  const auto objectives =
      fast ? base::JsonObject{{"relay", base::JsonObject{{"firstSeconds", 1}}}, {"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}}}}
           : base::JsonObject{};
  const auto patch = base::JsonObject{{"objectives", objectives}};
  patch.assign(balance);
  return scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4, .balance = patch}));
}

static void give(base::Ref<Scene> s, double seat, std::string name, double seconds) {
  grantBuff(base::make<Rt>({.ctx = s->ctx, .world = s->world}), s->world->players[seat], name, s->world->tick + seconds * 30);
  run(s, 2);
}

static base::Array<base::Ref<Entity>> pickups(base::Ref<Scene> s) {
  return s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::pickup && !e->removed; });
}

static base::Array<base::Ref<Entity>> sensors(base::Ref<Scene> s, double team) {
  return s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::sensor && !e->removed && e->team == team; });
}

static base::Ref<Entity> relayMast(base::Ref<Scene> s) {
  return *getEntity(s->world, s->world->relay->entityId);
}

static base::Ref<Entity> wrecker(base::Ref<Scene> s) {
  return *getEntity(s->world, s->world->wrecker->entityId);
}

static base::Array<std::string> statusKinds(base::Ref<Scene> s, base::Ref<Entity> e) {
  return s->world->statuses.filter([&](base::Ref<Status> x) { return x->targetId == e->id; })
      .map([&](base::Ref<Status> x) { return base::str(x->kind); })
      .sort();
}

static void sameTeamView(base::Ref<Scene> x, base::Ref<Scene> y, double team, std::string message) {
  test::equal(base::stringify(buildTeamView(x->ctx, x->world, team)), base::stringify(buildTeamView(y->ctx, y->world, team)), message);
}

// ---- buffs ------------------------------------------------------------------------------------------------------

CL_TEST("buffs: clearing a buff camp drops its pickup at the post; whoever touches it holds the buff for its full length") {
  const auto s = district();
  run(s, 30 * 30 + 1);
  const auto a = operative(s, A);
  const auto index = s->ctx->map->camps.findIndex([&](base::Ref<MapCamp> c) { return c->buff == "BITE" && c->side == TeamName::A; });
  const auto def = s->ctx->map->camps[index];
  place(s, a, def->x + 3, def->y);
  for (const auto& id : s->world->camps[index]->members) hit(s, *getEntity(s->world, id), 9999, a);
  run(s, 1);
  const auto p = pickups(s).get(0);
  test::ok(p.has(), "a pickup lies there");
  test::deepEqual(base::JsonArray{p->subtype, p->x, p->y, p->buffUntil, p->originTeam}, base::JsonArray{"BITE", def->x, def->y, 0, 0});
  test::equal(p->expireTick - s->world->tick, 30 * 30 - 1, "it lies for 30 seconds");
  const auto seen = view(s, A)->entities.find([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::pickup; });
  test::deepEqual(seen ? base::toJson(seen->buffs) : base::Json{}, base::JsonArray{base::JsonObject{{"name", "BITE"}, {"ticksLeft", 120 * 30}}});
  test::equal(seen ? base::Json(seen->inert) : base::Json{}, false);
  place(s, a, def->x + 0.5, def->y);
  run(s, 1);
  test::equal(pickups(s).length(), 0);
  const auto held = s->world->players[A]->buffs;
  test::deepEqual(held.map([&](base::Ref<HeldBuff> b) { return base::JsonArray{b->name, b->until - s->world->tick}; }),
                  base::JsonArray{base::JsonArray{"BITE", 120 * 30 - 1}});
  test::equal(s->world->players[A]->granted.length(), 1, "the buff is one granted Program");
  test::equal(s->world->players[A]->programs.length(), 0, "and no part of the build");
  test::equal(s->world->players[A]->price, 0, "nor of its price");
  test::deepEqual(view(s, A)->self->buffs.map([&](base::Ref<BuffView> b) { return b->name; }), base::JsonArray{"BITE"});
  // The camp returns after its own respawn time (buff camps: 150 s), measured from the kill of its last member.
  test::equal(s->world->camps[index]->respawnTick - s->world->tick, 150 * 30 - 2);
}

CL_TEST("buffs: a pickup that nobody collects disappears") {
  const auto s = district();
  dropPickup(s->ctx, s->world, "BITE", 120, 25, 0, -1);
  run(s, 30 * 30 - 1);
  test::equal(pickups(s).length(), 1);
  run(s, 2);
  test::equal(pickups(s).length(), 0);
}

CL_TEST("BITE: basic attacks slow and burn what they hit, through the status mechanics of Programs") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 118, 24);
  place(s, b, 122, 24);
  give(s, A, "BITE");
  const auto speed = b->speed;
  orderAttack(s, A, b);
  run(s, 20);
  test::deepEqual(statusKinds(s, b), base::JsonArray{"dot", "slow"});
  test::ok(base::abs(b->speed - speed * 0.8) < 1e-9, "slowed by a fifth");
  const auto effects = view(s, B)->self->effects.map([&](base::Ref<EffectView> e) { return base::JsonArray{e->kind, e->hostile}; });
  test::deepEqual(effects.sort(), base::JsonArray{base::JsonArray{"dot", true}, base::JsonArray{"slow", true}}, "the victim sees both on itself");
  double burn = 0;
  for (double i = 0; i < 60; i++) {
    run(s, 1);
    for (const auto& e : s->world->events) {
      if (const auto damage = e.tryAs<SimEventDamage>(); damage && damage->tick == s->world->tick - 1 && damage->instance->programId == "bite")
        burn += damage->amount;
    }
  }
  // 6 + 0.1 x 50 Weapon Power = 11 Tech damage a second against 20 Firewall, in pulses of half a second.
  test::ok(base::abs(burn - 2 * 11 * (100.0 / 120)) < 1e-6, base::cat("the burn's damage carries the buff's Program id (", burn, ")"));
  // It ends on its tick: no new slow afterwards.
  s->world->players[A]->buffs[0]->until = s->world->tick + 1;
  run(s, 3);
  test::equal(s->world->players[A]->buffs.length(), 0);
  test::equal(s->world->players[A]->granted.length(), 0);
  run(s, 6 * 30);
  test::deepEqual(statusKinds(s, b), base::JsonArray{}, "the last burn has run out and nothing renews it");
}

CL_TEST("OVERCLOCK: Bandwidth and Energy regenerate at twice the rate and recharge sources fill 30 % faster") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto slow = active("slow", {base::Json::parse(R"({"block":"del.self","effects":[{"block":"def.heal","amount":1}]})")},
                           {{"charges", base::Json::parse(R"({"block":"act.charges","max":1,"sources":[{"block":"rch.time","seconds":100}]})")}});
  equip(s, A, {slow}, {}, false);
  place(s, a, 120, 25);
  const auto measure = [&]() {
    a->bw = 0;
    a->en = 0;
    const auto ps = programState(s, A, "slow");
    ps->charges = 0;
    ps->fill = 0;
    run(s, 60);
    return base::Array<double>{a->bw, a->en, ps->fill};
  };
  const auto plain = measure();
  give(s, A, "OVERCLOCK");
  test::deepEqual(base::JsonArray{a->resBoost, a->rechargeBoost}, base::JsonArray{1, 0.3});
  const auto boosted = measure();
  test::ok(base::abs(boosted[0] - 2 * plain[0]) < 1e-6, base::cat("Bandwidth ", plain[0], " -> ", boosted[0]));
  test::ok(base::abs(boosted[1] - 2 * plain[1]) < 1e-6, base::cat("Energy ", plain[1], " -> ", boosted[1]));
  test::ok(base::abs(boosted[2] - 1.3 * plain[2]) < 1e-6, base::cat("fill ", plain[2], " -> ", boosted[2]));
  const auto shown = view(s, A)->self->effects.filter([&](base::Ref<EffectView> e) { return e->kind == "buff"; }).map([&](base::Ref<EffectView> e) {
    return base::JsonArray{e->name, e->value, base::toJson(e->ticksLeft)};
  });
  test::deepEqual(shown, base::JsonArray{base::JsonArray{"resourceRegen", 1, nullptr}, base::JsonArray{"recharge", 0.3, nullptr}});
  test::equal(s->world->players[A]->price, view(s, A)->self->buildPrice, "the build's price is unchanged by the buff");
}

CL_TEST("ESCORT: two Sensors circle the holder, see into cover and reveal hidden traps") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  // Team B's Operative hides in the cover patch in the middle of the trench; A looks at it from the alley.
  place(s, a, 110, 75);
  place(s, b, 120, 75);
  test::notEqual(b->coverId, -1, "it stands in cover");
  test::equal(base::bitAnd(b->seenBy, 1) != 0, false, "cover hides it from outside");
  give(s, A, "ESCORT");
  const auto mine = sensors(s, 0);
  test::equal(mine.length(), 2);
  test::ok(mine.every([&](base::Ref<Entity> e) { return e->vision == 12 && e->detects && e->hp == 150; }));
  for (double i = 0; i < 6 * 30; i += 15) {
    run(s, 15);
    test::equal(base::bitAnd(b->seenBy, 1) != 0, true, base::cat("seen in cover at tick ", s->world->tick));
    for (const auto& e : mine) {
      const auto d = base::sqrt((e->x - a->x) * (e->x - a->x) + (e->y - a->y) * (e->y - a->y));
      test::ok(d <= 4 + 1e-6, "a Sensor stays within its circle");
    }
  }
  const auto shown = view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::sensor; });
  test::equal(shown.length(), 2);
  test::ok(shown.every([&](base::Ref<EntityView> e) { return e->vision == 12 && e->detects && e->sourceId == view(s, A)->self->id; }));
  // The other team sees the Sensors as units of team A, without their vision numbers.
  place(s, b, 114, 75);
  const auto theirs = view(s, B)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::sensor; });
  test::ok(theirs.length() > 0 && theirs.every([&](base::Ref<EntityView> e) { return e->team == ViewTeam::A && e->vision == 0 && !e->detects; }));
}

CL_TEST("ESCORT: a hidden trap is seen from the Sensors' whole radius") {
  const auto withBuff = district();
  const auto without = district();
  const auto trap = active(
      "mine", {base::JsonObject{{"block", "wld.trap"}, {"range", 12}, {"radius", 1}, {"revealRange", 3}, {"onTrigger", base::JsonArray{HIT_50()}}}});
  for (const auto& s : base::Array<base::Ref<Scene>>{withBuff, without}) {
    equip(s, B, {trap});
    place(s, operative(s, A), 112, 24);
    place(s, operative(s, B), 126, 24);
  }
  give(withBuff, A, "ESCORT");
  run(without, 2);
  for (const auto& s : base::Array<base::Ref<Scene>>{withBuff, without}) {
    test::equal(cast(s, B, "mine", base::make<CastOptions>({.x = 120, .y = 24}))->reason, base::none);
    run(s, 3);
  }
  test::equal(view(without, A)->zones.length(), 0, "8 m away the trap is hidden");
  test::deepEqual(view(withBuff, A)->zones.map([&](base::Ref<ZoneView> z) { return z->kind; }), base::JsonArray{"trap"}, "the Sensors show it");
}

CL_TEST("ESCORT: an enemy Operative can shoot a Sensor down; it is not replaced, and nothing else attacks it") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 116, 24);
  place(s, b, 122, 24);
  give(s, A, "ESCORT");
  const auto drone = createDrone(s->ctx, s->world, 1, 0, DroneType::ranged, 121, 26);
  run(s, 30);
  test::notEqual(drone->targetId, 0, "the Drone found a target");
  test::ok(sensors(s, 0).every([&](base::Ref<Entity> e) { return e->id != drone->targetId; }), "and it is not a Sensor");
  const auto target = sensors(s, 0)[0];
  orderAttack(s, B, target);
  run(s, 5 * 30);
  test::equal(sensors(s, 0).length(), 1, "one Sensor is gone");
  test::equal(s->world->players[A]->buffs.length(), 1, "the buff itself stays");
  run(s, 20 * 30);
  test::equal(sensors(s, 0).length(), 1, "and no new Sensor comes");
  // Own Sensors are no targets, and an attack-move does not pick an enemy's.
  send(s, A, base::make<CommandAttack>({.target = aliasFor(s, A, sensors(s, 0)[0])}));
  runUntilApplied(s);
  test::equal(privateEvents(s, A, "rejected")[0]["reason"], "friendly");
}

CL_TEST("buffs: several different buffs can be held; the same one again only moves its end") {
  const auto s = district();
  give(s, A, "BITE", 100);
  give(s, A, "OVERCLOCK", 60);
  give(s, A, "BITE", 40);
  const auto p = s->world->players[A];
  test::deepEqual(p->buffs.map([&](base::Ref<HeldBuff> b) { return b->name; }), base::JsonArray{"BITE", "OVERCLOCK"});
  test::equal(p->granted.length(), 2, "BITE is granted once");
  const auto until = p->buffs[0]->until;
  give(s, A, "BITE", 200);
  test::ok(p->buffs[0]->until > until, "the later end counts");
  test::equal(p->granted.length(), 2);
}

CL_TEST("buffs: when the holder dies its buffs fall as pickups with the time they had left; the killer's team can steal them") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 118, 24);
  place(s, b, 124, 24);
  give(s, A, "BITE", 100);
  give(s, A, "ESCORT", 80);
  const auto ends = s->world->players[A]->buffs.map([&](base::Ref<HeldBuff> x) { return x->until; });
  test::equal(sensors(s, 0).length(), 2);
  hit(s, a, 99999, b);
  run(s, 1);
  test::equal(a->alive, false);
  test::equal(s->world->players[A]->buffs.length(), 0);
  test::equal(s->world->players[A]->granted.length(), 0);
  test::equal(sensors(s, 0).length(), 0, "the Sensors go with their holder");
  const auto dropped = pickups(s);
  test::deepEqual(dropped.map([&](base::Ref<Entity> p) { return base::JsonArray{p->subtype, p->buffUntil, p->originTeam}; }),
                  base::JsonArray{base::JsonArray{"BITE", ends[0], 0}, base::JsonArray{"ESCORT", ends[1], 0}});
  test::ok(dropped.every([&](base::Ref<Entity> p) { return base::abs(p->x - 118) < 1 && p->y == 24; }), "where it died");
  test::deepEqual(
      view(s, B)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::pickup; }).map([&](base::Ref<EntityView> e) {
        return e->buffs[0]->ticksLeft;
      }),
      ends.map([&](double t) { return t - s->world->tick; }));
  // The killer steps on one of them (the two lie 0.9 m apart): the buff is its own now, until the same tick.
  place(s, b, dropped[0]->x - 0.7, dropped[0]->y);
  run(s, 1);
  const auto stolen = s->world->events.find([&](SimEvent e) { return e.is<SimEventPickup>(); });
  const auto pickup = stolen ? (*stolen).tryAs<SimEventPickup>() : base::Opt<base::Ref<SimEventPickup>>{};
  test::deepEqual(pickup ? base::Json(base::JsonArray{pickup->seat, pickup->buff, pickup->originTeam, pickup->fresh}) : base::Json{},
                  base::JsonArray{B, "BITE", 0, false});
  test::deepEqual(s->world->players[B]->buffs.map([&](base::Ref<HeldBuff> x) { return base::JsonArray{x->name, x->until}; }),
                  base::JsonArray{base::JsonArray{"BITE", ends[0]}});
  // A team mate of the dead holder saves the other one.
  place(s, operative(s, A2), dropped[1]->x + 0.7, dropped[1]->y);
  run(s, 2);
  test::deepEqual(s->world->players[A2]->buffs.map([&](base::Ref<HeldBuff> x) { return base::JsonArray{x->name, x->until}; }),
                  base::JsonArray{base::JsonArray{"ESCORT", ends[1]}});
  test::equal(sensors(s, 0).length(), 2, "with fresh Sensors");
  // The dead holder comes back without them.
  run(s, 30 * 30);
  test::equal(a->alive, true);
  test::equal(s->world->players[A]->buffs.length(), 0);
}

CL_TEST("buffs: a holder that dies against a wall drops its buffs on walkable ground, where another Operative collects both") {
  const auto s = district();
  const auto grid = s->ctx->grid;
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  // In the passage from the top lane down towards the Relay, against its east wall.
  const double x = 102.75;
  const double y = 36.25;
  test::ok(isNav(grid, x, y, a->radius) && isNav(grid, x - 0.45, y, a->radius), "open ground at the holder and west of it");
  test::ok(!isNav(grid, x + 0.45, y, a->radius), "the wall where the second drop would lie");
  place(s, a, x, y);
  give(s, A, "BITE", 100);
  give(s, A, "ESCORT", 80);
  hit(s, a, 99999, b);
  run(s, 1);
  test::equal(a->alive, false);
  const auto dropped = pickups(s);
  test::deepEqual(dropped.map([&](base::Ref<Entity> p) { return p->subtype; }), base::JsonArray{"BITE", "ESCORT"});
  test::ok(dropped.every([&](base::Ref<Entity> p) { return isNav(grid, p->x, p->y, a->radius); }), "both lie on walkable ground");
  test::ok(dropped.every([&](base::Ref<Entity> p) { return p->x <= x && base::abs(p->x - x) < 1 && p->y == y; }),
           "on this side of the wall, where it died");
  // A team mate of the dead holder walks to where it died and picks up both.
  const auto a2 = operative(s, A2);
  place(s, a2, x - 2, y + 5);
  test::ok(send(s, A2, base::make<CommandMove>({.type = CommandTag::move, .x = x, .y = y})));
  for (double i = 0; i < 10 * 30 && s->world->players[A2]->buffs.length() < 2; i++) run(s, 1);
  test::deepEqual(s->world->players[A2]->buffs.map([&](base::Ref<HeldBuff> h) { return h->name; }).sort(), base::JsonArray{"BITE", "ESCORT"});
  test::equal(pickups(s).length(), 0);
}

CL_TEST("buffs: a holder that dies deep inside a wall while phasing drops its buff back on walkable ground") {
  const auto s = district();
  const auto a = operative(s, A);
  equip(s, A, {active("phase", {base::JsonObject{{"block", "mob.terrain_pass"}, {"seconds", 3}}})});
  place(s, a, 120, 20);
  give(s, A, "BITE");
  cast(s, A, "phase");
  run(s, 3);
  test::ok(send(s, A, base::make<CommandMove>({.x = 120, .y = 10})));
  run(s, 75);
  test::equal(a->y, 10, "the holder walked through the north wall of the top lane");
  hit(s, a, 99999, operative(s, B));
  run(s, 1);
  const auto dropped = pickups(s);
  test::equal(dropped.length(), 1);
  test::ok(isNav(s->ctx->grid, dropped[0]->x, dropped[0]->y, a->radius));
}

CL_TEST("buffs: the clock of a dropped buff keeps running on the ground") {
  const auto s = district();
  const auto a = operative(s, A);
  place(s, a, 118, 24);
  give(s, A, "BITE", 5);
  hit(s, a, 99999, operative(s, B));
  run(s, 1);
  const auto p = pickups(s)[0];
  test::equal(p->expireTick, p->buffUntil, "it lies no longer than the buff has left");
  run(s, 5 * 30);
  test::equal(pickups(s).length(), 0);
}

CL_TEST("buffs: of two Operatives that touch a pickup in the same tick the nearer one gets it, at equal distance by tick parity") {
  const auto nearer = district();
  dropPickup(nearer->ctx, nearer->world, "BITE", 120, 25, 0, -1);
  place(nearer, operative(nearer, A), 120.6, 25);
  place(nearer, operative(nearer, B), 119.7, 25);
  run(nearer, 1);
  test::equal(nearer->world->players[B]->buffs.length(), 1, "0.3 m beats 0.6 m, whatever the seat order");
  const base::Array<double> winners;
  for (const auto& wait : base::Array<double>{0, 1}) {
    const auto s = district();
    run(s, wait);
    dropPickup(s->ctx, s->world, "BITE", 120, 25, 0, -1);
    place(s, operative(s, A), 120.5, 25);
    place(s, operative(s, B), 119.5, 25);
    run(s, 1);
    winners.push(s->world->players[A]->buffs.length() == 1 ? A : B);
  }
  test::deepEqual(winners, base::Array<double>{A, B}, "even tick: the lower seat, odd tick: the higher seat");
}

CL_TEST("buffs: st.boost and wld.sensor are priced and purchasable in BLOCKS") {
  const auto s = district();
  test::ok(BLOCKS().get("st.boost") && BLOCKS().get("wld.sensor"));
  for (const auto& node : base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 1}},
                                          base::JsonObject{{"block", "wld.sensor"}, {"vision", 12}}}) {
    const auto r = normaliseBuild(
        s->ctx->rules,
        base::JsonObject{{"augments", base::JsonObject{}},
                         {"programs", base::JsonArray{base::JsonObject{
                                          {"id", "x"}, {"root", base::JsonObject{{"block", "act.passive"}, {"standing", base::JsonArray{node}}}}}}}});
    test::equal(r.is<BuildProblem>(), false);
  }
}

// ---- Relay ------------------------------------------------------------------------------------------------------

CL_TEST("Relay: it cannot be taken before its start time, then by standing at it uncontested for the capture time") {
  const auto s = district(false);
  const auto a = operative(s, A);
  place(s, a, RELAY()->x + 3, RELAY()->y);
  run(s, 60 * 30);
  test::equal(s->world->relay->owner, -1, "nothing before two minutes");
  test::equal(view(s, A)->objectives[0]->up, false);
  run(s, 60 * 30);
  test::equal(s->world->relay->capTicks, 0);
  run(s, 8 * 30 - 1);
  test::equal(s->world->relay->owner, -1);
  const auto progress = view(s, A)->objectives[0];
  test::deepEqual(base::JsonArray{base::toJson(progress->capturingTeam), progress->up, base::toJson(progress->owner)},
                  base::JsonArray{"A", true, nullptr});
  test::ok(progress->captureProgress.has() && *progress->captureProgress > 0.99);
  run(s, 1);
  test::equal(s->world->relay->owner, 0);
  for (const auto& team : base::Array<double>{0, 1}) {
    const auto ev = s->world->teamEvents[team].find([&](ViewEvent e) { return e.is<ViewEventObjective>(); });
    test::deepEqual(
        ev,
        base::JsonObject{
            {"type", "objective"}, {"tick", s->world->tick - 1}, {"objective", "relay"}, {"change", "captured"}, {"team", "A"}, {"lane", nullptr}},
        "announced to both teams");
  }
  test::equal(relayMast(s)->team, 0);
  const auto pub = view(s, B)->objectives[0];
  test::deepEqual(base::JsonArray{base::toJson(pub->owner), base::toJson(pub->lockedUntilTick), pub->visible, base::toJson(pub->captureProgress)},
                  base::JsonArray{"A", s->world->tick - 1 + s->ctx->rules->relay->lockTicks, false, nullptr});
}

CL_TEST("Relay: both teams at it stall the capture, leaving lets it run back, and a lock protects a fresh holder") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  run(s, 31);
  place(s, a, RELAY()->x + 3, RELAY()->y);
  run(s, 4 * 30);
  test::equal(s->world->relay->capTicks, 120);
  place(s, b, RELAY()->x - 3, RELAY()->y);
  run(s, 3 * 30);
  test::equal(s->world->relay->capTicks, 120, "contested: nothing moves");
  place(s, a, 120, 25);
  place(s, b, 124, 25);
  run(s, 30);
  test::deepEqual(base::JsonArray{s->world->relay->capTeam, s->world->relay->capTicks}, base::JsonArray{0, 90}, "nobody there: it runs back");
  // Team B starts its own capture: A's progress is gone at once.
  place(s, b, RELAY()->x - 3, RELAY()->y);
  run(s, 1);
  test::deepEqual(base::JsonArray{s->world->relay->capTeam, s->world->relay->capTicks}, base::JsonArray{1, 1});
  run(s, 8 * 30);
  test::equal(s->world->relay->owner, 1);
  const auto taken = s->world->tick;
  // Recapture: during the lock team A makes no progress, after it the same capture takes the Relay over.
  place(s, b, 124, 25);
  place(s, a, RELAY()->x + 3, RELAY()->y);
  run(s, s->ctx->rules->relay->lockTicks - 30);
  test::deepEqual(base::JsonArray{s->world->relay->owner, s->world->relay->capTicks}, base::JsonArray{1, 0}, "locked");
  run(s, 30 + 8 * 30);
  test::equal(s->world->relay->owner, 0, "retaken");
  test::ok(s->world->tick - taken >= s->ctx->rules->relay->lockTicks + 8 * 30);
  // The holder standing at its own Relay keeps an enemy from taking it.
  run(s, s->ctx->rules->relay->lockTicks + 30);
  place(s, b, RELAY()->x - 3, RELAY()->y);
  run(s, 20 * 30);
  test::equal(s->world->relay->owner, 0, "defended by presence");
}

CL_TEST("Relay: the holder's team earns its income and sees the trench, but not into cover") {
  const auto s = district();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto b2 = operative(s, B2);
  run(s, 31);
  // Team B stands in the trench far from any unit of team A: one in the open, one in the cover patch.
  place(s, b, 120, 90);
  place(s, b2, 120, 75);
  place(s, a, RELAY()->x + 3, RELAY()->y);
  test::equal(base::bitAnd(b->seenBy, 1) != 0, false);
  run(s, 8 * 30 + 1);
  test::equal(s->world->relay->owner, 0);
  test::equal(base::bitAnd(b->seenBy, 1) != 0, true, "the trench is in sight");
  test::equal(base::bitAnd(b2->seenBy, 1) != 0, false, "cover still hides");
  test::ok(view(s, A)->entities.some([&](base::Ref<EntityView> e) { return e->seat == B; }));
  // Outside the trench the Relay shows nothing.
  place(s, b, 129, 75);
  run(s, 1);
  test::equal(base::bitAnd(b->seenBy, 1) != 0, false);
  const auto before = s->world->players.map([&](base::Ref<Player> p) { return p->credits; });
  run(s, 60 * 30);
  const auto gain = s->world->players.map([&](base::Ref<Player> p, double i) { return p->credits - before[i]; });
  const auto relay = 60 * s->ctx->rules->relay->incomePerSecond;
  test::ok(relay > 0);
  test::deepEqual(gain.slice(0, 4), base::JsonArray{180 + relay, 180 + relay, 180 + relay, 180 + relay},
                  "passive 3 a second plus the Relay's income, for every member");
  test::deepEqual(gain.slice(4), base::JsonArray{180, 180, 180, 180});
  test::equal(s->world->players[A2]->relayCredits, relay);
}

// ---- Wrecker ----------------------------------------------------------------------------------------------------

CL_TEST("Wrecker: it stands in its pit from its spawn time, fights back, and recovers when it is left alone") {
  const auto s = district(false);
  const auto w = wrecker(s);
  test::equal(w->alive, false);
  test::equal(view(s, A)->objectives[1]->up, false);
  test::equal(view(s, A)->objectives[1]->respawnTick, 300 * 30);
  run(s, 300 * 30 + 1);
  test::deepEqual(base::JsonArray{w->alive, w->hp, w->x, w->y, w->inert}, base::JsonArray{true, 4000, PIT()->x, PIT()->y, false});
  test::ok(s->world->teamEvents[0].some([&](ViewEvent e) {
    const auto objective = e.tryAs<ViewEventObjective>();
    return objective && objective->change == ViewEventObjectiveChange::spawned;
  }),
           "its return is announced");
  const auto a = operative(s, A);
  place(s, a, PIT()->x - 5, PIT()->y);
  run(s, 3 * 30);
  test::equal(a->hp, a->maxHp, "it leaves a bystander alone");
  orderAttack(s, A, w);
  run(s, 4 * 30);
  test::ok(w->hp < 4000 && a->hp < a->maxHp && w->targetId == a->id);
  send(s, A, base::make<CommandMove>({.x = 120, .y = 80}));
  run(s, 12 * 30);
  test::deepEqual(base::JsonArray{w->targetId, w->hp}, base::JsonArray{0, 4000}, "beyond its leash it gives up and recovers");
}

CL_TEST("Wrecker: it turns on the attacker with the most Integrity, so a team shares its fire") {
  const auto s = district();
  run(s, 31);
  const auto w = wrecker(s);
  const auto a = operative(s, A);
  const auto a2 = operative(s, A2);
  place(s, a, PIT()->x - 5, PIT()->y);
  place(s, a2, PIT()->x + 5, PIT()->y);
  orderAttack(s, A, w);
  orderAttack(s, A2, w);
  const base::Set<double> targets;
  for (double i = 0; i < 16 * 30; i++) {
    run(s, 1);
    if (w->targetId != 0) targets.add(w->targetId);
  }
  test::deepEqual(base::Array<double>::from(targets).sort(), base::Array<double>{a->id, a2->id}.sort(), "both were its target in turn");
  test::ok(a->hp < a->maxHp && a2->hp < a2->maxHp);
  test::ok(base::abs(a->hp - a2->hp) < 200, "and the damage is spread");
}

CL_TEST("Wrecker: the team of the killing blow takes it; its mech sets off to the lane the rule names and pushes it") {
  const auto s =
      district(true, {{"objectives", base::Json::parse(R"({"relay":{"firstSeconds":1},"wrecker":{"firstSpawnSeconds":1,"respawnSeconds":100}})")}});
  run(s, 31);
  const auto w = wrecker(s);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, PIT()->x - 5, PIT()->y);
  place(s, b, PIT()->x + 5, PIT()->y);
  // Team A did the work, team B lands the last hit: a steal.
  hit(s, w, 3900, a);
  const auto credits = s->world->players.map([&](base::Ref<Player> p) { return p->earned; });
  hit(s, w, 500, b);
  run(s, 1);
  const auto takenAt = s->world->tick - 1;
  test::equal(w->alive, false);
  test::deepEqual(base::JsonArray{s->world->wrecker->takenBy, s->world->wrecker->lane, s->world->wrecker->respawnTick},
                  base::JsonArray{1, 1, takenAt + 100 * 30});
  const auto paid = s->world->players.map([&](base::Ref<Player> p, double i) { return p->earned - credits[i]; });
  test::deepEqual(paid, base::JsonArray{0, 0, 0, 0, 50, 50, 50, 50}, "every member of the taking team is paid");
  for (const auto& team : base::Array<double>{0, 1}) {
    const auto ev = s->world->teamEvents[team].find([&](ViewEvent e) {
      const auto objective = e.tryAs<ViewEventObjective>();
      return objective && objective->change == ViewEventObjectiveChange::taken;
    });
    test::deepEqual(
        ev,
        base::JsonObject{{"type", "objective"}, {"tick", takenAt}, {"objective", "wrecker"}, {"change", "taken"}, {"team", "B"}, {"lane", "bottom"}});
  }
  const auto pub = view(s, A)->objectives[1];
  test::deepEqual(base::JsonArray{pub->up, base::toJson(pub->owner), base::toJson(pub->lane), base::toJson(pub->respawnTick)},
                  base::JsonArray{false, "B", "bottom", takenAt + 100 * 30});
  run(s, 5 * 30);
  const auto mech = s->world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::drone && e->subtype == "wrecker"; });
  test::ok(mech.has(), "the mech sets off five seconds later");
  test::deepEqual(base::JsonArray{mech->team, mech->lane, mech->hp, mech->prefersStructures, mech->reward},
                  base::JsonArray{1, 1, s->ctx->rules->wrecker->mech->maxHp, true, s->ctx->rules->wrecker->mechReward});
  place(s, a, 120, 60);
  place(s, b, 124, 60);
  const auto outer = structure(s, "A.bottom.outer");
  run(s, 45 * 30);
  test::ok(mech->y > 118 && mech->x < 100,
           base::cat("it walked down the trench and along the bottom lane (", base::toFixed(mech->x, 1), ", ", base::toFixed(mech->y, 1), ")"));
  test::ok(outer->hp < outer->maxHp, "and works on team A's outer Node");
  // Killing it pays the last hitter like a Drone.
  const auto before = s->world->players[A]->credits;
  hit(s, *mech, 99999, a);
  run(s, 1);
  test::equal(s->world->players[A]->credits - before >= 120, true);
  // The neutral machine is back after its respawn time, whatever became of the mech.
  run(s, takenAt + 100 * 30 + 1 - s->world->tick);
  test::deepEqual(base::JsonArray{w->alive, w->hp}, base::JsonArray{true, 4000});
}

CL_TEST("Wrecker: the mech joins the lane on which its team is furthest ahead; level lanes go to the one nearest the pit") {
  const auto s = district();
  test::equal(wreckerLane(s->ctx, s->world, 0, PIT()->x, PIT()->y), 1, "level: bottom, next to the pit");
  test::equal(wreckerLane(s->ctx, s->world, 1, PIT()->x, PIT()->y), 1);
  structure(s, "B.top.outer")->alive = false;
  test::equal(wreckerLane(s->ctx, s->world, 0, PIT()->x, PIT()->y), 0, "team A is ahead on top");
  test::equal(wreckerLane(s->ctx, s->world, 1, PIT()->x, PIT()->y), 1, "that says nothing about team B");
  structure(s, "B.bottom.outer")->alive = false;
  structure(s, "B.bottom.gate")->alive = false;
  test::equal(wreckerLane(s->ctx, s->world, 0, PIT()->x, PIT()->y), 1);
}

// ---- information ------------------------------------------------------------------------------------------------

CL_TEST("information: buffs, their holders, pickups and Sensors in the fog change nothing in the other team's view") {
  const auto x = district();
  const auto y = district();
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) {
    place(s, operative(s, B), 166, 60);
    place(s, operative(s, B2), 170, 62);
    run(s, 2);
  }
  // Only in x: team B holds two buffs (with Sensors), and a pickup lies at its camp.
  give(x, B, "ESCORT");
  give(x, B2, "BITE");
  dropPickup(x->ctx, x->world, "OVERCLOCK", 148.5, 61, 0, 1);
  run(y, 4);
  for (double w = 0; w < 30; w++) {
    if (w == 5)
      for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) send(s, B, base::make<CommandMove>({.x = 156, .y = 44}));
    run(x, 3);
    run(y, 3);
    sameTeamView(x, y, 0, base::cat("window ", w));
  }
  test::notEqual(base::stringify(buildTeamView(x->ctx, x->world, 1)), base::stringify(buildTeamView(y->ctx, y->world, 1)),
                 "team B does see its own buffs");
  // The death of the holder out of sight: the drop is not announced either (the kill feed is, in both worlds).
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) hit(s, operative(s, B2), 99999, operative(s, A));
  run(x, 1);
  run(y, 1);
  test::equal(pickups(x).length(), 2);
  for (double w = 0; w < 5; w++) {
    run(x, 3);
    run(y, 3);
    sameTeamView(x, y, 0, base::cat("after the death, window ", w));
  }
}

CL_TEST("information: a capture of the Relay in progress is known only at the Relay; the change of holder is public") {
  const auto x = district();
  const auto y = district();
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) run(s, 31);
  // In x team B stands at the Relay; in y the same Operative stands just outside the capture radius. Team A is
  // at home and sees neither.
  place(x, operative(x, B), RELAY()->x + 3, RELAY()->y);
  place(y, operative(y, B), RELAY()->x + 8, RELAY()->y);
  for (double t = 0; t < 8 * 30 - 1; t++) {
    run(x, 1);
    run(y, 1);
    if (base::mod(t, 3) == 0) sameTeamView(x, y, 0, base::cat("tick ", t));
  }
  test::ok(x->world->relay->capTicks > 200 && y->world->relay->capTicks == 0);
  test::equal(view(x, B)->objectives[0]->capturingTeam, TeamName::B, "the capturing team sees its own progress");
  run(x, 1);
  run(y, 1);
  const auto a = buildTeamView(x->ctx, x->world, 0);
  test::equal(a->objectives[0]->owner, TeamName::B);
  test::ok(a->events.some([&](ViewEvent e) {
    const auto objective = e.tryAs<ViewEventObjective>();
    return objective && objective->change == ViewEventObjectiveChange::captured;
  }),
           "the capture itself reaches team A");
  // Team A now tries to retake it out of team B's units' sight: the holder still learns of it, through the mast.
  run(x, x->ctx->rules->relay->lockTicks + 30);
  place(x, operative(x, B), 200, 75);
  place(x, operative(x, A), RELAY()->x - 3, RELAY()->y);
  run(x, 30);
  const auto holder = view(x, B)->objectives[0];
  test::deepEqual(base::JsonArray{holder->visible, base::toJson(holder->capturingTeam)}, base::JsonArray{true, "A"});
  test::ok(view(x, B)->entities.some([&](base::Ref<EntityView> e) { return e->seat == A; }), "and sees who it is: the Relay shows the trench");
}

CL_TEST("information: a fight with the Wrecker out of sight leaves the other team's view untouched; its take is public") {
  const auto x = district();
  const auto y = district();
  for (const auto& s : base::Array<base::Ref<Scene>>{x, y}) {
    run(s, 31);
    place(s, operative(s, B), PIT()->x + 5, PIT()->y);
  }
  orderAttack(x, B, wrecker(x));
  run(y, x->world->tick - y->world->tick);
  for (double w = 0; w < 40; w++) {
    run(x, 3);
    run(y, 3);
    sameTeamView(x, y, 0, base::cat("window ", w));
  }
  test::ok(wrecker(x)->hp < wrecker(y)->hp, "in x the Wrecker is being fought");
  const auto pit = view(x, A)->objectives[1];
  test::deepEqual(base::JsonArray{pit->visible, pit->up, base::toJson(pit->owner)}, base::JsonArray{false, true, nullptr});
  test::equal(view(x, A)->entities.some([&](base::Ref<EntityView> e) { return e->subtype == "wrecker"; }), false);
  hit(x, wrecker(x), 99999, operative(x, B));
  run(x, 1);
  test::ok(buildTeamView(x->ctx, x->world, 0)->events.some([&](ViewEvent e) {
    const auto objective = e.tryAs<ViewEventObjective>();
    return objective && objective->change == ViewEventObjectiveChange::taken && objective->team == TeamName::B && objective->lane == "bottom";
  }));
}

CL_TEST("determinism: a match with every objective in play gives the same hashes twice") {
  const auto play = [&]() {
    const auto s = district();
    run(s, 31);
    const base::Array<std::string> hashes;
    give(s, A, "ESCORT");
    give(s, B, "BITE");
    place(s, operative(s, A), RELAY()->x + 3, RELAY()->y);
    place(s, operative(s, B), PIT()->x + 5, PIT()->y);
    place(s, operative(s, B2), PIT()->x - 5, PIT()->y);
    orderAttack(s, B, wrecker(s));
    orderAttack(s, B2, wrecker(s));
    for (double w = 0; w < 200; w++) {
      if (w == 90) send(s, A, base::make<CommandMove>({.x = PIT()->x, .y = PIT()->y - 4}));
      if (w == 150) hit(s, wrecker(s), 99999, operative(s, A));
      run(s, 3);
      hashes.push(hashWorld(s->world));
    }
    test::equal(s->world->relay->owner, 0);
    test::equal(s->world->wrecker->takenBy, 0);
    return hashes;
  };
  const auto first = play();
  const auto second = play();
  test::deepEqual(first, second);
}

CL_TEST("objectives: a map without them, and objectives switched off in the data, play as before") {
  const auto tiny = scene();
  test::deepEqual(base::JsonArray{tiny->world->relay->entityId, tiny->world->wrecker->entityId}, base::JsonArray{0, 0});
  test::deepEqual(view(tiny, 0)->objectives, base::JsonArray{});
  run(tiny, 60);
  const auto off = scene(base::make<SceneOptions>(
      {.map = loadMap("district"),
       .teamSize = 4,
       .balance = base::JsonObject{{"objectives", base::Json::parse(R"({"relay":{"implemented":false},"wrecker":{"implemented":false}})")}}}));
  const auto w = wrecker(off);
  test::ok(w->inert && w->alive && relayMast(off)->inert);
  place(off, operative(off, A), RELAY()->x + 3, RELAY()->y);
  run(off, 400 * 30);
  test::equal(off->world->relay->owner, -1);
  test::equal(w->inert, true);
  test::deepEqual(view(off, A)->objectives.map([&](base::Ref<ObjectiveView> o) { return o->up; }), base::JsonArray{false, false});
}

}  // namespace cl::sim::objectives_tests
