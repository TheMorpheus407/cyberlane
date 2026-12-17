// Wave 7 Summons & Terrain tests: wld.turret, wld.pet, wld.clone, wld.wall, wld.enclosure, wld.pickup,
// wld.smoke, ter.brush, destructible traps/walls, plus strict fog checks for smoke and brush.
#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("wld.turret resolver: deploys stationary turret that attacks visible enemies and respects maxActive") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("tur",
                {base::JsonObject{{"block", "wld.turret"},
                                  {"range", 6},
                                  {"attackRange", 8},
                                  {"integrity", 250},
                                  {"amount", 40},
                                  {"aps", 1.5},
                                  {"seconds", 15},
                                  {"maxActive", 1}}},
                {{"charges", base::JsonObject{{"block", "act.charges"},
                                              {"max", 2},
                                              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}}})});
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  const double b0 = b->hp;
  cast(s, A, "tur", base::make<CastOptions>({.x = 40, .y = 20}));
  run(s, 45);
  test::ok(b0 - b->hp > 40, base::cat("turret shot enemy Operative: lost ", base::toFixed(b0 - b->hp, 1)));
  cast(s, A, "tur", base::make<CastOptions>({.x = 36, .y = 20}));
  run(s, 3);
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->subtype == "turret" && e->alive; }).length(), 1,
              "maxActive cap enforced");
}

CL_TEST("wld.turret price: grows with damage, fire rate, integrity, attackRange and maxActive") {
  const auto base_ = active("t0", {base::JsonObject{{"block", "wld.turret"},
                                                    {"range", 5},
                                                    {"attackRange", 5},
                                                    {"integrity", 150},
                                                    {"amount", 15},
                                                    {"aps", 0.8},
                                                    {"seconds", 10},
                                                    {"maxActive", 1}}});
  const auto moreDmg = active("t1", {base::JsonObject{{"block", "wld.turret"},
                                                      {"range", 5},
                                                      {"attackRange", 5},
                                                      {"integrity", 150},
                                                      {"amount", 50},
                                                      {"aps", 0.8},
                                                      {"seconds", 10},
                                                      {"maxActive", 1}}});
  const auto moreAps = active("t2", {base::JsonObject{{"block", "wld.turret"},
                                                      {"range", 5},
                                                      {"attackRange", 5},
                                                      {"integrity", 150},
                                                      {"amount", 15},
                                                      {"aps", 1.8},
                                                      {"seconds", 10},
                                                      {"maxActive", 1}}});
  const auto moreHp = active("t3", {base::JsonObject{{"block", "wld.turret"},
                                                     {"range", 5},
                                                     {"attackRange", 5},
                                                     {"integrity", 600},
                                                     {"amount", 15},
                                                     {"aps", 0.8},
                                                     {"seconds", 10},
                                                     {"maxActive", 1}}});
  const auto moreRange = active("t4", {base::JsonObject{{"block", "wld.turret"},
                                                        {"range", 5},
                                                        {"attackRange", 9},
                                                        {"integrity", 150},
                                                        {"amount", 15},
                                                        {"aps", 0.8},
                                                        {"seconds", 10},
                                                        {"maxActive", 1}}});
  const auto moreActive = active("t5", {base::JsonObject{{"block", "wld.turret"},
                                                         {"range", 5},
                                                         {"attackRange", 5},
                                                         {"integrity", 150},
                                                         {"amount", 15},
                                                         {"aps", 0.8},
                                                         {"seconds", 10},
                                                         {"maxActive", 3}}});
  test::ok(total({base::toJson(moreDmg)}) > total({base::toJson(base_)}), "higher damage costs more");
  test::ok(total({base::toJson(moreAps)}) > total({base::toJson(base_)}), "higher fire rate costs more");
  test::ok(total({base::toJson(moreHp)}) > total({base::toJson(base_)}), "higher integrity costs more");
  test::ok(total({base::toJson(moreRange)}) > total({base::toJson(base_)}), "wider attackRange costs more");
  test::ok(total({base::toJson(moreActive)}) > total({base::toJson(base_)}), "higher maxActive costs more");
}

CL_TEST("wld.pet resolver: summons mobile combat pet that chases and attacks enemy") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("pet", {base::JsonObject{{"block", "wld.pet"},
                                         {"integrity", 350},
                                         {"moveSpeed", 6},
                                         {"attackRange", 2},
                                         {"amount", 45},
                                         {"aps", 1.5},
                                         {"seconds", 15},
                                         {"maxActive", 1}}})});
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const double b0 = b->hp;
  cast(s, A, "pet");
  run(s, 60);
  test::ok(b0 - b->hp > 40, base::cat("pet chased and struck enemy: lost ", base::toFixed(b0 - b->hp, 1)));
}

