#include "client/shop/upgrades.h"
#include "base/test.h"
#include "client/shop/editorPaths.h"
#include "client/shop/editorPrimitives.h"
#include "client/shop/starters.h"
#include "sim/pricing/preview.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Ref<sim::MatchContext> ctx() {
  static thread_local const auto value = sim::scene(base::make<sim::SceneOptions>({.uplink = true}))->ctx;
  return value;
}

static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = sim::createPreview(ctx()->balance, ctx()->pricingData, ctx()->windowTicks, ctx()->teamSize);
  return value;
}

CL_TESTS() {
  for (const auto& seed : STARTERS().concat(PASSIVES())) {
    test::add(seed->id + ": every offered catalogue step compiles, preserves its source and prices consistently", [=] {
      const auto original = clone(seed);
      const double cost = preview()->price(base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(seed)}}});
      test::ok(cost >= preview()->coefficient("programFloor"), seed->id + " costs at least programFloor");
      const auto offers = upgrades(seed, preview());
      test::ok(offers.length() >= 2, seed->id + " offers steps");
      test::equal(base::Set<std::string>::from(offers.map([&](auto o) { return o->id; })).size(), offers.length());
      for (const auto& o : offers) {
        const auto next = o->apply(seed);
        test::deepEqual(preview()->validate(base::toJson(next))->errors, base::Array<std::string>{}, o->id);
        const double nextPrice =
            preview()->price(base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(next)}}});
        test::equal(o->cost, base::max(0, nextPrice - cost), o->id);
        test::equal(o->refund, nextPrice < cost ? base::floor(ctx()->balance->credits->sellRefund.orElse(0) * (cost - nextPrice)) : 0, o->id);
        test::notDeepEqual(next, seed);
        test::notEqual(o->before, o->after);
      }
      test::deepEqual(seed, original);
    });
  }

  for (const auto& seed : STARTERS()) {
    test::add(seed->id + ": ten successive up-steps on the normalised definition remain purchasable", [=] {
      auto def = seed;
      for (double i = 0; i < 10; i++) {
        const auto program = preview()->validate(base::toJson(def))->program;
        const base::Opt<base::Ref<sim::ProgramDef>> normalized = program ? program->def : base::Opt<base::Ref<sim::ProgramDef>>(base::none);
        test::ok(normalized);
        const auto choices = upgrades(*normalized, preview()).filter([&](auto c) { return c->direction == sim::StepDirection::up; });
        test::ok(choices.length());
        const auto next = choices[base::mod(3 * i + 1, choices.length())]->apply(*normalized);
        test::ok(preview()->price(
                     base::JsonObject{{"augments", base::JsonObject{{"compute", 1}}}, {"programs", base::JsonArray{base::toJson(next)}}}) >= 0);
        def = next;
      }
      test::deepEqual(preview()->validate(base::toJson(def))->errors, base::Array<std::string>{});
    });
  }
}

CL_TEST("recharge and charges stop stepping up at their bounds and flat damage keeps scaling") {
  const auto shot = clone(STARTERS()[0]);
  const auto charges = nodeAt(shot, "root.charges");
  const auto time = nodeAt(shot, "root.charges.sources[0]");
  const auto effect = nodeAt(shot, "root.do[0].onHit[0]");
  test::ok(isNode(charges) && isNode(time) && isNode(effect));
  charges.asObject().set("max", 10);
  time.asObject().set("seconds", 0.5);
  effect.asObject().set("amount", base::JsonObject{{"flat", 25}, {"compute", 0.6}});
  const auto options = upgrades(shot, preview());
  test::ok(!options.some(
      [&](auto o) { return o->direction == sim::StepDirection::up && base::Array<std::string>{"Recharge", "Charges"}.includes(o->label); }));
  test::ok(options.some([&](auto o) { return o->direction == sim::StepDirection::down && o->label == "Charges"; }),
           "capped charges can still step down");
  const auto damage = options.find([&](auto o) { return o->label == "Damage" && o->direction == sim::StepDirection::up; });
  test::ok(damage);
  const auto next = nodeAt(damage->apply(shot), "root.do[0].onHit[0]");
  test::ok(isNode(next));
  test::deepEqual(next["amount"], base::JsonObject{{"flat", 40}, {"compute", 0.6}});
}

}  // namespace cl::client
