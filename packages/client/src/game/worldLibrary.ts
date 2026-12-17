// Loading the world: kit parts, structures, Drone and neutral models, each fetched once per page and kept for the
// next match. A map asks only for what it uses (Backstreet has no camps, no Relay, no Wrecker). Nothing waits: the
// game draws the graybox until a part is there and swaps it in when it arrives. A file that cannot be had is said
// once in the console and never asked for again; its stand-in (worldView.ts) or the graybox stays.
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import type { MapData } from "@cyberlane/protocol";
import kitTableJson from "../../../../art/world/world_table.json" with { type: "json" };
import structureTableJson from "../../../../art/models/structures_table.json" with { type: "json" };
import unitTableJson from "../../../../art/models/units_table.json" with { type: "json" };
import { loadGlb } from "./glb.ts";
import { hasKitModel } from "./world/kitDelivery.ts";
import type { StructureEntry, StructureTemplate } from "./structureModels.ts";
import { prepareStructureTemplate, STRUCTURE_MODEL } from "./structureModels.ts";
import type { UnitEntry, UnitTemplate } from "./unitModels.ts";
import { bakeUnit } from "./unitModels.ts";
import type { KitEntry, KitLibrary, KitTemplate } from "./worldView.ts";
import { attachReduced, prepareKitTemplate } from "./worldView.ts";

function table<T>(json: unknown): Record<string, T> {
  return Object.fromEntries(Object.entries(json as Record<string, unknown>).filter(([k]) => k !== "_doc")) as Record<string, T>;
}

export const KIT_TABLE = table<KitEntry>(kitTableJson);
export const STRUCTURE_TABLE = table<StructureEntry>(structureTableJson);
export const UNIT_TABLE = table<UnitEntry>(unitTableJson);

/** The client's unit key (units.ts) to its model. Strays are decommissioned lane drones: the melee drone, neutral. */
export const UNIT_MODEL: Record<string, string> = {
  melee: "drone_melee",
  ranged: "drone_ranged",
  siege: "drone_siege",
  strays: "drone_melee",
  discs: "scrub_disc",
  hounds: "scrap_hound",
  vendor: "vending_mimic",
  wrecker: "wrecker_mech",
  relay: "relay",
  // M5: the mech of a taken Wrecker is the same machine in its team's colour; a Sensor of ESCORT is the swarm's disc.
  mech: "wrecker_mech",
  sensor: "scrub_disc",
};

type Entry<T> = { state: "loading" } | { state: "ready"; value: T } | { state: "failed"; reason: string };

export interface WorldUrls {
  kit: Record<string, string>;
  /** Per kit part drawn at the generator's full mesh: its reduced files (world/kit.ts attachReduced). */
  kitReduced?: Record<string, { far?: string; passes?: string }>;
  structures: Record<string, string>;
  units: Record<string, string>;
}

export interface WorldLibraryOptions {
  urls: WorldUrls;
  load?: (url: string, name: string) => Promise<GLTF>;
  warn?: (line: string) => void;
}

/** What a map needs: every kit part, its structures, the lane Drones, and the neutrals of its camps and objectives. */
export function neededFor(map: MapData): { kit: string[]; structures: string[]; units: string[] } {
  const pickups = new Set<string>();
  const units = new Set(["drone_melee", "drone_ranged", "drone_siege"]);
  for (const c of map.camps) {
    const m = UNIT_MODEL[c.type];
    if (m) units.add(m);
    if (c.buff) pickups.add(`pickup_${c.buff.toLowerCase()}`);
    if (c.buff === "ESCORT") units.add(UNIT_MODEL.sensor);
  }
  for (const o of map.objectives) if (UNIT_MODEL[o.type]) units.add(UNIT_MODEL[o.type]);
  const kit = Object.keys(KIT_TABLE).filter((k) => {
    if (!hasKitModel(k)) return false;
    const e = KIT_TABLE[k];
    if (e.group === "pickup") return pickups.has(k);
    if (e.group === "camp") {
      if (k.startsWith("wrecker_")) return map.objectives.some((o) => o.type === "wrecker");
      return map.camps.length > 0;
    }
    if (k === "ground_trench_4m" || k === "trench_edge_2m") return map.walkable.some((s) => s.tag === "trench" || s.tag === "pit");
    if (k.startsWith("hero_")) return map.id === "district";
    return true;
  });
  const structures = [...new Set(map.structures.map((s) => STRUCTURE_MODEL[s.kind]).filter((k) => k !== undefined))];
  return { kit, structures, units: [...units] };
}

export class WorldLibrary {
  private readonly opts: WorldLibraryOptions;
  private readonly kitParts = new Map<string, Entry<KitTemplate>>();
  private readonly structs = new Map<string, Entry<StructureTemplate>>();
  private readonly units = new Map<string, Entry<UnitTemplate>>();
  private readonly pending = new Map<string, Promise<void>>();
  /** Called when anything new is ready (the game swaps it in). */
  onReady: (() => void) | null = null;
  private readonly times: Record<string, { ms: number }> = {};

  constructor(opts: WorldLibraryOptions) {
    this.opts = opts;
  }

  private warn(line: string): void {
    (this.opts.warn ?? ((l: string) => console.warn(l)))(line);
  }

  private load(url: string, name: string): Promise<GLTF> {
    return (this.opts.load ?? loadGlb)(url, name);
  }

