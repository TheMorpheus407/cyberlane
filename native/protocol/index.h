// Protocol between match server and client. The view and command types belong to the rules core and are only
// passed on here; this package adds the message envelope, input validation, snapshot deltas and the encoding.
#pragma once

#include "base/base.h"
#include "protocol/account.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "protocol/presets.h"
#include "protocol/snapshot.h"
#include "protocol/validate.h"
#include "sim/index.h"

namespace cl::protocol {

using sim::BalanceData;
using sim::Build;
using sim::BuildRequest;
using sim::BuildView;
using sim::CastingView;
using sim::Command;
using sim::EffectView;
using sim::EntityView;
using sim::MapData;
using sim::ModeData;
using sim::PlayerInfo;
using sim::PlayerView;
using sim::Point;
using sim::PricingData;
using sim::ProgramDef;
using sim::ProgramStateView;
using sim::SelfView;
using sim::StructureView;
using sim::TeamName;
using sim::TeamView;
using sim::ViewEvent;
using sim::ZoneView;

}  // namespace cl::protocol
