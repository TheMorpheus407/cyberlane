#include <cmath>

#include "base/test.h"
#include "client/game/guide/chargeWaitModel.h"
#include "client/programs/model.h"
#include "client/shop/starters.h"
#include "sim/programs/scaling.h"
#include "sim/view/types.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Ref<ProgramBook> book() {
  static thread_local const auto value = base::create<ProgramBook>(sim::scene(base::make<sim::SceneOptions>({.teamSize = 1}))->ctx->balance);
  return value;
}

static base::Ref<ProgramInfo> needle() {
  static thread_local const auto value = [] {
    const auto info = book()->info(base::toJson(STARTERS()[0]));
    test::ok(info);
    return *info;
  }();
  return value;
}

static base::Ref<sim::ProgramStateView> empty() {
  static thread_local const auto value =
      base::make<sim::ProgramStateView>({.id = needle()->id, .charges = 0, .maxCharges = 1, .fill = 0, .stage = 0, .stageTicksLeft = 0, .on = false});
  return value;
}

CL_TEST("Needle's empty slot and refusal share the time left on the confirmed charge") {
  test::deepEqual(chargeWaitModel(needle(), empty(), {}, 30), base::make<ChargeWaitModelResult>({.label = "16s", .message = "Needle ready in 16s"}));

  const auto first = base::make<sim::ProgramStateView>(*empty());
  first->fill = .06;
  const auto firstWait = chargeWaitModel(needle(), first, {}, 30);
  test::equal(firstWait ? base::Opt<std::string>(firstWait->label) : base::none, "15s");

  const auto second = base::make<sim::ProgramStateView>(*empty());
  second->fill = .753;
  const auto secondWait = chargeWaitModel(needle(), second, {}, 30);
  test::equal(secondWait ? base::Opt<std::string>(secondWait->label) : base::none, "4s");

  const auto third = base::make<sim::ProgramStateView>(*empty());
  third->fill = .999;
  const auto thirdWait = chargeWaitModel(needle(), third, {}, 30);
  test::equal(thirdWait ? base::Opt<std::string>(thirdWait->label) : base::none, "1s");

  const auto charged = base::make<sim::ProgramStateView>(*empty());
  charged->charges = 1;
  test::equal(chargeWaitModel(needle(), charged, {}, 30), base::none);
}

CL_TEST("only unconditional recharge sources give the player a countdown") {
  const auto root = needle()->def->root;
  test::ok(root.truthy() && root.typeOf() == "object");
  const auto def = base::make<sim::ProgramDef>(*needle()->def);
  def->root = root.asObject().clone();
  def->root.asObject().set(
      "charges",
      base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"}, {"count", 3}}}}});
  const auto onHit = book()->info(base::toJson(def));
  test::ok(onHit);
  test::equal(chargeWaitModel(*onHit, empty(), {}, 30), base::none);
  test::equal(chargeWaitModel(needle(), base::none, {}, 30), base::none);
}

CL_TEST("the next charge's seconds are the empty slot's count unrounded, at any fill and with boosts") {
  const auto whole = rechargeSecondsLeft(needle(), 0, {}, 30);
  test::ok(whole.has() && *whole > 15.5 && *whole <= 16.5, base::cat("Needle's whole recharge ", whole.orElse(-1), " s rounds to its 16s"));
  const auto half = rechargeSecondsLeft(needle(), .5, {}, 30);
  test::ok(half.has() && whole.has() && std::abs(*half - *whole / 2) < 1e-9, "half filled, half the time");
  // A boost of a half for 4 s gains 2 s.
  const auto boost = base::make<sim::EffectView>({.kind = "buff", .name = "recharge", .value = .5, .ticksLeft = 120, .hostile = false});
  const auto boosted = rechargeSecondsLeft(needle(), 0, {boost}, 30);
  test::ok(boosted.has() && whole.has() && std::abs(*boosted - (*whole - 2)) < 1e-9, "a timed boost gains what it covers");
}

CL_TEST("recharge bonuses shorten the prediction only for their remaining duration") {
  const auto boost = base::make<sim::EffectView>({.kind = "buff", .name = "recharge", .value = .5, .ticksLeft = 120, .hostile = false});
  const auto timed = chargeWaitModel(needle(), empty(), {boost}, 30);
  test::equal(timed ? base::Opt<std::string>(timed->label) : base::none, "14s");

  const auto permanent = base::make<sim::EffectView>(*boost);
  permanent->ticksLeft = base::none;
  const auto continuous = chargeWaitModel(needle(), empty(), {permanent}, 30);
  test::equal(continuous ? base::Opt<std::string>(continuous->label) : base::none, "11s");
}

}  // namespace cl::client
