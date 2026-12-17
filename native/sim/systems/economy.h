// Credits: the one place where they are granted, and passive income.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"

#include <string>

namespace cl::sim {

/** Grants whole Credits to a player and tells that player. */
void grantCredits(base::Ref<World> world, double seat, double amount, std::string reason);

/** Credits that passive income pays in the tick `tick`: whole Credits, spread evenly, exact over time. */
double passiveCreditsAt(double tick, double perSecond, double tickRate);

/** Passive income is paid to every player, alive or dead. It is not announced tick by tick. */
void passiveIncome(base::Ref<MatchContext> ctx, base::Ref<World> world);

/** Total Credits a team has earned so far. */
double teamEarned(base::Ref<World> world, double team);

}  // namespace cl::sim
