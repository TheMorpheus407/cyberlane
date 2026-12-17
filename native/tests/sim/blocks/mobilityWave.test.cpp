// Wave 6 Mobility tests: mob.grapple, mob.return, mob.swap, mob.terrain_pass, mob.carry_ally, mob.portal,
// plus cc.ground interaction and mob.dash.toward catalogue switch.
#include "base/test.h"
#include "sim/content/data.h"
#include "sim/pricing/preview.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/world/grid.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json balance() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("balance.json"));
  return value;
}

static base::Json pricing() {
  static thread_local const auto value = base::readJsonFile(base::contentPath("pricing.json"));
  return value;
}

CL_TEST("mob.grapple resolver: hooks an enemy unit or wall and zips caster to the impact point") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("hook",
                {base::JsonObject{{"block", "mob.grapple"}, {"range", 12}, {"width", 0.8}, {"speed", 36}, {"pullSpeed", 36}, {"terrain", true}}})});
  place(s, a, 38, 20);
  place(s, b, 46, 20);
  cast(s, A, "hook", base::make<CastOptions>({.x = 48, .y = 20}));
  run(s, 25);
  test::ok(a->x > 43, base::cat("caster zipped to hooked enemy: a.x=", base::toFixed(a->x, 2)));
  // Wall grapple: fire straight up toward the lane wall at y=14.
  place(s, a, 40, 20);
  s->world->players[A]->programs[0]->charges = 1;
  cast(s, A, "hook", base::make<CastOptions>({.x = 40, .y = 12}));
  run(s, 25);
  test::ok(a->y < 17, base::cat("caster zipped to wall latch point: a.y=", base::toFixed(a->y, 2)));
}

CL_TEST("mob.grapple price: grows with range, pullSpeed and terrain latch") {
  const auto base_ =
      active("g0", {base::JsonObject{{"block", "mob.grapple"}, {"range", 5}, {"width", 0.5}, {"speed", 24}, {"pullSpeed", 20}, {"terrain", false}}});
  const auto longer =
      active("g1", {base::JsonObject{{"block", "mob.grapple"}, {"range", 15}, {"width", 0.5}, {"speed", 24}, {"pullSpeed", 20}, {"terrain", false}}});
  const auto fasterPull =
      active("g2", {base::JsonObject{{"block", "mob.grapple"}, {"range", 5}, {"width", 0.5}, {"speed", 24}, {"pullSpeed", 40}, {"terrain", false}}});
  const auto wallLatch =
      active("g3", {base::JsonObject{{"block", "mob.grapple"}, {"range", 5}, {"width", 0.5}, {"speed", 24}, {"pullSpeed", 20}, {"terrain", true}}});
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer range costs more");
  test::ok(total({base::toJson(fasterPull)}) > total({base::toJson(base_)}), "faster pullSpeed costs more");
  test::ok(total({base::toJson(wallLatch)}) > total({base::toJson(base_)}), "terrain latch costs more");
}

CL_TEST("mob.return resolver: drops return anchor and snaps caster back on recast or auto-expiry") {
  // Auto-expiry case.
  const auto s = scene();
  const auto a = operative(s, A);
  equip(s, A, {active("ret", {base::JsonObject{{"block", "mob.return"}, {"seconds", 1.5}, {"auto", true}}})});
  place(s, a, 38, 20);
  cast(s, A, "ret");
  run(s, 3);
  place(s, a, 48, 20);
  test::ok(a->x > 47);
  run(s, 50);
  test::ok(base::abs(a->x - 38) < 1, base::cat("auto-return snapped caster back to anchor: x=", base::toFixed(a->x, 2)));

  // Manual recast case (auto: false + act.recast): snaps back immediately on second cast.
  const auto s2 = scene();
  const auto a2 = operative(s2, A);
  equip(s2, A,
        {active("ret2", {base::JsonObject{{"block", "mob.return"}, {"seconds", 4}, {"auto", false}}},
                {{"recast", base::JsonObject{{"block", "act.recast"},
                                             {"window", 4},
                                             {"stages", base::JsonArray{base::JsonObject{
                                                            {"block", "act.stage"},
                                                            {"do", base::JsonArray{base::JsonObject{
                                                                       {"block", "mob.return"}, {"seconds", 4}, {"auto", false}}}}}}}}}})});
  place(s2, a2, 38, 20);
  cast(s2, A, "ret2");
  run(s2, 3);
  place(s2, a2, 48, 20);
  cast(s2, A, "ret2");
  run(s2, 3);
  test::ok(base::abs(a2->x - 38) < 1, base::cat("manual recast snapped caster back immediately: x=", base::toFixed(a2->x, 2)));
}

