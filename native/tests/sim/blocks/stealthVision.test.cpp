// Wave 5 Stealth & Vision tests: vis.stealth, vis.camouflage, vis.true_sight, wld.decoy, vis.disguise, vis.remote_view,
// including strict server-side fog indistinguishability checks (byte-identical enemy PlayerViews).
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {

struct MkResult {
  base::Ref<Scene> s;
  base::Ref<Entity> a;
  base::Ref<Entity> b;
};
CL_FIELDS(MkResult, s, a, b);

}  // namespace

CL_TEST("vis.stealth resolver: hides unit from enemy vision with byte-identical fog view, spotted by tower true sight, breaks on cast") {
  const auto mk = [&](double moveX) {
    const auto s = scene();
    const auto a = operative(s, A);
    const auto b = operative(s, B);
    const auto cloak = active("cloak", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 3}}});
    equip(s, B, {cloak});
    place(s, a, 44, 20);
    place(s, b, 62, 20);  // start out of A's vision
    cast(s, B, "cloak");
    run(s, 3);
    // Move stealthed B right next to A (outside A.mid.outer's x=30, r=12 tower true sight) — A must see NOTHING!
    place(s, b, moveX, 20);
    run(s, 3);
    return base::make<MkResult>({.s = s, .a = a, .b = b});
  };
  const auto x = mk(45);
  const auto y = mk(47);
  y->b->hp = 123;
  // Byte-identical enemy PlayerView regardless of stealthed Operative's position or Integrity!
  test::equal(base::stringify(view(x->s, A)), base::stringify(view(y->s, A)), "stealthed enemy produces byte-identical opponent view");
  test::equal(view(x->s, A)
                  ->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; })
                  .length(),
              0);
  // Stepping inside enemy tower vision (A.mid.outer at x=30, vision=12) reveals stealthed Operative!
  place(x->s, x->b, 40, 20);
  test::equal(view(x->s, A)
                  ->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; })
                  .length(),
              1, "enemy tower true sight spots stealth");
  // Casting any Program breaks stealth and reveals B on next tick.
  const auto ping = active("ping", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}, {"seconds", 1}}});
  equip(x->s, B, {active("cloak", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 3}}}), ping});
  place(x->s, x->b, 45, 20);
  cast(x->s, B, "cloak");
  run(x->s, 3);
  test::equal(view(x->s, A)
                  ->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; })
                  .length(),
              0);
  cast(x->s, B, "ping");
  run(x->s, 3);
  test::equal(view(x->s, A)
                  ->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; })
                  .length(),
              1, "casting breaks stealth");
}

CL_TEST("vis.stealth price: grows with duration") {
  const auto s1 = active("s1", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 1}}});
  const auto s2 = active("s2", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 4}}});
  test::ok(total({base::toJson(s2)}) > total({base::toJson(s1)}));
}

CL_TEST("vis.camouflage resolver: hidden outside detectRadius, spotted inside detectRadius") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, B, {active("camo", {base::JsonObject{{"block", "vis.camouflage"}, {"seconds", 10}, {"detectRadius", 5}}})});
  place(s, a, 38, 20);
  place(s, b, 47, 20);  // 9 m away (< 14 m normal vision, > 5 m detectRadius)
  cast(s, B, "camo");
  run(s, 3);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "hidden beyond 5 m detectRadius");
  place(s, b, 41.5, 20);  // 3.5 m away (< 5 m detectRadius)
  run(s, 1);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "spotted inside detectRadius");
}

