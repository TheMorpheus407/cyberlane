// The builds of the league's first comparison: six ways to spend Credits on Programs, one build without
// Programs that dodges, and one without Programs that does not. Each build is a list of purchases in order,
// the tactics for its Programs, and the Augments it keeps buying afterwards.
//
// These builds exist to test the price function, not to be good: each leans on one idea so that a wrong price
// for that idea shows up as a win rate out of line with the build's price.
#pragma once

#include <string>
#include <variant>

#include "base/base.h"
#include "bots/kit.h"
#include "bots/shop.h"
#include "sim/programs/types.h"

namespace cl::bots {

CL_ENUM(BuildSpecTactic, generic, kit);

struct BuildSpec {
  std::string name;
  /** What the build is meant to show. */
  std::string idea;
  base::Array<Step> opening;
  /** Hand-written casting rules; used only with `tactic: "kit"`. */
  base::Array<base::Ref<KitEntry>> kit;
  /** How the bot casts: by reading the definitions (the default), or by the hand-written kit. */
  base::Opt<BuildSpecTactic> tactic = base::none;
  /** Augment orders the persona draws from once the opening is bought. */
  base::Array<base::Array<std::string>> plans;
  /** Steps out of everything it can see coming. */
  bool dodge;
  /** Id of the Program that takes it home, if it has one. */
  base::Null<std::string> uplink;
  /**
   * Only read by the generic script package (content/scripts/bot-generic): overrides of the pilot's style
   * (retreat_at, standoff, siege_seconds, ...), a number or a [low, high] range each. The TypeScript bots ignore it.
   */
  base::Opt<base::Record<std::variant<double, bool, base::Array<double>>>> style = base::none;
};
CL_FIELDS(BuildSpec, name, idea, opening, kit, tactic, plans, dodge, uplink, style);

/** The Uplink: a channel that takes the bot back to its base. Cheap; any damage ends it. */
base::Ref<sim::ProgramDef> UPLINK();

base::Record<base::Ref<BuildSpec>> BUILDS();

/** The names of the builds in the order of the comparison table. */
base::Array<std::string> BUILD_NAMES();

}  // namespace cl::bots
