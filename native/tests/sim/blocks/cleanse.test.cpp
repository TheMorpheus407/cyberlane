#include "base/test.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.cleanse resolver: usable while stunned to strip stun/debuffs, grants CC immunity, and leaves airborne alone") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto purge = active("purge", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "all"}, {"immuneSeconds", 1}}});
  const auto stun =
      active("stun", {
                         base::JsonObject{{"block", "del.target_enemy"},
                                          {"range", 10},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 3}},
                                                                      base::JsonObject{{"block", "st.vulnerable"}, {"pct", 0.3}, {"seconds", 4}}}}},
                     });
  const auto knockup = active("pop", {
                                         base::JsonObject{{"block", "del.target_enemy"},
                                                          {"range", 10},
                                                          {"effects", base::JsonArray{base::JsonObject{{"block", "cc.airborne"}, {"seconds", 2}}}}},
                                     });
  equip(s, A, {purge});
  equip(s, B, {stun, knockup});
  place(s, a, 40, 20);
  place(s, b, 44, 20);

  cast(s, B, "stun", base::make<CastOptions>({.target = a}));
  test::ok(base::bitAnd(a->cc, CC_STUN) != 0, "stunned first");
  // Self-cleanse works while stunned and clears both stun and vulnerability!
  cast(s, A, "purge");
  test::equal(a->cc, 0, "stun and vulnerability cleansed");

  // Brief post-cleanse CC immunity blocks an immediate follow-up knock-up.
  cast(s, B, "pop", base::make<CastOptions>({.target = a}));
  test::equal(base::bitAnd(a->cc, CC_AIRBORNE), 0, "CC immunity prevents follow-up CC");

  // Once immunity ends and airborne lands, purge cannot be cast while airborne.
  run(s, 35);
  s->world->players[A]->programs[0]->charges = 1;
  s->world->players[B]->programs[1]->charges = 1;
  cast(s, B, "pop", base::make<CastOptions>({.target = a}));
  test::ok(base::bitAnd(a->cc, CC_AIRBORNE) != 0, "airborne landed");
  cast(s, A, "purge");
  test::ok(base::bitAnd(a->cc, CC_AIRBORNE) != 0, "cleanse cannot remove or cast during airborne");
}

CL_TEST("def.cleanse price: scope all and CC immunity raise price") {
  const auto ccOnly = active("c1", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "cc"}, {"immuneSeconds", 0}}});
  const auto all = active("c2", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "all"}, {"immuneSeconds", 0}}});
  const auto immune = active("c3", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "cc"}, {"immuneSeconds", 1.5}}});
  test::ok(total({base::toJson(all)}) > total({base::toJson(ccOnly)}), "cleansing debuffs costs more than CC only");
  test::ok(total({base::toJson(immune)}) > total({base::toJson(ccOnly)}), "post-cleanse immunity costs more");
}

}  // namespace cl::sim