CL_TEST("vis.camouflage price: smaller detectRadius and longer duration cost more") {
  const auto wide = active("c1", {base::JsonObject{{"block", "vis.camouflage"}, {"seconds", 8}, {"detectRadius", 9}}});
  const auto tight = active("c2", {base::JsonObject{{"block", "vis.camouflage"}, {"seconds", 8}, {"detectRadius", 3}}});
  const auto long_ = active("c3", {base::JsonObject{{"block", "vis.camouflage"}, {"seconds", 20}, {"detectRadius", 6}}});
  const auto short_ = active("c4", {base::JsonObject{{"block", "vis.camouflage"}, {"seconds", 4}, {"detectRadius", 6}}});
  test::ok(total({base::toJson(tight)}) > total({base::toJson(wide)}), "smaller detection radius costs more");
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}), "longer camouflage costs more");
}

CL_TEST("vis.true_sight resolver: reveals stealthed enemies and cover-hidden enemies within radius") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("ts", {base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 3}}},
                {{"charges", base::JsonObject{{"block", "act.charges"},
                                              {"max", 1},
                                              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 8}}}}}}})});
  equip(s, B,
        {active("cloak", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 4}}}),
         active("br", {base::JsonObject{{"block", "ter.brush"}, {"range", 10}, {"radius", 2.5}, {"seconds", 20}, {"maxActive", 1}}})});
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  cast(s, B, "cloak");
  run(s, 3);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "hidden without true sight");
  cast(s, A, "ts");
  run(s, 3);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "true sight reveals stealthed enemy");

  // Wait for true sight to expire (3 s + buffer), hide B in cover (ter.brush), verify hidden, then reveal with true sight (3 + 3 <= 6 s / 15 s ceiling).
  run(s, 100);
  cast(s, B, "br", base::make<CastOptions>({.x = 43, .y = 20}));
  // The cast shows the caster for the reveal time (spec v3 section 7, concealment); the hiding begins after it.
  run(s, 3 + s->ctx->rules->revealAfterActTicks);
  test::ok(b->coverId >= 10000, "enemy stands in cover");
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "cover-hidden without true sight");
  s->world->players[A]->programs[0]->charges = 1;
  cast(s, A, "ts");
  run(s, 3);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "true sight reveals cover-hidden enemy");
}

CL_TEST("vis.true_sight price: grows with radius and duration") {
  const base::Record<base::Json> ch = {
      {"charges", base::JsonObject{
                      {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 12}}}}}}};
  const auto base_ = active("t0", {base::JsonObject{{"block", "vis.true_sight"}, {"radius", 5}, {"seconds", 3}}}, ch);
  const auto wider = active("t1", {base::JsonObject{{"block", "vis.true_sight"}, {"radius", 14}, {"seconds", 3}}}, ch);
  const auto longer = active("t2", {base::JsonObject{{"block", "vis.true_sight"}, {"radius", 5}, {"seconds", 8}}}, ch);
  test::ok(total({base::toJson(wider)}) > total({base::toJson(base_)}), "wider radius costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer duration costs more");
}

