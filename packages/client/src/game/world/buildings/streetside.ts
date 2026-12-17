import type { MapData } from "@cyberlane/protocol";
import type { WorldPlan } from "../../worldPlan.ts";
import { curbFurniture } from "../plates/curb.ts";
import type { BuildingKind,BuildingPlace } from "./layout.ts";

interface Site { x: number; y: number; yaw: number }
export type PlaceOnPlot = (site: Site, kind: BuildingKind, travel: number, scale: number) => boolean;

export function washCourtShops(map: MapData, add: PlaceOnPlot, buildings: readonly BuildingPlace[]): void {
  for (const yard of map.camps.filter(c => c.type === "discs")) {
    const out = yard.side === "A" ? -1 : 1;
    // Keep bao-corner as the sole food hall framing the wash court; flank opposite shoulders with planters & service frontage.
    const foodHall = buildings.some(b => b.kind === "bao-corner" && Math.hypot(b.x - yard.x, b.y - yard.y) < 19);
    add({ x: yard.x + out * 7.8, y: yard.y + 4.2, yaw: -out * 0.24 }, foodHall ? "parcel-window" : "bao", 2.2, 0.89);
    add({ x: yard.x - out * 6.6, y: yard.y + 0.4, yaw: out * 0.18 }, "planter", 1, 0.95);
    // Low street planters & seating along the south outer rim keep 01 / SPOTLESS 100% open while dressing the pocket apron.
    add({ x: yard.x - 2.8, y: yard.y + 7.5, yaw: Math.PI }, "planter-rain", 1.8, 0.92);
    add({ x: yard.x + 0.2, y: yard.y + 7.6, yaw: Math.PI }, "bench", 1.8, 0.94);
    add({ x: yard.x + 3.0, y: yard.y + 7.5, yaw: Math.PI }, "planter-hazel", 1.8, 0.92);
  }
}

/** Group seating at planted entrances and reserve room beside the parked service vehicles. */
export function forecourtFurniture(map: MapData, plan: WorldPlan, add: PlaceOnPlot): void {
  for (const s of curbFurniture(map,plan)) {
    const kind = s.kind === "vehicle" ? "vehicle" : "planter";
    if (!add(s,kind,1.5,1)) continue;
    const neighbour = kind === "vehicle" ? "meter-room" : "bench";
    add({ x:s.x + (kind === "vehicle" ? 3.2 : 2.1),y:s.y-.2,yaw:s.yaw },neighbour,1.2,.93);
  }
  for (const base of map.bases) {
    const side = base.team === "A" ? -1 : 1;
    // Dress the NW shopfront rim with lush planters and benches while keeping the western skyline overlook (1.05..1.65 rad) clear.
    for (const [angle, kind] of [[0.48, "planter"], [0.60, "bench"], [0.88, "planter-hazel"], [1.85, "planter"]] as const) {
      const yaw = -side * angle, radius = base.r + 1.45;
      add({ x: base.x - Math.sin(yaw) * radius, y: base.y - Math.cos(yaw) * radius, yaw }, kind, 1.5, 1);
    }
  }
}
