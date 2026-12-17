import type { MapData } from "@cyberlane/protocol";
import type { KitDims, WorldPlan } from "../worldPlan.ts";
import { sampleField } from "./fields.ts";
import { seededRandom } from "./random.ts";
import { bayBounds, clearSilhouette, occupiedSites, overlaps, type Bounds, type StreetVolume } from "./shopPlan.ts";

export function utilityPlan(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>, streets: Bounds[]): StreetVolume[] {
  const occupied = occupiedSites(plan, kit).concat(streets);
  const housings: StreetVolume[] = [];
  const rand = seededRandom(map.height + 441);
  for (let y = 2; y < map.height - 2; y += 3.5) {
    for (let x = 2; x < map.width - 2; x += 4.5) {
      const cx = x + rand() * 0.8, cy = y + rand() * 0.7;
      if (sampleField(plan.walk, cx, cy) < 1.8 || rand() < 0.25) continue;
      const bay = {
        x: cx, y: cy, width: 1.4 + rand() * 1.25, depth: 1.2 + rand() * 0.55,
        height: 0.65 + rand() * 0.65, yaw: rand() < 0.5 ? 0 : Math.PI / 2
      };
      const box = bayBounds(bay);
      if (overlaps(box, occupied) || !clearSilhouette(plan, bay)) continue;
      housings.push(bay);
      occupied.push(box);
    }
  }
  return housings;
}