CL_TEST("wld.pet price: grows with damage, integrity, speed and maxActive") {
  const auto base_ = active("p0", {base::JsonObject{{"block", "wld.pet"},
                                                    {"integrity", 200},
                                                    {"moveSpeed", 4},
                                                    {"attackRange", 1.5},
                                                    {"amount", 20},
                                                    {"aps", 0.8},
                                                    {"seconds", 10},
                                                    {"maxActive", 1}}});
  const auto moreDmg = active("p1", {base::JsonObject{{"block", "wld.pet"},
                                                      {"integrity", 200},
                                                      {"moveSpeed", 4},
                                                      {"attackRange", 1.5},
                                                      {"amount", 60},
                                                      {"aps", 0.8},
                                                      {"seconds", 10},
                                                      {"maxActive", 1}}});
  const auto moreHp = active("p2", {base::JsonObject{{"block", "wld.pet"},
                                                     {"integrity", 700},
                                                     {"moveSpeed", 4},
                                                     {"attackRange", 1.5},
                                                     {"amount", 20},
                                                     {"aps", 0.8},
                                                     {"seconds", 10},
                                                     {"maxActive", 1}}});
  const auto faster = active("p3", {base::JsonObject{{"block", "wld.pet"},
                                                     {"integrity", 200},
                                                     {"moveSpeed", 7},
                                                     {"attackRange", 1.5},
                                                     {"amount", 20},
                                                     {"aps", 0.8},
                                                     {"seconds", 10},
                                                     {"maxActive", 1}}});
  const auto moreActive = active("p4", {base::JsonObject{{"block", "wld.pet"},
                                                         {"integrity", 200},
                                                         {"moveSpeed", 4},
                                                         {"attackRange", 1.5},
                                                         {"amount", 20},
                                                         {"aps", 0.8},
                                                         {"seconds", 10},
                                                         {"maxActive", 2}}});
  test::ok(total({base::toJson(moreDmg)}) > total({base::toJson(base_)}), "higher damage costs more");
  test::ok(total({base::toJson(moreHp)}) > total({base::toJson(base_)}), "higher integrity costs more");
  test::ok(total({base::toJson(faster)}) > total({base::toJson(base_)}), "higher moveSpeed costs more");
  test::ok(total({base::toJson(moreActive)}) > total({base::toJson(base_)}), "higher maxActive costs more");
}

CL_TEST("wld.clone resolver: attacks at damageShare and takes amplified damageTakenMul") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(
      s, A,
      {active("cln", {base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.5}, {"damageTakenMul", 2}, {"integrity", 400}, {"seconds", 10}}})});
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const double b0 = b->hp;
  cast(s, A, "cln");
  run(s, 40);
  const auto cl_ = s->world->entities.find([&](base::Ref<Entity> e) { return e->subtype == "clone" && e->alive; });
  test::ok(cl_.has(), "clone spawned");
  test::ok(b0 - b->hp > 15, base::cat("clone attacked enemy: lost ", base::toFixed(b0 - b->hp, 1)));
  const double clHp0 = (*cl_)->hp;
  hit(s, *cl_, 50, b, DamageType::override_);
  test::ok(clHp0 - (*cl_)->hp > 95, base::cat("clone took 2x amplified damage: lost ", base::toFixed(clHp0 - (*cl_)->hp, 1)));
}

CL_TEST("wld.clone price: grows with damageShare and lowers when damageTakenMul is higher") {
  const auto base_ =
      active("c0", {base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.2}, {"damageTakenMul", 2}, {"integrity", 400}, {"seconds", 10}}});
  const auto moreShare =
      active("c1", {base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.6}, {"damageTakenMul", 2}, {"integrity", 400}, {"seconds", 10}}});
  const auto fragile =
      active("c2", {base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.2}, {"damageTakenMul", 3}, {"integrity", 400}, {"seconds", 10}}});
  test::ok(total({base::toJson(moreShare)}) > total({base::toJson(base_)}), "higher damageShare costs more");
  test::ok(total({base::toJson(fragile)}) < total({base::toJson(base_)}), "higher damageTakenMul lowers price");
}

