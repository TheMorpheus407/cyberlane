// What still sounds once the match is decided (pure). The fault: the own attack's sound went on firing after
// the victory. The server sends the deciding view and stops; the client went on predicting the own
// Operative's basic attack on its own clock, and every predicted release started the attack sound again. From the
// deciding view on, nothing of the fight starts (no effect of its groups, no loop, no figure line, no announcer call);
// what belongs to the end plays: the Core's fall, the announcer's result, the interface and the winner's line.
import type { AnnouncerEvent } from "./announcerModel.ts";
import { SOUNDS } from "./soundMap.ts";
import type { VoiceOccasion } from "./voiceDirector.ts";

const END_EFFECTS: ReadonlySet<string> = new Set(["core_destroyed"]);
const END_CALLS: ReadonlySet<AnnouncerEvent> = new Set<AnnouncerEvent>(["core_destroyed_own", "core_destroyed_enemy", "victory", "defeat", "draw"]);

/** The own Operative still fights: it is online and no view has named a winner. */
export function stillFighting(alive: boolean, winner: string | null): boolean {
  return alive && winner === null;
}

export function effectAfterEnd(id: string): boolean {
  return END_EFFECTS.has(id) || SOUNDS[id]?.group === "ui";
}

export function callAfterEnd(event: AnnouncerEvent): boolean {
  return END_CALLS.has(event);
}

export function lineAfterEnd(occasion: VoiceOccasion): boolean {
  return occasion === "victory";
}
