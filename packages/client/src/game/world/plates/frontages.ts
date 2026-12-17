import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

/** Far-side entrances face the camera. Leave a paved pedestrian ledge between the door and the curb. */
export function frontages(plan: WorldPlan): Proxy[] {
  const result: Proxy[] = [];
  for (const loop of plan.loops) {
    for (let i = 0; i < loop.length; i += 2) {
      const j = (i + 2) % loop.length;
      const dx = loop[j] - loop[i], dz = loop[j + 1] - loop[i + 1];
      const length = Math.hypot(dx, dz);
      if (length < 0.7 || dx / length < 0.72) continue;
      const yaw = Math.atan2(-dz, dx);
      const count = Math.ceil(length / 6.8), width = length / count;
      for (let k = 0; k < count; k++) {
        const fraction = (k + 0.5) / count;
        const box: Proxy = {
          x: loop[i] + dx * fraction - 2.35 * Math.sin(yaw), y: loop[i + 1] + dz * fraction - 2.35 * Math.cos(yaw),
          yaw, width: width - 0.03, depth: 2.9, bottom: 0.04, height: 3, kind: "kestrel",
        };
        if ([-1, 0, 1].every(a => [-1, 0, 1].every(b => {
          const [x, z] = bayPoint(box, a * box.width / 2, b * box.depth / 2);
          return sampleField(plan.walk, x, z) > 0.3 && sampleField(plan.walk, x, z - 2.4) > 0.3;
        }))) result.push(box);
      }
    }
  }
  return result;
}
