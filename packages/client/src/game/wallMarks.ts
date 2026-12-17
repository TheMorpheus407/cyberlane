// What a Wall or Enclosure segment means for the viewer, as ground marks under its pillar. The pillar itself
// looks the same in every state; the marks say what the viewer cannot tell from it: "I can walk through this"
// and "this stops my shots".
import type { TeamName, ZoneView } from "@cyberlane/protocol";
import { TEAM_COLOR } from "./colors.ts";
import type { HoloShape, HoloStyle } from "./holograms.ts";

/** The colour projectile barriers use, so that everything that stops shots reads alike. */
const SHOT_STOP_COLOR = 0x38bdf8;

export interface WallMark {
  shape: HoloShape;
  style: HoloStyle;
}

type Stops = ZoneView["stopsMove"];

/** True when a field object of `team` with this state stops something of the viewer's team. */
export function stopsViewer(state: Stops, team: ZoneView["team"], myTeam: TeamName): boolean {
  return state === "all" || (state === "enemy" && team !== myTeam);
}

export function wallMarks(z: ZoneView, x: number, y: number, myTeam: TeamName): WallMark[] {
  const marks: WallMark[] = [];
  if (!stopsViewer(z.stopsMove, z.team, myTeam)) {
    // Passable for the viewer: a pale open ring in the owner's colour instead of a solid footprint.
    marks.push({
      shape: { kind: "ring", x, y, inner: Math.max(0.05, z.radius - 0.1), outer: z.radius },
      style: { color: TEAM_COLOR[z.team], look: "none", opacity: 0.36 },
    });
  }
  if (stopsViewer(z.stopsShots, z.team, myTeam)) {
    marks.push({
      shape: { kind: "ring", x, y, inner: z.radius, outer: z.radius + 0.14 },
      style: { color: SHOT_STOP_COLOR, look: "tech", opacity: 0.88 },
    });
  }
  return marks;
}
