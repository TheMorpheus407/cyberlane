#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.health_floor resolver: refuses lethal damage and executes down to the floor while active") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto stand = active("stand", {base::JsonObject{{"block", "def.health_floor"}, {"minPct", 0.1}, {"seconds", 3}}});
  const auto exec = active("exec", {base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 10},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.3}}}}}});
  equip(s, A, {stand});
  equip(s, B, {exec});
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "stand");
  // Massive lethal hit cannot kill; clamps at 10% of 600 = 60 Integrity.
  hit(s, a, 5000, b, DamageType::override_);
  run(s, 1);
  test::equal(a->alive, true, "survived lethal burst");
  test::ok(a->hp >= 60, base::cat("clamped at >= 60 HP, got ", a->hp));

  // Even dmg.execute cannot kill through health_floor!
  cast(s, B, "exec", base::make<CastOptions>({.target = a}));
  run(s, 3);
  test::equal(a->alive, true, "survived execute under health floor");
  test::ok(a->hp >= 60, base::cat("still at >= 60 HP after execute, got ", a->hp));
}

CL_TEST("def.health_floor price: grows with duration, floor share, and offence") {
  const auto short_ = active("hf1", {base::JsonObject{{"block", "def.health_floor"}, {"minPct", 0.05}, {"seconds", 2}}});
  const auto long_ = active("hf2", {base::JsonObject{{"block", "def.health_floor"}, {"minPct", 0.05}, {"seconds", 5}}});
  const auto higher = active("hf3", {base::JsonObject{{"block", "def.health_floor"}, {"minPct", 0.25}, {"seconds", 2}}});
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}), "longer floor costs more");
  test::ok(total({base::toJson(higher)}) > total({base::toJson(short_)}), "higher Integrity floor costs more");
}

}  // namespace cl::sim
