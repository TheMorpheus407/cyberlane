// The only way out of the rules core for bots and clients: the snapshot and the events a team or a player may
// perceive. Everything here is freshly built plain data; entity ids are the viewing team's aliases, so that no
// number in a view depends on something the team has not seen.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/types.h"
#include "sim/view/types.h"

namespace cl::sim {

/** The filtered snapshot and events for one team. */
base::Ref<TeamView> buildTeamView(base::Ref<MatchContext> ctx, base::Ref<World> world, double team);

/** The filtered snapshot and events for one player: the team view plus the own Operative in full. */
base::Ref<PlayerView> buildPlayerView(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat);

}  // namespace cl::sim
