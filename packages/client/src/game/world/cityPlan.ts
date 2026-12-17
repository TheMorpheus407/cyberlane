import type { MapData } from "@cyberlane/sim";
import { ROOF_Y, sampleField } from "../worldPlan.ts";
import type { Field, KitDims, WorldPlan } from "../worldPlan.ts";
import { occupiedSites, overlaps, type Bounds } from "./shopPlan.ts";
import { seededRandom } from "./random.ts";

export interface Building {
  x: number; y: number; bottom: number; width: number; depth: number; height: number;
  variant: number;
}

function clearSight(walk: Field, box: Bounds, height: number): boolean {
  // Include the swept silhouette at the near edge and both sides of the perspective camera.
  // Half-metre sampling with a one-metre clearance also catches diagonal alleys between samples.
  for (let y = box.top - height * 1.4; y <= box.bottom + 1; y += 0.5) {
    for (let x = box.left - height * 0.65; x <= box.right + height * 0.65 + 0.5; x += 0.5) {
      if (sampleField(walk, x, y) < 1) return false;
    }
  }
  return true;
}

export function cityPlan(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>, streets: Bounds[] = []): Building[] {
  const buildings: Building[] = [];
  const rand = seededRandom(map.height * 29 + 812);
  const sites = occupiedSites(plan, kit).concat(streets);
  for (let z = 3; z < map.height - 2; z += 5.5) {
    for (let x = 4; x < map.width - 3; x += 7.5) {
      const width = 3.8 + rand() * 3.2, depth = 2.8 + rand() * 2.2;
      const height = 1.8 + rand() * 3.6;
      const cx = x + (rand() - 0.5) * 1.2, cy = z + (rand() - 0.5) * 0.8;
      if (sampleField(plan.walk, cx, cy) < 2) continue;
      for (const scale of [1, 0.55]) {
        const w = width * scale, d = depth * scale, h = height * scale * scale;
        const box = { left: cx - w / 2, right: cx + w / 2, top: cy - d / 2, bottom: cy + d / 2 };
        if (overlaps(box, sites) || !clearSight(plan.walk, box, ROOF_Y + h + 1)) continue;
        buildings.push({ x: cx, y: cy, bottom: ROOF_Y, width: w, depth: d, height: h, variant: Math.floor(rand() * 16) });
        sites.push(box);
        break;
      }
    }
  }
  // Towers beyond the deck rise out of a lower street. The southern blocks stay below playing level.
  for (let z = -83; z <= map.height + 74; z += 12) {
    for (let x = -89; x <= map.width + 88; x += 13) {
      const dx = Math.max(-x, x - map.width, 0), dz = Math.max(-z, z - map.height, 0);
      if (Math.max(dx, dz) < 8) continue;
      const width = 5.5 + rand() * 6.8, depth = 5.5 + rand() * 5.3;
      const front = z > map.height || (dx > 0 && z > 0);
      const top = front ? -3 - rand() * 12 : Math.min(26, 0.6 * Math.max(dx, dz)) * rand() + 2;
      buildings.push({ x, y: z, bottom: -32, width, depth, height: 32 + top, variant: Math.floor(rand() * 16) });
    }
  }
  return buildings;
}
