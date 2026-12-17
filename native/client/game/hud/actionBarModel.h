#pragma once

#include <string>

#include "base/base.h"
#include "client/game/guide/chargeWaitModel.h"
#include "client/keybindings.h"
#include "client/programs/visual.h"
#include "sim/programs/types.h"
#include "sim/view/types.h"

namespace cl::client {

inline constexpr double SLOTS_PER_LAYER = PROGRAM_SLOTS / 2;

class VisualSource {
 public:
  virtual ~VisualSource() = default;
  virtual base::Null<base::Ref<ProgramVisual>> of(base::Ref<sim::ProgramDef> def) = 0;
};

CL_ENUM(SlotLockValue, noCharge, noBandwidth, noEnergy, noIntegrity, noCredits, disabled, outOfRange, busy);
using SlotLock = base::Null<SlotLockValue>;

struct SlotStatusStage {
  double next;
  double of;
  double left;
  double total;
};
CL_FIELDS(SlotStatusStage, next, of, left, total);

struct SlotStatus {
  SlotLock lock;
  base::Opt<double> charges = base::none;
  base::Opt<base::Null<base::Ref<ChargeWait>>> chargeWait = base::none;
  base::Opt<base::Null<base::Ref<SlotStatusStage>>> stage = base::none;
};
CL_FIELDS(SlotStatus, lock, charges, chargeWait, stage);

Action programAction(double slot);

base::Array<base::Null<std::string>> assignSlots(base::Array<base::Null<std::string>> previous, base::Array<std::string> active);

struct SlotModelResultProgramStage {
  std::string label;
  double fill;
};
CL_FIELDS(SlotModelResultProgramStage, label, fill);

struct SlotModelResultProgram {
  base::Ref<ProgramVisual> visual;
  base::Null<double> recharge;
  bool aiming;
  bool flash;
  bool on;
  SlotLock lock;
  std::string lockText;
  std::string hint;
  std::string chargeTime;
  std::string charges;
  std::string cost;
  std::string costLabel;
  base::Null<base::Ref<SlotModelResultProgramStage>> stage;
};
CL_FIELDS(SlotModelResultProgram, visual, recharge, aiming, flash, on, lock, lockText, hint, chargeTime, charges, cost, costLabel, stage);

struct SlotModelResult {
  std::string key;
  base::Null<base::Ref<SlotModelResultProgram>> program;
};
CL_FIELDS(SlotModelResult, key, program);

struct ActionBarModelResultTooltip {
  base::Ref<ProgramVisual> visual;
  bool innate;
};
CL_FIELDS(ActionBarModelResultTooltip, visual, innate);

struct ActionBarModelResult {
  base::Array<base::Ref<SlotModelResult>> visible;
  base::Null<base::Ref<SlotModelResult>> innate;
  std::string layer;
  bool shifted;
  base::Array<base::Ref<ProgramVisual>> passives;
  base::Null<base::Ref<ActionBarModelResultTooltip>> tooltip;
};
CL_FIELDS(ActionBarModelResult, visible, innate, layer, shifted, passives, tooltip);

base::Ref<ActionBarModelResult> actionBarModel(base::Ref<sim::SelfView> self, base::Array<base::Null<std::string>> slots,
                                               base::Null<base::Ref<sim::ProgramDef>> uplink, double layer,
                                               base::Fn<std::string(Action action)> labels, base::Ref<VisualSource> visuals,
                                               base::Fn<base::Ref<SlotStatus>(std::string id)> status, double aiming, base::Array<double> flashes,
                                               double now, double hover);

struct OverclockModelBoost {
  double regen;
  double recharge;
};
CL_FIELDS(OverclockModelBoost, regen, recharge);

std::string overclockModel(base::Null<double> seconds, base::Ref<OverclockModelBoost> boost);

using ActionBarModel = ActionBarModelResult;
using SlotModel = SlotModelResult;

}  // namespace cl::client
