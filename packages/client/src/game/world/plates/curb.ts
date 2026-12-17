import { laneSection } from "./laneSection.ts";
import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import type { Proxy } from "./proxies.ts";

/** Allow room on the apron for the roof silhouette as seen from the match camera. */
export function curbFurniture(map: MapData, plan: WorldPlan): (Proxy & { curb: true })[] {
  const result: (Proxy & { curb: true })[] = [];
  for (const lane of map.lanes) {
    for (const [offset, kind] of [[-49, "planter"], [-38, "planter"], [-17, "vehicle"], [17, "vehicle"], [41, "planter"]] as const) {
      const x = map.width / 2 + offset;
      const section = laneSection(lane, x);
      if (!section) continue;
      const { z } = section;
      const width = kind === "vehicle" ? 3.8 : 3.1;
      const depth = kind === "vehicle" ? 1.85 : 0.95;
      const height = kind === "vehicle" ? 1.75 : 0.93;
      for (let north = z - 4; north > z - 17; north -= 0.25) {
        const clear = [-1, -0.5, 0, 0.5, 1].every(u => [-1, 0, 1].every(v => {
          const px = x + u * (width / 2 + 0.15), pz = north + v * depth / 2;
          return Math.min(sampleField(plan.walk, px, pz), sampleField(plan.walk, px, pz - height)) > 0.25;
        }));
        if (clear) {
          result.push({ x, y: north, yaw: 0, width, depth, height, bottom: 0.03, kind, curb: true });
          break;
        }
      }
    }
  }
  return result;
}
