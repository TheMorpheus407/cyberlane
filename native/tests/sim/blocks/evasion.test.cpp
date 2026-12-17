#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.evasion resolver: evades basic attacks up to hit limit while Programs still land") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto dodge = active("blur", {base::JsonObject{{"block", "def.evasion"}, {"seconds", 4}, {"hits", 2}}});
  equip(s, A, {dodge});
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "blur");
  const double hp0 = a->hp;
  // Two basic attacks miss completely.
  hit(s, a, 80, b, DamageType::kinetic, SourceKind::basicAttack);
  hit(s, a, 80, b, DamageType::kinetic, SourceKind::basicAttack);
  test::equal(a->hp, hp0, "first two basic attacks evaded");
  // Programs bypass evasion even before hits are spent — and third attack lands after 2 charges spent.
  hit(s, a, 60, b, DamageType::override_, SourceKind::program);
  test::equal(a->hp, hp0 - 60, "Program damage bypasses basic-attack evasion");
  const double hpAfterProg = a->hp;
  hit(s, a, 60, b, DamageType::override_, SourceKind::basicAttack);
  test::equal(a->hp, hpAfterProg - 60, "third basic attack lands once 2-hit evasion is spent");
  run(s, 1);
}

CL_TEST("def.evasion price: grows with duration and hit cap") {
  const auto oneHit = active("e1", {base::JsonObject{{"block", "def.evasion"}, {"seconds", 4}, {"hits", 1}}});
  const auto threeHits = active("e2", {base::JsonObject{{"block", "def.evasion"}, {"seconds", 4}, {"hits", 3}}});
  const auto unlimited = active("e3", {base::JsonObject{{"block", "def.evasion"}, {"seconds", 4}, {"hits", 0}}});
  test::ok(total({base::toJson(threeHits)}) > total({base::toJson(oneHit)}), "3-hit block costs more than 1-hit");
  test::ok(total({base::toJson(unlimited)}) > total({base::toJson(threeHits)}), "full-duration evasion costs more than 3-hit cap");
}

}  // namespace cl::sim
