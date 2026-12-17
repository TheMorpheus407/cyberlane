#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.projectile_block resolver: destroys enemy shots entering the barrier while instant areas bypass it") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto wall =
      active("ward",
             {base::JsonObject{{"block", "def.projectile_block"}, {"range", 4}, {"radius", 2}, {"seconds", 4}, {"integrity", 0}, {"follow", false}}});
  const auto shot = active(
      "shot", {base::JsonObject{{"block", "del.line"},
                                {"range", 16},
                                {"width", 0.6},
                                {"speed", 20},
                                {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}}}});
  const auto circle = active(
      "blast", {base::JsonObject{{"block", "del.circle"},
                                 {"range", 16},
                                 {"radius", 2.5},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 70}, {"type", "override"}}}}}});
  equip(s, A, {wall});
  equip(s, B, {shot, circle});
  place(s, a, 38, 20);
  place(s, b, 48, 20);

  // Deploy barrier between A (38) and B (48) at x = 42.
  cast(s, A, "ward", base::make<CastOptions>({.x = 42, .y = 20}));
  const double hp0 = a->hp;
  // Enemy line shot fires across x = 42 -> intercepted!
  cast(s, B, "shot", base::make<CastOptions>({.x = 38, .y = 20}));
  run(s, 20);
  test::ok(hp0 - a->hp < 1, base::cat("enemy projectile blocked by barrier, damage taken: ", base::toFixed(hp0 - a->hp, 1)));

  // Counterplay: instant ground circle bypasses projectile barrier.
  const double hp1 = a->hp;
  cast(s, B, "blast", base::make<CastOptions>({.x = 38, .y = 20}));
  run(s, 3);
  test::ok(hp1 - a->hp > 65, "instant area bypasses projectile barrier");
}

CL_TEST("def.projectile_block price: grows with duration, radius, follow, and indestructible integrity") {
  const auto base_ = active(
      "w1", {base::JsonObject{{"block", "def.projectile_block"}, {"range", 3}, {"radius", 2}, {"seconds", 2}, {"integrity", 0}, {"follow", false}}});
  const auto bigger = active(
      "w2", {base::JsonObject{{"block", "def.projectile_block"}, {"range", 3}, {"radius", 4}, {"seconds", 2}, {"integrity", 0}, {"follow", false}}});
  const auto destructible = active(
      "w3",
      {base::JsonObject{{"block", "def.projectile_block"}, {"range", 3}, {"radius", 2}, {"seconds", 2}, {"integrity", 300}, {"follow", false}}});
  const auto mobile = active(
      "w4", {base::JsonObject{{"block", "def.projectile_block"}, {"range", 3}, {"radius", 2}, {"seconds", 2}, {"integrity", 0}, {"follow", true}}});
  test::ok(total({base::toJson(bigger)}) > total({base::toJson(base_)}), "wider barrier costs more");
  test::ok(total({base::toJson(base_)}) > total({base::toJson(destructible)}), "indestructible barrier costs more than destructible");
  test::ok(total({base::toJson(mobile)}) > total({base::toJson(base_)}), "following barrier costs more");
}

}  // namespace cl::sim
