import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import { laneSection } from "./laneSection.ts";
import type { Proxy } from "./proxies.ts";

// Shops follow the actual far sidewalk and leave the Node's street and the foreground curb free.
export function nodeShops(map: MapData, plan: WorldPlan): Proxy[] {
  const result: Proxy[] = [];
  for (const node of map.structures.filter(s => s.kind === "outer")) {
    const lane = map.lanes.find(l => l.id === node.lane);
    if (!lane) continue;
    for (const [offset, brand] of [[-6, "longwave"], [10, "bao"]] as const) {
      const x = node.x + (node.team === "A" ? offset : -offset);
      const section = laneSection(lane, x);
      if (!section) continue;
      const width = 4.65, depth = 1.65;
      for (let z = section.z - 3; z > section.z - 17; z -= 0.20) {
        if ([-1, -0.5, 0, 0.5, 1].every(u => [-1, 0, 1].every(v =>
          sampleField(plan.walk, x + u * width / 2, z - 0.85 + v * depth / 2) > 0.40))) {
          result.push({ x, y: z - 0.85, width, depth, height: 2.04, bottom: 0.44, yaw: 0, kind: brand, retail: brand });
          break;
        }
      }
    }
  }
  return result;
}
