#pragma once

#include <string>

#include "base/base.h"
#include "client/programs/model.h"
#include "sim/view/types.h"

namespace cl::client {

struct ChargeWaitModelResult {
  std::string label;
  std::string message;
};
CL_FIELDS(ChargeWaitModelResult, label, message);

/**
 * Seconds until a Program's next charge from `fill` (0..1) on: its time sources at their rates, sped up by the
 * recharge buffs until they expire. None where a source is anything but time (hits, takedowns), whose instant no
 * one can tell. chargeWaitModel words it for the empty slot; the frame puts it on the clock (ProgramSlot::chargeReadyAt).
 */
base::Null<double> rechargeSecondsLeft(base::Ref<ProgramInfo> info, double fill, base::Array<base::Ref<sim::EffectView>> effects, double tickRate);

base::Null<base::Ref<ChargeWaitModelResult>> chargeWaitModel(base::Ref<ProgramInfo> info, base::Opt<base::Ref<sim::ProgramStateView>> state,
                                                             base::Array<base::Ref<sim::EffectView>> effects, double tickRate);

using ChargeWait = ChargeWaitModelResult;

}  // namespace cl::client
