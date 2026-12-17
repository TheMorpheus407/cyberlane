import { promenadeLights } from "./promenade.ts";
import { concourses } from "./concourse.ts";
import type { MapData } from "@cyberlane/protocol";
import { ROOF_Y, type WorldPlan, type KitDims } from "../../worldPlan.ts";
import { type ShopBay, type ShopName, type StreetVolume, bayBounds, overlaps } from "../shopPlan.ts";
import { fixturePlan, type Fixture } from "../fixtures.ts";
import { cityPlan } from "../cityPlan.ts";
import { washCourtCounters, yardLandmarks } from "./landmarks.ts";
import { frontages } from "./frontages.ts";
import { exchangeFronts } from "./exchanges.ts";
import { curbFurniture } from "./curb.ts";
import { nodeShops } from "./nodeShops.ts";
import { exchangeArcades } from "./arcade.ts";
import { commercialBays } from "./commercial.ts";

export interface Proxy extends StreetVolume { bottom: number; kind: string; fixture?: Fixture; retail?: ShopName; counter?: "bao" | "charge" | "salvage" | "vendor" }

export function proxyVolumes(map: MapData, plan: WorldPlan, kit: Record<string, KitDims>, shops: ShopBay[]): Proxy[] {
  const fixtures = [
    ...washCourtCounters(map, plan), ...curbFurniture(map, plan), ...commercialBays(map, plan),
    ...exchangeArcades(map, plan), ...nodeShops(map, plan), ...yardLandmarks(map, plan), ...exchangeFronts(map, plan),
  ];
  const occupied = fixtures.map(bayBounds);
  const free = (b: StreetVolume): boolean => !overlaps(bayBounds(b), occupied);
  const city = cityPlan(map, plan, kit, [...shops.map(bayBounds), ...occupied]);
  const walls = plan.placements.filter(p => p.layer === "wall");
  const lights = fixturePlan(walls);
  return [
    ...concourses(map, plan), ...fixtures, ...promenadeLights(fixtures, plan),
    ...frontages(plan).filter(free),
    ...shops.filter(free).map(b => ({ ...b, bottom: ROOF_Y, kind: b.brand, retail: b.brand })),
    ...city.map(b => ({ ...b, yaw: 0, kind: "tenement" })),
    ...walls.map(p => ({
      x: p.x, y: p.y, yaw: p.yaw, width: kit[p.part].dims[0] * p.sx,
      depth: 0.36, bottom: 0, height: ROOF_Y, kind: "wall", fixture: lights.get(p),
    })),
  ];
}
