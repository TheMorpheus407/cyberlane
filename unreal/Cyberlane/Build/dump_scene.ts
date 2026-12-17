// Writes the world around a camera focus as a scene file for the Unreal client (ACyberlaneGameMode), from the same
// pure layout code the browser client builds its world with (inventory(): worldPlan + streetDressing), without a
// browser:   node unreal/Cyberlane/Build/dump_scene.ts <out dir> [focusX focusY distance radius aspect look.json]
// The look file (environment, material parameters, console variables: unreal/Cyberlane/Build/scenes/night.json) is merged in as it is.
// Output: <out>/scene.json (meshes with three.js world matrices, lamps as lights, rigged models' places, camera, environment),
//         <out>/models/<key>.glb (links to the delivered files, plus the ground cut along the kerb walls, Build/ground_cut.ts).
import { existsSync, mkdirSync, readFileSync, rmSync, symlinkSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { buildGrid } from "@cyberlane/sim";
import { CAMERA } from "../../../packages/client/src/game/camera.ts";
import { inventory, type Install } from "../../../packages/client/src/game/world/groundAudit/inventory.ts";
import { openDrop } from "../../../packages/client/src/game/world/drawnGround.ts";
import { ROOF_Y } from "../../../packages/client/src/game/world/fields.ts";
import { cityLevels } from "../../../packages/client/src/game/world/buildings/lowerCity.ts";
import { baseDropFloor, OVERLOOK_UNDERCUT, overlookNorth, southOverlook } from "../../../packages/client/src/game/world/overlook.ts";
import { cutLevel, glb, type Level, type Material, type Mesh, plane, skirts, wallField } from "./ground_cut.ts";
import { streetLife } from "./street_life.ts";

const repo = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");
const json = <T>(path: string): T => JSON.parse(readFileSync(join(repo, path), "utf8")) as T;
const [out, fx = "11", fy = "52", dist = String(CAMERA.zoomDefault), radius = "80", aspect = String(3428 / 1624), lookFile = "unreal/Cyberlane/Build/scenes/night.json", mapArg = "district"] = process.argv.slice(2);
const focus = { x: Number(fx), y: Number(fy) };

type Vec3 = [number, number, number];
interface Bounds { min: Vec3; max: Vec3; skinned: boolean; triangles: number }

/** Bounds of a GLB in scene space from its accessors' min/max, node transforms applied (translation and scale). */
function glbBounds(path: string): Bounds {
  const file = readFileSync(path);
  const g = JSON.parse(file.toString("utf8", 20, 20 + file.readUInt32LE(12)));
  const min: Vec3 = [Infinity, Infinity, Infinity], max: Vec3 = [-Infinity, -Infinity, -Infinity];
  let triangles = 0;
  const visit = (i: number, t: Vec3, s: Vec3): void => {
    const n = g.nodes[i];
    const ns: Vec3 = n.scale ?? [1, 1, 1], nt: Vec3 = n.translation ?? [0, 0, 0];
    const ws: Vec3 = [s[0] * ns[0], s[1] * ns[1], s[2] * ns[2]];
    const wt: Vec3 = [t[0] + s[0] * nt[0], t[1] + s[1] * nt[1], t[2] + s[2] * nt[2]];
    if (n.mesh !== undefined) for (const p of g.meshes[n.mesh].primitives) {
      const a = g.accessors[p.attributes.POSITION];
      if (p.indices !== undefined) triangles += g.accessors[p.indices].count / 3;
      for (let k = 0; k < 3; k++) {
        const lo = wt[k] + ws[k] * a.min[k], hi = wt[k] + ws[k] * a.max[k];
        min[k] = Math.min(min[k], lo, hi);
        max[k] = Math.max(max[k], lo, hi);
      }
    }
    for (const c of n.children ?? []) visit(c, wt, ws);
  };
  for (const r of g.scenes[g.scene ?? 0].nodes) visit(r, [0, 0, 0], [1, 1, 1]);
  return { min, max, skinned: (g.skins ?? []).length > 0, triangles };
}

/** three.js world matrix (column-major) of an installed model: T(x, lift, y) * Ry(yaw) * S * T(-pivot), as placed.ts frame(). */
function matrix(install: Install, b: Bounds): number[] {
  let scale: Vec3, pivot: Vec3, lift: number;
  if (install.kind === "origin") {
    scale = [install.sx, install.sy, install.sz]; pivot = [0, 0, 0]; lift = install.elev;
  } else {
    const size = [0, 1, 2].map(k => Math.max(1e-6, b.max[k] - b.min[k]));
    pivot = [(b.min[0] + b.max[0]) / 2, b.min[1], (b.min[2] + b.max[2]) / 2];
    lift = install.bottom;
    if (install.kind === "fill") scale = [install.width / size[0], install.height / size[1], install.depth / size[2]];
    else { const s = Math.min(install.width / size[0], install.depth / size[2], install.height / size[1]); scale = [s, s, s]; }
  }
  const c = Math.cos(install.yaw), s = Math.sin(install.yaw);
  // Columns of Ry(yaw) * S; translation = position - (Ry*S) * pivot.
  const m = [c * scale[0], 0, -s * scale[0], 0, 0, scale[1], 0, 0, s * scale[2], 0, c * scale[2], 0];
  const px = m[0] * pivot[0] + m[4] * pivot[1] + m[8] * pivot[2];
  const py = m[1] * pivot[0] + m[5] * pivot[1] + m[9] * pivot[2];
  const pz = m[2] * pivot[0] + m[6] * pivot[1] + m[10] * pivot[2];
  return [...m, install.x - px, lift - py, install.y - pz, 1].map(v => Math.round(v * 1e5) / 1e5);
}

const mapId = mapArg;
const map = json<any>(`content/maps/${mapId}.json`);
const kit = Object.fromEntries(Object.entries(json<Record<string, any>>("art/world/world_table.json")).filter(([k]) => k !== "_doc"));
const balance = json<any>("content/balance.json");
const structures = json<Record<string, any>>("art/models/structures_table.json");
const objectiveRadius = { relay: balance.objectives.relay?.radius ?? 1.5, wrecker: balance.objectives.wrecker?.neutral?.radius ?? 2 };
const { objects, plan } = inventory({
  map, kit, structures, objectiveRadius,
  structureRadius: Object.fromEntries(Object.entries(balance.structures).flatMap(([k, v]: [string, any]) => (typeof v === "object" ? [[k, v.radius]] : []))),
});

rmSync(join(out, "models"), { recursive: true, force: true });
mkdirSync(join(out, "models"), { recursive: true });
const R = Number(radius);
const near = (x: number, y: number): boolean => Math.hypot(x - focus.x, y - focus.y) <= R;
const bounds = new Map<string, Bounds>();
const keys = new Map<string, string>();
// name and family: the layout's own words for the placement (inventory()), so that a fault seen in a picture of the
// map (Build/mapshot) names the rule that placed it; the game reads asset and matrix only.
const meshes: { asset: string; matrix: number[]; name?: string; family?: string }[] = [];
const lights: Record<string, unknown>[] = [];
const rigged: { name: string; matrix: number[] }[] = [];
const skipped: Record<string, number> = {};
const counts: Record<string, number> = {};
let triangles = 0;

// Lamps that are models in the world and lights in Unreal: where the light sits (fraction of the model's height)
// and what it emits. Colours are the kit's own: sodium amber and cobalt on the rails, cyan neon on the masts.
const LAMPS: Record<string, { at: number; color: Vec3; candela: number; range: number; alt?: Vec3; volumetric: number }> = {
  "quay-lantern": { at: 0.86, color: [1.0, 0.60, 0.26], candela: 520, range: 18, alt: [0.35, 0.62, 1.0], volumetric: 0.5 },
  "street_lamp_neon": { at: 0.9, color: [0.40, 0.85, 1.0], candela: 160, range: 16, volumetric: 0.25 },
  "street_bollard_lamp": { at: 0.85, color: [1.0, 0.68, 0.36], candela: 110, range: 8, volumetric: 0.4 },
  "inset-beacon": { at: 1.0, color: [0.3, 0.75, 1.0], candela: 20, range: 4, volumetric: 0.2 },
};

// The file a placement is drawn from: the generator's own delivery (`<part>-ultra.glb`) where one exists beside the
// file the layout names, else the best tier there is (the layout names a part or one of its reduced tiers).
// `camp_scrap_heap` stays on the 2.6 m stand-in in world_table.json so street layout and tests keep its reservation;
// the Unreal scene takes the generated street-kit bin and fits it into the camp's salvage alcove.
const TIERS = ["ultra", "high", "medium", "low"];
const MODEL_OVERRIDES: Record<string, string> = {
  "world/kit/camp_scrap_heap.glb": "world/gen/streetkit/camp_scrap_heap.glb",
};
function delivered(model: string): string {
  const base = MODEL_OVERRIDES[model] ?? model;
  const stem = base.replace(/\.glb$/, "").replace(/-(ultra|high|medium|low)$/, "");
  for (const tier of TIERS) if (existsSync(join(repo, "art", `${stem}-${tier}.glb`))) return `${stem}-${tier}.glb`;
  return base;
}

function fitInstall(o: { name: string; install: Install }): Install {
  if (o.name !== "camp_scrap_heap" || o.install.kind !== "origin") return o.install;
  // Turn the 1.77 x 1.41 m salvage bin to its 3/4 view (wire mesh + fork slots + angled orange panel facing the camp)
  // and nudge it slightly clear of the camp wall and B.hounds.1's quay lantern; companion scrap is added in dress_scene.py.
  const side = o.install.x < map.width / 2 ? 1 : -1;
  const yawDeg = side > 0 ? -60 : -68;
  const s = 1.08;
  return {
    ...o.install,
    x: o.install.x - 0.1 * side,
    y: o.install.y - 0.27,
    yaw: (yawDeg * Math.PI) / 180,
    sx: o.install.sx * s,
    sy: o.install.sy * s,
    sz: o.install.sz * s,
  };
}

let lampIndex = 0;
for (const o of objects) {
  if (!near(o.install.x, o.install.y)) continue;
  const model = delivered(o.model);
  const path = join(repo, "art", model);
  let b = bounds.get(model);
  if (!b) {
    try { b = glbBounds(path); } catch { skipped[`${model} (unreadable)`] = (skipped[`${model} (unreadable)`] ?? 0) + 1; continue; }
    bounds.set(model, b);
  }
  // A rigged model (the Holdfast structures) is not a static mesh: it is listed with its place, and the Figures
  // module stands the imported skeletal mesh there (Build/stage_scene.py names the asset and the clip).
  if (b.skinned) { rigged.push({ name: o.name, matrix: matrix(o.install, b) }); counts.rigged = (counts.rigged ?? 0) + 1; continue; }
  let key = keys.get(model);
  if (!key) {
    const parts = model.replace(/\.glb$/, "").split("/");
    key = `${parts[parts.length - 2]}_${parts[parts.length - 1]}`.replace(/[^A-Za-z0-9_]/g, "_");
    keys.set(model, key);
    symlinkSync(path, join(out, "models", `${key}.glb`));
  }
  const m = matrix(fitInstall(o), b);
  meshes.push({ asset: key, matrix: m, name: o.name, family: o.family });
  counts[o.family] = (counts[o.family] ?? 0) + 1;
  triangles += b.triangles;
  const lamp = LAMPS[o.name];
  if (lamp) {
    const h = b.min[1] + (b.max[1] - b.min[1]) * lamp.at;
    const cx = (b.min[0] + b.max[0]) / 2, cz = (b.min[2] + b.max[2]) / 2;
    const pos = [m[0] * cx + m[4] * h + m[8] * cz + m[12], m[1] * cx + m[5] * h + m[9] * cz + m[13] + 0.05, m[2] * cx + m[6] * h + m[10] * cz + m[14]];
    // A quay lantern keeps the colour the layout gave it (LampSite.tone), whichever lanterns are left out before it.
    const color = lamp.alt && (o.tone ?? lampIndex++ % 2) ? lamp.alt : lamp.color;
    lights.push({ kind: "point", pos: pos.map(v => Math.round(v * 1000) / 1000), color, candela: lamp.candela, range: lamp.range, sourceRadius: 0.1, shadows: lamp.candela >= 90, volumetric: lamp.volumetric });
  }
}

// The ground (Build/ground_cut.ts): the walkable floor at 0, the deck (inside the map, not walkable: the block tops)
// at 0.895, the lower city's gallery and street, each cut along its true edge. Floor and deck follow the contour the
// kerb walls stand on (the plan's simplified loops; World.md 5.2): the floor reaches under the walls, so that no gap
// opens at their feet, and the deck begins just behind the walls' fronts, above their bodies (0.85 m), as the
// browser's roof did (CLIP.roofMin). Where the deck is open (the drops beside the bases, District's opening over the
// promenade) and at the map's edge it ends 5 cm inside the quay castings that stand there. Every open edge gets a
// skirt down to the next level, and a dark plane lies under everything.
// The ground meshes are cut per map: District keeps the plain names its materials are assigned to
// (Build/make_ground.py), every other map carries its id.
const groundKey = (part: string): string => (mapId === "district" ? part : `${part}_${mapId}`);
const grid = buildGrid(map, []);
const FLOOR_REACH = 0.45;   // behind the wall line: under the walls' bodies (0.6 m deep), never beyond them
const DECK_FROM = 0.05;     // behind the wall line: the walls' fronts stand 2 to 7 cm in front of it
const TUCK = 0.05;          // into the castings at the map's edge and along the openings
const open = openDrop(map);
const overlook = southOverlook(map);
const dropFloors = map.bases.map((b: { x: number; y: number; r: number }) => baseDropFloor(map, b));
const outside = (x: number, z: number): number => Math.max(-x, x - map.width, -z, z - map.height);
const dropAt = (x: number, z: number): boolean => open(Math.min(map.width, Math.max(0, x)), Math.min(map.height, Math.max(0, z)));
const nearDrop = (x: number, z: number): boolean =>
  dropAt(x, z) || dropAt(x - TUCK, z) || dropAt(x + TUCK, z) || dropAt(x, z - TUCK) || dropAt(x, z + TUCK);
const wall = wallField(plan.loops);
const clip = (beyond: number): [number, number, number, number] =>
  [Math.max(-beyond, focus.x - R), Math.max(-beyond, focus.y - R), Math.min(map.width + beyond, focus.x + R), Math.min(map.height + beyond, focus.y + R)];
const levels: Level[] = [
  { name: groundKey("ground_floor"), y: 0, inside: (x, z) => outside(x, z) <= 0 && wall.at(x, z) < FLOOR_REACH, rect: clip(0), step: 0.125, texture: "art/world/gen/paving.webp", tile: 8, roughness: 0.3 },
  { name: groundKey("ground_deck"), y: ROOF_Y, inside: (x, z) => outside(x, z) <= TUCK && wall.at(x, z) > DECK_FROM && !nearDrop(x, z), rect: clip(TUCK), step: 0.125, texture: "art/world/gen/roof.webp", tile: 6, roughness: 0.55 },
  // Below the deck: the gallery around the city (into its outer castings), the promenade under District's opening
  // (reaching under the deck's edge) and the lower street under the drops beside the bases.
  { name: groundKey("ground_lower"), y: cityLevels.gallery, inside: (x, z) => {
    const out = outside(x, z);
    if (out > 0) return out <= cityLevels.galleryDepth + TUCK;
    if (overlook && x > overlook.west && x < overlook.east && z > overlookNorth(overlook, overlook.west) - OVERLOOK_UNDERCUT) return true;
    return dropFloors.some((f: { west: number; east: number; north: number; south: number }) => x >= f.west && x <= f.east && z >= f.north && z <= f.south);
  }, rect: clip(cityLevels.galleryDepth + TUCK), step: 0.25, texture: "art/world/gen/paving.webp", tile: 8, roughness: 0.3 },
  { name: groundKey("ground_street"), y: cityLevels.street, inside: (x, z) => outside(x, z) > cityLevels.galleryDepth, rect: clip(70), step: 0.5, texture: "art/world/gen/road.webp", tile: 8, roughness: 0.35 },
];
const UNDER = cityLevels.street - 0.6;
const groundFile = (name: string, mesh: Mesh, material: Material): void => {
  writeFileSync(join(out, "models", `${name}.glb`), glb(name, mesh, material));
  meshes.push({ asset: name, matrix: [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1] });
  counts[name] = mesh.indices.length / 3;
};
const cuts = levels.map(level => ({ level, ...cutLevel(level) }));
for (const { level, mesh } of cuts) {
  groundFile(level.name, mesh, { texture: readFileSync(join(repo, level.texture)), webp: level.texture.endsWith(".webp"), roughness: level.roughness });
}
const skirt = skirts(cuts, levels, UNDER, 5);
groundFile(groundKey("ground_skirt"), skirt.mesh, { texture: readFileSync(join(repo, "art/world/gen/finishes/service-concrete.webp")), webp: true, roughness: 0.6 });
// The night's background (0x06080d) as a surface: whatever gap is left shows this, not the sky.
groundFile(groundKey("ground_under"), plane(clip(80), UNDER, 8), { color: [0.002, 0.0025, 0.004, 1], roughness: 1 });
const ground = { wallSegments: wall.segments, skirtMetres: Math.round(skirt.metres) };

/** Run lengths over the grid's cells, alternating closed and open, starting closed (UCyberlaneWorldSubsystem reads them). */
function walkRuns(open: Uint8Array): number[] {
  const runs: number[] = [];
  let value = 0, count = 0;
  for (const cell of open) {
    if (cell === value) count++;
    else { runs.push(count); value = cell; count = 1; }
  }
  runs.push(count);
  return runs;
}
const d = Number(dist);
const scene = {
  source: { focus, distance: d, radius: R, objects: counts, sourceTriangles: triangles, skipped, ground },
  camera: { focusX: focus.x, focusY: focus.y, distance: d, aspect: Number(aspect) },
  map: { id: mapId, width: map.width, height: map.height, cell: grid.cell, cols: grid.cols, rows: grid.rows, walk: walkRuns(grid.open) },
  ...json<Record<string, unknown>>(lookFile),
  meshes, lights, rigged,
  // Grates, steam vents, kitchen flues, sign auras and the traffic below, over the whole map (Build/street_life.ts).
  streetLife: streetLife(map, kit, objectiveRadius),
};
const lightScale = Number((scene as Record<string, unknown>).lightScale ?? 1);
for (const l of lights) l.candela = (l.candela as number) * lightScale;
writeFileSync(join(out, "scene.json"), JSON.stringify(scene));
console.log(JSON.stringify({ ...scene.source, assets: keys.size + cuts.length + 2, placements: meshes.length, lights: lights.length }, null, 1));
