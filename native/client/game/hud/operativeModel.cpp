#include "client/game/hud/operativeModel.h"

#include "client/game/concealModel.h"
#include "client/game/hud/formatModel.h"

namespace cl::client {

base::Array<base::Array<std::string>> STATS() {
  static thread_local const base::Array<base::Array<std::string>> value = {
      {"damage", "Basic attack damage"},
      {"speed", "Basic attacks per second"},
      {"range", "Attack range in metres"},
      {"move", "Move speed in metres per second"},
      {"plating", "Plating"},
      {"firewall", "Firewall"},
  };
  return value;
}

base::Ref<HudOperativeModelResult> hudOperativeModel(base::Ref<sim::SelfView> self, double credits, double tickRate) {
  const auto meter = [&](std::string label, double current, double maximum) {
    return base::make<HudOperativeModelResultMeters>({
        .label = label,
        .value = base::cat(current, " / ", base::round(maximum)),
        .fill = fraction(current, maximum),
    });
  };
  const auto integrity = base::make<HudOperativeModelResultMeters>(*meter("Integrity", base::ceil(self->integrity), self->maxIntegrity));
  integrity->fill = fraction(self->integrity, self->maxIntegrity);
  const auto bandwidth = base::make<HudOperativeModelResultMeters>(*meter("Bandwidth", base::floor(self->bandwidth), self->maxBandwidth));
  bandwidth->fill = fraction(self->bandwidth, self->maxBandwidth);
  const auto energy = base::make<HudOperativeModelResultMeters>(*meter("Energy", base::floor(self->energy), self->maxEnergy));
  energy->fill = fraction(self->energy, self->maxEnergy);
  return base::make<HudOperativeModelResult>({
      .meters = {integrity, bandwidth, energy},
      .credits = numberFormat()->format(credits),
      .stats =
          {
              base::str(base::round(self->attackDamage)),
              base::toFixed(tickRate / base::max(1, self->attackCooldown), 2),
              base::str(self->attackRange),
              base::toFixed(self->moveSpeed, 2),
              base::str(base::round(self->plating)),
              base::str(base::round(self->firewall)),
          },
      .hidden = self->alive && self->hidden,
      .status = concealStatus(self->alive, self->hidden, self->inCover),
      .respawn = self->alive ? base::Null<std::string>(base::none) : base::cat("Back online in ", base::ceil(self->respawnIn / tickRate), "s"),
  });
}

base::Array<base::Ref<BuffModelsResult>> buffModels(base::Ref<sim::SelfView> self, base::Ref<ObjectiveRules> rules) {
  return (self->alive ? self->buffs : base::Array<base::Ref<sim::BuffView>>{}).map([&](base::Ref<sim::BuffView> buff) {
    const double seconds = base::ceil(buff->ticksLeft / rules->tickRate);
    return base::make<BuffModelsResult>({
        .name = buff->name,
        .time = formatClock(seconds),
        .low = seconds <= 10,
        .fill = fraction(buff->ticksLeft, rules->buffTicks ? rules->buffTicks->get(buff->name).orElse(buff->ticksLeft) : buff->ticksLeft),
    });
  });
}

base::Null<base::Ref<RelayModelResult>> relayModel(base::Ref<sim::PlayerView> view, base::Ref<ObjectiveRules> rules) {
  const auto relay = view->objectives.find([&](base::Ref<sim::ObjectiveView> objective) { return objective->type == sim::ObjectiveViewType::relay; });
  const auto owner = relay ? relay->owner : base::Null<sim::TeamName>(base::none);
  return owner.has() ? base::make<RelayModelResult>({
                           .team = *owner,
                           .text = base::cat(*owner == view->team ? "Your" : "Enemy", " Relay · +", rules->relayIncomePerSecond.orElse(0), " CR/s"),
                       })
                     : base::Null<base::Ref<RelayModelResult>>(base::none);
}

}  // namespace cl::client
