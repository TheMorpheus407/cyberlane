import type { MapData } from "@cyberlane/protocol";

export interface Gallery {
  x: number; y: number; yaw: number; width: number; depth: number;
}

/** The exchange is below the plaza so its flush glazing can span walkable cells. */
export function galleryPlan(map: MapData): Gallery[] {
  return map.bases.map(b => ({
    x: b.x, y: b.y - b.r * 0.62, yaw: b.team === "A" ? 0.14 : -0.14,
    width: b.r * 0.77, depth: 4.85,
  }));
}
