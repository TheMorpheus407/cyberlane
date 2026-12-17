#pragma once

#include <string>

#include "base/base.h"
#include "protocol/messages.h"
#include "sim/content/data.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

struct Hit {
  double tick;
  std::string who;
  base::Null<sim::ViewTeam> team;
  std::string with;
  double amount;
  double absorbed;
  sim::DamageType type;
};
CL_FIELDS(Hit, tick, who, team, with, amount, absorbed, type);

base::Array<base::Ref<Hit>> recentHits(base::Array<base::Ref<Hit>> previous, base::Ref<sim::PlayerView> view,
                                       base::Array<base::Ref<protocol::RosterEntry>> roster, base::Array<sim::ViewEvent> events, double tickRate);

struct RecapModelResultGroups : Hit {
  double hits;
  std::string value;
  double share;
};
CL_FIELDS_EXTENDS(RecapModelResultGroups, Hit, hits, value, share);

struct RecapModelResultTimeline : Hit {
  std::string time;
  std::string value;
};
CL_FIELDS_EXTENDS(RecapModelResultTimeline, Hit, time, value);

struct RecapModelResult {
  std::string total;
  base::Array<base::Ref<RecapModelResultGroups>> groups;
  base::Array<base::Ref<RecapModelResultTimeline>> timeline;
};
CL_FIELDS(RecapModelResult, total, groups, timeline);

base::Ref<RecapModelResult> recapModel(base::Array<base::Ref<Hit>> rows, double tick, double tickRate);
using RecapModel = RecapModelResult;

}  // namespace cl::client
