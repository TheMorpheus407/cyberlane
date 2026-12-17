// Part 2 tests: buyable body size (chassis) and Control resilience (resilience), including large-body pathing,
// mass-weighted body-blocking, displacement resistance, hull reach, hitbox liability, and pricing.
#include "base/test.h"
#include "sim/programs/scaling.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/grid.h"
#include "sim/world/pathfind.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("chassis: grows radius up to 1.25 m cap with +40 Integrity/lv and refunds cleanly on downgrade") {
  const auto s = scene();
  const auto a = operative(s, A);
  s->world->players[A]->credits = 20000;
  const double startCredits = s->world->players[A]->credits;
  const double baseHp = a->maxHp;
  const double baseRadius = a->radius;

  const auto q1 = commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {{"chassis", 15}}, .programs = {}})));
  test::equal(q1->ok, true);
  test::ok(q1->cost > 0, base::cat("max chassis costs positive Credits: ", q1->cost));
  test::ok(base::abs(a->radius - 1.25) < 1e-6, base::cat("radius capped at 1.25 m: ", a->radius));
  test::equal(a->maxHp, baseHp + 15 * 40, "adds +40 max Integrity per level");

  const auto view = buildPlayerView(s->ctx, s->world, A);
  test::ok(base::abs(view->self->radius - 1.25) < 1e-6, "SelfView exposes grown radius");
  const auto selfEnt = view->entities.find([&](base::Ref<EntityView> e) { return e->id == view->self->id; });
  test::ok(selfEnt && base::abs((*selfEnt)->radius - 1.25) < 1e-6, "EntityView exposes grown radius");

  // Levels have no cap, but the body stays at the width the map lets through, and its Integrity with it.
  const auto over = commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {{"chassis", 16}}, .programs = {}})));
  test::equal(over->ok, true);
  test::ok(base::abs(a->radius - 1.25) < 1e-6 && base::abs(a->maxHp - (baseHp + 15 * 40)) < 1e-6 && over->cost == 0,
           "past the widest body a level changes nothing and costs nothing");

  const auto down = commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  test::equal(down->ok, true);
  test::equal(down->refund, q1->cost);
  test::equal(s->world->players[A]->credits, startCredits, "full refund restores Credits");
  test::equal(a->radius, baseRadius);
}

CL_TEST("chassis: large bodies (1.25 m) have one connected navLarge region and route across both maps") {
  const auto bal = loadBalance();
  for (const auto& mapId : base::Array<std::string>{"district", "backstreet"}) {
    const auto map = loadMap(mapId);
    const auto footprints = map->structures.map([&](base::Ref<MapStructure> st) {
      return base::make<Footprint>(
          {.x = st->x, .y = st->y, .r = base::field<base::Ref<StructureData>>(bal->structures, base::str(st->kind))->radius});
    });
    const auto grid = buildGrid(map, footprints);
    const auto scratch = createPathScratch(grid);
    const auto navMaskForResult = navMaskFor(grid, 1.25);
    const auto nav = navMaskForResult->nav;
    const auto region = navMaskForResult->region;

    const base::Set<double> regions;
    for (double i = 0; i < nav.length(); i++)
      if (nav[i] == 1) regions.add(region[i]);
    test::equal(regions.size(), 1, base::cat(mapId, ": navLarge must be one single connected region"));

    const auto spawnA = map->bases[0]->spawns[0];
    const auto spawnB = map->bases[1]->spawns[0];
    const auto path = findPath(grid, scratch, spawnA->x, spawnA->y, spawnB->x, spawnB->y, 1.25);
    test::ok(path && path->length() >= 2, base::cat(mapId, ": max-chassis Operative routes base-to-base"));
    for (const auto& camp : map->camps) {
      const auto toCamp = findPath(grid, scratch, spawnA->x, spawnA->y, camp->x, camp->y, 1.25);
      test::ok(toCamp && toCamp->length() >= 2, base::cat(mapId, ": max-chassis Operative reaches camp ", camp->id));
    }
  }
}

CL_TEST("chassis: mass-weighted separation lets a large Operative body-block smaller units") {
  const auto s = scene();
  const auto big = operative(s, A);
  const auto small = operative(s, B);
  s->world->players[A]->credits = 20000;
  test::equal(commitBuild(s->ctx, s->world, A, base::toJson(base::make<Build>({.augments = {{"chassis", 15}}, .programs = {}})))->ok, true);
  // Overlap them side by side along x: sum of radii = 1.25 + 0.5 = 1.75 m; place 1.0 m apart.
  place(s, big, 40, 20);
  place(s, small, 41, 20);
  run(s, 1);
  const double movedBig = base::abs(big->x - 40);
  const double movedSmall = base::abs(small->x - 41);
  test::ok(movedSmall > movedBig * 5,
           base::cat("small (", base::toFixed(movedSmall, 3), ") pushed >5x further than big (", base::toFixed(movedBig, 3), ")"));
}

