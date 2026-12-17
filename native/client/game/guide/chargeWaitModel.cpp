#include "client/game/guide/chargeWaitModel.h"

#include "sim/programs/types.h"

namespace cl::client {

namespace {
struct ChargeWaitModelBoost {
  double share;
  double until;
};
CL_FIELDS(ChargeWaitModelBoost, share, until);
}  // namespace

base::Null<double> rechargeSecondsLeft(base::Ref<ProgramInfo> info, double fill, base::Array<base::Ref<sim::EffectView>> effects, double tickRate) {
  double rate = 0;
  for (const auto& source : info->prog->sources) {
    if (source->block != "rch.time") return base::none;
    rate += 1 / source->p["seconds"].asNumber();
  }
  if (rate == 0) return base::none;

  // A boost contributes only until its expiry, including when the charge would take longer.
  double baseSecondsLeft = (1 - fill) / rate;
  double elapsed = 0;
  const auto boosts = effects.filter([&](base::Ref<sim::EffectView> effect) { return effect->kind == "buff" && effect->name == "recharge"; })
                          .map([&](base::Ref<sim::EffectView> effect) {
                            return base::make<ChargeWaitModelBoost>(
                                {.share = effect->value, .until = effect->ticksLeft == base::none ? base::Infinity : *effect->ticksLeft / tickRate});
                          })
                          .sort([&](base::Ref<ChargeWaitModelBoost> a, base::Ref<ChargeWaitModelBoost> b) { return a->until - b->until; });
  double speed = 1 + boosts.reduce([&](double sum, base::Ref<ChargeWaitModelBoost> boost) { return sum + boost->share; }, 0.0);
  for (const auto& boost : boosts) {
    const double duration = base::min(baseSecondsLeft / speed, boost->until - elapsed);
    baseSecondsLeft -= duration * speed;
    elapsed += duration;
    if (baseSecondsLeft <= 0) break;
    speed -= boost->share;
  }
  return elapsed + baseSecondsLeft / speed;
}

base::Null<base::Ref<ChargeWaitModelResult>> chargeWaitModel(base::Ref<ProgramInfo> info, base::Opt<base::Ref<sim::ProgramStateView>> state,
                                                             base::Array<base::Ref<sim::EffectView>> effects, double tickRate) {
  if (!state || state->maxCharges == 0 || state->charges > 0) return base::none;
  const auto seconds = rechargeSecondsLeft(info, state->fill, effects, tickRate);
  if (!seconds.has()) return base::none;

  // The next view that grants the charge owns the transition to ready.
  const auto label = base::cat(base::max(1, base::round(*seconds)), "s");
  return base::make<ChargeWaitModelResult>({.label = label, .message = base::cat(info->name, " ready in ", label)});
}

}  // namespace cl::client
