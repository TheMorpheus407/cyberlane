import type { MapData } from "@cyberlane/protocol";
import { sampleField, type WorldPlan } from "../../worldPlan.ts";
import { bayPoint } from "../shopPlan.ts";
import type { Proxy } from "./proxies.ts";

export interface Landmark extends Proxy { site: string }

export function washCourtCounters(map: MapData, plan: WorldPlan): (Proxy & { curb: true })[] {
  const result: (Proxy & { curb: true })[] = [];
  for (const yard of map.camps.filter(c => c.type === "discs")) {
    const side = yard.side === "A" ? -1 : 1;
    for (const [offset, north] of [[6.2, 3.6], [6.8, 4.3], [7.4, 4.6], [8.0, 5.0], [5.2, 5.5], [4.9, 6.1], [4.5, 6.8], [4.5, 7.8], [15.7, 5.5], [16.45, 5.5]]) {
      const bay: Proxy & { curb: true } = {
        x: yard.x + side * offset, y: yard.y - north, yaw: side * 0.16,
        width: 3.56, depth: 1.68, height: 2.52, bottom: 0.08, kind: "bao", retail: "bao", counter: "bao", curb: true as const
      };
      if (![-1, -0.5, 0, 0.5, 1].every(u => [-1, 0, 1].every(v => {
        const [x, z] = bayPoint(bay, u * 1.8, v * 0.95);
        return Math.min(sampleField(plan.walk, x, z), sampleField(plan.walk, x, z - 1.8)) > 0.28;
      }))) continue;
      result.push(bay);
      break;
    }
  }
  return result;
}

export function yardLandmarks(map: MapData, plan: WorldPlan): Landmark[] {
  const result: Landmark[] = [];
  for (const site of map.camps) {
    const brand = site.type === "discs" ? "spotless" : site.type === "vendor" ? "overvolt" : site.type === "hounds" ? "holdfast" : "bao";
    for (const direction of [-1.18, 1.18, -0.86, 0.86, -0.49, 0.49, 0, -1.7, 1.7, 2.4, -2.4, Math.PI]) {
      let found = false;
      for (const setback of [6.7, 7.5, 8.5, 9.5, 10.5]) {
        const angle = site.side === "A" ? direction : -direction;
        const scale = Math.abs(direction) > 1.2 ? 0.68 : 1;
        const b: Landmark = {
          x: site.x + Math.sin(angle) * setback, y: site.y - Math.cos(angle) * setback,
          yaw: -angle * 0.3, width: 4.8 * scale, depth: 2.3 * scale, height: 2.45 * scale, bottom: 0.02, kind: brand,
          counter: site.type === "discs" ? undefined : site.type === "vendor" ? "vendor" :
            site.type === "hounds" ? "salvage" : site.id.endsWith(".3") ? "bao" : "charge",
          retail: brand === "holdfast" ? undefined : brand, site: site.id,
        };
        if (result.some(l => Math.hypot(l.x - b.x, l.y - b.y) < 5.6)) continue;
        let clear = true;
        for (let u = -3; u <= 3 && clear; u += 0.4) for (let v = -3.4; v <= 1.6; v += 0.4) {
          const [x, z] = bayPoint(b, u * scale, v * scale);
          if (sampleField(plan.walk, x, z) < 0.38) { clear = false; break; }
        }
        if (!clear) continue;
        result.push(b);
        found = true;
        break;
      }
      if (found) break;
    }
  }
  return result;
}
