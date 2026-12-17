#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

base::Array<sim::TeamName> TEAMS();

std::string structureName(std::string kind);

std::string teamName(sim::TeamName team, sim::TeamName own);

struct TeamStripModelMatch {
  base::Array<base::Ref<protocol::RosterEntry>> roster;
  double tickRate;
};
CL_FIELDS(TeamStripModelMatch, roster, tickRate);

struct TeamStripModelResultPlayers {
  double seat;
  std::string name;
  base::Opt<protocol::FigureId> figure = base::none;
  std::string state;
  base::Null<double> seconds;
  bool own;
};
CL_FIELDS(TeamStripModelResultPlayers, seat, name, figure, state, seconds, own);

CL_ENUM(TeamStripModelResultStructuresGlyph, core, gate, node);
CL_ENUM(TeamStripModelResultStructuresState, down, destroyed, open, up, shielded);

struct TeamStripModelResultStructures {
  std::string name;
  std::string id;
  TeamStripModelResultStructuresGlyph glyph;
  TeamStripModelResultStructuresState state;
  base::Null<double> seconds;
  base::Null<double> health;
};
CL_FIELDS(TeamStripModelResultStructures, name, id, glyph, state, seconds, health);

struct TeamStripModelResult {
  sim::TeamName team;
  std::string name;
  double score;
  base::Array<base::Ref<TeamStripModelResultPlayers>> players;
  base::Array<base::Array<base::Ref<TeamStripModelResultStructures>>> structures;
};
CL_FIELDS(TeamStripModelResult, team, name, score, players, structures);

base::Array<base::Ref<TeamStripModelResult>> teamStripModel(base::Ref<sim::PlayerView> view, base::Ref<TeamStripModelMatch> match,
                                                            base::Map<double, double> observedRespawns = {});

using TeamStripModel = base::Array<base::Ref<TeamStripModelResult>>;

}  // namespace cl::client