CL_TEST("chassis: resists hostile knockback and pull proportionally while keeping full self-dash distance") {
  const auto pushProg =
      active("shove", {base::JsonObject{{"block", "del.target_enemy"},
                                        {"range", 10},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "cc.knockback"}, {"distance", 6}, {"speed", 30}}}}}});
  const auto dashProg = active("dash", {base::JsonObject{{"block", "mob.dash"}, {"distance", 6}, {"speed", 30}}});

  // Compare knockback on normal (0.5 m) vs max-chassis (1.25 m) target.
  const auto s1 = scene();
  equip(s1, B, {pushProg});
  place(s1, operative(s1, A), 40, 20);
  place(s1, operative(s1, B), 44, 20);
  cast(s1, B, "shove", base::make<CastOptions>({.target = operative(s1, A)}));
  run(s1, 15);
  const double pushedNormal = 40 - operative(s1, A)->x;

  const auto s2 = scene();
  s2->world->players[A]->credits = 20000;
  commitBuild(s2->ctx, s2->world, A, base::toJson(base::make<Build>({.augments = {{"chassis", 15}}, .programs = {}})));
  equip(s2, B, {pushProg});
  place(s2, operative(s2, A), 40, 20);
  place(s2, operative(s2, B), 44, 20);
  cast(s2, B, "shove", base::make<CastOptions>({.target = operative(s2, A)}));
  run(s2, 15);
  const double pushedBig = 40 - operative(s2, A)->x;
  test::ok(pushedBig < pushedNormal * 0.5 && pushedBig > pushedNormal * 0.35,
           base::cat("big pushed ", base::toFixed(pushedBig, 2), " m vs normal ", base::toFixed(pushedNormal, 2), " m"));

  // Self-dash keeps full distance even at max chassis.
  const auto s3 = scene();
  equip(s3, A, {dashProg}, {{"chassis", 15}});
  place(s3, operative(s3, A), 40, 20);
  cast(s3, A, "dash", base::make<CastOptions>({.x = 50, .y = 20}));
  run(s3, 15);
  const double dashed = operative(s3, A)->x - 40;
  test::ok(base::abs(dashed - 6) < 0.25, base::cat("self-dash keeps full 6 m: ", base::toFixed(dashed, 2)));
}

CL_TEST("chassis: extends basic-attack and body-centred nova reach, and enlarges hitbox against enemy skillshots") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  // At 6.9 m centre-to-centre, base Operative (6 + 0.5 = 6.5 m) cannot attack, max chassis (6 + 0.75 + 0.5 = 7.25 m) can!
  place(s, a, 40, 20);
  place(s, b, 46.9, 20);
  test::equal(inAttackRange(a, b), false);
  equip(s, A, {}, {{"chassis", 15}});
  test::equal(inAttackRange(a, b), true, "larger chassis hull extends attack reach");

  // Body-centred nova of radius 3 m: at 4.0 m centre-to-centre, base misses (3 + 0.5 = 3.5), max chassis hits (3.75 + 0.5 = 4.25).
  const auto nova = active(
      "nova", {base::JsonObject{{"block", "del.nova"},
                                {"radius", 3},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}});
  const auto n1 = scene();
  equip(n1, A, {nova});
  place(n1, operative(n1, A), 40, 20);
  place(n1, operative(n1, B), 44.0, 20);
  const double b1Hp0 = operative(n1, B)->hp;
  cast(n1, A, "nova");
  run(n1, 3);
  test::equal(b1Hp0 - operative(n1, B)->hp, 0, "base nova misses at 4.0 m");

  const auto n2 = scene();
  equip(n2, A, {nova}, {{"chassis", 15}});
  place(n2, operative(n2, A), 40, 20);
  place(n2, operative(n2, B), 44.0, 20);
  const double b2Hp0 = operative(n2, B)->hp;
  cast(n2, A, "nova");
  run(n2, 3);
  test::ok(b2Hp0 - operative(n2, B)->hp > 49, "max-chassis nova hits at 4.0 m");

  // Hitbox liability: line shot passing 1.1 m beside centre misses a 0.5 m Operative (0.25+0.5=0.75) and hits a 1.25 m one (0.25+1.25=1.5).
  const auto line =
      active("shot", {base::JsonObject{{"block", "del.line"},
                                       {"range", 12},
                                       {"width", 0.5},
                                       {"speed", 30},
                                       {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}});
  const auto h1 = scene();
  equip(h1, B, {line});
  place(h1, operative(h1, A), 40, 21.1);
  place(h1, operative(h1, B), 46, 20);
  cast(h1, B, "shot", base::make<CastOptions>({.x = 34, .y = 20}));
  const auto log1 = runLog(h1, 15);
  test::equal(totalDamage(log1, operative(h1, A)), 0, "narrow shot misses normal body 1.1 m off-axis");

  const auto h2 = scene();
  s->world->players[A]->credits = 20000;
  equip(h2, A, {}, {{"chassis", 15}});
  equip(h2, B, {line});
  place(h2, operative(h2, A), 40, 21.1);
  place(h2, operative(h2, B), 46, 20);
  cast(h2, B, "shot", base::make<CastOptions>({.x = 34, .y = 20}));
  const auto log2 = runLog(h2, 15);
  test::equal(totalDamage(log2, operative(h2, A)), 50, "same shot hits enlarged chassis");
}

