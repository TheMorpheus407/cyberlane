// Information tests for Programs: everything a Program creates goes through the same vision filter as the rest.
// Builds (definitions and standing values) are public; charges, resources and what happens in the fog are not.
// Where possible the test is indistinguishability: two worlds that differ only in hidden state must give
// byte-identical views to the team that cannot see the difference.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static void sameView(base::Ref<Scene> x, base::Ref<Scene> y, double seat, std::string message);
static base::Array<base::Record<base::Json>> events(base::Ref<PlayerView> v, std::string type);
static base::Ref<Scene> fog();

static base::Ref<ProgramDef> SHOT() {
  static thread_local const auto value =
      active("shot", {base::JsonObject{{"block", "del.line"},
                                       {"range", 40},
                                       {"width", 1.2},
                                       {"speed", 15},
                                       {"onHit", base::JsonArray{HIT_50(), base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 2}}}}}});
  return value;
}

static base::Ref<ProgramDef> POOL() {
  static thread_local const auto value = active(
      "pool", {base::JsonObject{
                  {"block", "del.circle"},
                  {"range", 12},
                  {"radius", 1},
                  {"atPoint", base::JsonArray{base::JsonObject{
                                  {"block", "wld.zone"},
                                  {"radius", 3},
                                  {"seconds", 6},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}, {"type", "override"}}}}}}}}});
  return value;
}

static base::Ref<ProgramDef> LATE() {
  static thread_local const auto value = active(
      "late", {base::JsonObject{{"block", "del.circle"}, {"range", 12}, {"radius", 2.5}, {"delay", 2}, {"effects", base::JsonArray{HIT_50()}}}});
  return value;
}

static base::Ref<ProgramDef> WINDUP() {
  static thread_local const auto value =
      active("windup", {base::JsonObject{{"block", "del.line"}, {"range", 12}, {"width", 1}, {"speed", 20}, {"onHit", base::JsonArray{HIT_50()}}}},
             {{"castTime", 1}});
  return value;
}

static base::Ref<ProgramDef> ZAP() {
  static thread_local const auto value = targeted("zap", {HIT_50()}, 14);
  return value;
}

static void sameView(base::Ref<Scene> x, base::Ref<Scene> y, double seat, std::string message) {
  test::equal(base::stringify(view(x, seat)), base::stringify(view(y, seat)), message);
}

static base::Array<base::Record<base::Json>> events(base::Ref<PlayerView> v, std::string type) {
  return v->events.filter([&](ViewEvent e) { return base::str(CL_GET(e, type)) == type; }).map([](ViewEvent e) {
    return base::toJson(e).asObject();
  });
}

/**
 * Team A's Operative stands at x = 20. Its team's outer Node at (30, 20) sees 12 m, so along y = 17 team A sees
 * to about x = 41.6. Team B's Operative stands in the fog at x = 46.
 */
static base::Ref<Scene> fog() {
  const auto s = duel(26);
  place(s, operative(s, A), 20, 17);
  place(s, operative(s, B), 46, 17);
  equip(s, B, {SHOT(), POOL(), LATE(), WINDUP(), ZAP()});
  return s;
}

CL_TEST("information: builds are public, with definitions and standing price, also for enemies nobody sees") {
  const auto s = fog();
  const auto v = view(s, A);
  const auto enemy = v->players[B];
  test::deepEqual(enemy->build->programs.map([](base::Ref<ProgramDef> p) { return p->id; }),
                  base::Array<std::string>{"shot", "pool", "late", "windup", "zap"});
  test::equal(enemy->build->programs[0]->root["block"], "act.active", "the whole definition, normalised");
  test::ok(enemy->buildPrice > 500, "and what the build is worth");
  test::equal(enemy->programs, base::none, "but not its charges");
  test::equal(enemy->credits, base::none);
  const auto own = view(s, B);
  test::deepEqual(own->self->programs.map([](base::Ref<ProgramStateView> p) { return base::JsonArray{p->id, p->charges, p->maxCharges}; }),
                  base::JsonArray{base::JsonArray{"shot", 1, 1}, base::JsonArray{"pool", 1, 1}, base::JsonArray{"late", 1, 1},
                                  base::JsonArray{"windup", 1, 1}, base::JsonArray{"zap", 1, 1}});
  test::equal(view(s, 3)->players[B]->programs->length(), 5, "team mates see each other's charges");
  // A view cannot be used to change a build.
  test::frozen();
  v->players[B]->build->programs.setLength(0);
  test::equal(view(s, A)->players[B]->build->programs.length(), 5);
}