CL_TEST("mob.return price: grows with window duration") {
  const auto short_ = active("r1", {base::JsonObject{{"block", "mob.return"}, {"seconds", 2}, {"auto", true}}});
  const auto long_ = active("r2", {base::JsonObject{{"block", "mob.return"}, {"seconds", 8}, {"auto", true}}});
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}));
}

CL_TEST("mob.swap resolver: exchanges caster and target positions and respects spell shield") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(
      s, A,
      {active("swp",
              {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}},
              {{"charges", base::JsonObject{{"block", "act.charges"},
                                            {"max", 2},
                                            {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}}})});
  equip(s, B, {active("ward", {base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 5}}})});
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  // First: spell shield blocks the swap completely.
  cast(s, B, "ward");
  run(s, 2);
  cast(s, A, "swp", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(base::abs(a->x - 38) < 0.5 && base::abs(b->x - 45) < 0.5, "spell shield blocked mob.swap");
  // Second: once spell shield is spent, positions swap cleanly.
  cast(s, A, "swp", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(base::abs(a->x - 45) < 1 && base::abs(b->x - 38) < 1,
           base::cat("positions swapped: a.x=", base::toFixed(a->x, 1), ", b.x=", base::toFixed(b->x, 1)));
}

CL_TEST("mob.swap price: positive and scales with cast range") {
  const auto near = active(
      "s1", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 4}, {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}});
  const auto far = active(
      "s2", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 12}, {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}});
  test::ok(total({base::toJson(far)}) > total({base::toJson(near)}) && total({base::toJson(near)}) > total({}));
}

CL_TEST("mob.terrain_pass resolver: allows walking straight through a wall and snaps cleanly on expiry") {
  const auto s = scene();
  const auto a = operative(s, A);
  equip(s, A, {active("ph", {base::JsonObject{{"block", "mob.terrain_pass"}, {"seconds", 2}}})});
  // Wall sits between lane y=14 and alley y=8.5 at x=40.
  place(s, a, 40, 15);
  cast(s, A, "ph");
  run(s, 3);
  test::equal(a->terrainPass, true, "terrainPass active");
  send(s, A, base::make<CommandMove>({.x = 40, .y = 11}));  // directly inside the solid wall!
  run(s, 30);
  test::ok(a->y < 13.5, base::cat("phased straight into/through wall: y=", base::toFixed(a->y, 2)));
  // Let terrain_pass expire — movement snaps unit out onto legal nav ground.
  run(s, 45);
  test::equal(a->terrainPass, false);
  test::equal(isNav(s->ctx->grid, a->x, a->y, a->radius), true,
              base::cat("snapped back to legal nav cell at (", base::toFixed(a->x, 2), ", ", base::toFixed(a->y, 2), ")"));
}

CL_TEST("mob.terrain_pass price: grows with duration") {
  const auto short_ = active("p1", {base::JsonObject{{"block", "mob.terrain_pass"}, {"seconds", 1.5}}});
  const auto long_ = active("p2", {base::JsonObject{{"block", "mob.terrain_pass"}, {"seconds", 6}}});
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}));
}

