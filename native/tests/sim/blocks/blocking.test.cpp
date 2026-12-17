// What a Wall or an Enclosure stops is bought: movement and projectiles, each
// for nobody, for everyone, or for the enemy team only. The Portal stops nothing and arms after half a second.
#include "sim/programs/blocking.h"
#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {
struct AcrossAWallResult {
  base::Ref<Scene> s;
  base::Ref<Entity> a;
  base::Ref<Entity> b;
};
CL_FIELDS(AcrossAWallResult, s, a, b);
}  // namespace

static base::Ref<ProgramDef> wall(std::string id, Stops stopsMove, Stops stopsShots, double integrity = 0, double width = 6);
static base::Ref<AcrossAWallResult> acrossAWall(Stops stopsMove, Stops stopsShots, double integrity = 0, double width = 6);

static base::Ref<ProgramDef> wall(std::string id, Stops stopsMove, Stops stopsShots, double integrity, double width) {
  return active(id, {base::JsonObject{{"block", "wld.wall"},
                                      {"range", 10},
                                      {"width", width},
                                      {"seconds", 6},
                                      {"integrity", integrity},
                                      {"stopsMove", base::str(stopsMove)},
                                      {"stopsShots", base::str(stopsShots)}}});
}

static base::Ref<ProgramDef> LINE_SHOT() {
  static thread_local const auto value = active(
      "shot", {base::JsonObject{{"block", "del.line"},
                                {"range", 16},
                                {"width", 0.6},
                                {"speed", 20},
                                {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}}}});
  return value;
}

static base::Ref<ProgramDef> BLAST() {
  static thread_local const auto value = active(
      "blast", {base::JsonObject{{"block", "del.circle"},
                                 {"range", 16},
                                 {"radius", 2.5},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 70}, {"type", "override"}}}}}});
  return value;
}

/** A stands at x 35, B at 47, A's wall across the lane at x 41. Returns both bodies. */
static base::Ref<AcrossAWallResult> acrossAWall(Stops stopsMove, Stops stopsShots, double integrity, double width) {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {wall("wall", stopsMove, stopsShots, integrity, width), LINE_SHOT()});
  equip(s, B, {LINE_SHOT(), BLAST()});
  place(s, a, 35, 20);
  place(s, b, 47, 20);
  cast(s, A, "wall", base::make<CastOptions>({.x = 41, .y = 20}));
  run(s, 3);
  return base::make<AcrossAWallResult>({.s = s, .a = a, .b = b});
}

CL_TEST("blocking: the default Wall is the Wall from before the ruling: it stops everyone's movement and no projectile") {
  const auto before = active("w", {base::JsonObject{{"block", "wld.wall"}, {"range", 10}, {"width", 6}, {"seconds", 6}, {"integrity", 0}}});
  test::equal(total({base::toJson(before)}), total({base::toJson(wall("w", Stops::all, Stops::none))}), "the defaults are all and none");
  const auto acrossAWallResult = acrossAWall(Stops::all, Stops::none);
  const auto s = acrossAWallResult->s;
  const auto a = acrossAWallResult->a;
  const auto b = acrossAWallResult->b;
  send(s, B, base::make<CommandMove>({.x = 36, .y = 20}));
  send(s, A, base::make<CommandMove>({.x = 46, .y = 20}));
  run(s, 40);
  test::ok(b->x > 41.2, base::cat("the enemy is stopped: b.x=", base::toFixed(b->x, 2)));
  test::ok(a->x < 40.8, base::cat("the owner is stopped by their own wall: a.x=", base::toFixed(a->x, 2)));
  const double hp = a->hp;
  cast(s, B, "shot", base::make<CastOptions>({.x = 35, .y = 20}));
  run(s, 25);
  test::ok(hp - a->hp > 100, "a line shot flies through a wall that stops no projectile");
}

CL_TEST("blocking: a Wall that stops only the enemy team's movement lets its own team walk through") {
  const auto acrossAWallResult = acrossAWall(Stops::enemy, Stops::none);
  const auto s = acrossAWallResult->s;
  const auto a = acrossAWallResult->a;
  const auto b = acrossAWallResult->b;
  send(s, B, base::make<CommandMove>({.x = 36, .y = 20}));
  send(s, A, base::make<CommandMove>({.x = 45, .y = 20}));
  run(s, 60);
  test::ok(b->x > 41.2, base::cat("the enemy is stopped: b.x=", base::toFixed(b->x, 2)));
  test::ok(a->x > 42, base::cat("the owner walked through: a.x=", base::toFixed(a->x, 2)));
}

CL_TEST("blocking: a Wall that stops nobody's movement is walked through by both teams") {
  const auto acrossAWallResult = acrossAWall(Stops::none, Stops::all);
  const auto s = acrossAWallResult->s;
  const auto a = acrossAWallResult->a;
  const auto b = acrossAWallResult->b;
  send(s, B, base::make<CommandMove>({.x = 38, .y = 24}));
  send(s, A, base::make<CommandMove>({.x = 45, .y = 16}));
  run(s, 70);
  test::ok(b->x < 40, base::cat("the enemy walked through: b.x=", base::toFixed(b->x, 2)));
  test::ok(a->x > 42, base::cat("the owner walked through: a.x=", base::toFixed(a->x, 2)));
}