CL_TEST("information: charges, resources and wind-ups of an unseen enemy do not change what the other team is told") {
  const auto x = fog();
  const auto y = fog();
  // In y the enemy has spent charges and resources, is in the middle of a wind-up and has toggled nothing visible.
  const auto e = operative(y, B);
  programState(y, B, "shot")->charges = 0;
  programState(y, B, "pool")->fill = 0.7;
  e->bw = 12;
  e->en = 3;
  cast(y, B, "windup", base::make<CastOptions>({.x = 60, .y = 17}));
  cast(x, B, "late", base::make<CastOptions>({.x = 58, .y = 17}));
  // Bring both worlds to the same tick, with different things going on in the fog.
  const double until = base::max(x->world->tick, y->world->tick) + 12;
  run(x, until - x->world->tick);
  run(y, until - y->world->tick);
  test::equal(x->world->tick, y->world->tick);
  test::ok(y->world->players[B]->casting != base::none && x->world->entities.some([](base::Ref<Entity> e) { return e->kind == EntityKind::zone; }),
           "a wind-up in one, a telegraph in the other");
  sameView(x, y, A, "team A's view is byte-identical");
  test::equal(base::stringify(buildTeamView(x->ctx, x->world, 0)), base::stringify(buildTeamView(y->ctx, y->world, 0)));
}

CL_TEST("information: a cast is perceived only by those who see the caster; a shot from the fog is seen when it enters vision") {
  const auto s = fog();
  const auto a = operative(s, A);
  const auto c = cast(s, B, "shot", base::make<CastOptions>({.x = 20, .y = 17}));
  test::equal(c->reason, base::none);
  const auto va = view(s, A);
  test::equal(events(va, "cast").length(), 0, "team A did not see the cast");
  test::equal(va->entities.filter([](base::Ref<EntityView> e) { return e->kind == EntityViewKind::projectile; }).length(), 0,
              "nor the shot, 26 m away");
  test::equal(events(view(s, B), "cast").length(), 1, "the caster's team did");
  double seenAt = -1;
  for (double i = 0; i < 60 && seenAt < 0; i++) {
    run(s, 1);
    const auto shots = view(s, A)->entities.filter([](base::Ref<EntityView> e) { return e->kind == EntityViewKind::projectile; });
    if (shots.length() > 0) {
      seenAt = shots[0]->x;
      test::equal(shots[0]->subtype, "program");
      test::deepEqual(base::JsonArray{base::toJson(shots[0]->vx), base::toJson(shots[0]->vy), shots[0]->radius}, base::JsonArray{-15, 0, 0.6},
                      "what is seen of it: where it flies and how wide it is");
      test::equal(shots[0]->sourceId, base::none, "not who fired it");
      test::equal(shots[0]->program, base::none, "and not which Program it is: the id would name the owner");
    }
  }
  test::ok(seenAt > 41 && seenAt <= 41.7, base::cat("it appears at the edge of the team's vision: x = ", seenAt));
  run(s, 60);
  // The hit: damage is perceived (the target is its own unit), the source is not.
  test::ok(a->hp < 600);
  const auto slowed = view(s, A)->self->effects;
  test::deepEqual(slowed.map([](base::Ref<EffectView> f) { return base::JsonArray{f->kind, f->value, f->hostile}; }),
                  base::JsonArray{base::JsonArray{"slow", 0.4, true}}, "its own status is shown");
}

CL_TEST("information: damage from an unseen owner names neither the owner nor the Program; from a seen one it names both") {
  const auto s = fog();
  const auto a = operative(s, A);
  cast(s, B, "shot", base::make<CastOptions>({.x = 20, .y = 17}));
  base::Array<base::Record<base::Json>> dmg;
  for (double i = 0; i < 80 && dmg.length() == 0; i++) {
    run(s, 1);
    dmg = events(view(s, A), "damage").filter([&](base::Record<base::Json> e) { return e["target"] == a->alias[0]; });
  }
  test::equal(dmg.length(), 1);
  test::deepEqual(base::JsonArray{dmg[0]["attacker"], dmg[0]["program"], dmg[0]["sourceKind"]}, base::JsonArray{nullptr, nullptr, "program"},
                  "hit from the fog");
  // Seen: the same damage with attribution.
  const auto t = duel(8);
  equip(t, B, {ZAP()});
  cast(t, B, "zap", base::make<CastOptions>({.target = operative(t, A)}));
  const auto seen = events(view(t, A), "damage")[0];
  test::deepEqual(base::JsonArray{seen["attacker"], seen["program"]}, base::JsonArray{operative(t, B)->alias[0], "zap"});
  const auto castSeen = events(view(t, A), "cast")[0];
  test::deepEqual(base::JsonArray{castSeen["caster"], castSeen["program"], castSeen["aim"], castSeen["target"]},
                  base::JsonArray{operative(t, B)->alias[0], "zap", "enemy", operative(t, A)->alias[0]});
}