CL_TEST("mob.carry_ally resolver: pulls an ally straight to the caster") {
  const auto s = scene();
  const auto a0 = operative(s, 0);
  const auto a1 = operative(s, 1);
  equip(s, 0,
        {active("pull", {base::JsonObject{{"block", "del.target_ally"},
                                          {"range", 12},
                                          {"includeSelf", false},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 36}}}}}})});
  place(s, a0, 35, 20);
  place(s, a1, 45, 20);
  cast(s, 0, "pull", base::make<CastOptions>({.target = a1}));
  run(s, 20);
  test::ok(base::abs(a1->x - 35) < 1.5, base::cat("ally pulled to rescuer: a1.x=", base::toFixed(a1->x, 2)));
}

CL_TEST("mob.carry_ally price: grows with pull speed and range") {
  const auto base_ = active("c0", {base::JsonObject{{"block", "del.target_ally"},
                                                    {"range", 6},
                                                    {"includeSelf", false},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 15}}}}}});
  const auto faster = active("c1", {base::JsonObject{{"block", "del.target_ally"},
                                                     {"range", 6},
                                                     {"includeSelf", false},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 50}}}}}});
  const auto farther = active("c2", {base::JsonObject{{"block", "del.target_ally"},
                                                      {"range", 14},
                                                      {"includeSelf", false},
                                                      {"effects", base::JsonArray{base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 15}}}}}});
  test::ok(total({base::toJson(faster)}) > total({base::toJson(base_)}), "faster speed costs more");
  test::ok(total({base::toJson(farther)}) > total({base::toJson(base_)}), "longer range costs more");
}

