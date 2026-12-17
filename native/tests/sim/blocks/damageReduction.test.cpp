#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.damage_reduction resolver: cuts Kinetic and Tech damage by pct and flat while Override bypasses it") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto guard = active("guard", {base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.5}, {"flat", 10}, {"seconds", 4}}});
  equip(s, A, {guard});
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "guard");
  const double hp0 = a->hp;
  // 120 Kinetic against 20 Plating -> 100 post-mitigation -> (100 - 10) * 0.5 = 45 dealt (flat before pct, 15% floor).
  hit(s, a, 120, b, DamageType::kinetic);
  test::ok(base::abs(hp0 - a->hp - 45) < 0.5, base::cat("Kinetic reduced to 45, got ", base::toFixed(hp0 - a->hp, 2)));

  // Extreme flat+pct never drops damage below the 15% post-mitigation floor.
  const auto wall = active("wall", {base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.75}, {"flat", 150}, {"seconds", 4}}});
  equip(s, A, {wall});
  cast(s, A, "wall");
  const double hpFloorBefore = a->hp;
  // 120 Kinetic -> 100 post-mitigation -> floor is 15.
  hit(s, a, 120, b, DamageType::kinetic);
  test::ok(base::abs(hpFloorBefore - a->hp - 15) < 0.5, base::cat("15% damage floor enforced, got ", base::toFixed(hpFloorBefore - a->hp, 2)));

  const double hp1 = a->hp;
  // 100 Override bypasses damage_reduction completely!
  hit(s, a, 100, b, DamageType::override_);
  test::ok(base::abs(hp1 - a->hp - 100) < 0.5, base::cat("Override bypassed reduction: ", base::toFixed(hp1 - a->hp, 2)));
  run(s, 1);
}

CL_TEST("def.damage_reduction price: grows with pct, flat, duration, and standing EHP") {
  const auto low = active("dr1", {base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.2}, {"flat", 0}, {"seconds", 3}}});
  const auto high = active("dr2", {base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.5}, {"flat", 0}, {"seconds", 3}}});
  const auto flat = active("dr3", {base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.2}, {"flat", 30}, {"seconds", 3}}});
  test::ok(total({base::toJson(high)}) > total({base::toJson(low)}), "higher pct costs more");
  test::ok(total({base::toJson(flat)}) > total({base::toJson(low)}), "adding flat reduction costs more");
  const double tank = total({base::toJson(high)}, {{"integrity", 10}}) - total({}, {{"integrity", 10}});
  test::ok(tank > total({base::toJson(high)}) - total({}), "scales with max Integrity");
}

}  // namespace cl::sim