CL_TEST("wld.wall resolver: blocks walking units and breaks when destructible integrity reaches 0") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {active("wall", {base::JsonObject{{"block", "wld.wall"}, {"range", 10}, {"width", 6}, {"seconds", 4}, {"integrity", 100}}})});
  place(s, a, 35, 20);
  place(s, b, 44, 20);
  cast(s, A, "wall", base::make<CastOptions>({.x = 41, .y = 20}));
  run(s, 3);
  const auto pillars =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "wall" && e->alive; });
  test::ok(pillars.length() >= 3, "wall pillars spawned");
  // Enemy trying to walk straight through the wall at x=41 is blocked.
  send(s, B, base::make<CommandMove>({.x = 36, .y = 20}));
  run(s, 20);
  test::ok(b->x > 41.2, base::cat("wall blocked walking Operative: b.x=", base::toFixed(b->x, 2)));
  // Destructible wall segment breaks when damaged to 0.
  hit(s, pillars[0], 150, b, DamageType::override_);
  run(s, 2);
  test::equal(pillars[0]->alive, false, "destructible wall pillar destroyed");
}

CL_TEST("wld.wall price: grows with width and duration, discounts when destructible") {
  const auto base_ = active("w0", {base::JsonObject{{"block", "wld.wall"}, {"range", 8}, {"width", 3}, {"seconds", 2}, {"integrity", 0}}});
  const auto wider = active("w1", {base::JsonObject{{"block", "wld.wall"}, {"range", 8}, {"width", 6}, {"seconds", 2}, {"integrity", 0}}});
  const auto longer = active("w2", {base::JsonObject{{"block", "wld.wall"}, {"range", 8}, {"width", 3}, {"seconds", 6}, {"integrity", 0}}});
  const auto destructible = active("w3", {base::JsonObject{{"block", "wld.wall"}, {"range", 8}, {"width", 3}, {"seconds", 2}, {"integrity", 150}}});
  test::ok(total({base::toJson(wider)}) > total({base::toJson(base_)}), "wider wall costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer wall costs more");
  test::ok(total({base::toJson(destructible)}) < total({base::toJson(base_)}), "destructible wall costs less than indestructible");
}

CL_TEST("wld.enclosure resolver: rings target point with blocking wall pillars") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {active("cage", {base::JsonObject{{"block", "wld.enclosure"}, {"range", 10}, {"radius", 3}, {"seconds", 4}, {"integrity", 0}}})});
  place(s, a, 36, 20);
  place(s, b, 42, 20);
  cast(s, A, "cage", base::make<CastOptions>({.x = 42, .y = 20}));
  run(s, 3);
  send(s, B, base::make<CommandMove>({.x = 52, .y = 20}));
  run(s, 30);
  test::ok(b->x < 45, base::cat("enclosure trapped walking enemy inside ring: b.x=", base::toFixed(b->x, 2)));
}

CL_TEST("wld.enclosure price: grows with duration and radius") {
  const auto base_ = active("e0", {base::JsonObject{{"block", "wld.enclosure"}, {"range", 8}, {"radius", 2.5}, {"seconds", 1.5}, {"integrity", 0}}});
  const auto wider = active("e1", {base::JsonObject{{"block", "wld.enclosure"}, {"range", 8}, {"radius", 5}, {"seconds", 1.5}, {"integrity", 0}}});
  const auto longer = active("e2", {base::JsonObject{{"block", "wld.enclosure"}, {"range", 8}, {"radius", 2.5}, {"seconds", 5}, {"integrity", 0}}});
  test::ok(total({base::toJson(wider)}) > total({base::toJson(base_)}), "wider enclosure costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer enclosure costs more");
}

CL_TEST("wld.pickup resolver: orb collected on touch heals Operative and vanishes") {
  const auto s = scene();
  const auto a = operative(s, A);
  equip(s, A,
        {active("orb", {base::JsonObject{{"block", "wld.pickup"},
                                         {"range", 8},
                                         {"radius", 1.5},
                                         {"seconds", 10},
                                         {"who", "ally"},
                                         {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}}}}}})});
  place(s, a, 38, 20);
  a->hp = 300;
  cast(s, A, "orb", base::make<CastOptions>({.x = 40, .y = 20}));
  run(s, 5);
  place(s, a, 40, 20);
  run(s, 3);
  test::ok(a->hp >= 415, base::cat("stepping onto pickup healed Operative: hp=", base::toFixed(a->hp, 1)));
  test::equal(
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && e->subtype == "pickup" && !e->removed; }).length(),
      0, "pickup consumed");
}

