import type { WorldPlan, KitDims } from "../worldPlan.ts";
import type { BuildingPlace } from "./buildings/layout.ts";
import type { StreetVolume } from "./shopPlan.ts";
import { lampSites } from "./lampSites.ts";
import { kitVolume, occupiedCells, type SceneryGrid } from "./solidFootprints.ts";
import { streetSignPlacements } from "./streetSigns.ts";
import type { MapData } from "@cyberlane/protocol";

interface Crossing extends StreetVolume {
  kind: string;
  layer: "open" | "nav";
  cells: number[];
}

export function surveySolids(grid: SceneryGrid, plan: WorldPlan, kit: Record<string,KitDims>,
  places: readonly BuildingPlace[], lowerCity: readonly BuildingPlace[], map?: MapData) {
  const crossings: Crossing[] = [];
  let contours = 0, objects = 0;
  function inspect(volume: StreetVolume, kind: string, layer: "open" | "nav"): void {
    if (layer === "nav") contours++;
    else objects++;
    const cells = occupiedCells(grid, volume, layer);
    if (cells.length) crossings.push({ ...volume, kind, layer, cells });
  }
  for (const v of places) inspect(v,v.kind,"open");
  for (const lamp of lampSites(grid,plan.placements,places)) inspect(lamp,"street lantern","open");
  for (const v of lowerCity) inspect(v,v.kind,"open");
  if (map) {
    for (const s of streetSignPlacements(map, kit, places, lowerCity)) {
      if (kit[s.part]) inspect(kitVolume(s, kit[s.part]), s.part, "open");
    }
  }
  for (const p of plan.placements) {
    // Grass is traversable cover. Continuous deck pixels have a separate renderer-vs-grid test.
    if (p.part === "cover_grass_1m" || p.layer === "roof") continue;
    const v = kitVolume(p,kit[p.part]);
    if (v.height > .18) inspect(v,p.part,p.layer === "wall" ? "nav" : "open");
  }
  return { buildingsAndFurniture: places.length, lowerCity: lowerCity.length, testedFreeStanding: objects, testedContourParts: contours, crossings };
}
