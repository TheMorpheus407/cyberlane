#pragma once

#include <string>

#include "base/base.h"
#include "client/game/hud/actionBarModel.h"
#include "client/programs/visual.h"
#include "protocol/messages.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

struct ScoreboardModelResultRowsPrograms {
  std::string name;
  base::Opt<base::Ref<ProgramVisualIcon>> icon = base::none;
  std::string details;
};
CL_FIELDS(ScoreboardModelResultRowsPrograms, name, icon, details);

struct ScoreboardModelResultRows {
  std::string name;
  base::Opt<protocol::FigureId> figure = base::none;
  bool own;
  base::Array<std::string> scores;
  std::string credits;
  std::string price;
  std::string augments;
  base::Array<base::Ref<ScoreboardModelResultRowsPrograms>> programs;
};
CL_FIELDS(ScoreboardModelResultRows, name, figure, own, scores, credits, price, augments, programs);

struct ScoreboardModelResult {
  sim::TeamName team;
  std::string name;
  base::Array<base::Ref<ScoreboardModelResultRows>> rows;
};
CL_FIELDS(ScoreboardModelResult, team, name, rows);

base::Array<base::Ref<ScoreboardModelResult>> scoreboardModel(base::Ref<sim::PlayerView> view, base::Array<base::Ref<protocol::RosterEntry>> roster,
                                                              base::Ref<VisualSource> visuals);

using ScoreboardModel = base::Array<base::Ref<ScoreboardModelResult>>;

base::Opt<protocol::FigureId> localFigure(ScoreboardModel teams);

struct ResultModelResult {
  std::string title;
  base::Null<sim::TeamName> winner;
  base::Null<std::string> winnerLabel;
  std::string time;
  std::string score;
};
CL_FIELDS(ResultModelResult, title, winner, winnerLabel, time, score);

base::Ref<ResultModelResult> resultModel(base::Ref<sim::PlayerView> view);

}  // namespace cl::client
