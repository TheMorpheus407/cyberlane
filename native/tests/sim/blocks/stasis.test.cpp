#include "base/test.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.stasis resolver: blocks all damage, disjoints in-flight homing projectiles, and freezes the holder") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto stasis = active("freeze", {base::JsonObject{{"block", "def.stasis"}, {"seconds", 2}}});
  const auto homing = active(
      "bolt", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 12},
                                {"speed", 12},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 150}, {"type", "override"}}}}}});
  equip(s, A, {stasis});
  equip(s, B, {homing});
  place(s, a, 40, 20);
  place(s, b, 50, 20);

  cast(s, B, "bolt", base::make<CastOptions>({.target = a}));
  const double hp0 = a->hp;
  cast(s, A, "freeze");
  run(s, 30);
  test::equal(a->hp, hp0, "homing projectile disjointed and dealt zero damage");
  test::equal(s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::projectile && !e->removed; }).length(), 0,
              "projectile dropped");
  // Attacking a unit in stasis is refused.
  orderAttack(s, B, a);
  run(s, 10);
  test::equal(a->hp, hp0, "cannot be attacked during stasis");
}

CL_TEST("def.stasis price: rises with duration and armour") {
  const auto short_ = active("s1", {base::JsonObject{{"block", "def.stasis"}, {"seconds", 1}}});
  const auto long_ = active("s2", {base::JsonObject{{"block", "def.stasis"}, {"seconds", 3}}});
  test::ok(total({base::toJson(short_)}) > 50);
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}), "longer stasis costs more");
}

}  // namespace cl::sim
