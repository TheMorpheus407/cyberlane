import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

/** Leave the interactive terminal on its plinth, with the teller window immediately behind it. */
export function exchangeFronts(map: MapData, plan: WorldPlan): Proxy[] {
  const result: Proxy[] = [];
  for (const terminal of plan.placements.filter(p => p.part === "shop_terminal")) {
    const distance = (p: { x: number; y: number }): number => Math.hypot(p.x - terminal.x, p.y - terminal.y);
    const base = map.bases.reduce((best, b) => distance(b) < distance(best) ? b : best);
    const yaw = Math.atan2(base.x - terminal.x, base.y - terminal.y);
    for (const setback of [3, 3.75, 4.5]) {
      const bank: Proxy = {
        x: terminal.x - Math.sin(yaw) * setback, y: terminal.y - Math.cos(yaw) * setback,
        yaw, width: 7.4, depth: 3.2, height: 3.1, bottom: 0.04, kind: "credence",
      };
      if (![-1, -0.5, 0, 0.5, 1].every(a => [-1, 0, 1].every(b => {
        const [x, z] = bayPoint(bank, a * bank.width / 2, b * bank.depth / 2);
        return sampleField(plan.walk, x, z) > 0.2;
      }))) continue;
      result.push(bank);
      break;
    }
  }
  return result;
}
