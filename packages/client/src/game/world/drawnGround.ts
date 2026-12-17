// The ground the renderer draws at a map point, as worldView.ts and the painted plates lay it out: the walkable
// floor at 0, the bank's deck (the painted plates' receiver, or the kit roof where no plate is delivered), the
// gallery and street of the lower city outside the map, the promenade under District's opening, and the lower street
// under the open drops beside the bases (the plate shader cuts the deck there). Street dressing stands on the deck
// and is left out where the deck is open.
import type { MapData } from "@cyberlane/protocol";
import { CLIP, ROOF_Y, sampleField, type Field } from "./fields.ts";
import { cityLevels } from "./buildings/lowerCity.ts";
import { BASE_DROP_REACH, baseDropFloor, inOverlook, OVERLOOK_UNDERCUT, overlookNorth, southOverlook } from "./overlook.ts";
import type { StreetVolume } from "./shopPlan.ts";

export type GroundKind = "floor" | "deck" | "roof" | "gallery" | "street" | "promenade";

export interface Surface {
  y: number;
  kind: GroundKind;
}

/** The open terraces beside a base: the plate shader's inBaseOverlook (plates/material.ts), in map terms. */
export function inBaseDrop(map: Pick<MapData, "bases">, x: number, y: number): boolean {
  for (const base of map.bases) {
    const side = base.team === "A" ? -1 : 1;
    const rx = x - base.x, ry = y - base.y;
    const r = Math.hypot(rx, ry);
    if (r <= base.r + 0.45 || r > base.r + BASE_DROP_REACH) continue;
    const angle = Math.atan2(rx * side, -ry);
    if ((angle > 0.42 && angle < 0.89) || (angle > 1.17 && angle < 1.62)) return true;
  }
  return false;
}

/** Where the bank has no deck: the drops beside the bases and District's opening over the lower promenade. */
export function openDrop(map: Pick<MapData, "id" | "walkable" | "bases" | "width" | "height">): (x: number, y: number) => boolean {
  const overlook = southOverlook(map);
  return (x, y) => x >= 0 && y >= 0 && x <= map.width && y <= map.height && (inOverlook(overlook, x, y) || inBaseDrop(map, x, y));
}

/** Whether any part of a footprint reaches over an open drop (corners, edge midpoints and centre). */
export function overDrop(open: (x: number, y: number) => boolean, v: StreetVolume): boolean {
  const c = Math.cos(v.yaw), s = Math.sin(v.yaw);
  for (const a of [-0.5, 0, 0.5]) for (const b of [-0.5, 0, 0.5]) {
    const lx = a * v.width, lz = b * v.depth;
    if (open(v.x + lx * c + lz * s, v.y - lx * s + lz * c)) return true;
  }
  return false;
}

/**
 * The surfaces drawn at a point, highest first. `painted(x, y)`: whether a painted plate is delivered for the point's
 * cell (then the kit roof is left out and the plate's deck is the bank's top).
 */
export function drawnGround(map: MapData, walk: Field, painted: (x: number, y: number) => boolean): (x: number, y: number) => Surface[] {
  const overlook = southOverlook(map);
  const open = openDrop(map);
  return (x, y) => {
    const outside = Math.max(-x, x - map.width, -y, y - map.height);
    if (outside > 0) return [outside <= cityLevels.galleryDepth ? { y: cityLevels.gallery, kind: "gallery" } : { y: cityLevels.street, kind: "street" }];
    if (sampleField(walk, x, y) < CLIP.floorMax) return [{ y: 0, kind: "floor" }];
    const out: Surface[] = [];
    if (!open(x, y)) out.push(painted(x, y) ? { y: cityLevels.deck, kind: "deck" } : { y: ROOF_Y, kind: "roof" });
    // The promenade reaches under the deck's edge (plates/geometry.ts).
    if (overlook && x > overlook.west && x < overlook.east && y > overlookNorth(overlook, overlook.west) - OVERLOOK_UNDERCUT) {
      out.push({ y: overlook.floor, kind: "promenade" });
    }
    // The lower street lies under the whole corner behind a base (plates/geometry.ts); the eye meets it in the drops.
    if (map.bases.some(b => { const f = baseDropFloor(map, b); return x >= f.west && x <= f.east && y >= f.north && y <= f.south; })) {
      out.push({ y: cityLevels.gallery, kind: "gallery" });
    }
    return out;
  };
}
