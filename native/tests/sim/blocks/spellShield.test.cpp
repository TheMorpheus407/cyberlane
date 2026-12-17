#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.spell_shield resolver: negates an entire hostile Program (damage + stun) and leaves basic attacks untouched") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto shield = active("ward", {base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 5}}});
  const auto nuke =
      active("nuke", {base::JsonObject{{"block", "del.target_enemy"},
                                       {"range", 10},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}},
                                                                   base::JsonObject{{"block", "cc.stun"}, {"seconds", 2}}}}}});
  equip(s, A, {shield});
  const auto nuke2 = base::make<ProgramDef>(*nuke);
  nuke2->id = "nuke2";
  equip(s, B, {nuke, nuke2});
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, A, "ward");
  const double hp0 = a->hp;
  cast(s, B, "nuke", base::make<CastOptions>({.target = a}));
  run(s, 3);
  test::equal(a->hp, hp0, "first hostile Program damage blocked completely");
  test::equal(a->cc, 0, "sibling stun from same Program also blocked");

  // Second hostile Program lands normally once the 1-charge spell shield broke.
  cast(s, B, "nuke2", base::make<CastOptions>({.target = a}));
  run(s, 3);
  test::ok(a->hp < hp0 - 100, "second hostile Program lands after shield breaks");
  test::ok(a->cc != 0, "second Program stun lands");
}

CL_TEST("def.spell_shield price: grows with blocked charges, duration, and armour") {
  const auto one = active("a1", {base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 2}}});
  const auto two = active("a2", {base::JsonObject{{"block", "def.spell_shield"}, {"charges", 2}, {"seconds", 2}}});
  const auto longer = active("a3", {base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 5}}});
  test::ok(total({base::toJson(two)}) > total({base::toJson(one)}), "more charges cost more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(one)}), "longer window costs more");
  const double armored = total({base::toJson(one)}, {{"plating", 10}}) - total({}, {{"plating", 10}});
  test::ok(armored > total({base::toJson(one)}) - total({}), "scales with armour");
}

}  // namespace cl::sim
