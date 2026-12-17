// Auto-buy for a match that starts: the build order in force for the Operative on the player's seat.
import type { Command, MatchStart } from "@cyberlane/protocol";
import type { Preview } from "@cyberlane/sim";
import { matchesPurchase } from "../shop/purchase.ts";
import { AutoBuy } from "./autoBuy.ts";
import { checkOrder, problemNote } from "./entries.ts";
import { chosenFor } from "./library.ts";
import { loadLocalLibrary } from "./storage.ts";

/** Null when the player chose no build order for this Operative (or it is empty). */
export function startAutoBuy(match: MatchStart, preview: Preview, send: (cmd: Command) => number, notice: (text: string) => void): AutoBuy | null {
  const preset = chosenFor(loadLocalLibrary(), match.roster[match.seat]?.figure ?? null);
  if (!preset || preset.steps.length === 0) return null;
  notice(`Build order ${preset.name}: auto-buy is on (pause it in the shop)`);
  // What of the order does not fit is said before anything is bought; it is passed over, never replaced.
  const note = problemNote(checkOrder(preview, preset.steps), "Fix it in the build-order editor after the match");
  if (note) notice(`Build order ${preset.name}: ${note}`);
  return new AutoBuy(preview, preset, { send, notice, same: (wanted, actual) => matchesPurchase(wanted, actual, preview) });
}
