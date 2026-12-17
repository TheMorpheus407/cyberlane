// The Uplink key (B) and how an Uplink's channel is shown. Since balance round 2 every Operative may hold the Uplink
// from the start (`innateUplink` in the balance of the match): it is in nobody's build, its definition is in the
// balance and its charge in the own view's `self.programs`. With the switch off the Uplink is a Program the build
// has to buy, as before. Pure (no DOM, no three.js), so that tests run it in Node against the real core.
#include "client/game/uplink.h"

namespace cl::client {

/**
 * What the Uplink key casts. Where the match gives every Operative the Uplink, that one, whatever else the build
 * holds (a bought Program that also takes its owner home keeps its own slot and key). Otherwise the first Program
 * of the build that takes its owner home (`mob.teleport`), as before the switch.
 */
UplinkChoice uplinkChoice(base::Ref<ProgramBook> book, base::Ref<sim::PlayerView> view) {
  if (book->uplink != base::none) return base::make<UplinkChoiceHeld>({.info = *book->uplink, .innate = true});
  for (const auto& def : view->self->build->programs) {
    const auto info = book->info(base::toJson(def));
    if (info && info->recall) return base::make<UplinkChoiceHeld>({.info = *info, .innate = false});
  }
  return base::make<UplinkChoiceNone>({.info = base::none, .text = NO_UPLINK_TEXT});
}

/**
 * How the channel of a unit in the view is drawn: "uplink" if the Program it channels takes its owner home (the
 * innate Uplink of any player, or one a build bought), "channel" for any other channel, null without a channel.
 */
base::Null<ChannelLookResult> channelLook(base::Ref<ProgramBook> book, base::Ref<sim::PlayerView> view, base::Ref<sim::EntityView> e) {
  if (e->casting == base::none || e->casting->kind != sim::CastingViewKind::channel) return base::none;
  const auto info = e->seat >= 0 ? book->held(
                                       [&]() -> base::Opt<base::Array<base::Ref<sim::ProgramDef>>> {
                                         const auto player = view->players.get(e->seat);
                                         if (player) return player->build->programs;
                                         return base::none;
                                       }(),
                                       e->casting->program)
                                 : base::none;
  return info && info->recall == true ? ChannelLookResult::uplink : ChannelLookResult::channel;
}

/**
 * Channel length in seconds read directly from the rules' compiled Program definition (`act.channel`), never
 * hard-coded. Returns 0 for non-channel Programs or unknown definitions.
 */
double channelDurationSeconds(base::Null<base::Ref<ProgramInfo>> info) {
  if (!info || info->kind != sim::ProgramKind::channel) return 0;
  const auto root = info->prog->nodes.get(0);
  if (!root || root->block != "act.channel") return 0;
  const auto seconds = root->p.get("seconds").orElse(base::Json{});
  return seconds.isNumber() && base::isFinite(seconds.asNumber()) && seconds.asNumber() > 0 ? seconds.asNumber() : 0;
}

}  // namespace cl::client
