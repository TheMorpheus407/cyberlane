// The bot interface. A bot is an ordinary script client: once per command window it receives the filtered view
// of its player and answers with commands. It never touches the world state.
//
// The interface is plain data in both directions so that the Lua host of M4 can serve it one to one:
// `init` and `view` become Lua tables, the returned list becomes a table of command tables.
import type { BalanceData, Command, MapData, ModeData, PlayerView, PricingData, TeamName } from "@cyberlane/sim";

/** Static knowledge every player has before the match: the map, the published numbers, the own seat. */
export interface BotInit {
  seat: number;
  team: TeamName;
  /** Index within the team. */
  slot: number;
  teamSize: number;
  /** Match seed; bots derive their own random stream from it. The rules themselves use no randomness. */
  seed: number;
  tickRate: number;
  windowTicks: number;
  map: MapData;
  balance: BalanceData;
  mode: ModeData;
  /**
   * The published price coefficients (content/pricing.json). With them a bot computes P(E) itself, as a client
   * does for previews. Left out, the pricing shipped with the rules core is used.
   */
  pricing?: PricingData;
  /** Role parameters from the roster, e.g. the lane to play. */
  lane: string;
}

export interface Bot {
  /** Called once per command window with the view at the window boundary. Returns the commands to send. */
  onWindow(view: PlayerView): Command[];
}

export type BotFactory = (init: BotInit) => Bot;
