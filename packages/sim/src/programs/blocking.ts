// What a Program-built field object stops (by decision: blocking is an effect one buys).
// Two properties, movement and projectiles, each with the same three states; a Wall or an Enclosure carries
// both, a projectile barrier is the fixed case (nothing, enemy), every other object stops nothing.
import type { CNode, ParamSpec, Pricer } from "./types.ts";

export type Stops = "none" | "all" | "enemy";

export const STOPS_VALUES: Stops[] = ["none", "all", "enemy"];

export const STOPS_MOVE_PARAM: ParamSpec = {
  kind: "enum",
  values: STOPS_VALUES,
  def: "all",
  doc: "Whose walking, dashes and pushes it stops: nobody's, everyone's (the owner's team included), or only the enemy team's.",
};

export const STOPS_SHOTS_PARAM: ParamSpec = {
  kind: "enum",
  values: STOPS_VALUES,
  def: "none",
  doc: "Whose Program projectiles it stops (line, homing and returning shots; basic attacks are targeted and pass): nobody's, everyone's, or only the enemy team's.",
};

/** True when an object with this state stops something that belongs to `team`. */
export function stopsTeam(state: Stops | undefined, objectTeam: number, team: number): boolean {
  if (state === undefined || state === "none") return false;
  return state === "all" || team !== objectTeam;
}

export function checkStopsSomething(n: CNode, err: (message: string) => void): void {
  if (n.p.stopsMove === "none" && n.p.stopsShots === "none") {
    err("stopsMove and stopsShots are both none: an object that stops nothing does nothing; choose all or enemy for one of them");
  }
}

/**
 * Price multiplier of the two properties together, relative to the object that stops everyone's movement and
 * no projectile (the Wall before that decision, factor 1). The parts add: each is paid for on its own, and the
 * pair (enemy, enemy) carries a factor on top.
 */
export function stopsFactor(pr: Pricer, n: CNode): number {
  const move = n.p.stopsMove as Stops;
  const shots = n.p.stopsShots as Stops;
  const m = move === "all" ? 1 : move === "enemy" ? pr.k("stopsMoveEnemy") : 0;
  const s = shots === "all" ? pr.k("stopsShotsAll") : shots === "enemy" ? pr.k("stopsShotsEnemy") : 0;
  // Stopping only the enemy twice is more than its parts: whoever is held behind such an object can neither
  // leave nor shoot back, while the owner's team does both (measured on the Enclosure, balance round 3).
  const both = move === "enemy" && shots === "enemy" ? pr.k("stopsBothEnemy") : 1;
  return (m + s) * both;
}
