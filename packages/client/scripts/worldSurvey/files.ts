import { existsSync, readdirSync } from "node:fs";
import { modelTier, tieredFiles } from "../../src/game/world/modelTier.ts";
import type { MapData } from "@cyberlane/protocol";
import district from "../../../../content/maps/district.json" with { type: "json" };
import backstreet from "../../../../content/maps/backstreet.json" with { type: "json" };
import { planWorld, type WorldPlan } from "../../src/game/worldPlan.ts";
import { KIT_TABLE, neededFor } from "../../src/game/worldLibrary.ts";
import { shopPlan } from "../../src/game/world/shopPlan.ts";
import { streetPlan } from "../../src/game/world/streetPlan.ts";
import { accessPlan } from "../../src/game/world/accessPlan.ts";
import { buildingPlaces } from "../../src/game/world/buildings/layout.ts";
import { lowerCityPlaces } from "../../src/game/world/buildings/lowerCity.ts";
import {buildingFiles} from "../../src/game/world/buildings/lodFiles.ts";
import { generatedStreetKit,hasKitModel,repeatingKit } from "../../src/game/world/kitDelivery.ts";
import { sceneryGrid } from "../../src/game/world/solidFootprints.ts";
import { brushBeds, specimen } from "../../src/game/world/plates/brushPlan.ts";
import {yardSurfacePlan} from "../../src/game/world/yardSurfacePlan.ts";
import { detailLevels } from "../../src/game/world/buildings/detail.ts";
import { horizonTile, platesFor } from "../../src/game/world/plates/layout.ts";

const root = "art/world/gen/";
export type Family = "kit" | "structures" | "machines" | "ground" | "horizon" | "buildings" | "furniture" | "programs";
export type Tier = typeof detailLevels[number];
export const maps = [district,backstreet] as unknown as MapData[];

/** Once-per-URL ceiling for entering a single map with a cold cache and visiting all its sites. */
export function filesFor(map: MapData, quality: Tier): Map<string, Family> {
  const files = new Map<string, Family>();
  const need = neededFor(map);
  const tier = modelTier(quality);
  const streetKit = tieredFiles(Object.fromEntries(readdirSync(root+"streetkit").filter(f => f.endsWith(".glb")).map(f => [f.slice(0,-4),f])),tier);
  for (const k of need.kit) {
    files.set(
      generatedStreetKit.has(k) ? root + `streetkit/${streetKit[k]}`
        : k.startsWith("pickup_") ? `art/models/field/pickups/${k}.glb`
        : `art/world/kit/${k}.glb`,
      "kit",
    );
    // A part drawn at the generator's full mesh also loads its reduced meshes (assets.ts kitReducedUrls).
    if (generatedStreetKit.has(k) && streetKit[k] === `${k}-ultra.glb`) {
      if (existsSync(root + `streetkit/${k}-low.glb`)) files.set(root + `streetkit/${k}-low.glb`, "kit");
      if (repeatingKit.has(k) && existsSync(root + `streetkit/${k}-high.glb`)) files.set(root + `streetkit/${k}-high.glb`, "kit");
    }
  }
  for (const s of need.structures) files.set(root+`holdfast/${s}.glb`, "structures");
  for (const u of need.units) {
    files.set(`art/models/field/units/${u}.glb`, u === "relay" ? "structures" : "machines");
  }
  const plan = planWorld(map, { kit: KIT_TABLE });
  const planned=new Set(plan.placements.map(p=>p.part));
  for (const part of planned) {
    if (hasKitModel(part) && !need.kit.includes(part)) throw Error("Unregistered kit model in "+map.id+": "+part);
  }
  const upperStreet = buildingPlaces(map,plan,KIT_TABLE,shopPlan(map,plan,KIT_TABLE));
  const places = [...upperStreet,...lowerCityPlaces(map,upperStreet)];
  const kinds = new Set(places.map(p => p.kind));
  for (const kind of kinds) {
    const asset = buildingFiles(kind,quality);
    if (!asset) throw Error("Missing architecture asset for "+kind);
    for (const file of asset.variants) files.set(root+asset.family+"/"+file,asset.family);
  }
  for (const file of ["edges/foundation","edges/quay","fixtures/inset-beacon","fixtures/quay-lantern-"+tier]) {
    files.set(root+file+".glb","furniture");
  }
  if (map.cover.length) {
    const kinds = new Set(brushBeds(map,sceneryGrid(map),quality).flatMap(b=>b.crowns.map(specimen)));
    for (const kind of kinds) files.set(root+`planting/${kind}-${quality === "high" ? "high" : "low"}.glb`,"furniture");
  }
  for (const o of map.objectives) {
    const stock = o.type==="relay" ? "relay-foot" : o.type==="wrecker" ? "slew-bearing" : null;
    if (stock) files.set(root+`planting/${stock}-${quality==="low" ? "low":"high"}.glb`,"furniture");
  }
  for (const [file,family] of surfaceFilesFor(map,quality,plan)) files.set(file,family);
  for (const name of ["courser.glb","double.glb","field-kit.glb","armour.webp","smoke.webp"]) files.set(root+"programs/"+name,"programs");
  if (!files.has(root+"plates/sedge.webp")) files.set(root+"plates/sedge.webp","programs");
  return files;
}

/** The map's material inventory is available before any architecture LOD arrives. */
export function surfaceFilesFor(map: MapData, quality: Tier, plan: WorldPlan = planWorld(map,{kit:KIT_TABLE})) {
  const files = new Map<string,"ground" | "horizon">();
  if (map.cover.length) files.set(root+"planting/soil.webp","ground");
  const images = ["paving","finishes/exchange-court","finishes/berth","enamel/type","enamel/paint","enamel/water-film",
    "finishes/pavement-grain","finishes/footway"];
  if (quality !== "low") images.push("road");
  if (yardSurfacePlan(map)) images.push("yards/works"+(quality==="low" ? "-low" : ""));
  if (plan.placements.some(p => p.floor === "trench" || p.part === "camp_pad")) images.push("finishes/service-concrete");
  if (plan.placements.some(p => p.part === "roof_4m")) images.push("roof");
  const covers = accessPlan(map,streetPlan(map,plan.placements),plan.walk);
  images.push(...new Set(covers.map(c => c.kind)));
  for (const name of images) files.set(root+name+".webp", "ground");
  for (const tile of platesFor(map)) {
    if (!horizonTile(map,tile)) continue;
    const path = root+`plates/${map.id}/${tile.col}_${tile.row}-low.webp`;
    if (existsSync(path)) files.set(path,"horizon");
  }
  return files;
}