CL_TEST("blocking: a Wall that stops everyone's projectiles stops the line shots of both teams; areas and basic attacks reach over it") {
  const auto acrossAWallResult = acrossAWall(Stops::all, Stops::all);
  const auto s = acrossAWallResult->s;
  const auto a = acrossAWallResult->a;
  const auto b = acrossAWallResult->b;
  const double hpA = a->hp;
  const double hpB = b->hp;
  cast(s, B, "shot", base::make<CastOptions>({.x = 35, .y = 20}));
  cast(s, A, "shot", base::make<CastOptions>({.x = 47, .y = 20}));
  run(s, 25);
  test::equal(a->hp, hpA, "the enemy's line shot is stopped");
  test::equal(b->hp, hpB, "the owner's line shot is stopped too");
  cast(s, B, "blast", base::make<CastOptions>({.x = 35, .y = 20}));
  run(s, 3);
  test::ok(hpA - a->hp > 65, "an instant area reaches over the wall");
  // Basic attacks are targeted, not projectiles: no wall stops them.
  place(s, a, 39.3, 20);
  place(s, b, 43.5, 20);
  const double hpB2 = b->hp;
  orderAttack(s, A, b);
  run(s, 60);
  test::ok(b->hp < hpB2, "a basic attack across the wall lands");
}

CL_TEST("blocking: a Wall that stops only enemy projectiles lets its own team shoot through") {
  const auto acrossAWallResult = acrossAWall(Stops::all, Stops::enemy);
  const auto s = acrossAWallResult->s;
  const auto a = acrossAWallResult->a;
  const auto b = acrossAWallResult->b;
  const double hpA = a->hp;
  const double hpB = b->hp;
  cast(s, B, "shot", base::make<CastOptions>({.x = 35, .y = 20}));
  cast(s, A, "shot", base::make<CastOptions>({.x = 47, .y = 20}));
  run(s, 25);
  test::equal(a->hp, hpA, "the enemy's line shot is stopped");
  test::ok(hpB - b->hp > 100, "the owner's line shot passes");
}

CL_TEST("blocking: stopped projectiles wear a destructible segment, and basic attacks on a segment break it") {
  // Two metres wide: three segments a metre apart, the middle one on the line between the two Operatives.
  const auto acrossAWallResult = acrossAWall(Stops::all, Stops::enemy, 100, 2);
  const auto s = acrossAWallResult->s;
  const auto a = acrossAWallResult->a;
  const auto enemy = acrossAWallResult->b;
  const auto middle = s->world->entities.filter([](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "wall" && e->alive; })
                          .sort([](base::Ref<Entity> p, base::Ref<Entity> q) { return base::abs(p->y - 20) - base::abs(q->y - 20); })[0];
  const double hpA = a->hp;
  cast(s, B, "shot", base::make<CastOptions>({.x = 35, .y = 20}));
  run(s, 25);
  test::equal(a->hp, hpA, "the first shot is stopped");
  test::equal(middle->hp, 20, "and takes its 80 from the segment");
  orderAttack(s, B, middle);
  test::ok(enemy->alive);
  run(s, 90);
  test::equal(middle->alive, false, "basic attacks on the segment break it");
  const double hp2 = a->hp;
  send(s, B, base::make<CommandStop>({}));
  recharge(s, B);
  cast(s, B, "shot", base::make<CastOptions>({.x = 35, .y = 20}));
  run(s, 25);
  test::ok(hp2 - a->hp > 100, "the breach lets the next shot through");
}

CL_TEST("blocking: an Enclosure carries the same two properties") {
  const auto cage = [](Stops stopsMove, Stops stopsShots) {
    return active("cage", {base::JsonObject{{"block", "wld.enclosure"},
                                            {"range", 10},
                                            {"radius", 3},
                                            {"seconds", 6},
                                            {"integrity", 0},
                                            {"stopsMove", base::str(stopsMove)},
                                            {"stopsShots", base::str(stopsShots)}}});
  };
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {cage(Stops::enemy, Stops::enemy)});
  equip(s, B, {LINE_SHOT()});
  place(s, a, 34, 20);
  place(s, b, 42, 20);
  cast(s, A, "cage", base::make<CastOptions>({.x = 42, .y = 20}));
  run(s, 3);
  const double hpA = a->hp;
  cast(s, B, "shot", base::make<CastOptions>({.x = 34, .y = 20}));
  send(s, A, base::make<CommandMove>({.x = 42, .y = 21}));
  run(s, 8);
  send(s, B, base::make<CommandMove>({.x = 52, .y = 20}));
  run(s, 60);
  test::ok(b->x < 45, base::cat("the enemy is held inside: b.x=", base::toFixed(b->x, 2)));
  test::equal(a->hp, hpA, "the enemy's shot does not leave the ring");
  test::ok(base::abs(a->x - 42) < 1.5, base::cat("the owner walked into the ring: a.x=", base::toFixed(a->x, 2)));
  test::ok(total({base::toJson(cage(Stops::enemy, Stops::none))}) > total({base::toJson(cage(Stops::all, Stops::none))}),
           "enemy-only movement costs more than everyone's");
}

