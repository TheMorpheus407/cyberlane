import { bankFoundations } from "./world/buildings/foundations.ts";
import { buildingStreets } from "./world/buildings/streets.ts";
import { coverPlanting } from "./world/plates/cover.ts";
import { paintedLibrary } from "./world/plates/library.ts";
import { paintedScenery } from "./world/plates/scenery.ts";
import { KitVisibility, type ReducedBatch } from "./world/kitVisibility.ts";
import { kitNearField } from "./world/kitNearField.ts";
import { mergeOutlinePieces, type OutlinePiece } from "./world/kitOutlines.ts";
import { spatialCells } from "./world/spatialCells.ts";
// The map drawn from the world kit (art/world/kit): the plan of worldPlan.ts turned into one instanced draw per part
// and mesh (plus its ink outline), with the kit shader of worldShaders.ts: toon light, the drawn fog, and the pixel
// clips by the walkable field that make the visible edge of floor, wall and roof the contour of the map data.
//
// Parts are loaded once per page and shared; a part that cannot be loaded is replaced by its nearest relative
// (a 4 m wall by the 2 m one stretched, a missing floor by the lane floor) and said once in the console; without
// the parts a map needs (a block edge and a floor) the game keeps the graybox map.
import type { WorldQuality } from "./render/quality.ts";
import { rainGrain } from "./world/rainFilm.ts";
import { bollardColorRgb, buildLaneReflections, SIGN_GLOW_RGB, windowReflections } from "./world/windowReflections.ts";
import { lightScreens } from "./world/lightScreens.ts";
import { streetLamps } from "./world/streetLamps.ts";
import { exchangePaint } from "./world/exchangePaint.ts";
import { nodeHexRings } from "./world/nodeHalo.ts";
import { filteredStock } from "./world/filteredStock.ts";
import { streetDressing } from "./world/streetDressing.ts";
import { openDrop } from "./world/drawnGround.ts";
import { exchangeGuides } from "./world/exchangeGuides.ts";
import { exchangeLights } from "./world/exchangeLights.ts";
import { actorRimUniforms } from "./render/actorRim.ts";
import { OPTICS_LAYER } from "./render/streetOptics.ts";
import { OccluderGrid } from "./render/occlusionCull.ts";
import { accessCovers } from "./world/accessCovers.ts";
import { accessPlan } from "./world/accessPlan.ts";
import { buildWorldAtmosphere } from "./world/atmosphere.ts";
import { streamTexture } from "./world/streamTexture.ts";
import { shopInteriors } from "./world/shopInteriors.ts";
import { lightBake } from "./world/lightBake.ts";
import { roadLettering } from "./world/lettering.ts";
import { hasKitModel, selfLitKit } from "./world/kitDelivery.ts";
import { modelTier } from "./world/modelTier.ts";
import { enamelPlan } from "./world/enamelPlan.ts";
import { markings } from "./world/markings.ts";
import { streetPlan } from "./world/streetPlan.ts";
import { surfaceTexture } from "./world/surfaces.ts";
import { fixturePlan } from "./world/fixtures.ts";
import { yardSurfaces } from "./world/yardSurfaces.ts";
import * as THREE from "three";
import { kitPart } from "./world/kit.ts";
import type { DrawablePart, KitLibrary } from "./world/kit.ts";
import type { MapData } from "@cyberlane/protocol";
import { createKitMaterial, createKitOutlineMaterial, worldUniforms } from "./worldShaders.ts";
import type { KitClip } from "./worldShaders.ts";
import type { FloorKind, KitDims, Placement, WorldPlan } from "./worldPlan.ts";
import { FIELD_RANGE, FLOOR_KINDS, fieldBytes, planWorld } from "./worldPlan.ts";
import { walkField } from "./world/fields.ts";
import { southOverlook } from "./world/overlook.ts";
import { WET_DEPTH, WET_STEP, wetnessMap } from "./world/wetness.ts";
export * from "./world/kit.ts";

const CHUNK = 64;
const DENSE_PART = 20000;
const DENSE_CHUNK = 12;

