import type { PlayerView, TeamName } from "@cyberlane/protocol";
import type { MinimapMark } from "../objectives.ts";
import { formatClock } from "./formatModel.ts";

export interface MapPoint { x: number; y: number }
export interface MapPing extends MapPoint { team: TeamName | null; at: number }

const PING_TIME = 2400;

export function minimapModel(
  view: PlayerView, position: MapPoint | null, footprint: readonly MapPoint[], marks: readonly MinimapMark[],
  pings: readonly MapPing[], now: number,
) {
  const units = view.entities.filter((entity) => !(
    entity.id === view.self.id || entity.inert || entity.kind === "projectile" || entity.kind === "pickup" ||
    ((entity.kind === "drone" || entity.kind === "neutral") && entity.subtype === "wrecker")
  ));
  const activePings = pings.filter((ping) => now - ping.at < PING_TIME);
  return {
    structures: view.structures.map((s) => ({
      x: s.x, y: s.y, team: s.team, status: s.status, kind: s.kind,
    })),
    places: marks.filter((mark) => mark.kind === "relay" || mark.kind === "wrecker").map((mark) => {
      const timer = mark.kind === "relay" ? mark.opensIn : mark.returnsIn;
      return { ...mark, timer: timer === null ? null : formatClock(timer) };
    }),
    things: marks.filter((mark) => mark.kind === "pickup" || mark.kind === "mech"),
    drones: units.filter((unit) => unit.kind !== "operative").map(({ x, y, team }) => ({ x, y, team })),
    operatives: units.filter((unit) => unit.kind === "operative").map(({ x, y, team }) => ({ x, y, team })),
    self: position && view.self.alive ? { ...position, team: view.team } : null,
    footprint: footprint.length === 4 ? footprint : [],
    activePings,
    rings: activePings.flatMap((ping) => [0, 0.35].flatMap((offset) => {
      const progress = (now - ping.at) / PING_TIME - offset;
      return progress < 0 ? [] : [{ ...ping, radius: 4 + progress * 18, alpha: (1 - progress) * 0.9 }];
    })),
  };
}

export type MinimapModel = ReturnType<typeof minimapModel>;
