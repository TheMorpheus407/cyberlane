#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.untargetable resolver: disjoints homing shots and evades areas while existing DoT still ticks") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto phase = active("phase", {base::JsonObject{{"block", "def.untargetable"}, {"seconds", 2}}});
  const auto burn = active(
      "burn", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 12},
                                {"effects", base::JsonArray{base::JsonObject{
                                                {"block", "dmg.dot"}, {"amount", 40}, {"seconds", 3}, {"interval", 0.5}, {"type", "override"}}}}}});
  const auto missile = active(
      "missile", {base::JsonObject{{"block", "del.target_enemy"},
                                   {"range", 12},
                                   {"speed", 10},
                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 180}, {"type", "override"}}}}}});
  const auto blast = active(
      "blast", {base::JsonObject{{"block", "del.circle"},
                                 {"range", 12},
                                 {"radius", 4},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}, {"type", "override"}}}}}});
  equip(s, A, {phase});
  equip(s, B, {burn, missile, blast});
  place(s, a, 38, 20);
  place(s, b, 46, 20);

  // Apply DoT and launch a slow homing missile, then go untargetable mid-flight.
  cast(s, B, "burn", base::make<CastOptions>({.target = a}));
  cast(s, B, "missile", base::make<CastOptions>({.target = a}));
  run(s, 2);
  test::equal(
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && e->subtype == "homing" && !e->removed; })
          .length(),
      1, "homing missile in flight");
  cast(s, A, "phase");
  const double hpAfterPhase = a->hp;
  // Area blast cannot hit while untargetable, and the homing missile disjoints cleanly.
  cast(s, B, "blast", base::make<CastOptions>({.x = 38, .y = 20}));
  run(s, 25);
  test::equal(
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && e->subtype == "homing" && !e->removed; })
          .length(),
      0, "homing missile disjointed");
  // Only DoT ticked (~20–40 dmg), neither the 180 homing missile nor the 150 blast!
  test::ok(hpAfterPhase - a->hp > 10 && hpAfterPhase - a->hp < 60,
           base::cat("existing DoT ticked (", base::toFixed(hpAfterPhase - a->hp, 1), ") while 180 homing + 150 blast missed"));
}

CL_TEST("def.untargetable price: grows with duration and armour") {
  const auto s1 = active("u1", {base::JsonObject{{"block", "def.untargetable"}, {"seconds", 1}}});
  const auto s2 = active("u2", {base::JsonObject{{"block", "def.untargetable"}, {"seconds", 3}}});
  test::ok(total({base::toJson(s2)}) > total({base::toJson(s1)}), "longer untargetability costs more");
  const double baseDelta = total({base::toJson(s1)}) - total({});
  const double armouredDelta = total({base::toJson(s1)}, {{"plating", 5}, {"firewall", 5}}) - total({}, {{"plating", 5}, {"firewall", 5}});
  test::ok(armouredDelta > baseDelta, base::cat("higher armour raises def.untargetable marginal price (", armouredDelta, " > ", baseDelta, ")"));
}

}  // namespace cl::sim
