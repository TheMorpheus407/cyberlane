import type { Placement } from "./placements.ts";

/** The inset beacon's box: flush in the brass shoulder, two centimetres above the floor. */
export const GUIDE_BOX = { width: .44, depth: .16, height: .054, bottom: .02 } as const;

/** The lamps sit in the brass shoulder around the exchange mark, clear of its diamond and lettering. */
export function exchangeGuides(placements: ReadonlyArray<Pick<Placement, "part" | "x" | "y" | "sx">>) {
  return placements.filter(p => p.part === "shop_mark").flatMap(p => {
    const points = [];
    for (const side of [-1,1]) {
      for (const along of [-1.48,1.94]) {
        points.push({ x: p.x+side*2.78*p.sx, y: p.y+along*p.sx, yaw: Math.PI/2 });
      }
      for (const across of [-1.80,1.80]) {
        points.push({ x: p.x+across*p.sx, y: p.y+(side<0 ? -2.08 : 2.91)*p.sx, yaw: 0 });
      }
    }
    return points;
  });
}
