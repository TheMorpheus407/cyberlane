#pragma once

#include <string>

#include "base/base.h"
#include "client/scripts/runtimeView.h"
#include "script/control.h"

namespace cl::client {

struct ScriptChipModelResultPanelSwitches {
  script::SwitchDomain domain;
  std::string label;
  bool disabled;
  bool checked;
};
CL_FIELDS(ScriptChipModelResultPanelSwitches, domain, label, disabled, checked);

struct ScriptChipModelResultPanel {
  RuntimeState state;
  std::string name;
  std::string access;
  std::string hash;
  std::string error;
  base::Null<std::string> pause;
  double load;
  std::string budget;
  std::string timing;
  std::string hand;
  base::Array<base::Ref<ScriptChipModelResultPanelSwitches>> switches;
  base::Array<std::string> log;
};
CL_FIELDS(ScriptChipModelResultPanel, state, name, access, hash, error, pause, load, budget, timing, hand, switches, log);

struct ScriptChipModelResult {
  base::Null<base::Ref<ScriptChipModelResultPanel>> panel;
  base::Null<std::string> message;
};
CL_FIELDS(ScriptChipModelResult, panel, message);

base::Ref<ScriptChipModelResult> scriptChipModel(base::Null<base::Ref<RuntimeView>> view, bool over, bool haltReported, std::string pauseKey);

using ScriptChipModel = ScriptChipModelResultPanel;

}  // namespace cl::client
