import { isWallRun } from "./edgeStock.ts";
import type { MapData } from "@cyberlane/protocol";
import { footprint, ROOF_Y, sampleField } from "../worldPlan.ts";
import type { KitDims, WorldPlan } from "../worldPlan.ts";
import { seededRandom } from "./random.ts";

export const SHOPS = ["credence", "bao", "kestrel", "spotless", "overvolt", "longwave"] as const;
export type ShopName = typeof SHOPS[number];
export interface StreetVolume {
  x: number; y: number; yaw: number; width: number; depth: number; height: number;
}
export interface ShopBay extends StreetVolume { brand: ShopName }
export interface Bounds { left: number; right: number; top: number; bottom: number }

export function boundsOf(points: number[][]): Bounds {
  const xs = points.map(p => p[0]), ys = points.map(p => p[1]);
  return { left: Math.min(...xs), right: Math.max(...xs), top: Math.min(...ys), bottom: Math.max(...ys) };
}

export function overlaps(bounds: Bounds, sites: Bounds[]): boolean {
  return sites.some(s => s.right > bounds.left && s.left < bounds.right && s.bottom > bounds.top && s.top < bounds.bottom);
}

export function bayPoint(b: StreetVolume, across: number, forward: number): [number, number] {
  const c = Math.cos(b.yaw), s = Math.sin(b.yaw);
  return [b.x + across * c + forward * s, b.y - across * s + forward * c];
}

export function bayBounds(b: StreetVolume): Bounds {
  return boundsOf([-1, 1].flatMap(u => [-1, 1].map(v => bayPoint(b, u * b.width / 2, v * b.depth / 2))));
}

export function occupiedSites(plan: WorldPlan, kit: Record<string, KitDims>): Bounds[] {
  return plan.placements.filter(p => p.solid && p.layer !== "wall" && kit[p.part])
    .map(p => boundsOf(footprint(p, kit[p.part], 0.15)));
}

function streetBrand(map: MapData, x: number, y: number, variant: number): ShopName {
  if (map.bases.some(b => Math.hypot(x - b.x, y - b.y) < b.r + 5)) return "credence";
  const camp = map.camps.find(c => Math.hypot(c.x - x, c.y - y) < 9);
  if (camp?.type === "discs") return "spotless";
  if (camp?.type === "vendor") return "overvolt";
  return SHOPS[1 + variant % (SHOPS.length - 1)];
}

export function clearSilhouette(plan: WorldPlan, bay: StreetVolume): boolean {
  const { width, depth, height } = bay;
  // Sweep the silhouette towards the far side of the fixed-pitch camera, with room for the eaves.
  let clear = true;
  for (let u = -width / 2; clear && u <= width / 2 + 0.45; u += 0.45) {
    for (let v = -depth / 2; clear && v <= depth / 2 + 0.45; v += 0.45) {
      const [px, py] = bayPoint(bay, Math.min(u, width / 2), Math.min(v, depth / 2));
      for (let z = 0; clear && z <= (ROOF_Y + height) * 1.22 + 0.4; z += 0.4) {
        clear = sampleField(plan.walk, px, py - z) > 0.52;
      }
    }
  }
  return clear;
}

export function shopPlan(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>): ShopBay[] {
  const out: ShopBay[] = [];
  const sites = occupiedSites(plan, kit);
  const rand = seededRandom(map.width * 63);
  for (const p of plan.placements) {
    if (!isWallRun(p)) continue;
    const c = Math.cos(p.yaw), s = Math.sin(p.yaw);
    const depth = 1.9 + rand() * 1.25, height = 1.65 + rand() * 1.05;
    const width = 3.6 + rand() * 2.3;
    const offset = 0.96 + depth / 2 + Math.max(0, -c) * (height + ROOF_Y) * 1.2;
    const x = p.x - offset * s, y = p.y - offset * c;
    const bay = { x, y, yaw: p.yaw, width, height, depth, brand: streetBrand(map, x, y, Math.floor(rand() * 13)) };
    const box = bayBounds(bay);
    if (box.left < 0 || box.top < 0 || box.right > map.width || box.bottom > map.height || overlaps(box, sites)) continue;
    if (!clearSilhouette(plan, bay)) continue;
    out.push(bay);
    sites.push({ left: box.left - 0.4, right: box.right + 0.4, top: box.top - 0.4, bottom: box.bottom + 0.4 });
  }
  return out;
}

export function rooftopPlan(plan: WorldPlan, shops: ShopBay[]): (StreetVolume & { base: number })[] {
  return shops.flatMap((b, i) => {
    const [x, y] = bayPoint(b, b.width * (i % 2 ? 0.17 : -0.17), -b.depth * 0.14);
    const housing = { x, y, yaw: b.yaw, width: b.width * 0.44, depth: b.depth * 0.61, height: 0.57, base: b.height };
    return clearSilhouette(plan, { ...housing, height: b.height + housing.height }) ? [housing] : [];
  });
}