CL_TEST("information: a visible wind-up shows the Program and the aim point; a cast on a hidden ally does not give its position away") {
  const auto s = duel(8);
  equip(s, B,
        {WINDUP(), active("mend",
                          {base::JsonObject{{"block", "del.target_ally"},
                                            {"range", 30},
                                            {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 50}}}}}},
                          {{"castTime", 1}})});
  cast(s, B, "windup", base::make<CastOptions>({.x = 30, .y = 19}));
  const auto foe = view(s, A)->entities.find([](base::Ref<EntityView> e) { return e->seat == B; });
  test::ok(foe && foe->casting);
  test::deepEqual(base::JsonArray{foe->casting->program, base::str(foe->casting->kind), base::toJson(foe->casting->x), base::toJson(foe->casting->y)},
                  base::JsonArray{"windup", "windup", 30, 19});
  test::ok(foe->casting->ticksLeft > 20 && foe->casting->ticksLeft <= 30);
  run(s, 60);
  // The ally of B stands in its base, far outside team A's vision.
  const auto mate = operative(s, 3);
  const auto c = cast(s, B, "mend", base::make<CastOptions>({.target = mate}));
  test::equal(c->reason, base::none);
  const auto ev = events(view(s, A), "cast")[0];
  test::equal(ev["target"], nullptr, "the unseen target is not named");
  test::deepEqual(base::JsonArray{ev["x"], ev["y"]}, base::JsonArray{operative(s, B)->x, operative(s, B)->y}, "and its position is not in the event");
  const auto found = view(s, A)->entities.find([](base::Ref<EntityView> e) { return e->seat == B; });
  const auto casting = found ? found->casting : base::Null<base::Ref<CastingView>>(base::none);
  test::deepEqual(base::JsonArray{casting ? base::toJson(casting->x) : base::Json{}, casting ? base::toJson(casting->y) : base::Json{}},
                  base::JsonArray{nullptr, nullptr}, "nor in the wind-up");
}

CL_TEST("information: zones and telegraphs are seen where the team has vision, with their owner only if the owner is seen") {
  const auto s = fog();
  cast(s, B, "pool", base::make<CastOptions>({.x = 44, .y = 17}), 2);
  cast(s, B, "late", base::make<CastOptions>({.x = 38, .y = 17}), 2);
  // The pool lies at x = 44, outside team A's vision (to about 41.6); the telegraph at 38 inside it.
  auto v = view(s, A);
  test::deepEqual(v->zones.map([](base::Ref<ZoneView> z) {
    return base::JsonArray{base::str(z->kind), z->x, z->radius, base::str(z->team), base::toJson(z->sourceId), base::toJson(z->program)};
  }),
                  base::JsonArray{base::JsonArray{"telegraph", 38, 2.5, "B", nullptr, nullptr}});
  test::ok(*v->zones[0]->ticksLeft > 40 && *v->zones[0]->ticksLeft <= 60, "with the time until it hits");
  test::equal(v->entities.filter([](base::Ref<EntityView> e) { return base::str(e->kind) == "zone"; }).length(), 0,
              "zones are not mixed into the entity list");
  test::equal(view(s, B)->zones.length(), 2, "the owner's team sees both");
  test::equal(view(s, B)->zones[0]->program, "pool");
  place(s, operative(s, A), 31, 16);
  run(s, 2);
  v = view(s, A);
  test::deepEqual(v->zones.map([](base::Ref<ZoneView> z) { return base::str(z->kind); }).sort(), base::Array<std::string>{"telegraph", "zone"},
                  "a step forward and the pool is in sight");
}

