#pragma once

#include <string>

#include "base/base.h"
#include "client/game/objectives.h"
#include "sim/content/data.h"
#include "sim/view/types.h"

namespace cl::client {

base::Array<base::Array<std::string>> STATS();

struct HudOperativeModelResultMeters {
  std::string label;
  std::string value;
  double fill;
};
CL_FIELDS(HudOperativeModelResultMeters, label, value, fill);

struct HudOperativeModelResult {
  base::Array<base::Ref<HudOperativeModelResultMeters>> meters;
  std::string credits;
  base::Array<std::string> stats;
  bool hidden;
  std::string status;
  base::Null<std::string> respawn;
};
CL_FIELDS(HudOperativeModelResult, meters, credits, stats, hidden, status, respawn);

base::Ref<HudOperativeModelResult> hudOperativeModel(base::Ref<sim::SelfView> self, double credits, double tickRate);

struct BuffModelsResult {
  std::string name;
  std::string time;
  bool low;
  double fill;
};
CL_FIELDS(BuffModelsResult, name, time, low, fill);

base::Array<base::Ref<BuffModelsResult>> buffModels(base::Ref<sim::SelfView> self, base::Ref<ObjectiveRules> rules);

struct RelayModelResult {
  sim::TeamName team;
  std::string text;
};
CL_FIELDS(RelayModelResult, team, text);

base::Null<base::Ref<RelayModelResult>> relayModel(base::Ref<sim::PlayerView> view, base::Ref<ObjectiveRules> rules);

using OperativeModel = HudOperativeModelResult;
using BuffModel = BuffModelsResult;

}  // namespace cl::client