CL_TEST("chassis pricing: strictly positive at every level including max EHP and prices aura synergy") {
  const auto s = scene();
  double prev = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {}, .programs = {}})));
  for (double lv = 1; lv <= 15; lv++) {
    const double p = buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"chassis", lv}}, .programs = {}})));
    test::ok(p > prev, base::cat("chassis lv ", lv, " (", p, ") > lv ", lv - 1, " (", prev, ")"));
    prev = p;
  }
  // Even at max defensive build (30 integrity + 20 plating + 20 firewall), every chassis level still costs Credits.
  double tankPrev =
      buildPrice(s->ctx, base::toJson(base::make<Build>({.augments = {{"integrity", 30}, {"plating", 20}, {"firewall", 20}}, .programs = {}})));
  for (double lv = 1; lv <= 15; lv++) {
    const double p = buildPrice(
        s->ctx,
        base::toJson(base::make<Build>({.augments = {{"integrity", 30}, {"plating", 20}, {"firewall", 20}, {"chassis", lv}}, .programs = {}})));
    test::ok(p > tankPrev, base::cat("max-tank chassis lv ", lv, " (", p, ") > lv ", lv - 1, " (", tankPrev, ")"));
    tankPrev = p;
  }
  // Nova synergy: a body-centred nova costs more on a max-chassis build than on a base build.
  const auto nova = active(
      "nova", {base::JsonObject{
                  {"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}}}}}});
  const double novaBase = total({base::toJson(nova)}) - total({});
  const double novaBig = total({base::toJson(nova)}, {{"chassis", 15}}) - total({}, {{"chassis", 15}});
  test::ok(novaBig > novaBase, base::cat("nova costs more with chassis (", novaBig, " > ", novaBase, ")"));
}

CL_TEST("resilience: reduces stun, root, slow and silence durations by up to 50%, leaves airborne untouched, and prices convexly") {
  const auto stun = active("stun", {base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 10},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 2}}}}}});
  const auto airborne = active("pop", {base::JsonObject{{"block", "del.target_enemy"},
                                                        {"range", 10},
                                                        {"effects", base::JsonArray{base::JsonObject{{"block", "cc.airborne"}, {"seconds", 2}}}}}});

  const auto s = scene();
  equip(s, A, {}, {{"resilience", 10}});  // 50%
  equip(s, B, {stun, airborne});
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  test::equal(buildPlayerView(s->ctx, s->world, A)->self->resilience, 50);
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  // 2 s stun (60 ticks) -> 30 ticks at 50% resilience (cast applies on window boundary, 1 tick elapses before run(1)).
  const double tickBeforeStun = s->world->tick;
  cast(s, B, "stun", base::make<CastOptions>({.target = a}));
  const auto st = s->world->statuses.find([&](base::Ref<Status> x) { return x->targetId == a->id && x->kind == StatusKind::stun; });
  test::ok(st, "stun applied");
  test::ok((*st)->until - s->world->tick <= 30 && (*st)->until - tickBeforeStun >= 29 && (*st)->until - tickBeforeStun <= 34,
           base::cat("50% resilience halves stun duration: left=", (*st)->until - s->world->tick));
  // Wait past the 6 s control-fatigue window so only resilience is under test.
  run(s, 220);

  // 2 s airborne (60 ticks) -> still 60 ticks (ignores resilience!).
  const double tickBeforePop = s->world->tick;
  cast(s, B, "pop", base::make<CastOptions>({.target = a}));
  const auto ab = s->world->statuses.find([&](base::Ref<Status> x) { return x->targetId == a->id && x->kind == StatusKind::airborne; });
  test::ok(ab, "airborne applied");
  test::ok((*ab)->until - s->world->tick >= 57 && (*ab)->until - tickBeforePop >= 59,
           base::cat("airborne ignores resilience: left=", (*ab)->until - s->world->tick));

  // Convex pricing and EHP scaling.
  const double lv1 = total({}, {{"resilience", 1}});
  const double lv5 = total({}, {{"resilience", 5}});
  const double lv10 = total({}, {{"resilience", 10}});
  test::ok(lv1 > 0 && lv5 > lv1 * 5 && lv10 > lv5 * 2, base::cat("convex resilience pricing: ", lv1, ", ", lv5, ", ", lv10));
  const double onTank = total({}, {{"integrity", 10}, {"resilience", 5}}) - total({}, {{"integrity", 10}});
  test::ok(onTank > lv5, base::cat("resilience costs more with higher Integrity (", onTank, " > ", lv5, ")"));
}

}  // namespace cl::sim
