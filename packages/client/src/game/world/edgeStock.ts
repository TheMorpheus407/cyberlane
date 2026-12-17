import type { FloorKind } from "./fields.ts";
import { place, type KitDims, type Placement } from "./placements.ts";

export function isWallRun(p: Placement): boolean {
  return p.layer==="wall" && !p.part.startsWith("wall_corner") && p.part!=="wall_end";
}

/** The shoulders of the castings project beyond their foot. Seat the toe on a low course inside the surveyed box. */
export function wallSill(p: Placement, wall: KitDims, curb: KitDims): Placement {
  const width=(wall.bbox_max[0]-wall.bbox_min[0])*p.sx;
  const depth=Math.min(curb.dims[2],(wall.bbox_max[2]-wall.bbox_min[2])*p.sz);
  const toe=wall.bbox_max[2]*p.sz-depth/2;
  return place("curb_2m","edge",p.x+Math.sin(p.yaw)*toe,p.y+Math.cos(p.yaw)*toe,p.yaw,{
    sx:width/curb.dims[0],sz:depth/curb.dims[2],sy:.5,elev:p.elev-.025,
  });
}

/** Major frontage changes at block boundaries. Base overlooks and north-facing lane shopfronts use open railings; camp pits, objective arenas, and south banks retain solid dark armored walls so exterior light stays occluded. */
export function edgeStock(x: number, y: number, length: number, kind: FloorKind | null, big: boolean, ny = 0): string {
  if (kind === "base" && length >= 1.55) return "frontage_rail_4m";
  if (kind === "lane" && ny > 0.35 && length >= 1.65) return "frontage_rail_4m";
  const block = Math.floor(x / 21) + Math.floor(y / 17);
  if (big && kind === "lane" && block % 3 === 0) return "frontage_rail_4m";
  // Enclosed camp pits and Relay/Wrecker arenas use continuous solid armored barricades (matching target_camp.jpg)
  // rather than pale see-through fences so pit floors never leak outside signage reflections.
  if (kind === "trench") return big ? "wall_4m" : "wall_2m";
  if (length >= 2.6 && kind === "alley" && block % 5 === 0) return "service_fence_2m";
  return big ? "wall_4m" : "wall_2m";
}