CL_TEST("wld.decoy resolver: spawns walking hologram that fires onDeath when expired or destroyed") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("dec", {base::JsonObject{{"block", "wld.decoy"},
                                         {"distance", 6},
                                         {"seconds", 1},
                                         {"integrity", 150},
                                         {"onDeath", base::JsonArray{base::JsonObject{
                                                         {"block", "del.nova"},
                                                         {"radius", 4},
                                                         {"effects", base::JsonArray{base::JsonObject{
                                                                         {"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}}}}})});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double b0 = b->hp;
  cast(s, A, "dec", base::make<CastOptions>({.x = 46, .y = 20}));
  run(s, 10);
  const auto decoys = s->world->entities.filter([&](base::Ref<Entity> e) { return e->subtype == "decoy" && e->alive; });
  test::equal(decoys.length(), 1, "decoy spawned");
  test::ok(decoys[0]->x > 39, base::cat("decoy walked forward: x=", base::toFixed(decoys[0]->x, 2)));
  const auto enemyOps = view(s, B)->entities.filter(
      [&](base::Ref<EntityView> e) { return e->team == ViewTeam::A && e->kind == EntityViewKind::operative && e->seat == A; });
  test::equal(enemyOps.length(), 2, "enemy sees decoy masked as owner Operative");
  const auto allyDecoys =
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::drone && e->subtype == "decoy"; });
  test::equal(allyDecoys.length(), 1, "ally sees decoy as summon");
  run(s, 30);
  test::ok(b0 - b->hp > 60, base::cat("decoy exploded on expiry near enemy: lost ", base::toFixed(b0 - b->hp, 1)));
}

CL_TEST("wld.decoy price: grows with integrity, duration and onDeath burst") {
  const auto base_ = active("d0", {base::JsonObject{{"block", "wld.decoy"}, {"distance", 6}, {"seconds", 2}, {"integrity", 100}}});
  const auto tough = active("d1", {base::JsonObject{{"block", "wld.decoy"}, {"distance", 6}, {"seconds", 2}, {"integrity", 600}}});
  const auto longer = active("d2", {base::JsonObject{{"block", "wld.decoy"}, {"distance", 6}, {"seconds", 6}, {"integrity", 100}}});
  const auto bomb = active(
      "d3",
      {base::JsonObject{
          {"block", "wld.decoy"},
          {"distance", 6},
          {"seconds", 2},
          {"integrity", 100},
          {"onDeath",
           base::JsonArray{base::JsonObject{
               {"block", "del.nova"}, {"radius", 3}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}}}}}}}}});
  test::ok(total({base::toJson(tough)}) > total({base::toJson(base_)}), "higher integrity costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer duration costs more");
  test::ok(total({base::toJson(bomb)}) > total({base::toJson(base_)}), "onDeath burst costs more");
}

CL_TEST("vis.disguise resolver: shows Operative as Drone to enemies and breaks on damage") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, B, {active("disg", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 10}}})});
  equip(s, A,
        {active("poke",
                {base::JsonObject{{"block", "del.nova"},
                                  {"radius", 6},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}})});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, B, "disg");
  run(s, 3);
  const auto enemySeen = view(s, A)->entities.find([&](base::Ref<EntityView> e) { return e->team == ViewTeam::B; });
  test::ok(enemySeen && (*enemySeen)->kind == EntityViewKind::drone && (*enemySeen)->subtype == "melee" && (*enemySeen)->seat == -1,
           "enemy sees a melee Drone");
  const auto allySeen = view(s, B)->entities.find([&](base::Ref<EntityView> e) { return e->seat == B; });
  test::ok(allySeen && (*allySeen)->kind == EntityViewKind::operative, "own team still sees real Operative");
  // Dealing damage breaks the disguise.
  cast(s, A, "poke");
  run(s, 3);
  const auto revealed = view(s, A)->entities.find([&](base::Ref<EntityView> e) { return e->team == ViewTeam::B; });
  test::ok(revealed && (*revealed)->kind == EntityViewKind::operative && (*revealed)->seat == B, "damage broke disguise");
}

CL_TEST("vis.disguise price: grows with duration") {
  const auto s1 = active("g1", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 4}}});
  const auto s2 = active("g2", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 20}}});
  test::ok(total({base::toJson(s2)}) > total({base::toJson(s1)}));
}

