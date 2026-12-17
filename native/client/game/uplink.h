// The Uplink key (B) and how an Uplink's channel is shown. Since balance round 2 every Operative may hold the Uplink
// from the start (`innateUplink` in the balance of the match): it is in nobody's build, its definition is in the
// balance and its charge in the own view's `self.programs`. With the switch off the Uplink is a Program the build
// has to buy, as before. Pure (no DOM, no three.js), so that tests run it in Node against the real core.
#pragma once

#include <string>

#include "base/base.h"
#include "client/programs/model.h"
#include "sim/view/types.h"

namespace cl::client {

/** The key's answer where no Uplink is held: the switch is off and the build bought none. */
inline const std::string NO_UPLINK_TEXT = "No Uplink in your build: the shop sells one";

struct UplinkChoiceHeld {
  base::Ref<ProgramInfo> info;
  bool innate;
};
CL_FIELDS(UplinkChoiceHeld, info, innate);

struct UplinkChoiceNone {
  base::Null<base::Ref<ProgramInfo>> info;
  std::string text;
};
CL_FIELDS(UplinkChoiceNone, info, text);

/** What the Uplink key casts: the innate Uplink, a Program of the build that takes its owner home, or nothing. */
using UplinkChoice = base::Union<UplinkChoiceHeld, UplinkChoiceNone>;

/**
 * What the Uplink key casts. Where the match gives every Operative the Uplink, that one, whatever else the build
 * holds (a bought Program that also takes its owner home keeps its own slot and key). Otherwise the first Program
 * of the build that takes its owner home (`mob.teleport`), as before the switch.
 */
UplinkChoice uplinkChoice(base::Ref<ProgramBook> book, base::Ref<sim::PlayerView> view);

CL_ENUM(ChannelLookResult, uplink, channel);

/**
 * How the channel of a unit in the view is drawn: "uplink" if the Program it channels takes its owner home (the
 * innate Uplink of any player, or one a build bought), "channel" for any other channel, null without a channel.
 */
base::Null<ChannelLookResult> channelLook(base::Ref<ProgramBook> book, base::Ref<sim::PlayerView> view, base::Ref<sim::EntityView> e);

/**
 * Channel length in seconds read directly from the rules' compiled Program definition (`act.channel`), never
 * hard-coded. Returns 0 for non-channel Programs or unknown definitions.
 */
double channelDurationSeconds(base::Null<base::Ref<ProgramInfo>> info);

}  // namespace cl::client
