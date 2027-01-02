// The bot interface. A bot is an ordinary script client: once per command window it receives the filtered view
// of its player and answers with commands. It never touches the world state.
//
// The interface is plain data in both directions so that the Lua host of M4 can serve it one to one:
// `init` and `view` become Lua tables, the returned list becomes a table of command tables.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/preview.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

/** Static knowledge every player has before the match: the map, the published numbers, the own seat. */
struct BotInit {
  double seat;
  sim::TeamName team;
  /** Index within the team. */
  double slot;
  double teamSize;
  /** Match seed; bots derive their own random stream from it. The rules themselves use no randomness. */
  double seed;
  double tickRate;
  double windowTicks;
  base::Ref<sim::MapData> map;
  base::Ref<sim::BalanceData> balance;
  base::Ref<sim::ModeData> mode;
  /**
   * The published price coefficients (content/pricing.json). With them a bot computes P(E) itself, as a client
   * does for previews. Left out, the pricing shipped with the rules core is used.
   */
  base::Opt<base::Ref<sim::PricingData>> pricing = base::none;
  /** Role parameters from the roster, e.g. the lane to play. */
  std::string lane;
  /** The preview of these numbers, if the bots of a match share one; else the bot makes its own. Not part of the data. */
  base::Opt<base::Ref<sim::Preview>> preview = base::none;
};
CL_FIELDS(BotInit, seat, team, slot, teamSize, seed, tickRate, windowTicks, map, balance, mode, pricing, lane);

class Bot {
 public:
  virtual ~Bot() = default;
  /** Called once per command window with the view at the window boundary. Returns the commands to send. */
  virtual base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) = 0;
};

using BotFactory = base::Fn<base::Ref<Bot>(base::Ref<BotInit> init)>;

}  // namespace cl::bots
