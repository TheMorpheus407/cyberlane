// Credits: the one place where they are granted, and passive income.
#include "sim/systems/economy.h"
#include "sim/systems/events.h"

namespace cl::sim {

/** Grants whole Credits to a player and tells that player. */
void grantCredits(base::Ref<World> world, double seat, double amount, std::string reason) {
  const double credits = base::floor(amount);
  if (credits <= 0) return;
  const base::Ref<Player> p = world->players[seat];
  p->credits += credits;
  p->earned += credits;
  emitPrivate(world, seat, base::make<ViewEventCredits>({.type = ViewEventTag::credits, .tick = world->tick, .amount = credits, .reason = reason}));
}

/** Credits that passive income pays in the tick `tick`: whole Credits, spread evenly, exact over time. */
double passiveCreditsAt(double tick, double perSecond, double tickRate) {
  return base::floor(((tick + 1) * perSecond) / tickRate) - base::floor((tick * perSecond) / tickRate);
}

/** Passive income is paid to every player, alive or dead. It is not announced tick by tick. */
void passiveIncome(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const double amount = passiveCreditsAt(world->tick, ctx->rules->credits->passivePerSecond, ctx->rules->tickRate);
  if (amount <= 0) return;
  for (const auto& p : world->players) {
    p->credits += amount;
    p->earned += amount;
  }
}

/** Total Credits a team has earned so far. */
double teamEarned(base::Ref<World> world, double team) {
  double n = 0;
  for (const auto& p : world->players)
    if (p->team == team) n += p->earned;
  return n;
}

}  // namespace cl::sim
