import type { MapData } from "@cyberlane/protocol";
import { ROOF_Y, type WorldPlan, type KitDims } from "../worldPlan.ts";
import { bayBounds, clearSilhouette, occupiedSites, overlaps, type ShopBay, type StreetVolume } from "./shopPlan.ts";
import { seededRandom } from "./random.ts";
import { isWallRun } from "./edgeStock.ts";

export interface StreetProp extends StreetVolume { elevation?: number; kind: "planter" | "bench" | "truck" }

export function furniturePlan(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>, shops: ShopBay[]): StreetProp[] {
  const result: StreetProp[] = [], rand = seededRandom(map.height * 347);
  const occupied = occupiedSites(plan, kit).concat(shops.map(bayBounds));
  for (const p of plan.placements) {
    if (!isWallRun(p)) continue;
    const pick = rand();
    const kind = pick < 0.18 ? "truck" : pick < 0.47 ? "bench" : "planter";
    const [width, depth, height] = kind === "truck" ? [3.0, 2.0, 2.18] : kind === "bench" ? [1.9, 0.72, 0.95] : [2.1, 0.95, 1.23];
    const c = Math.cos(p.yaw), s = Math.sin(p.yaw);
    for (const setback of [0.68, 2.6]) {
      const offset = setback + depth / 2 + Math.max(0, -c) * (ROOF_Y + height);
      const prop = { kind, width, depth, height, yaw: p.yaw, x: p.x - s * offset, y: p.y - c * offset } as StreetProp;
      const box = bayBounds(prop);
      if (box.left < 0 || box.top < 0 || box.right > map.width || box.bottom > map.height) continue;
      if (overlaps(box, occupied) || !clearSilhouette(plan, prop)) continue;
      occupied.push({ left: box.left - 0.65, right: box.right + 0.65, top: box.top - 0.4, bottom: box.bottom + 0.4 });
      result.push(prop);
      break;
    }
  }
  return result;
}