function layerClip(p: Placement): KitClip {
  if (p.layer === "floor") return "floor";
  if (p.layer === "roof") return "roof";
  if (p.layer === "wall") return "wall";
  if (p.part === "cover_grass_1m") return "grass";
  return "none";
}

const FLOOR_LIT = new Set(["ground_lane_4m", "ground_alley_4m", "ground_trench_4m", "ground_base_4m", "camp_pad", "curb_2m", "trench_edge_2m"]);

export interface WorldView {
  group: THREE.Group;
  plan: WorldPlan;
  /** Conservative static AABBs of CORE_CUTAWAY scenery for exact CoreOcclusion culling. */
  occluders: OccluderGrid;
  /** Instanced draws, instances and triangles (the smoke run's report). */
  stats: { draws: number; instances: number; triangles: number; planMs: number; buildMs: number; standIns: string[] };
  update(focusX: number, focusZ: number, milliseconds: number, eye?: THREE.Camera): void;
  complete(library: KitLibrary): void;
  dispose(): void;
}

export interface WorldViewOptions {
  /** Draw the ink outline (off on a software renderer). */
  outlines: boolean;
  scenery?: boolean;
  detail?: WorldQuality;
  streaming?: boolean;
  objectiveRadius?: Record<string, number>;
}

/** The walkable field and the floor-kind field as the textures the kit shader samples. */
function fieldTextures(plan: WorldPlan): { walk: THREE.DataTexture; kind: THREE.DataTexture } {
  const w = plan.walk;
  const walk = new THREE.DataTexture(fieldBytes(w), w.cols, w.rows, THREE.RedFormat, THREE.UnsignedByteType);
  walk.magFilter = THREE.LinearFilter;
  walk.minFilter = THREE.LinearFilter;
  walk.unpackAlignment = 1;
  walk.needsUpdate = true;
  const k0 = plan.kinds.lane;
  const rgba = new Uint8Array(k0.cols * k0.rows * 4);
  FLOOR_KINDS.forEach((k, c) => {
    const b = fieldBytes(plan.kinds[k]);
    for (let i = 0; i < b.length; i++) rgba[i * 4 + c] = b[i];
  });
  const kind = new THREE.DataTexture(rgba, k0.cols, k0.rows, THREE.RGBAFormat, THREE.UnsignedByteType);
  kind.magFilter = THREE.LinearFilter;
  kind.minFilter = THREE.LinearFilter;
  kind.needsUpdate = true;
  return { walk, kind };
}

/** Where water stands on the map's walkable ground (see wetness.ts), as the texture the road shader samples. */
function wetnessTexture(map: MapData): THREE.DataTexture {
  const wet = wetnessMap(walkField(map, WET_STEP, WET_DEPTH));
  const texture = new THREE.DataTexture(wet.bytes, wet.cols, wet.rows, THREE.RGBAFormat, THREE.UnsignedByteType);
  texture.magFilter = THREE.LinearFilter;
  texture.minFilter = THREE.LinearFilter;
  texture.needsUpdate = true;
  return texture;
}

