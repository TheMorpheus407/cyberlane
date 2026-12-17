#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("st.boost resolver: accelerates recharge sources and resource regeneration when active or standing") {
  const auto s = duel(10);
  const auto chargeProg = active(
      "zap",
      {base::JsonObject{
          {"block", "del.target_enemy"}, {"range", 8}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}},
      {{"charges",
        base::JsonObject{
            {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}}});
  const auto boostProg = base::make<ProgramDef>(
      {.id = "oc",
       .name = "Overclock",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 1}},
                                                             base::JsonObject{{"block", "st.boost"}, {"stat", "resourceRegen"}, {"amount", 1}}}}}});
  equip(s, A, {chargeProg, boostProg});
  programState(s, A, "zap")->charges = 0;
  programState(s, A, "zap")->fill = 0;
  const auto a = operative(s, A);
  a->bw = 0;
  // With +100% recharge speed, a 10 s charge fills in 5 s (150 ticks after the standing effect resolves on tick 1).
  run(s, 151);
  test::equal(programState(s, A, "zap")->charges, 1, "10 s recharge completes in 5 s at +100% recharge boost");
  // Base bandwidth regen is 3/s; +100% -> 6/s -> ~30 bandwidth in 5 s (outside base).
  test::ok(a->bw > 25, base::cat("bandwidth regenerated at boosted rate (got ", a->bw, ")"));

  // Timed active cast version also applies and expires.
  const auto s2 = duel(10);
  const auto timedBoost =
      active("surge", {base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.5}, {"seconds", 2}}},
             {{"charges",
               base::JsonObject{
                   {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}}});
  equip(s2, A, {chargeProg, timedBoost});
  programState(s2, A, "zap")->charges = 0;
  programState(s2, A, "zap")->fill = 0;
  programState(s2, A, "surge")->charges = 1;
  cast(s2, A, "surge");
  run(s2, 120);
  test::ok(programState(s2, A, "zap")->fill > 0.45, base::cat("timed boost sped up fill (got ", programState(s2, A, "zap")->fill, ")"));
}

CL_TEST("st.boost price: scales with boost amount, duration and build Programs that use charges") {
  const base::Json regenLow = base::JsonObject{
      {"id", "r1"},
      {"root", base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "resourceRegen"}, {"amount", 0.5}}}}}}};
  const base::Json regenHigh = base::JsonObject{
      {"id", "r2"},
      {"root", base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "resourceRegen"}, {"amount", 1.5}}}}}}};
  test::ok(total({regenHigh}) > total({regenLow}), "stronger resourceRegen boost costs more");

  const base::Json rchSolo = base::JsonObject{
      {"id", "b1"},
      {"root", base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.5}}}}}}};
  const base::Json rchStrong = base::JsonObject{
      {"id", "b2"},
      {"root", base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 1.5}}}}}}};
  test::ok(total({rchStrong}) > total({rchSolo}), "stronger recharge boost costs more");

  const auto nuke = active(
      "nuke",
      {base::JsonObject{
          {"block", "del.target_enemy"}, {"range", 8}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}}}}}},
      {{"charges",
        base::JsonObject{
            {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 8}}}}}}});
  const double synergyDelta = total({base::toJson(nuke), rchSolo}) - total({base::toJson(nuke)}) - total({rchSolo});
  test::ok(synergyDelta > 0, base::cat("recharge boost costs extra with charged Programs (synergy ", synergyDelta, ")"));
}

}  // namespace cl::sim
