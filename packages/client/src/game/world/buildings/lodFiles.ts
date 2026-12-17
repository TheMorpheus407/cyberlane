import type {WorldQuality} from "../../render/quality.ts";
import {propFiles} from "../propFiles.ts";
import {buildingAssets} from "./catalog.ts";
import {detailLevels} from "./detail.ts";
import tierTable from "../../../../../../art/world/gen/buildings/tiers.json" with { type: "json" };

const buildingTiers: Readonly<Record<string,object>> = tierTable;

const furniture: Readonly<Record<string,string>> = {vehicle:"service-truck",planter:"planter","planter-hazel":"planter-hazel","planter-rain":"planter-rain","market-hauler":"market-hauler",bench:"bench"};

/** Benches, planters and parked vans: street furniture, not architecture. */
export const isStreetFurniture = (kind: string): boolean => Object.hasOwn(furniture,kind);

export function buildingFiles(kind: string,quality: WorldQuality) {
  const prop = furniture[kind], asset = buildingAssets[kind];
  if (!prop && !asset) return null;
  const tiers = detailLevels.slice(0,detailLevels.indexOf(quality)+1);
  if (prop) return {family:"furniture" as const,variants:propFiles(prop,quality)};
  // Each tier draws its own file; the top setting ends on the generator's full delivery where the building has one.
  // The top setting starts on the medium file, so no low shell is fetched on the way up.
  const variants: string[] = tiers.map(tier => asset[quality === "high" && tier === "low" ? "medium" : tier]);
  if (quality === "high" && Object.hasOwn(buildingTiers[kind] ?? {},"ultra")) variants.push(kind+"-ultra.glb");
  return {family:"buildings" as const,variants};
}
