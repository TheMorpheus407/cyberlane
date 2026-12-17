// Runs the ground audit (src/game/world/groundAudit) on a map from the files the game loads: the map, the kit table,
// the delivered plates, the structure table, the balance and every installed model.
import { existsSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import type { BalanceData, MapData } from "@cyberlane/protocol";
import { cellKey } from "../../src/game/world/plates/layout.ts";
import { drawnGround } from "../../src/game/world/drawnGround.ts";
import { inventory, type KitEntry, type StructureModelEntry } from "../../src/game/world/groundAudit/inventory.ts";
import { measureAll, type Measure } from "../../src/game/world/groundAudit/measure.ts";
import { placeModel } from "../../src/game/world/groundAudit/placed.ts";
import { violations } from "../../src/game/world/groundAudit/tolerances.ts";
import { glbShape } from "./glbPoints.ts";
import { deliveredFile } from "./kitDrawn.ts";

const repo = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..", "..");
const json = <T>(path: string): T => JSON.parse(readFileSync(join(repo, path), "utf8")) as T;

export function auditMap(id: "district" | "backstreet"): Measure[] {
  const map = json<MapData>(`content/maps/${id}.json`);
  const kit = Object.fromEntries(Object.entries(json<Record<string, KitEntry>>("art/world/world_table.json")).filter(([k]) => k !== "_doc"));
  const balance = json<BalanceData>("content/balance.json");
  const structures = json<Record<string, StructureModelEntry>>("art/models/structures_table.json");
  const { plan, objects } = inventory({
    map, kit, structures,
    objectiveRadius: { relay: balance.objectives.relay?.radius ?? 1.5, wrecker: balance.objectives.wrecker?.neutral?.radius ?? 2 },
    structureRadius: Object.fromEntries(Object.entries(balance.structures).flatMap(([k, v]) => (typeof v === "object" ? [[k, v.radius]] : []))),
  });
  // The plates library (plates/library.ts) finds the same files through the bundler.
  const known = new Map<string, boolean>();
  const plate = (x: number, y: number): boolean => {
    const key = cellKey(x, y);
    let has = known.get(key);
    if (has === undefined) known.set(key, (has = existsSync(join(repo, `art/world/gen/plates/${id}/${key}-low.webp`))));
    return has;
  };
  // A generated part is drawn from its tier files; the audit measures the top tier, the generator's delivery, as the
  // Unreal scene draws it (Build/dump_scene.ts).
  const placed = objects.map(o => placeModel(o, glbShape(join(repo, "art", deliveredFile(o.model)))));
  return measureAll(map, placed, drawnGround(map, plan.walk, plate));
}

/** Findings per "piece rule" (e.g. "vehicle size"), sorted. */
export function findingCounts(measures: Measure[]): Record<string, number> {
  const counts: Record<string, number> = {};
  for (const m of measures) for (const v of violations(m)) counts[`${m.name} ${v.rule}`] = (counts[`${m.name} ${v.rule}`] ?? 0) + 1;
  return Object.fromEntries(Object.entries(counts).sort(([a], [b]) => a.localeCompare(b)));
}
