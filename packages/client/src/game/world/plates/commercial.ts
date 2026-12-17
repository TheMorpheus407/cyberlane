import { laneSection } from "./laneSection.ts";
import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

/** Two neighbours flank a lane junction. The survey locates a closed frontage on either side. */
export function commercialBays(map: MapData, plan: WorldPlan): (Proxy & { sign: string })[] {
  const result: (Proxy & { sign: string })[] = [];
  for (const lane of map.lanes) {
    const offsets = map.lanes.length === 1 ? [-30, -10.8, 10.8, 30] : [-10.8, 10.8];
    for (const offset of offsets) {
      const x = map.width / 2 + offset;
      const section = laneSection(lane, x);
      if (!section) continue;
      const { z, yaw } = section;
      for (let north = z - 3; north > z - 17; north -= 0.2) {
        if (sampleField(plan.walk, x, north) < 0.55) continue;
        const sign: "kestrel" | "longwave" = offset < 0 ? "kestrel" : "longwave";
        const bay = { x, y: north - 1.35, yaw, width: 4.6, depth: 2.7, height: 2.9, bottom: 0.025, kind: sign, retail: sign, sign };
        if (![-1, -0.5, 0, 0.5, 1].every(u => [-1, 0, 1].every(v => {
          const [px, pz] = bayPoint(bay, u * bay.width / 2, v * bay.depth / 2);
          return sampleField(plan.walk, px, pz) > 0.2 && sampleField(plan.walk, px, pz - 2.1) > 0.2;
        }))) continue;
        result.push(bay);
        break;
      }
    }
  }
  return result;
}
