import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

/** The arcade follows the closed bank of the forecourt. Leave the existing interactive terminal accessible. */
export function exchangeArcades(map: MapData, plan: WorldPlan): Proxy[] {
  const bays: Proxy[] = [];
  for (const base of map.bases) {
    const terminal = plan.placements.find(p => p.part === "shop_terminal" && Math.hypot(p.x - base.x, p.y - base.y) < base.r + 10);
    if (!terminal) continue;
    const heading = Math.atan2(terminal.x - base.x, terminal.y - base.y);
    const pitch = 3.05 / (base.r + 1.5);
    for (let module = -5; module <= 5; module++) {
      const angle = heading + pitch * module;
      for (let radius = base.r + 1.35; radius <= base.r + 4; radius += 0.3) {
        const bay = {
          x: base.x + radius * Math.sin(angle), y: base.y + radius * Math.cos(angle), yaw: angle + Math.PI,
          width: 3.06, depth: 1.75, bottom: 0.16, height: 2.85, kind: module === (base.team === "A" ? 1 : -1) ? "exchange-door" : "exchange-arcade"
        };
        if (bay.x < 0.8 || bay.x > map.width - 0.8 || Math.hypot(bay.x - terminal.x, bay.y - terminal.y) < 2.1) break;
        if ([-1, 0, 1].every(u => [-1, 0, 1].every(v => {
          const [x, z] = bayPoint(bay, u * bay.width / 2, v * bay.depth / 2);
          return sampleField(plan.walk, x, z) > 0.2;
        }))) {
          bays.push(bay);
          if (module === (base.team === "A" ? -1 : 1)) {
            // The low transom remains below the skyline in the fixed base camera.
            const [x, y] = bayPoint(bay, 0, bay.depth / 2 + 0.035);
            bays.push({ ...bay, x, y, width: 2.65, depth: 0.07, bottom: 1.08, height: 0.55, kind: "exchange-sign" });
          }
          break;
        }
      }
    }
  }
  return bays;
}
