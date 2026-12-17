// The Uplink key (B) and how an Uplink's channel is shown. Since balance round 2 every Operative may hold the Uplink
// from the start (`innateUplink` in the balance of the match): it is in nobody's build, its definition is in the
// balance and its charge in the own view's `self.programs`. With the switch off the Uplink is a Program the build
// has to buy, as before. Pure (no DOM, no three.js), so that tests run it in Node against the real core.
import type { EntityView, PlayerView } from "@cyberlane/protocol";
import type { ProgramBook, ProgramInfo } from "../programs/model.ts";

/** The key's answer where no Uplink is held: the switch is off and the build bought none. */
export const NO_UPLINK_TEXT = "No Uplink in your build: the shop sells one";

/** What the Uplink key casts: the innate Uplink, a Program of the build that takes its owner home, or nothing. */
export type UplinkChoice = { info: ProgramInfo; innate: boolean } | { info: null; text: string };

/**
 * What the Uplink key casts. Where the match gives every Operative the Uplink, that one, whatever else the build
 * holds (a bought Program that also takes its owner home keeps its own slot and key). Otherwise the first Program
 * of the build that takes its owner home (`mob.teleport`), as before the switch.
 */
export function uplinkChoice(book: ProgramBook, view: PlayerView): UplinkChoice {
  if (book.uplink !== null) return { info: book.uplink, innate: true };
  for (const def of view.self.build.programs) {
    const info = book.info(def);
    if (info?.recall) return { info, innate: false };
  }
  return { info: null, text: NO_UPLINK_TEXT };
}

/**
 * How the channel of a unit in the view is drawn: "uplink" if the Program it channels takes its owner home (the
 * innate Uplink of any player, or one a build bought), "channel" for any other channel, null without a channel.
 */
export function channelLook(book: ProgramBook, view: PlayerView, e: EntityView): "uplink" | "channel" | null {
  if (e.casting === null || e.casting.kind !== "channel") return null;
  const info = e.seat >= 0 ? book.held(view.players[e.seat]?.build.programs, e.casting.program) : null;
  return info?.recall === true ? "uplink" : "channel";
}

/**
 * Channel length in seconds read directly from the rules' compiled Program definition (`act.channel`), never
 * hard-coded. Returns 0 for non-channel Programs or unknown definitions.
 */
export function channelDurationSeconds(info: ProgramInfo | null): number {
  if (!info || info.kind !== "channel") return 0;
  const root = info.prog.nodes[0];
  if (!root || root.block !== "act.channel") return 0;
  const seconds = root.p.seconds;
  return typeof seconds === "number" && Number.isFinite(seconds) && seconds > 0 ? seconds : 0;
}