export function buildWorldView(map: MapData, lib: KitLibrary<DrawablePart>, opts: WorldViewOptions): WorldView | null {
  if (!kitPart(lib, "ground_lane_4m")) return null;
  const t0 = performance.now();
  const kitDims: Record<string, KitDims> = {};
  for (const [name, e] of Object.entries(lib.table)) if (opts.streaming || !hasKitModel(name) || kitPart(lib, name)) kitDims[name] = e;
  const plan = planWorld(map, { kit: kitDims, scenery: opts.scenery, objectiveRadius: opts.objectiveRadius });
  const t1 = performance.now();
  const { walk, kind } = fieldTextures(plan);
  worldUniforms.walkMap.value = walk;
  worldUniforms.walkRange.value = FIELD_RANGE;
  worldUniforms.kindMap.value = kind;
  const wet = opts.detail === "low" ? null : wetnessTexture(map);
  worldUniforms.wetMap.value = wet;

  const group = new THREE.Group();
  group.name = "world-kit";
  const library = paintedLibrary(map);
  const quality = opts.detail ?? "medium";
  const yards = opts.scenery === false ? null : yardSurfaces(map,quality==="low");
  if (yards) group.add(yards.group);
  const planting = opts.scenery !== false && map.cover.length ? coverPlanting(map,quality) : null;
  if (planting) group.add(planting.mesh);
  const dressing = opts.scenery === false ? null : streetDressing(map, plan, kitDims);
  const streetscape = dressing?.streetscape ?? [];
  const lowerCity = dressing?.lowerCity ?? [];
  const architecture = buildingStreets(opts.scenery === false ? [] : [...streetscape, ...lowerCity], quality);
  group.add(architecture.group);
  const bakedLight = lightBake(map.width, map.height, plan.placements.filter(p => p.layer !== "scenery"),
    kitDims, streetscape);
  const fixtures = fixturePlan(plan.placements);
  const overlook = southOverlook(map);
  const lanternSites = dressing?.lanterns ?? [];
  const lanterns = streetLamps(lanternSites, modelTier(quality));
  group.add(lanterns.group);
  const guideSites = opts.scenery === false ? [] : exchangeGuides(plan.placements);
  const guides = exchangeLights(guideSites);
  group.add(guides.group);
  const streetSigns = dressing?.signs ?? [];
  const lamps = windowReflections(map.width,map.height,fixtures,streetscape,lanternSites,guideSites,lightScreens(plan.placements,kitDims,streetscape,map.cover));
  const reflections = lamps.texture;
  actorRimUniforms.streetLight.value = reflections;
  actorRimUniforms.streetSpan.value.set(map.width, map.height);
  const laneReflections = map.id === "backstreet"
    ? buildLaneReflections(map.width, map.height, fixtures, streetscape, lanternSites, streetSigns, map.cover)
    : null;
  const foundations = bankFoundations(dressing?.footed ?? [],map.width,map.height,quality,overlook,openDrop(map));
  group.add(foundations.mesh);
  const painting = paintedScenery(map, opts.scenery === false ? [] : library.tiles, streetscape, quality,
    bakedLight, reflections, architecture.loadedKinds);
  group.add(painting.group);
  const grain = rainGrain();
  const plaza = streamTexture(new URL("../../../../art/world/gen/finishes/exchange-court.webp",import.meta.url).href,"#1a3548");
  const berth = streamTexture(new URL("../../../../art/world/gen/finishes/berth.webp",import.meta.url).href,"#303b4c");
  const interiors = opts.detail === "low" ? null : shopInteriors();
  const spawns = map.bases.flatMap(b => b.spawns.map(p => new THREE.Vector2(p.x,p.y)));
  const courts = map.bases.map(b => new THREE.Vector3(b.x, b.y, b.r));
  const streets = streetPlan(map, plan.placements);
  const coverSites = accessPlan(map, streets, plan.walk);
  const covers = accessCovers(coverSites, reflections);
  group.add(covers.group);
  const atmosphere = opts.scenery === false
    ? null
    : buildWorldAtmosphere(map, quality, lanternSites, streetSigns, coverSites, reflections);
  if (atmosphere) group.add(atmosphere.group);
  const enamel = enamelPlan(streets,plan.walk);
  const marks = markings(map.width,map.height,enamel.marks);
  const enamelledCourt = exchangePaint(enamel.marks);
  group.add(enamelledCourt.mesh);
  const nodeRings = nodeHexRings(map);
  group.add(nodeRings.mesh);
  const lettering = roadLettering(enamel.labels);
  group.add(lettering.mesh);
  const textures: THREE.Texture[] = [marks, bakedLight, reflections, grain, plaza, berth];
  if (interiors) textures.push(...interiors.textures);
  if (laneReflections) textures.push(laneReflections);
  const surfaces = new Map<string, THREE.Texture>();
  const groups = new Map<string, Placement[]>();
  const streetStock = filteredStock(plan.placements, streetscape, kitDims);
  for (const p of [...plan.placements, ...streetSigns]) {
    if (p.layer === "scenery" && !streetStock.has(p) && !streetSigns.includes(p)) continue;
    if (p.layer === "cover" || !hasKitModel(p.part)) continue;
    if (opts.scenery !== false && p.layer === "roof" && library.covers(p.x,p.y)) continue;
    const k = `${p.part}|${p.floor ?? ""}`;
    const list = groups.get(k);
    if (list) list.push(p);
    else groups.set(k, [p]);
  }
  const visibility = new KitVisibility(kitNearField());
  const occluders = new OccluderGrid(map.width, map.height);
  if (opts.scenery !== false) {
    for (const s of [...streetscape, ...lowerCity]) {
      const c = Math.abs(Math.cos(s.yaw));
      const sn = Math.abs(Math.sin(s.yaw));
      const halfX = (s.width * c + s.depth * sn) * 0.5 + 0.4;
      const halfZ = (s.width * sn + s.depth * c) * 0.5 + 0.4;
      occluders.addBox(s.x - halfX, s.bottom, s.y - halfZ, s.x + halfX, s.bottom + s.height + 0.4, s.y + halfZ);
    }
    for (const l of lanternSites) {
      const c = Math.abs(Math.cos(l.yaw));
      const sn = Math.abs(Math.sin(l.yaw));
      const halfX = (l.width * c + l.depth * sn) * 0.5 + 0.35;
      const halfZ = (l.width * sn + l.depth * c) * 0.5 + 0.35;
      occluders.addBox(l.x - halfX, l.bottom, l.y - halfZ, l.x + halfX, l.bottom + l.height + 0.35, l.y + halfZ);
    }
    for (const o of map.objectives) {
      if (o.type !== "relay" && o.type !== "wrecker") continue;
      const half = (o.type === "relay" ? 2.48 : 3.45) * 0.6;
      occluders.addBox(o.x - half, 0, o.y - half, o.x + half, 0.5, o.y + half);
    }
  }
  const tmpOccBox = new THREE.Box3();
  const materials: THREE.Material[] = [];
  const outlineMaterialCache = new Map<string, THREE.ShaderMaterial>();
  const mergedOutlineGeos: THREE.BufferGeometry[] = [];
  interface PendingOutlineBucket {
    material: THREE.ShaderMaterial;
    renderOrder: number;
    pieces: OutlinePiece[];
  }
  const pendingOutlines = new Map<string, PendingOutlineBucket>();
  const getOutlineMaterial = (clip: KitClip, holes: boolean): THREE.ShaderMaterial => {
    const k = `${clip}|${holes ? 1 : 0}`;
    let mat = outlineMaterialCache.get(k);
    if (!mat) {
      mat = createKitOutlineMaterial(clip, holes);
      outlineMaterialCache.set(k, mat);
      materials.push(mat);
    }
    return mat;
  };
  const stats = { draws: 0, instances: 0, triangles: 0, planMs: t1 - t0, buildMs: 0, standIns: [] as string[] };
  const m = new THREE.Matrix4();
  const q = new THREE.Quaternion();
  const up = new THREE.Vector3(0, 1, 0);
  const pos = new THREE.Vector3();
  const scl = new THREE.Vector3();
  function addPart(library: KitLibrary<DrawablePart>, key: string, list: Placement[]): void {
    const part = key.split("|")[0];
    const tpl = kitPart(library, part);
    if (!tpl || (tpl.name !== part && !library.missing.includes(part))) return;
    groups.delete(key);
    const standIn = `${part} -> ${tpl.name}`;
    if (tpl.name !== part && !stats.standIns.includes(standIn)) stats.standIns.push(standIn);
    const first = list[0];
    const clip = layerClip(first);
    const kindIndex = first.floor ? FLOOR_KINDS.indexOf(first.floor as FloorKind) : undefined;
    const lightGroup = part === "roof_4m" ? "roof" : FLOOR_LIT.has(part) ? "floor" : null;
    // A stand-in keeps the placement's size: a wall_2m standing in for a wall_4m is stretched to the same length.
    const stretch = tpl.name !== part ? (lib.table[part]?.dims[0] ?? 1) / Math.max(0.01, tpl.entry.dims[0]) : 1;
    // Instances in tiles of CHUNK metres: a tile whose bounds are outside the view is not drawn (the game camera sees
    // about 45 x 30 m of a 240 x 150 m map), so the GPU only gets the parts near the camera.
    // A part at the generator's full mesh has hundreds of thousands of triangles: its tiles are small, so that only
    // the instances in the picture are drawn (District places 1,495 kerbs).
    const triangles = tpl.meshes.reduce((n, mesh) => n + (mesh.geometry.index?.count ?? mesh.geometry.getAttribute("position").count) / 3, 0);
    const chunks = spatialCells(list, triangles > DENSE_PART ? DENSE_CHUNK : CHUNK);
    const stock = first.floor ?? (clip === "roof" ? "roof" : part === "camp_pad" ? "trench" : undefined);
    const buildLane = map.id === "backstreet" && first.floor === "lane";
    const buildAlley = map.id === "backstreet" && first.floor === "alley";
    let surface = stock ? surfaces.get(stock) : undefined;
    if (stock && !surface) {
      surface = surfaceTexture(stock, opts.detail === "low");
      if (buildLane) surface.wrapS = surface.wrapT = THREE.MirroredRepeatWrapping;
      surfaces.set(stock, surface);
      textures.push(surface);
    }
    const rail = part === "wall_2m" || part === "wall_4m";
    const solidBarrier = part === "wall_2m" || part === "wall_4m" || part === "wall_corner_in" || part === "wall_corner_out" || part === "wall_end";
    const isSign = part.startsWith("sign_");
    const isSelfLit = selfLitKit.has(part);
    const isSkyline = part.startsWith("skyline_tower_");
    const isSelfTint = part === "street_bollard_lamp";
    const signRgb = isSign ? SIGN_GLOW_RGB[part] : undefined;
    const signGlow = signRgb ? new THREE.Color(signRgb[0] / 255, signRgb[1] / 255, signRgb[2] / 255) : null;
    const holes = !isSkyline && (clip === "wall" || clip === "roof" || isSign || first.layer === "scenery"
      || solidBarrier || part === "frontage_rail_4m" || part === "service_fence_2m"
      || part === "curb_2m" || part === "shop_terminal" || part === "respawn_cradle" || part === "camp_scrap_heap");
    const lamp = new THREE.Color();
    if (rail && tpl.meshes.length) lamps.lightRail(list,tpl.name,stretch);
    if (isSign && tpl.meshes.length) lamps.lightSigns(list,part);
    if (isSelfLit && tpl.meshes.length) lamps.lightSelfLit(list,part);
    const selfPower = part === "street_bollard_lamp" ? 2.15
      : part === "street_lamp_neon" ? 2.15
      : part === "vending_glow" ? 2.10
      : part === "neon_signboard" ? 2.10
      : part === "street_bike" ? 1.95
      : part === "street_holdfast_booth" ? 1.9
      : part === "hero_bao_front" ? 2.68
      : part === "hero_sirene_front" ? 2.62
      : part === "hero_kestrel_holo" ? 1.9
      : part === "hero_bao_annex" ? 2.68
      : part === "hero_everrest_front" ? 2.68
      : part === "hero_opaline_front" ? 1.7
      : part === "hero_higgsfield_front" ? 2.4
      : part === "hero_gloss_front" ? 2.68
      : part === "hero_longwave_front" ? 2.68
      : part === "hero_overvolt_kiosk" ? 2.25
      : part === "base_shop_bay" ? 2.20
      : 2.55;
    const interior = interiors?.byPart.get(part) ?? null;
    for (const mesh of tpl.meshes) {
      const geometry = mesh.geometry;
      if (holes && !geometry.boundingBox) geometry.computeBoundingBox();
      const localBox = holes ? geometry.boundingBox : null;
      const mat = createKitMaterial({
        yards: first.floor==="trench" || first.floor==="alley" || part==="camp_pad" ? yards : null,
        base: mesh.base,
        surface, marks, rail, solidBarrier, signGlow, bakedLight,
        reflections: (buildLane || buildAlley) && laneReflections ? laneReflections : reflections,
        rainGrain: grain, detail: opts.detail, buildLane, buildAlley,
        selfLit: mesh.emissive ? {
          map: mesh.emissive,
          power: selfPower,
          tint: isSelfTint,
        } : null,
        interior,
        finish: mesh.finish,
        relief: mesh.relief,
        clip,
        kind: kindIndex,
        plaza: kindIndex === 3 ? { texture: plaza, courts, berth, spawns } : undefined,
        lightGroup,
        led: !isSign && !isSelfLit && mesh.led ? { map: mesh.led, color: new THREE.Color(0xdcefff) } : null,
        holes,
        side: isSign || part === "cover_grass_1m" ? THREE.DoubleSide : THREE.FrontSide,
      });
      materials.push(mat);
      const om = tpl.entry.outline && opts.outlines && !rail && !mesh.finish ? getOutlineMaterial(clip, holes) : null;
      const order = clip === "floor" ? -2 : (isSign || isSelfLit) ? 3.2 : holes ? 3 : 0;
      for (const chunk of chunks) {
        const inst = new THREE.InstancedMesh(geometry, mat, chunk.length);
        inst.name = part;
        // Only reflect real lit architecture, glowing signs, self-lit curb fixtures, and solid walls —
        // keep thin railings (`frontage_rail_4m`, `service_fence_2m`) and low curbs (`curb_2m`) out of the planar mirror
        // so white vertical rail pickets and jagged curb shelves never project across the wet road.
        const mirrored = solidBarrier || isSign || isSelfLit || part === "shop_terminal";
        // A part with a mesh for the passes shows its full mesh in the picture only (kitVisibility.ts).
        if (mesh.passes) inst.userData.pictureOnly = true;
        else if (mirrored) inst.layers.enable(OPTICS_LAYER);
        const outlineMats: THREE.Matrix4[] | null = om ? [] : null;
        chunk.forEach((p, i) => {
          q.setFromAxisAngle(up, p.yaw);
          pos.set(p.x, p.elev, p.y);
          // Tight tangent weld on curved wall castings closes Relay & pit miter seams into solid continuous barricades,
          // without widening tiny tucked corner-bevel caps (p.sx < 0.22) past their square corner posts.
          const weld = part === "wall_2m" ? (p.sx < 0.22 ? 1 : p.sx < 0.85 ? 1.18 : 1.08) : part === "wall_4m" ? 1.03 : 1;
          scl.set(p.sx * stretch * weld, p.sy, p.sz);
          m.compose(pos, q, scl);
          inst.setMatrixAt(i, m);
          if (outlineMats) outlineMats.push(m.clone());
          if (localBox) {
            tmpOccBox.copy(localBox).applyMatrix4(m);
            occluders.addBox(
              tmpOccBox.min.x - 0.25, tmpOccBox.min.y, tmpOccBox.min.z - 0.25,
              tmpOccBox.max.x + 0.25, tmpOccBox.max.y + 0.25, tmpOccBox.max.z + 0.25,
            );
          }
          if (rail) {
            const fixture = fixtures.get(p);
            inst.setColorAt(i, lamp.setRGB(fixture ? 1 : 0, fixture === "blue" ? 1 : 0, 0));
          } else if (isSelfTint) {
            const [r, g, b] = bollardColorRgb(p.x, p.y);
            inst.setColorAt(i, lamp.setRGB(r / 255, g / 255, b / 255));
          }
        });
        inst.instanceMatrix.needsUpdate = true;
        inst.computeBoundingSphere();
        inst.matrixAutoUpdate = false;
        // Floors under everything (-2), ground rings (<=2), foreground walls/roofs (3), signs/buildings (3.2) for smooth cutaway.
        inst.renderOrder = order;
        group.add(inst);
        stats.draws++;
        stats.instances += chunk.length;
        stats.triangles += ((geometry.index?.count ?? geometry.getAttribute("position").count) / 3) * chunk.length;
        const twin = (shape: THREE.BufferGeometry): THREE.InstancedMesh => {
          const copy = new THREE.InstancedMesh(shape, mat, chunk.length);
          copy.name = part;
          copy.instanceMatrix = inst.instanceMatrix;
          copy.instanceColor = inst.instanceColor;
          copy.boundingSphere = inst.boundingSphere;
          copy.matrixAutoUpdate = false;
          copy.renderOrder = inst.renderOrder;
          group.add(copy);
          stats.draws++;
          return copy;
        };
        const reduced: ReducedBatch = {};
        if (mesh.passes) {
          reduced.passes = twin(mesh.passes);
          // Not in the picture (layer 0); the shadow pass takes it up itself, the mirror by its layer.
          reduced.passes.layers.disable(0);
          if (mirrored) reduced.passes.layers.enable(OPTICS_LAYER);
          if (mesh.far) {
            reduced.far = twin(mesh.far);
            reduced.far.userData.pictureOnly = true;
          }
        }
        visibility.add(inst, reduced);
        if (om && outlineMats) {
          const cx = Math.floor(chunk[0].x / CHUNK);
          const cy = Math.floor(chunk[0].y / CHUNK);
          const bk = `${clip}|${holes ? 1 : 0}|${order}|${cx},${cy}`;
          let bucket = pendingOutlines.get(bk);
          if (!bucket) {
            bucket = { material: om, renderOrder: order, pieces: [] };
            pendingOutlines.set(bk, bucket);
          }
          // Every instance's vertices are baked into the tile's outline: a part at the generator's full mesh gives its
          // reduced mesh, whose silhouette is the same to within millimetres.
          bucket.pieces.push({ geometry: mesh.passes ?? geometry, matrices: outlineMats });
        }
      }
    }
  }
  // The world never moves: once placed, a part's matrices are final. Parts that arrive later (streaming) are frozen the same way.
  function addParts(library: KitLibrary<DrawablePart>): void {
    const previous = stats.draws;
    for (const [key, list] of groups) addPart(library, key, list);
    for (const bucket of pendingOutlines.values()) {
      const merged = mergeOutlinePieces(bucket.pieces);
      if (!merged) continue;
      mergedOutlineGeos.push(merged);
      const mesh = new THREE.Mesh(merged, bucket.material);
      mesh.renderOrder = bucket.renderOrder;
      mesh.matrixAutoUpdate = false;
      mesh.matrixWorldAutoUpdate = false;
      group.add(mesh);
      visibility.addMesh(mesh);
      stats.draws++;
    }
    pendingOutlines.clear();
    if (previous === stats.draws) return;
    group.updateMatrixWorld(true);
    group.traverse(obj => { obj.matrixAutoUpdate = false; obj.matrixWorldAutoUpdate = false; });
  }
  addParts(lib);
  stats.buildMs = performance.now() - t0;
  return {
    group,
    plan,
    occluders,
    stats,
    update(x, z, milliseconds, eye) {
      visibility.update(eye);
      planting?.update(milliseconds, eye);
      foundations.update(eye);
      lanterns.update(eye);
      guides.update(eye);
      painting.update(x, z, milliseconds, eye);
      architecture.update(x, z, milliseconds, eye);
      atmosphere?.update(x, z, milliseconds / 1000, eye);
      lamps.update(architecture.loadedKinds, milliseconds, lanterns.ready, guides.ready);
    },
    complete: addParts,
    dispose() {
      if (actorRimUniforms.streetLight.value === reflections) actorRimUniforms.streetLight.value = null;
      for (const mat of materials) mat.dispose();
      for (const geo of mergedOutlineGeos) geo.dispose();
      painting.dispose();
      foundations.dispose();
      planting?.dispose();
      yards?.dispose();
      architecture.dispose();
      atmosphere?.dispose();
      lanterns.dispose();
      guides.dispose();
      covers.dispose();
      enamelledCourt.dispose();
      nodeRings.dispose();
      lettering.dispose();
      for (const texture of textures) texture.dispose();
      for (const child of group.children) if (child instanceof THREE.InstancedMesh) child.dispose();
      walk.dispose();
      kind.dispose();
      if (worldUniforms.walkMap.value === walk) worldUniforms.walkMap.value = null;
      if (worldUniforms.kindMap.value === kind) worldUniforms.kindMap.value = null;
      if (worldUniforms.wetMap.value === wet) worldUniforms.wetMap.value = null;
      wet?.dispose();
    },
  };
}
