import type { MapData } from "@cyberlane/protocol";
import { cityLevels } from "./buildings/lowerCity.ts";

/**
 * The bottom lane of District runs along the edge of the upper city. Behind the balustrade of its south curb the
 * deck is open: the eye goes down to a promenade of the lower city, lined with lit fronts under the lane. The
 * opening follows the lane's south curb along its straight middle stretch and reaches to the map's south edge,
 * where the lower city's own gallery continues at the same level.
 */
export interface Overlook {
  west: number;
  east: number;
  /** The x of the lane's southernmost point and the opening's north edge there. */
  apexX: number;
  apexY: number;
  /** How much the north edge recedes per metre away from the apex (the lane bends north on both sides). */
  slope: number;
  /** Height of the promenade's floor. */
  floor: number;
}

/** The deck is open beside each base, between the base's rim and this far beyond it (two wedges, plates/material.ts). */
export const BASE_DROP_REACH = 24;
/**
 * The floor of the lower street under a base's two openings: from the base to the map edge behind it and as far
 * north as the openings reach. Under the closed deck around them it is hidden.
 */
export function baseDropFloor(map: Pick<MapData, "width">, base: { x: number; y: number; r: number }): { west: number; east: number; north: number; south: number } {
  const reach = base.r + BASE_DROP_REACH;
  const outer = base.x < map.width / 2 ? Math.max(0, base.x - reach) : Math.min(map.width, base.x + reach);
  return { west: Math.min(outer, base.x), east: Math.max(outer, base.x), north: Math.max(0, base.y - reach), south: base.y + OVERLOOK_UNDERCUT };
}

/** The promenade's floor reaches this far north under the deck: a steep look under the balustrade meets floor. */
export const OVERLOOK_UNDERCUT = 3;
/** Depth of the curb's wall casting: the opening begins behind it. */
const BALUSTRADE = 0.62;

export function southOverlook(map: Pick<MapData, "id" | "walkable">): Overlook | null {
  if (map.id !== "district") return null;
  // The two lane capsules that meet at the bottom lane's southernmost point.
  const lane = map.walkable.flatMap(s => (s.shape === "capsule" && s.tag === "lane" ? [s] : []));
  if (!lane.length) return null;
  const west = lane.reduce((a, b) => (b.by > a.by ? b : a));
  const east = lane.find(s => s.ax === west.bx && s.ay === west.by);
  if (!east) return null;
  const slope = (west.by - west.ay) / (west.bx - west.ax);
  return {
    west: west.ax + 2, east: east.bx - 2, apexX: west.bx, apexY: west.by + west.r + BALUSTRADE, slope, floor: cityLevels.gallery,
  };
}

/** The opening's north edge at an x between its west and east ends. */
export function overlookNorth(o: Overlook, x: number): number {
  return o.apexY - Math.abs(x - o.apexX) * o.slope;
}

export function inOverlook(o: Overlook | null, x: number, y: number): boolean {
  return o !== null && x > o.west && x < o.east && y > overlookNorth(o, x);
}

/** Whether a box (map coordinates) reaches into the opening. The north edge is highest at the apex. */
export function boxInOverlook(o: Overlook | null, box: { left: number; right: number; top: number; bottom: number }): boolean {
  if (o === null || box.right <= o.west || box.left >= o.east) return false;
  const left = Math.max(box.left, o.west), right = Math.min(box.right, o.east);
  return box.bottom > Math.min(overlookNorth(o, left), overlookNorth(o, right));
}

/** The same test for a shader: `overlook` is (west, east, apexX, apexY), `overlookSlope` the slope. */
export const OVERLOOK_GLSL = /* glsl */ `
  uniform vec4 overlook;
  uniform float overlookSlope;
  bool inSouthOverlook(vec2 xz) {
    return xz.x > overlook.x && xz.x < overlook.y && xz.y > overlook.w - abs(xz.x - overlook.z) * overlookSlope;
  }
`;

/** Uniform values for OVERLOOK_GLSL; an opening that contains nothing where the map has none. */
export function overlookUniforms(o: Overlook | null): { overlook: [number, number, number, number]; overlookSlope: number } {
  return o ? { overlook: [o.west, o.east, o.apexX, o.apexY], overlookSlope: o.slope } : { overlook: [1, 0, 0, 1e9], overlookSlope: 0 };
}
