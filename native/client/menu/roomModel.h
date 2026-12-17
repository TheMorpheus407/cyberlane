#pragma once

#include <string>

#include "base/base.h"
#include "protocol/account.h"
#include "protocol/messages.h"
#include "sim/content/data.h"

#include "client/menu/operativeModel.h"
#include "client/menu/playModel.h"

namespace cl::client {

struct RoomModelResultLevels {
  protocol::AutomationLevelName value;
  std::string label;
};
CL_FIELDS(RoomModelResultLevels, value, label);

struct RoomModelResultTeamsSeatsClaim : protocol::ScriptClaim {
  std::string shortHash;
  std::string levelLabel;
};
CL_FIELDS_EXTENDS(RoomModelResultTeamsSeatsClaim, protocol::ScriptClaim, shortHash, levelLabel);

struct RoomModelResultTeamsSeats {
  double id;
  bool own;
  protocol::FigureId figure;
  std::string name;
  bool canSit;
  std::string tier;
  bool reconnecting;
  base::Null<base::Ref<RoomModelResultTeamsSeatsClaim>> claim;
};
CL_FIELDS(RoomModelResultTeamsSeats, id, own, figure, name, canSit, tier, reconnecting, claim);

struct RoomModelResultTeams {
  sim::TeamName team;
  std::string name;
  std::string count;
  base::Array<base::Ref<RoomModelResultTeamsSeats>> seats;
};
CL_FIELDS(RoomModelResultTeams, team, name, count, seats);

struct RoomModelResult {
  std::string code;
  std::string context;
  bool queue;
  bool running;
  bool canConfigure;
  bool seated;
  base::Null<base::Ref<OperativeModelResult>> picker;
  std::string pickerTitle;
  std::string pickerDescription;
  std::string summary;
  decltype(PlayModelResult::modes) modes;
  decltype(PlayModelResult::maps) maps;
  std::string mode;
  std::string map;
  protocol::BotStyle bots;
  protocol::AutomationLevelName level;
  std::string levelLabel;
  std::string levelText;
  base::Array<base::Ref<RoomModelResultLevels>> levels;
  std::string enforcement;
  std::string watching;
  std::string result;
  std::string status;
  base::Array<base::Ref<RoomModelResultTeams>> teams;
};
CL_FIELDS(RoomModelResult, code, context, queue, running, canConfigure, seated, picker, pickerTitle, pickerDescription, summary, modes, maps, mode,
          map, bots, level, levelLabel, levelText, levels, enforcement, watching, result, status, teams);

base::Ref<RoomModelResult> roomModel(base::Ref<protocol::RoomInfo> room, base::Array<base::Ref<protocol::ModeInfo>> modes);

using RoomView = RoomModelResult;

}  // namespace cl::client
