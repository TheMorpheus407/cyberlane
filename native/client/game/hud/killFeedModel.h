#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/content/data.h"
#include "sim/systems/events.h"

namespace cl::client {

struct KillFeedModelResultAttacker {
  std::string name;
  base::Opt<sim::TeamName> team = base::none;
  base::Opt<protocol::FigureId> figure = base::none;
};
CL_FIELDS(KillFeedModelResultAttacker, name, team, figure);

struct KillFeedModelResult {
  base::Ref<KillFeedModelResultAttacker> attacker;
  base::Ref<KillFeedModelResultAttacker> victim;
  double assists;
};
CL_FIELDS(KillFeedModelResult, attacker, victim, assists);

base::Ref<KillFeedModelResult> killFeedModel(base::Ref<sim::ViewEventKill> event, base::Array<base::Ref<protocol::RosterEntry>> roster);

using KillFeedModel = KillFeedModelResult;

}  // namespace cl::client
