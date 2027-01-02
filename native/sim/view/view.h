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

/** What a player knows about the own Operative. */
base::Ref<SelfView> buildSelfView(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat);

/** The team's events and the seat's own, in the order of their ticks. */
base::Array<ViewEvent> seatEventsOf(base::Ref<World> world, base::Ref<TeamView> view, double seat);

/** The filtered snapshot and events for one player: the team view plus the own Operative in full. */
base::Ref<PlayerView> buildPlayerView(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat);

}  // namespace cl::sim