CL_TEST("blocking: prices rise from none over all to enemy for both properties, and an object that stops nothing is refused") {
  const auto p = [](Stops m, Stops sh) {
    return total({base::toJson(wall("w", m, sh))});
  };
  test::ok(p(Stops::enemy, Stops::none) > p(Stops::all, Stops::none), "movement: enemy only above everyone");
  test::ok(p(Stops::all, Stops::all) > p(Stops::all, Stops::none), "projectiles: everyone above nobody");
  test::ok(p(Stops::all, Stops::enemy) > p(Stops::all, Stops::all), "projectiles: enemy only above everyone");
  test::ok(p(Stops::none, Stops::all) < p(Stops::all, Stops::all), "movement: nobody below everyone");
  test::ok(p(Stops::enemy, Stops::enemy) > p(Stops::enemy, Stops::all) && p(Stops::enemy, Stops::enemy) > p(Stops::all, Stops::enemy),
           "the dearest wall stops only the enemy, twice");
  const auto errors = errorsOf(base::toJson(wall("w", Stops::none, Stops::none)));
  test::ok(errors.some([](std::string e) { return base::includes(e, "stops nothing"); }), base::cat("refused with a reason: ", errors.join("; ")));
}

CL_TEST("blocking: views tell every team what a field object stops") {
  const auto s = acrossAWall(Stops::enemy, Stops::all)->s;
  for (const auto& seat : base::Array<double>{A, B}) {
    const auto walls = view(s, seat)->zones.filter([](base::Ref<ZoneView> z) { return z->kind == ZoneViewKind::wall; });
    test::ok(walls.length() >= 3, "the segments are in the view");
    test::ok(walls.every([](base::Ref<ZoneView> z) {
      return z->stopsMove == ZoneViewStopsMove::enemy && z->stopsShots == ZoneViewStopsShots::all && z->team == ViewTeam::A;
    }));
  }
  const auto s2 = scene();
  const auto a = operative(s2, A);
  equip(s2, A,
        {active("ward", {base::JsonObject{
                            {"block", "def.projectile_block"}, {"range", 4}, {"radius", 2}, {"seconds", 4}, {"integrity", 0}, {"follow", false}}})});
  place(s2, a, 38, 20);
  cast(s2, A, "ward", base::make<CastOptions>({.x = 40, .y = 20}));
  run(s2, 2);
  const auto barrier = view(s2, A)->zones.find([](base::Ref<ZoneView> z) { return z->kind == ZoneViewKind::barrier; });
  test::ok(barrier && (*barrier)->stopsMove == ZoneViewStopsMove::none && (*barrier)->stopsShots == ZoneViewStopsShots::enemy,
           "a projectile barrier is the fixed case");
}

CL_TEST("blocking: a Portal's pads stop nothing and carry nobody before they are armed") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("gate", {base::JsonObject{
                            {"block", "mob.portal"}, {"range", 12}, {"radius", 1.5}, {"seconds", 8}, {"twoWay", true}, {"bothTeams", false}}})});
  equip(s, B, {LINE_SHOT()});
  place(s, a, 35, 20);
  place(s, b, 50, 20);
  cast(s, A, "gate", base::make<CastOptions>({.x = 41, .y = 20}));
  run(s, 10);
  test::ok(base::abs(a->x - 35) < 0.1, "0.33 s after the cast the caster still stands on the entry pad");
  const auto pads = view(s, A)->zones.filter([](base::Ref<ZoneView> z) { return z->kind == ZoneViewKind::portal; });
  test::ok(pads.length() == 2 &&
           pads.every([](base::Ref<ZoneView> z) { return z->stopsMove == ZoneViewStopsMove::none && z->stopsShots == ZoneViewStopsShots::none; }));
  run(s, 8);
  test::ok(base::abs(a->x - 41) < 1.5, base::cat("after 0.5 s the pad carries the caster: a.x=", base::toFixed(a->x, 2)));
  // The enemy walks over the far pad and shoots across it: nothing stops either, and the pad does not carry them.
  const double hp = a->hp;
  cast(s, B, "shot", base::make<CastOptions>({.x = 41, .y = 20}));
  send(s, B, base::make<CommandMove>({.x = 38, .y = 21.3}));
  run(s, 130);
  test::ok(hp - a->hp > 100, "a shot crosses a portal pad");
  test::ok(b->x < 40, base::cat("the enemy walked over the pad without being carried: b.x=", base::toFixed(b->x, 2)));
}

}  // namespace cl::sim