CL_TEST("mob.carry_ally check: refused where its unit is the owner (del.self, or run by a trigger), kept below an ally delivery") {
  const base::Json pull = base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 30}};
  const auto owner = [](base::Array<std::string> errors) {
    return errors.some([](std::string e) { return base::includes(e, "pulls an ally to its owner, and here its unit is the owner"); });
  };
  test::ok(owner(errorsOf(base::toJson(active("s", {base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{pull}}}})))),
           "inside del.self");
  const base::Json onHit =
      base::JsonObject{{"id", "h"},
                       {"root", base::JsonObject{{"block", "act.passive"},
                                                 {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"}, {"effects", base::JsonArray{pull}}}}}}};
  test::ok(owner(errorsOf(onHit)), "in an on-hit trigger");
  const base::Json delayed = base::JsonObject{
      {"id", "d"},
      {"root", base::JsonObject{
                   {"block", "act.passive"},
                   {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                {"effects", base::JsonArray{base::JsonObject{
                                                                {"block", "del.delay"}, {"seconds", 0.5}, {"then", base::JsonArray{pull}}}}}}}}}};
  test::ok(owner(errorsOf(delayed)), "behind a delay in an on-hit trigger");
  test::deepEqual(
      errorsOf(base::toJson(
          active("a", {base::JsonObject{{"block", "del.target_ally"}, {"range", 8}, {"includeSelf", false}, {"effects", base::JsonArray{pull}}}}))),
      base::Array<std::string>{});
  test::deepEqual(errorsOf(base::toJson(
                      active("n", {base::JsonObject{{"block", "del.nova"}, {"radius", 4}, {"side", "ally"}, {"effects", base::JsonArray{pull}}}}))),
                  base::Array<std::string>{});
}

CL_TEST("mob.portal resolver: teleports stepping allied Operatives across the portal pair with cooldown") {
  const auto s = scene();
  const auto a0 = operative(s, 0);
  const auto a1 = operative(s, 1);
  equip(s, 0,
        {active("gate", {base::JsonObject{
                            {"block", "mob.portal"}, {"range", 12}, {"radius", 1.5}, {"seconds", 8}, {"twoWay", true}, {"bothTeams", false}}})});
  place(s, a0, 35, 20);
  place(s, a1, 35.5, 20);
  cast(s, 0, "gate", base::make<CastOptions>({.x = 47, .y = 20}));
  // The pads arm half a second after the cast.
  run(s, 20);
  test::ok(base::abs(a0->x - 47) < 1.5, base::cat("caster stepped through portal to exit: a0.x=", base::toFixed(a0->x, 2)));
  test::ok(base::abs(a1->x - 47) < 1.5, base::cat("ally stepped through portal to exit: a1.x=", base::toFixed(a1->x, 2)));
  // Cooldown prevents immediate bounce-back on the exit pad during the first 1.5 s.
  run(s, 30);
  test::ok(base::abs(a0->x - 47) < 1.5, "2 s portal cooldown prevents immediate bounce-back");
  // After 2 s cooldown expires, twoWay exit returns a0 back to entry at x=35.
  run(s, 40);
  test::ok(base::abs(a0->x - 35) < 1.5, base::cat("twoWay exit returned caster after cooldown: a0.x=", base::toFixed(a0->x, 2)));

  // One-way portal (twoWay: false) does not send anyone back from the exit.
  const auto s2 = scene();
  const auto u0 = operative(s2, 0);
  equip(s2, 0,
        {active("gate1", {base::JsonObject{
                             {"block", "mob.portal"}, {"range", 12}, {"radius", 1.5}, {"seconds", 8}, {"twoWay", false}, {"bothTeams", false}}})});
  place(s2, u0, 35, 20);
  cast(s2, 0, "gate1", base::make<CastOptions>({.x = 47, .y = 20}));
  run(s2, 20);
  test::ok(base::abs(u0->x - 47) < 1.5, "one-way portal sent caster to exit");
  run(s2, 75);
  test::ok(base::abs(u0->x - 47) < 1.5, "one-way exit does not teleport back");
}

CL_TEST("mob.portal price: grows with range, lifetime, and twoWay; cheaper when enemies can also use it") {
  const auto base_ = active(
      "p0", {base::JsonObject{{"block", "mob.portal"}, {"range", 10}, {"radius", 1.2}, {"seconds", 8}, {"twoWay", false}, {"bothTeams", false}}});
  const auto farther = active(
      "p1", {base::JsonObject{{"block", "mob.portal"}, {"range", 18}, {"radius", 1.2}, {"seconds", 8}, {"twoWay", false}, {"bothTeams", false}}});
  const auto longer = active(
      "p2", {base::JsonObject{{"block", "mob.portal"}, {"range", 10}, {"radius", 1.2}, {"seconds", 14}, {"twoWay", false}, {"bothTeams", false}}});
  const auto twoWay = active(
      "p3", {base::JsonObject{{"block", "mob.portal"}, {"range", 10}, {"radius", 1.2}, {"seconds", 8}, {"twoWay", true}, {"bothTeams", false}}});
  const auto shared = active(
      "p4", {base::JsonObject{{"block", "mob.portal"}, {"range", 10}, {"radius", 1.2}, {"seconds", 8}, {"twoWay", false}, {"bothTeams", true}}});
  test::ok(total({base::toJson(farther)}) > total({base::toJson(base_)}), "longer range costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer lifetime costs more");
  test::ok(total({base::toJson(twoWay)}) > total({base::toJson(base_)}), "twoWay costs more");
  test::ok(total({base::toJson(base_)}) > total({base::toJson(shared)}), "allowing enemies through lowers price");
}

CL_TEST("catalogue offers mob.dash.toward mode switch (dash_to_unit reachable via +/-)") {
  const auto pv = createPreview(base::fromJson<base::Ref<BalanceData>>(balance()), base::fromJson<base::Ref<PricingData>>(pricing()), 6, 1);
  const auto stride = pv->catalogue(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}))
                          ->additions.find([&](base::Ref<CatalogueStep> s) { return s->targetId == "stride"; });
  test::ok(stride.has());
  const auto steps = pv->catalogue((*stride)->build)->programs[0]->steps;
  test::ok(
      steps.some([&](base::Ref<CatalogueStep> s) { return s->block == "mob.dash" && s->field == "toward" && base::endsWith(s->id, ":set:target"); }));
}

}  // namespace cl::sim