CL_TEST("wld.pickup price: self/ally pickup costs more than open-to-any pickup") {
  const auto ally = active("p1", {base::JsonObject{{"block", "wld.pickup"},
                                                   {"range", 6},
                                                   {"radius", 1.2},
                                                   {"seconds", 10},
                                                   {"who", "ally"},
                                                   {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 100}}}}}});
  const auto any = active("p2", {base::JsonObject{{"block", "wld.pickup"},
                                                  {"range", 6},
                                                  {"radius", 1.2},
                                                  {"seconds", 10},
                                                  {"who", "any"},
                                                  {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 100}}}}}});
  test::ok(total({base::toJson(ally)}) > total({base::toJson(any)}));
}

CL_TEST("wld.smoke resolver: blocks enemy line of sight across cloud with byte-identical fog view") {
  const auto mk = [&](double bx) {
    const auto s = scene();
    const auto a = operative(s, A);
    const auto b = operative(s, B);
    equip(s, B, {active("smk", {base::JsonObject{{"block", "wld.smoke"}, {"range", 10}, {"radius", 3}, {"seconds", 5}}})});
    place(s, a, 33, 20);
    place(s, b, 50, 20);  // 17 m apart -> in fog; smoke range 10 reaches x=43 cleanly!
    cast(s, B, "smk", base::make<CastOptions>({.x = 43, .y = 20}));
    // The cast shows the caster for the reveal time (spec v3 section 7, concealment); the hiding begins after it.
    run(s, 3 + s->ctx->rules->revealAfterActTicks);
    // Move A to 38 and B behind the smoke at x=43 (within A's 14 m vision, blocked by smoke).
    place(s, a, 38, 20);
    place(s, b, bx, 20);
    run(s, 2);
    return s;
  };
  const auto x = mk(47);
  const auto y = mk(49);
  test::equal(
      view(x, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "smoke blocks sight line");
  test::equal(base::stringify(view(x, A)), base::stringify(view(y, A)), "smoked enemy leaves byte-identical view");
}

CL_TEST("wld.smoke price: grows with radius and duration") {
  const auto base_ = active("s0", {base::JsonObject{{"block", "wld.smoke"}, {"range", 8}, {"radius", 2}, {"seconds", 2}}});
  const auto wider = active("s1", {base::JsonObject{{"block", "wld.smoke"}, {"range", 8}, {"radius", 5}, {"seconds", 2}}});
  const auto longer = active("s2", {base::JsonObject{{"block", "wld.smoke"}, {"range", 8}, {"radius", 2}, {"seconds", 8}}});
  test::ok(total({base::toJson(wider)}) > total({base::toJson(base_)}), "wider smoke costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer smoke costs more");
}

CL_TEST("ter.brush resolver: hides unit standing inside temporary cover patch from outside enemies") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, B, {active("br", {base::JsonObject{{"block", "ter.brush"}, {"range", 10}, {"radius", 2.5}, {"seconds", 20}, {"maxActive", 2}}})});
  place(s, a, 38, 20);
  place(s, b, 45, 20);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "visible before brush");
  cast(s, B, "br", base::make<CastOptions>({.x = 45, .y = 20}));
  // The cast shows the caster for the reveal time (spec v3 section 7, concealment); the hiding begins after it.
  run(s, 3 + s->ctx->rules->revealAfterActTicks);
  test::ok(b->coverId >= 10000, base::cat("unit inside ter.brush has temporary coverId: ", b->coverId));
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      0, "hidden inside temporary brush");
  // Stepping inside the same brush reveals B.
  place(s, a, 44.5, 20);
  test::equal(
      view(s, A)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::B; }).length(),
      1, "revealed from inside same brush");
}

CL_TEST("ter.brush price: grows with radius, lifetime and maxActive") {
  const auto base_ = active("b0", {base::JsonObject{{"block", "ter.brush"}, {"range", 8}, {"radius", 1.5}, {"seconds", 10}, {"maxActive", 1}}});
  const auto wider = active("b1", {base::JsonObject{{"block", "ter.brush"}, {"range", 8}, {"radius", 3.5}, {"seconds", 10}, {"maxActive", 1}}});
  const auto longer = active("b2", {base::JsonObject{{"block", "ter.brush"}, {"range", 8}, {"radius", 1.5}, {"seconds", 50}, {"maxActive", 1}}});
  const auto moreActive = active("b3", {base::JsonObject{{"block", "ter.brush"}, {"range", 8}, {"radius", 1.5}, {"seconds", 10}, {"maxActive", 3}}});
  test::ok(total({base::toJson(wider)}) > total({base::toJson(base_)}), "wider brush costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer brush costs more");
  test::ok(total({base::toJson(moreActive)}) > total({base::toJson(base_)}), "higher maxActive costs more");
}

}  // namespace cl::sim
