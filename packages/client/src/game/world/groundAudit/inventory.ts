// Every object the world view places on a map (worldView.ts), with the model it installs and how it installs it: the
// same plan and street dressing (streetDressing.ts), the same filters, and the transform each installer applies.
import type { MapData } from "@cyberlane/protocol";
import { planWorld, type KitDims, type Placement, type WorldPlan } from "../../worldPlan.ts";
import type { BuildingPlace } from "../buildings/layout.ts";
import { buildingFiles } from "../buildings/lodFiles.ts";
import { foundationSites, quaySites } from "../buildings/bankPlan.ts";
import { openDrop } from "../drawnGround.ts";
import { exchangeGuides, GUIDE_BOX } from "../exchangeGuides.ts";
import { filteredStock } from "../filteredStock.ts";
import { hasKitModel } from "../kitDelivery.ts";
import { southOverlook } from "../overlook.ts";
import { streetDressing } from "../streetDressing.ts";
import { fitStructureFootprint } from "../structureFootprint.ts";
import { objectiveMounts } from "../yardSurfacePlan.ts";

export type Family = "building" | "lower" | "furniture" | "lantern" | "guide" | "mount" | "street" | "wall" | "camp" | "base"
  | "objective" | "structure" | "foundation";

/** origin: the model's origin at (x, elev, y), scaled per axis (the kit). box: its bounds' bottom centre at (x, bottom, y),
 *  one scale that fits the box (BuildingMesh). fill: its bounds stretched to the box (the retaining castings). */
export type Install =
  | { kind: "origin"; x: number; y: number; elev: number; yaw: number; sx: number; sy: number; sz: number }
  | { kind: "box" | "fill"; x: number; y: number; bottom: number; yaw: number; width: number; depth: number; height: number };

export interface PlacedObject {
  family: Family;
  name: string;
  /** Path below art/. */
  model: string;
  install: Install;
  /** A quay lantern: which of its two colours the scene gives it (LampSite.tone). */
  tone?: number;
}

export interface KitEntry extends KitDims {
  glb: string;
}

export interface StructureModelEntry {
  glb: string;
  radius: number;
}

export interface InventoryInput {
  map: MapData;
  kit: Record<string, KitEntry>;
  objectiveRadius: Record<string, number>;
  structures: Record<string, StructureModelEntry>;
  /** Collision radius of each structure kind (balance.json). */
  structureRadius: Record<string, number>;
}

export interface Inventory {
  plan: WorldPlan;
  objects: PlacedObject[];
}

const STRUCTURE_MODEL: Record<string, string> = { outer: "node", middle: "node", gate: "gate", core: "core" };

function kitFamily(p: Placement): Family | null {
  if (p.layer === "floor" || p.layer === "roof" || p.layer === "cover") return null;
  if (p.layer === "wall" || p.layer === "edge") return "wall";
  if (p.layer === "scenery") return "street";
  return p.layer;
}

function boxed(family: Family, name: string, model: string, p: Omit<BuildingPlace, "kind">): PlacedObject {
  return { family, name, model, install: { kind: "box", x: p.x, y: p.y, bottom: p.bottom, yaw: p.yaw, width: p.width, depth: p.depth, height: p.height } };
}

export function inventory(input: InventoryInput): Inventory {
  const { map, kit } = input;
  const plan = planWorld(map, { kit, scenery: true, objectiveRadius: input.objectiveRadius });
  const { streetscape, lowerCity, lanterns, signs, footed } = streetDressing(map, plan, kit);
  const stock = filteredStock(plan.placements, streetscape, kit);
  const objects: PlacedObject[] = [];
  for (const p of [...plan.placements, ...signs]) {
    const family = kitFamily(p);
    if (!family || !hasKitModel(p.part) || !kit[p.part]) continue;
    if (p.layer === "scenery" && !stock.has(p) && !signs.includes(p)) continue;
    objects.push({ family, name: p.part, model: kit[p.part].glb, install: { kind: "origin", x: p.x, y: p.y, elev: p.elev, yaw: p.yaw, sx: p.sx, sy: p.sy, sz: p.sz } });
  }
  for (const [family, places] of [["building", streetscape], ["lower", lowerCity]] as const) {
    for (const p of places) {
      const files = buildingFiles(p.kind, "high");
      if (!files) continue;
      const file = files.variants[files.variants.length - 1];
      const furniture = files.family === "furniture";
      objects.push(boxed(furniture ? "furniture" : family, p.kind, `world/gen/${files.family}/${file}`, p));
    }
  }
  for (const l of lanterns) objects.push({ ...boxed("lantern", "quay-lantern", "world/gen/fixtures/quay-lantern.glb", l), tone: l.tone });
  for (const g of exchangeGuides(plan.placements)) objects.push(boxed("guide", "inset-beacon", "world/gen/fixtures/inset-beacon.glb", { ...g, ...GUIDE_BOX }));
  for (const m of objectiveMounts(map)) objects.push(boxed("mount", m.kind, `world/gen/planting/${m.kind}-high.glb`, m));
  const fill = (name: string, s: Omit<BuildingPlace, "kind">): PlacedObject => ({
    family: "foundation", name, model: `world/gen/edges/${name}.glb`,
    install: { kind: "fill", x: s.x, y: s.y, bottom: s.bottom, yaw: s.yaw, width: s.width, depth: s.depth, height: s.height },
  });
  for (const s of quaySites(map.width, map.height, southOverlook(map))) objects.push(fill("quay", s));
  for (const s of foundationSites(footed, map.width, map.height, openDrop(map))) objects.push(fill("foundation", s));
  for (const s of map.structures) {
    const name = STRUCTURE_MODEL[s.kind];
    const entry = input.structures[name];
    if (!entry) continue;
    const scale = fitStructureFootprint(entry.radius, input.structureRadius[s.kind]);
    objects.push({ family: "structure", name, model: `models/${entry.glb}`, install: { kind: "origin", x: s.x, y: s.y, elev: 0, yaw: 0, sx: scale, sy: scale, sz: scale } });
  }
  return { plan, objects };
}