CL_TEST("information: a hidden trap is invisible to the other team until a unit of theirs comes close") {
  const auto withTrap = duel(20);
  const auto without = duel(20);
  const auto mine = active(
      "mine", {base::JsonObject{{"block", "wld.trap"}, {"range", 12}, {"radius", 1}, {"revealRange", 3}, {"onTrigger", base::JsonArray{HIT_50()}}}});
  for (const auto& s : base::Array<base::Ref<Scene>>{withTrap, without}) equip(s, A, {mine});
  cast(withTrap, A, "mine", base::make<CastOptions>({.x = 46, .y = 17}));
  run(without, withTrap->world->tick - without->world->tick);
  // Team B's Operative stands 10 m from the trap and sees its caster, but not the trap. The cast was seen;
  // it is the same in both worlds only if no cast happened, so compare the snapshots without the events.
  const auto strip = [&](base::Ref<Scene> s) {
    const auto v = view(s, B);
    const auto copy = base::make<PlayerView>(*v);
    copy->events = {};
    copy->players = v->players.map([](base::Ref<PlayerInfo> p) {
      const auto player = base::make<PlayerInfo>(*p);
      player->programs = base::none;
      return player;
    });
    return base::stringify(copy);
  };
  run(withTrap, 3);
  run(without, 3);
  test::equal(view(withTrap, B)->zones.length(), 0);
  test::equal(strip(withTrap), strip(without), "the trap changes nothing team B can observe");
  place(withTrap, operative(withTrap, B), 48.5, 17);
  run(withTrap, 2);
  const auto z = view(withTrap, B)->zones;
  test::deepEqual(z.map([](base::Ref<ZoneView> t) { return base::JsonArray{base::str(t->kind), t->x, base::str(t->team)}; }),
                  base::JsonArray{base::JsonArray{"trap", 46, "A"}}, "2.5 m away it is seen");
}

CL_TEST("information: statuses and shields are seen with the unit that carries them, and not without it") {
  const auto s = duel(8);
  const auto b = operative(s, B);
  equip(s, B,
        {active("ward", {base::JsonObject{{"block", "def.shield"}, {"amount", 120}, {"seconds", 6}},
                         base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 25}, {"seconds", 6}}})});
  cast(s, B, "ward", base::make<CastOptions>({}), 1);
  const auto seen = view(s, A)->entities.find([](base::Ref<EntityView> e) { return e->seat == B; });
  test::ok(seen);
  test::equal(seen->shield, 120);
  test::deepEqual(seen->effects.map([](base::Ref<EffectView> f) { return base::JsonArray{f->kind, f->name, f->value, f->hostile}; }),
                  base::JsonArray{base::JsonArray{"shield", "", 120, false}, base::JsonArray{"buff", "weaponPower", 25, false}});
  // In cover the unit and everything on it are gone from the view.
  place(s, b, 40, 24);
  place(s, operative(s, A), 36, 20);
  // Its cast showed it for the reveal time (spec v3 section 7, concealment); cover hides it once that is over.
  run(s, s->ctx->rules->revealAfterActTicks);
  test::equal(view(s, A)->entities.filter([](base::Ref<EntityView> e) { return e->seat == B; }).length(), 0);
  // A heal is perceived only by those who see the unit healed: here one in the fog (a cast from cover would show
  // the caster, spec v3 section 7, concealment).
  place(s, b, 60, 20);
  equip(s, B, {active("mend", {base::JsonObject{{"block", "def.heal"}, {"amount", 50}}})});
  b->hp = 300;
  cast(s, B, "mend");
  test::equal(events(view(s, A), "heal").length(), 0);
  test::equal(events(view(s, B), "heal").length(), 1);
  hit(s, b, 1, operative(s, 3));
}

CL_TEST("information: quotes are private and say nothing about anyone else") {
  const auto s = duel(8);
  s->world->players[A]->credits = 100;
  const auto q = cast(s, A, "nothing");
  test::equal(q->reason, "unknownProgram");
  const auto x = duel(8);
  const auto y = duel(8);
  // In y the enemy holds a large build; the price a player is quoted for its own build is the same.
  equip(y, B, {SHOT(), POOL(), ZAP()}, {{"weapon", 5}});
  equip(x, B, {});
  for (const auto& w : base::Array<base::Ref<Scene>>{x, y}) {
    place(w, operative(w, A), 6, 18);
    w->world->players[A]->credits = 500;
  }
  const auto quoted = [&](base::Ref<Scene> w) {
    send(w, A,
         base::make<CommandQuote>(
             {.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}, {"programs", base::JsonArray{base::toJson(ZAP())}}}}));
    runUntilApplied(w);
    return view(w, A)->events.filter([](ViewEvent e) { return CL_GET(e, type) == ViewEventTag::quote; });
  };
  const auto qx = quoted(x);
  const auto qy = quoted(y);
  test::equal(qx.length(), 1);
  test::deepEqual(qx, qy, "the same answer whatever the enemy holds");
  test::equal(view(y, B)->events.filter([](ViewEvent e) { return CL_GET(e, type) == ViewEventTag::quote; }).length(), 0, "nobody else hears of it");
}

}  // namespace cl::sim
