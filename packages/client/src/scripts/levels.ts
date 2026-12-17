// Automation levels as the client shows and applies them (spec v3 section 5). Pure: no DOM, no script host.
//
// A room has one of four levels. A script package asks for one of three in its manifest ("human" is the absence
// of a script). The client loads and starts a package only if its level stays within the room's; the script host
// then drops every command outside the package's level.
//
// What that is worth, and the interface says so wherever a level is shown: the official client keeps to the
// level. The server cannot tell a hand from a script, so against a modified client only "Fully scripted" holds.
import type { AutomationLevelName } from "@cyberlane/protocol";
import { automationWithin } from "@cyberlane/protocol";

/** A level a package can ask for. */
export type PackageLevel = Exclude<AutomationLevelName, "human">;

export const LEVEL_ORDER: readonly AutomationLevelName[] = ["human", "base", "noMovement", "full"];

export const LEVEL_LABEL: Record<AutomationLevelName, string> = {
  human: "Human",
  base: "Base scripts",
  noMovement: "No movement",
  full: "Fully scripted",
};

/** What scripts may do at a level, as a sentence. */
export const LEVEL_TEXT: Record<AutomationLevelName, string> = {
  human: "No scripts: every command comes from a hand.",
  base: "Scripts may buy and set up Programs in the base, nothing else.",
  noMovement: "Scripts may do everything except move the Operative.",
  full: "Scripts may do everything a hand can. The only level that is rated.",
};

/** The honest part, shown next to every level choice. */
export const ENFORCEMENT_NOTE =
  'The official client keeps to the level. The server cannot tell a hand from a script, so against a modified client only "Fully scripted" can be enforced; the other levels are an agreement between the players in the room.';

/** The `modeAutomation` the script host is started with for a room level (it reads content/modes.json's words). */
export function hostAutomation(level: AutomationLevelName): string {
  return level === "full" ? "scripted" : level;
}

export function isPackageLevel(v: unknown): v is PackageLevel {
  return v === "base" || v === "noMovement" || v === "full";
}

/** True if a package of level `pkg` may be loaded in a room of level `room`. */
export function fitsRoom(pkg: PackageLevel, room: AutomationLevelName): boolean {
  return automationWithin(pkg, room);
}

/** Null if the package may run in the room, otherwise the sentence the player reads. */
export function levelRefusal(name: string, pkg: PackageLevel, room: AutomationLevelName): string | null {
  if (fitsRoom(pkg, room)) return null;
  if (room === "human") return `This room is played by hand ("${LEVEL_LABEL.human}"): no script may run, so "${name}" stays out.`;
  return `"${name}" asks for the level "${LEVEL_LABEL[pkg]}", and this room permits scripts only up to "${LEVEL_LABEL[room]}" (${LEVEL_TEXT[room].charAt(0).toLowerCase()}${LEVEL_TEXT[room].slice(1).replace(/\.$/, "")}). It was not loaded.`;
}

/** What a package of a level takes over, for the list of packages. */
export const LEVEL_TAKES_OVER: Record<PackageLevel, string> = {
  base: "shopping and Program set-up in the base; you play",
  noMovement: "attacks, Programs and shopping; you walk",
  full: "the whole Operative, movement included",
};