  private async one<T>(map: Map<string, Entry<T>>, kind: string, name: string, url: string | undefined, prep: (g: GLTF) => T | Promise<T>): Promise<void> {
    if (map.has(name)) return;
    map.set(name, { state: "loading" });
    const t0 = performance.now();
    try {
      if (!url) throw new Error("no file in the build");
      const gltf = await this.load(url, name);
      map.set(name, { state: "ready", value: await prep(gltf) });
      this.times[`${kind.split(" ")[0]}:${name}`] = { ms: Math.round(performance.now() - t0) };
    } catch (err) {
      const reason = err instanceof Error ? err.message : String(err);
      map.set(name, { state: "failed", reason });
      this.warn(`World ${kind} "${name}" unavailable (${reason}); drawing ${kind === "kit part" ? "a stand-in or the graybox" : "the placeholder"}`);
    }
    // A failed last request also settles the kit and releases the available props.
    this.onReady?.();
  }

  /** A kit part's template; a part with a reduced file waits for that too (without it the full mesh draws everywhere). */
  private async preparedKit(name: string, gltf: GLTF): Promise<KitTemplate> {
    const template = prepareKitTemplate(name, KIT_TABLE[name], gltf);
    const reduced = this.opts.urls.kitReduced?.[name] ?? {};
    for (const role of ["far", "passes"] as const) {
      const url = reduced[role];
      if (!url) continue;
      try {
        attachReduced(template, role, await this.load(url, `${name} (${role})`));
      } catch {
        this.warn(`World kit part "${name}": its reduced mesh (${role}) is unavailable; the full mesh draws in its place`);
      }
    }
    return template;
  }

  /** Starts loading everything a map needs (once per file); resolves when all have arrived or failed. */
  request(map: MapData): Promise<void> {
    const key = map.id;
    const had = this.pending.get(key);
    if (had) return had;
    const need = neededFor(map);
    const { urls } = this.opts;
    const jobs: Promise<void>[] = [];
    for (const k of need.kit) jobs.push(this.one(this.kitParts, "kit part", k, urls.kit[k], (g) => this.preparedKit(k, g)));
    for (const s of need.structures) jobs.push(this.one(this.structs, "structure", s, urls.structures[s], (g) => prepareStructureTemplate(s, STRUCTURE_TABLE[s], g)));
    for (const u of need.units) jobs.push(this.one(this.units, "unit model", u, urls.units[u], (g) => bakeUnit(u, UNIT_TABLE[u], g)));
    const p = Promise.all(jobs).then(() => undefined);
    this.pending.set(key, p);
    return p;
  }

  /** Parts of the map that have arrived or failed, of all it needs (the loading screen's progress). */
  progress(map: MapData): { done: number; total: number } {
    const need = neededFor(map);
    const settled = <T>(m: Map<string, Entry<T>>, names: string[]): number => names.filter((n) => m.get(n)?.state === "ready" || m.get(n)?.state === "failed").length;
    return {
      done: settled(this.kitParts, need.kit) + settled(this.structs, need.structures) + settled(this.units, need.units),
      total: need.kit.length + need.structures.length + need.units.length,
    };
  }

  /** In a room, before the map data is there: what every map uses (block edges, floors, roofs, rim, structures, Drones). */
  prefetch(): void {
    const { urls } = this.opts;
    for (const k of Object.keys(KIT_TABLE)) {
      const g = KIT_TABLE[k].group;
      if (!hasKitModel(k) || g === "camp" || g === "pickup" || k.includes("trench")) continue;
      void this.one(this.kitParts, "kit part", k, urls.kit[k], (gl) => this.preparedKit(k, gl));
    }
    for (const s of ["node", "gate", "core"]) void this.one(this.structs, "structure", s, urls.structures[s], (g) => prepareStructureTemplate(s, STRUCTURE_TABLE[s], g));
    for (const u of ["drone_melee", "drone_ranged", "drone_siege"]) void this.one(this.units, "unit model", u, urls.units[u], (g) => bakeUnit(u, UNIT_TABLE[u], g));
  }

  /** Each completed module can fill its opening slot on the next render. */
  partialKit(map: MapData): KitLibrary {
    const templates = new Map<string, KitTemplate>();
    const missing: string[] = [];
    for (const k of neededFor(map).kit) {
      const e = this.kitParts.get(k);
      if (e?.state === "ready") templates.set(k, e.value);
      else if (e?.state === "failed") missing.push(k);
    }
    return { templates, missing, table: KIT_TABLE };
  }

  kit(map: MapData): KitLibrary | null {
    return this.kitSettled(map) ? this.partialKit(map) : null;
  }

  /** True once every kit part of the map has arrived or failed. */
  kitSettled(map: MapData): boolean {
    return neededFor(map).kit.every((k) => {
      const s = this.kitParts.get(k)?.state;
      return s === "ready" || s === "failed";
    });
  }

  structure(name: string): StructureTemplate | null {
    const e = this.structs.get(name);
    return e?.state === "ready" ? e.value : null;
  }

  unit(name: string): UnitTemplate | null {
    const e = this.units.get(name);
    return e?.state === "ready" ? e.value : null;
  }

  kitTemplate(name: string): KitTemplate | null {
    const e = this.kitParts.get(name);
    return e?.state === "ready" ? e.value : null;
  }

  report(): Record<string, unknown> {
    const out: Record<string, unknown> = {};
    const add = <T>(kind: string, m: Map<string, Entry<T>>, extra: (v: T) => unknown = () => ({})): void => {
      for (const [k, e] of m) out[`${kind}:${k}`] = e.state === "ready" ? { state: "ready", ...this.times[`${kind}:${k}`], ...(extra(e.value) as object) } : e;
    };
    add("kit", this.kitParts);
    add("structure", this.structs, (t) => ({ triangles: t.triangles }));
    add("unit", this.units, (t) => ({ triangles: t.triangles, bones: t.bones, blended: Number(t.blended.toFixed(4)) }));
    return out;
  }
}
