#include "base/test.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.invulnerable resolver: blocks all damage including executes while still allowing CC") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto inv = active("inv", {base::JsonObject{{"block", "def.invulnerable"}, {"seconds", 2}}});
  const auto hit =
      active("hit", {base::JsonObject{{"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 250}, {"type", "override"}},
                                                                  base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}}}}});
  equip(s, A, {inv});
  equip(s, B, {hit});
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "inv");
  const double hp0 = a->hp;
  cast(s, B, "hit", base::make<CastOptions>({.target = a}));
  run(s, 5);
  test::equal(a->hp, hp0, "invulnerable unit takes zero Override damage");
  test::ok(base::bitAnd(a->cc, CC_STUN) != 0, "counterplay: CC still applies during invulnerability");
}

CL_TEST("def.invulnerable price: dearer than stasis and scales with duration and offence") {
  const auto inv = active("i1", {base::JsonObject{{"block", "def.invulnerable"}, {"seconds", 2}}});
  const auto invLong = active("i2", {base::JsonObject{{"block", "def.invulnerable"}, {"seconds", 4}}});
  const auto st = active("s1", {base::JsonObject{{"block", "def.stasis"}, {"seconds", 2}}});
  test::ok(total({base::toJson(inv)}) > total({base::toJson(st)}), "unrestricted invulnerability costs more than stasis");
  test::ok(total({base::toJson(invLong)}) > total({base::toJson(inv)}), "longer invulnerability costs more");
  const double carry = total({base::toJson(inv)}, {{"weapon", 10}}) - total({}, {{"weapon", 10}});
  test::ok(carry > total({base::toJson(inv)}) - total({}), "scales with carry weapon output");
}

}  // namespace cl::sim