CL_TEST("vis.remote_view resolver: grants vision at remote point, sees cover when placed inside, enforces maxActive, and expires") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("eye",
                {base::JsonObject{{"block", "vis.remote_view"}, {"range", 20}, {"vision", 10}, {"seconds", 4}, {"integrity", 100}, {"maxActive", 1}}},
                {{"charges", base::JsonObject{{"block", "act.charges"},
                                              {"max", 3},
                                              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}}})});
  equip(s, B,
        {active("cloak", {base::JsonObject{{"block", "vis.stealth"}, {"seconds", 4}}}),
         active("br", {base::JsonObject{{"block", "ter.brush"}, {"range", 10}, {"radius", 2.5}, {"seconds", 20}, {"maxActive", 1}}})});
  place(s, a, 30, 20);
  place(s, b, 52, 20);  // 22 m away -> in fog!
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0);
  cast(s, A, "eye", base::make<CastOptions>({.x = 48, .y = 20}));
  run(s, 3);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "remote eye reveals enemy in fog");
  // Casting a second eye removes the first (maxActive = 1).
  cast(s, A, "eye", base::make<CastOptions>({.x = 35, .y = 20}));
  run(s, 3);
  test::equal(
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::sensor && e->subtype == "ward" && e->alive; }).length(), 1,
      "maxActive enforced");
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "old ward gone, enemy hidden again");
  // Placing a ward inside cover sees a cover-hidden enemy in that patch, then expires after 4 s (120 ticks).
  cast(s, B, "br", base::make<CastOptions>({.x = 52, .y = 20}));
  run(s, 3);
  cast(s, A, "eye", base::make<CastOptions>({.x = 52, .y = 20}));
  run(s, 3);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "ward placed in cover reveals cover-hidden enemy");
  run(s, 130);
  test::equal(
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::sensor && e->subtype == "ward" && e->alive; }).length(), 0,
      "ward expired after 4 s");
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "enemy hidden again after ward expiry");
  // Attack command targeting a stealthed enemy handle is rejected as notVisible.
  place(s, a, 44, 20);
  place(s, b, 47, 20);
  cast(s, B, "cloak");
  run(s, 3);
  send(s, A, base::make<CommandAttack>({.target = b->alias[0]}));
  run(s, s->ctx->windowTicks);
  const auto rej = view(s, A)->events.find([&](ViewEvent ev) {
    const auto rejected = ev.tryAs<ViewEventRejected>();
    return rejected && rejected->command == "attack";
  });
  test::ok(rej && rej->is<ViewEventRejected>() && rej->as<ViewEventRejected>()->reason == "notVisible",
           "attack on stealthed enemy rejected as notVisible");
}

CL_TEST("vis.remote_view price: grows with vision radius, lifetime, range, integrity and maxActive") {
  const auto base_ = active(
      "v0", {base::JsonObject{{"block", "vis.remote_view"}, {"range", 6}, {"vision", 6}, {"seconds", 10}, {"integrity", 80}, {"maxActive", 1}}});
  const auto moreVision = active(
      "v1", {base::JsonObject{{"block", "vis.remote_view"}, {"range", 6}, {"vision", 16}, {"seconds", 10}, {"integrity", 80}, {"maxActive", 1}}});
  const auto longer = active(
      "v2", {base::JsonObject{{"block", "vis.remote_view"}, {"range", 6}, {"vision", 6}, {"seconds", 40}, {"integrity", 80}, {"maxActive", 1}}});
  const auto farther = active(
      "v3", {base::JsonObject{{"block", "vis.remote_view"}, {"range", 20}, {"vision", 6}, {"seconds", 10}, {"integrity", 80}, {"maxActive", 1}}});
  const auto tougher = active(
      "v4", {base::JsonObject{{"block", "vis.remote_view"}, {"range", 6}, {"vision", 6}, {"seconds", 10}, {"integrity", 300}, {"maxActive", 1}}});
  const auto moreActive = active(
      "v5", {base::JsonObject{{"block", "vis.remote_view"}, {"range", 6}, {"vision", 6}, {"seconds", 10}, {"integrity", 80}, {"maxActive", 3}}});
  test::ok(total({base::toJson(moreVision)}) > total({base::toJson(base_)}), "wider vision costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer lifetime costs more");
  test::ok(total({base::toJson(farther)}) > total({base::toJson(base_)}), "longer cast range costs more");
  test::ok(total({base::toJson(tougher)}) > total({base::toJson(base_)}), "higher integrity costs more");
  test::ok(total({base::toJson(moreActive)}) > total({base::toJson(base_)}), "higher maxActive costs more");
}

}  // namespace cl::sim
