// The ten Operative figures in the match: GLB models on the shared skeleton with their 15 clips
// (art/models/operatives), drawn with the toon shading, team light, spring bones and helper bones of the proof scene
// the figures were built in. Clip choice is figureAnim.ts; this file loads, prepares, instances
// and poses.
//
// Loading: a figure is fetched only when a seat of the match plays it, once per page (templates are kept for the
// next match), and shared by every instance: geometry, smoothed normals, textures and clips are the template's; an
// instance owns its skeleton, mixer, materials (team colour, light power) and springs. A figure that fails to load
// stays a placeholder body; the failure is said once in the console and the match goes on.
import * as THREE from "three";
import { markSelfSurface, occludedSelf } from "./selfSilhouette.ts";
import type { GLTF } from "three/examples/jsm/loaders/GLTFLoader.js";
import { MeshoptSimplifier } from "three/examples/jsm/libs/meshopt_simplifier.module.js";
import { clone as cloneSkinned } from "three/examples/jsm/utils/SkeletonUtils.js";
import type { FigureId } from "@cyberlane/protocol";
import type { AttackClip, ClipName, ClipTable, DashAnticipationConfig, FigureState } from "./figureAnim.ts";
import { ClipDirector, HALO_DASH_ANTICIPATION, OMA_DASH_ANTICIPATION, withClipDurations } from "./figureAnim.ts";
import { basicAttackSyncFor } from "./basicAttackSync.ts";
import { enableActorLayer, unregisterActorMesh } from "./render/actorRim.ts";
import {
  createFigureMaterial,
  createFigureOutlineMaterial,
  createHeroDepthRimUniforms,
  createHeroFigureMaterial,
  createHeroOutlineMaterial,
  inferMaterialKind,
  NEUTRAL_ORM_TEX,
  resolveHeroFaceSlot,
  ZERO_LED_TEX,
  type FigureMaterialKind,
  type HeroDepthRimUniforms,
} from "./figureShader.ts";
import { factorOrmTexture } from "./world/materialLayer.ts";
import { matchFigureLighting, syncMatchLightingFromToon } from "./figureLighting.ts";
import { loadHeroMaps, type HeroMapBundle } from "./heroMaps.ts";
import { heroRenderConfigFor, resolveHeroPartStyle, type HeroRenderConfig } from "./heroRenderConfig.ts";
import { enableHeroDepthLayer, unregisterHeroDepthMesh } from "./render/heroDepthPass.ts";
import { shareSkeletons } from "./sharedSkeletons.ts";
import { SpringChain } from "./spring.ts";
import type { SpringParams } from "./spring.ts";
import { chainColliderSpecs } from "./springColliders.ts";
import { blendHeadNormals, ledMaskTexture, outlineUniforms, smoothedNormals } from "./toon.ts";

/** Per-figure Team-LED core boost overrides (default 0.68). */
const LED_CORE: Readonly<Record<string, number>> = {
  opal: 0.24,
  halo: 0.24,
  afk: 0.30,
  magpie: 0.26,
  oma: 0.14,
  hush: 0.52,
  lux: 0.26,
};

/** Per-figure open-lane rim-light strength overrides (default 0). */
const LANE_RIM: Readonly<Record<string, number>> = {
  sudo: 1,
  lux: 0.18,
};

/** Figures whose high-res LED masks use standard box-averaged mipmaps instead of MaxPool mip dilation. */
const BOX_MIP_LED: ReadonlySet<string> = new Set(["magpie", "lux"]);

/** Per-figure outline-normal smoothing passes for non-head/non-cloth meshes (default 0). */
const OUTLINE_SMOOTH: Readonly<Record<string, number>> = {
  opal: 3,
  halo: 3,
  afk: 2,
  magpie: 2,
  oma: 2,
  hush: 2,
  lux: 3,
};

/** Per-figure incoming-hit recoil multipliers (default 1.0). */
const HIT_RECOIL_SCALE: Readonly<Record<string, number>> = {
  opal: 0.34,
  afk: 0.42,
  magpie: 0.42,
  oma: 0.12,
  hush: 0.45,
  lux: 0.34,
  // Her hit clip is sized for the match camera and carries the recoil.
  sudo: 0.5,
  // His too: the mic arm goes up in front of the face.
  halo: 0.5,
};

/** Per-figure pre-launch dash anticipation presets passed to `ClipDirector`. */
const DASH_ANTICIPATION: Readonly<Record<string, Readonly<Required<DashAnticipationConfig>>>> = {
  halo: HALO_DASH_ANTICIPATION,
  oma: OMA_DASH_ANTICIPATION,
};

/** Shared match-camera screen-space depth-rim uniform block for opted-in hero figures (updated by game.ts). */
export const matchHeroDepthRim: HeroDepthRimUniforms = createHeroDepthRimUniforms();

/** Figures that keep a black cel ink outline in open lane view with a separate occluded-only local silhouette pass. */
const OPEN_LANE_OUTLINE: ReadonlySet<string> = new Set(["opal", "afk", "magpie", "halo", "oma", "hush", "sudo", "lux"]);

export interface FigureSpec {
  label: string;
  glb: string;
  height: number;
  skullTop: number;
  barLift?: number;
  runSpeed: number;
  head: number[];
  headTop: number[];
  neck: number[];
  springChains: Record<string, SpringParams & { parent: string; bones: string[]; colliderBones?: string[] }>;
  colliders: [string, number[], number][];
  helpers?: string[];
  /** Lengths of clips whose authored length differs from the shared clip table (a longer idle loop). */
  clipDurations?: Partial<Record<ClipName, number>>;
  teamLight?: string;
}

export interface FigureTable {
  radius: number;
  clips: ClipTable;
  figures: Record<string, FigureSpec>;
}

export type GltfLoad = (url: string) => Promise<GLTF>;

export interface FigureLibraryOptions {
  table: FigureTable;
  /** URL of each figure's GLB; a figure without one stays a placeholder. */
  urls: Partial<Record<string, string>>;
  load: GltfLoad;
  /** Widest base texture and LED mask kept on the GPU (the atlases are 2048 wide). */
  textureMaxWidth?: number;
  /** One line per figure that could not be loaded (default console.warn). */
  warn?: (line: string) => void;
}

export interface MeshSlotSpec {
  base: THREE.Texture;
  led: THREE.Texture;
  orm: THREE.Texture;
  normal: THREE.Texture | null;
  kind: FigureMaterialKind;
  matName: string;
}

export interface FigureTemplate {
  id: string;
  spec: FigureSpec;
  heroConfig: HeroRenderConfig | null;
  heroMaps: HeroMapBundle | null;
  scene: THREE.Group;
  bodyName: string;
  base: Map<THREE.Mesh, THREE.Texture>;
  led: Map<THREE.Mesh, THREE.Texture>;
  slots: Map<THREE.Mesh, MeshSlotSpec[]>;
  /** The far version of each mesh: the same vertices with fewer triangles (LOD_SHARE of them). */
  lod: Map<THREE.Mesh, THREE.BufferGeometry>;
  /** Optional filtered outline-only geometry (shares vertex buffers; e.g. HALO coif outer silhouette only). */
  outlineGeo: Map<THREE.Mesh, { near: THREE.BufferGeometry; far: THREE.BufferGeometry }>;
  /** Triangles of the figure, near and far. */
  triangles: { near: number; far: number };
  clips: Map<string, THREE.AnimationClip>;
  attackVariants: Partial<Record<AttackClip, string[]>>;
  hitAdd: THREE.AnimationClip | null;
  /** Bytes of the GLB as fetched, and the milliseconds of fetching and of preparing it. */
  bytes: number;
  loadMs: number;
  prepMs: number;
}

type Entry = { state: "loading"; promise: Promise<FigureTemplate | null> } | { state: "ready"; tpl: FigureTemplate } | { state: "failed"; reason: string };

/** Upper-body bones the additive flinch may move (hips and legs keep what the base clip does). */
const UPPER = /^(spine|chest|upperChest|neck|head|left(Shoulder|UpperArm|LowerArm|Hand)|right(Shoulder|UpperArm|LowerArm|Hand))\.quaternion$/;

export class FigureLibrary {
  private readonly opts: FigureLibraryOptions;
  private readonly entries = new Map<string, Entry>();
  /** New figures get the ink outline (the game turns it off on a software renderer). */
  outlines = true;

  constructor(opts: FigureLibraryOptions) {
    this.opts = opts;
  }

  get table(): FigureTable {
    return this.opts.table;
  }

  /** Starts loading a figure (once); resolves with its template, or null if it cannot be had. */
  request(id: FigureId | string): Promise<FigureTemplate | null> {
    const e = this.entries.get(id);
    if (e?.state === "loading") return e.promise;
    if (e?.state === "ready") return Promise.resolve(e.tpl);
    if (e?.state === "failed") return Promise.resolve(null);
    const promise = this.loadOne(id);
    this.entries.set(id, { state: "loading", promise });
    return promise;
  }

  private async loadOne(id: string): Promise<FigureTemplate | null> {
    const spec = this.opts.table.figures[id];
    const url = this.opts.urls[id];
    const warn = this.opts.warn ?? ((l: string) => console.warn(l));
    try {
      if (!spec) throw new Error("not in the figure table");
      if (!url) throw new Error("no model file");
      const t0 = performance.now();
      const gltf = await this.opts.load(url);
      const t1 = performance.now();
      const tpl = await prepareTemplate(id, spec, gltf, this.opts.textureMaxWidth ?? 1024);
      tpl.loadMs = t1 - t0;
      tpl.prepMs = performance.now() - t1;
      tpl.bytes = gltfBytes(gltf);
      this.entries.set(id, { state: "ready", tpl });
      return tpl;
    } catch (err) {
      const reason = err instanceof Error ? err.message : String(err);
      this.entries.set(id, { state: "failed", reason });
      warn(`Operative figure "${id}" unavailable (${reason}); drawing the placeholder body`);
      return null;
    }
  }

  state(id: string): "idle" | "loading" | "ready" | "failed" {
    return this.entries.get(id)?.state ?? "idle";
  }

  template(id: string): FigureTemplate | null {
    const e = this.entries.get(id);
    return e?.state === "ready" ? e.tpl : null;
  }

  /** A new instance of a loaded figure, or null while it loads or if it failed. */
  create(id: string, team: number): FigureInstance | null {
    const tpl = this.template(id);
    if (!tpl) return null;
    const f = new FigureInstance(tpl, this.opts.table, new THREE.Color(team));
    f.setOutline(this.outlines);
    return f;
  }

  /** Load times and sizes of the figures loaded so far (the smoke run reports them). */
  report(): Record<string, { state: string; bytes?: number; loadMs?: number; prepMs?: number; reason?: string; triangles?: { near: number; far: number } }> {
    const out: Record<string, { state: string; bytes?: number; loadMs?: number; prepMs?: number; reason?: string; triangles?: { near: number; far: number } }> = {};
    for (const [id, e] of this.entries) {
      if (e.state === "ready") out[id] = { state: "ready", bytes: e.tpl.bytes, loadMs: Math.round(e.tpl.loadMs), prepMs: Math.round(e.tpl.prepMs), triangles: { ...e.tpl.triangles } };
      else if (e.state === "failed") out[id] = { state: "failed", reason: e.reason };
      else out[id] = { state: e.state };
    }
    return out;
  }
}

function gltfBytes(gltf: GLTF): number {
  const json = gltf.parser?.json as { buffers?: { byteLength?: number }[] } | undefined;
  return json?.buffers?.reduce((s, b) => s + (b.byteLength ?? 0), 0) ?? 0;
}

async function capTexture(tex: THREE.Texture, maxWidth: number): Promise<void> {
  const img = tex.image as ImageBitmap | HTMLImageElement | undefined;
  if (!img || img.width <= maxWidth || typeof createImageBitmap === "undefined") return;
  const k = maxWidth / img.width;
  const small = await createImageBitmap(img, { resizeWidth: maxWidth, resizeHeight: Math.max(1, Math.round(img.height * k)), resizeQuality: "high" });
  if ("close" in img && typeof img.close === "function") img.close();
  tex.image = small;
  tex.needsUpdate = true;
}

async function prepareTemplate(id: string, spec: FigureSpec, gltf: GLTF, maxWidth: number): Promise<FigureTemplate> {
  const scene = gltf.scene;
  scene.updateMatrixWorld(true);
  // The body is the largest skinned mesh (skinned props such as AFK's rig or SUDO's tail are skinned too).
  let body: THREE.SkinnedMesh | null = null;
  scene.traverse((o) => {
    const m = o as THREE.SkinnedMesh;
    if (m.isSkinnedMesh && (!body || m.geometry.getAttribute("position").count > body.geometry.getAttribute("position").count)) body = m;
  });
  const heroConfig = heroRenderConfigFor(id);
  const heroMaps = heroConfig ? await loadHeroMaps(heroConfig) : null;
  const tpl: FigureTemplate = {
    id,
    spec,
    heroConfig,
    heroMaps,
    scene,
    bodyName: (body as THREE.SkinnedMesh | null)?.name ?? "",
    base: new Map(),
    led: new Map(),
    slots: new Map(),
    clips: new Map(),
    attackVariants: {},
    hitAdd: null,
    lod: new Map(),
    outlineGeo: new Map(),
    triangles: { near: 0, far: 0 },
    bytes: 0,
    loadMs: 0,
    prepMs: 0,
  };
  const meshes: THREE.Mesh[] = [];
  scene.traverse((o) => {
    if ((o as THREE.Mesh).isMesh) meshes.push(o as THREE.Mesh);
  });
  const textures = new Set<THREE.Texture>();
  const ledCache = new Map<THREE.Texture, THREE.Texture>();
  for (const m of meshes) {
    const rawMats = Array.isArray(m.material) ? (m.material as THREE.MeshStandardMaterial[]) : [m.material as THREE.MeshStandardMaterial];
    const geo = m.geometry as THREE.BufferGeometry;
    const isBody = m === body;
    // Split glTF primitives (e.g. face/head skin separated from body) also need head ellipsoid normals.
    const hasHeadSkin = isBody || rawMats.some((mat) => {
      const k = inferMaterialKind(m.name, mat.name, isBody);
      return k === "face" || k === "skin" || (id === "lux" && mat.name.toLowerCase().includes("skin"));
    });
    if (!geo.getAttribute("normal")) geo.computeVertexNormals();
    // Body & head/face primitives: Taubin-smoothed normals + head blend; matte cloth meshes: gentle smoothing to prevent fold hairline speckles & ortho outline chatter!
    const isCloth = /(hoodie|skirt|croptop|shorts|stocking|sneaker)/i.test(m.name) || (id === "halo" && /jacket/i.test(m.name));
    const isOmaHair = id === "oma" && m.name.toLowerCase().includes("hair");
    const toonN = smoothedNormals(geo, hasHeadSkin ? 4 : isCloth || id === "lux" ? 3 : isOmaHair ? 2 : 0);
    if (hasHeadSkin) {
      const hc = new THREE.Vector3().fromArray(spec.head).add(new THREE.Vector3().fromArray(spec.headTop)).multiplyScalar(0.5);
      const hr = (spec.headTop[1] - spec.head[1]) * 0.5;
      blendHeadNormals(m, toonN, { center: hc, radii: new THREE.Vector3(hr * 0.78, hr * 1.05, hr * 0.85), neckY: spec.neck[1] });
    }
    geo.setAttribute("toonNormal", new THREE.BufferAttribute(toonN, 3));
    const outlineSmooth = isOmaHair ? 4 : (hasHeadSkin || isCloth ? 2 : (OUTLINE_SMOOTH[id] ?? 0));
    geo.setAttribute("outlineNormal", new THREE.BufferAttribute(smoothedNormals(geo, outlineSmooth), 3));

    const slotSpecs: MeshSlotSpec[] = [];
    for (const mat of rawMats) {
      const rawKind = inferMaterialKind(m.name, mat.name, isBody);
      const kind: FigureMaterialKind = id === "lux" && mat.name.toLowerCase().includes("skin") ? "skin" : rawKind;
      const base = (mat.map as THREE.Texture | null) ?? ZERO_LED_TEX;
      base.colorSpace = THREE.SRGBColorSpace;
      base.anisotropy = 4;
      const small = ((base.image as { width?: number } | undefined)?.width ?? 0) <= 128;
      if (small) {
        base.magFilter = THREE.NearestFilter;
        base.minFilter = THREE.NearestFilter;
        base.generateMipmaps = false;
        base.needsUpdate = true;
      } else if (!textures.has(base)) {
        textures.add(base);
        // Keep dedicated face atlas crisp up to 3072 (3x2 1024px slots); cap body textures to maxWidth in match.
        await capTexture(base, kind === "face" ? Math.max(maxWidth, 3072) : maxWidth);
      }
      let led: THREE.Texture = ZERO_LED_TEX;
      const ledSrc = mat.emissiveMap;
      if (ledSrc) {
        const cached = ledCache.get(ledSrc);
        if (cached) {
          led = cached;
        } else {
          const ledW = ((ledSrc.image as { width?: number } | undefined)?.width ?? 0);
          if (BOX_MIP_LED.has(id) && ledW > 128) {
            // Standard box-averaged mipmaps prevent MaxPool mip dilation from speckling fine LED details at match zoom.
            led = ledSrc;
            led.colorSpace = THREE.NoColorSpace;
            led.generateMipmaps = true;
            led.minFilter = THREE.LinearMipmapLinearFilter;
            led.magFilter = THREE.LinearFilter;
            led.anisotropy = 4;
            if (!textures.has(led)) {
              textures.add(led);
              await capTexture(led, maxWidth);
            }
            led.needsUpdate = true;
          } else if (ledW > 128) {
            led = ledMaskTexture(ledSrc.image as ImageBitmap, maxWidth);
          } else {
            led = ledSrc;
            led.colorSpace = THREE.NoColorSpace;
            led.magFilter = THREE.NearestFilter;
            led.minFilter = THREE.NearestFilter;
            led.generateMipmaps = false;
            led.needsUpdate = true;
          }
          ledCache.set(ledSrc, led);
        }
      }
      let orm: THREE.Texture = factorOrmTexture(mat.roughness, mat.metalness);
      const ormSrc = mat.roughnessMap ?? mat.metalnessMap ?? mat.aoMap;
      if (ormSrc) {
        orm = ormSrc;
        orm.colorSpace = THREE.NoColorSpace;
        orm.anisotropy = 4;
        if (!textures.has(orm)) {
          textures.add(orm);
          await capTexture(orm, maxWidth);
        }
      }
      let normal: THREE.Texture | null = null;
      if (mat.normalMap) {
        normal = mat.normalMap;
        normal.colorSpace = THREE.NoColorSpace;
        normal.anisotropy = 4;
        if (!textures.has(normal)) {
          textures.add(normal);
          await capTexture(normal, maxWidth);
        }
      }
      slotSpecs.push({ base, led, orm, normal, kind, matName: mat.name });
      mat.dispose();
    }
    tpl.base.set(m, slotSpecs[0].base);
    tpl.led.set(m, slotSpecs[0].led);
    tpl.slots.set(m, slotSpecs);
    const lod = await farGeometry(geo);
    tpl.lod.set(m, lod);
    const wantOuterOnly = (id === "halo" && /coif/i.test(m.name))
      || (heroConfig !== null && slotSpecs.every((sp) => resolveHeroPartStyle(heroConfig, m.name, sp.matName).outerSilhouetteOnly));
    if (wantOuterOnly) {
      const thresh = heroConfig ? 0.26 : 0.22;
      tpl.outlineGeo.set(m, {
        near: outerSilhouetteGeo(geo, thresh),
        far: outerSilhouetteGeo(lod, thresh),
      });
    }
    tpl.triangles.near += (geo.index?.count ?? geo.getAttribute("position").count) / 3;
    tpl.triangles.far += (lod.index?.count ?? lod.getAttribute("position").count) / 3;
  }
  for (const clip of gltf.animations) tpl.clips.set(clip.name, clip);
  for (const baseKey of ["attack_ranged", "attack_melee"] as const) {
    const list: string[] = [];
    if (tpl.clips.has(baseKey)) list.push(baseKey);
    for (let k = 2; k <= 5; k++) {
      const vk = `${baseKey}_${k}`;
      if (tpl.clips.has(vk)) list.push(vk);
    }
    if (list.length > 1) tpl.attackVariants[baseKey] = list;
  }
  const hit = tpl.clips.get("hit");
  if (hit) {
    const src = hit.clone();
    src.tracks = src.tracks.filter((tr) => UPPER.test(tr.name));
    tpl.hitAdd = THREE.AnimationUtils.makeClipAdditive(src, 0);
    tpl.hitAdd.name = "hit_add";
  }
  return tpl;
}

/**
 * Share of the triangles kept for the far version. The game camera stands 20 to 29 m away, where a figure is 60 to 120
 * pixels tall; the 28k-30k triangles of the Tripo meshes matter there only to a CPU renderer (SwiftShader), which
 * spends most of its frame skinning them twice (body and outline).
 */
export const LOD_SHARE = 0.3;
/** Camera distances up to this draw the full mesh (close-ups); farther, the far version. */
export const LOD_NEAR_DISTANCE = 15;

/**
 * Returns an outline-only BufferGeometry sharing `geo`'s vertex buffers with only outward-facing outer-shell
 * triangles (omitting hollow inner-skullcap cavity faces and deep concave hair-lock valleys so BackSide cel ink
 * stays cleanly on the outer silhouette without interior speckles on HALO's white-blond hair).
 */
export function outerSilhouetteGeo(geo: THREE.BufferGeometry, minDot: number): THREE.BufferGeometry {
  const index = geo.index;
  const pos = geo.getAttribute("position") as THREE.BufferAttribute | undefined;
  if (!index || !pos) return geo;
  if (!geo.boundingBox) geo.computeBoundingBox();
  const bb = geo.boundingBox;
  if (!bb) return geo;
  const cx = (bb.min.x + bb.max.x) * 0.5;
  const cy = bb.min.y + (bb.max.y - bb.min.y) * 0.30;
  const cz = (bb.min.z + bb.max.z) * 0.5;
  const src = index.array;
  const kept: number[] = [];
  for (let i = 0; i + 2 < src.length; i += 3) {
    const a = src[i], b = src[i + 1], c = src[i + 2];
    const ax = pos.getX(a), ay = pos.getY(a), az = pos.getZ(a);
    const bx = pos.getX(b), by = pos.getY(b), bz = pos.getZ(b);
    const ex = pos.getX(c), ey = pos.getY(c), ez = pos.getZ(c);
    const abx = bx - ax, aby = by - ay, abz = bz - az;
    const acx = ex - ax, acy = ey - ay, acz = ez - az;
    const nx = aby * acz - abz * acy;
    const ny = abz * acx - abx * acz;
    const nz = abx * acy - aby * acx;
    const nLen = Math.hypot(nx, ny, nz);
    if (nLen < 1e-10) continue;
    const rx = (ax + bx + ex) / 3 - cx;
    const ry = (ay + by + ey) / 3 - cy;
    const rz = (az + bz + ez) / 3 - cz;
    const rLen = Math.hypot(rx, ry, rz);
    if (rLen < 1e-6) continue;
    if ((nx * rx + ny * ry + nz * rz) / (nLen * rLen) >= minDot) kept.push(a, b, c);
  }
  if (kept.length === 0 || kept.length === src.length) return geo;
  const out = new THREE.BufferGeometry();
  for (const [name, attr] of Object.entries(geo.attributes)) out.setAttribute(name, attr);
  out.setIndex(new THREE.BufferAttribute(pos.count > 65535 ? new Uint32Array(kept) : new Uint16Array(kept), 1));
  if (geo.boundingSphere) out.boundingSphere = geo.boundingSphere.clone();
  if (geo.boundingBox) out.boundingBox = geo.boundingBox.clone();
  return out;
}

/**
 * The far version of a mesh: meshoptimizer (shipped with three.js) collapses edges in the rest pose and returns a
 * smaller index buffer over the same vertex buffers, so skin weights, UVs, the smoothed normals and the LED mask stay
 * exactly the near mesh's. Open borders are locked, so that sleeves and collars do not open up.
 */
async function farGeometry(geo: THREE.BufferGeometry): Promise<THREE.BufferGeometry> {
  const index = geo.index;
  if (!index || index.count < 600) return geo;
  await MeshoptSimplifier.ready;
  const src = index.array instanceof Uint32Array ? index.array : new Uint32Array(index.array as ArrayLike<number>);
  const pos = geo.getAttribute("position") as THREE.BufferAttribute;
  const positions = pos.array instanceof Float32Array && pos.itemSize === 3 && !(pos as unknown as { isInterleavedBufferAttribute?: boolean }).isInterleavedBufferAttribute ? pos.array : Float32Array.from({ length: pos.count * 3 }, (_, i) => pos.getComponent(Math.floor(i / 3), i % 3));
  const far = new THREE.BufferGeometry();
  for (const [name, attr] of Object.entries(geo.attributes)) far.setAttribute(name, attr);
  if (geo.groups.length > 1) {
    const parts: Uint32Array[] = [];
    let total = 0;
    for (const g of geo.groups) {
      const slice = src.subarray(g.start, g.start + g.count);
      let part: Uint32Array;
      if (slice.length < 1800) {
        part = new Uint32Array(slice);
      } else {
        const target = Math.floor((slice.length * LOD_SHARE) / 3) * 3;
        const [simplified] = MeshoptSimplifier.simplify(slice, positions, 3, target, 0.02, ["LockBorder"]);
        part = simplified;
      }
      far.addGroup(total, part.length, g.materialIndex);
      parts.push(part);
      total += part.length;
    }
    const merged = new Uint32Array(total);
    let offset = 0;
    for (const p of parts) {
      merged.set(p, offset);
      offset += p.length;
    }
    far.setIndex(new THREE.BufferAttribute(merged, 1));
  } else {
    const target = Math.floor((src.length * LOD_SHARE) / 3) * 3;
    const [out] = MeshoptSimplifier.simplify(src, positions, 3, target, 0.02, ["LockBorder"]);
    far.setIndex(new THREE.BufferAttribute(out, 1));
  }
  far.boundingSphere = geo.boundingSphere;
  far.boundingBox = geo.boundingBox;
  return far;
}

const _pos = new THREE.Vector3();

/** One figure on the map: its own skeleton, mixer, materials and springs over the template's shared data. */
export class FigureInstance {
  readonly barLift: number;
  readonly object = new THREE.Group();
  readonly director: ClipDirector;
  readonly id: string;
  readonly isHero: boolean;
  private readonly faceAtlasMode: "quad2x2" | "grid3x2";
  private readonly model: THREE.Object3D;
  private readonly mixer: THREE.AnimationMixer;
  private readonly actions = new Map<string, THREE.AnimationAction>();
  private hitAction: THREE.AnimationAction | null = null;
  private running = new Set<THREE.AnimationAction>();
  private readonly mats: THREE.ShaderMaterial[] = [];
  private readonly faceMats: THREE.ShaderMaterial[] = [];
  private readonly outlineMats: THREE.ShaderMaterial[] = [];
  private readonly localOccMats: THREE.ShaderMaterial[] = [];
  private readonly springs: SpringChain[] = [];
  private readonly helpers: [THREE.Object3D, THREE.Object3D][] = [];
  private readonly spinnerBone: THREE.Object3D | null;
  private readonly recoilSpine: THREE.Object3D | null;
  private readonly recoilChest: THREE.Object3D | null;
  private readonly recoilHead: THREE.Object3D | null;
  private spinnerAngle = 0;
  private pulseValue = 1.0;
  private readonly shadow: THREE.Mesh;
  private springReset = true;
  private readonly lastPos = new THREE.Vector3(Infinity, 0, 0);
  /** Near and far geometry of every mesh and its outline. */
  private readonly detail: { meshes: THREE.Mesh[]; near: THREE.BufferGeometry; far: THREE.BufferGeometry }[] = [];
  private near = true;
  private readonly outlines: THREE.Mesh[] = [];
  private readonly boneCache = new Map<string, THREE.Object3D | null>();

  constructor(tpl: FigureTemplate, table: FigureTable, team: THREE.Color) {
    this.id = tpl.id;
    this.isHero = Boolean(tpl.heroConfig && tpl.heroMaps);
    this.faceAtlasMode = tpl.heroConfig?.faceAtlasMode ?? "quad2x2";
    this.barLift = tpl.spec.barLift ?? 0;
    this.model = cloneSkinned(tpl.scene);
    const src: THREE.Mesh[] = [];
    tpl.scene.traverse((o) => {
      if ((o as THREE.Mesh).isMesh) src.push(o as THREE.Mesh);
    });
    const dst: THREE.Mesh[] = [];
    this.model.traverse((o) => {
      if ((o as THREE.Mesh).isMesh) dst.push(o as THREE.Mesh);
    });
    shareSkeletons(src, dst);
    const faceY = tpl.spec.head[1] ?? tpl.spec.height * 0.84;
    const heroCfg = tpl.heroConfig;
    const heroMaps = tpl.heroMaps;
    const accentBounce = heroCfg ? new THREE.Color(heroCfg.accentBounceColor) : undefined;
    dst.forEach((m, i) => {
      m.frustumCulled = false;
      if (this.isHero) enableHeroDepthLayer(m);
      enableActorLayer(m);
      const slotSpecs = tpl.slots.get(src[i]) ?? [{
        base: tpl.base.get(src[i]) as THREE.Texture,
        led: tpl.led.get(src[i]) as THREE.Texture,
        orm: NEUTRAL_ORM_TEX,
        normal: null,
        kind: "body" as const,
        matName: "",
      }];
      const createdMats: THREE.ShaderMaterial[] = [];
      const createdOutlines: THREE.ShaderMaterial[] = [];
      for (const sp of slotSpecs) {
        let mat: THREE.ShaderMaterial;
        let olMat: THREE.ShaderMaterial;
        if (heroCfg && heroMaps) {
          const style = resolveHeroPartStyle(heroCfg, m.name, sp.matName);
          mat = createHeroFigureMaterial({
            baseMap: sp.base,
            ledMap: sp.led,
            ormMap: sp.orm,
            normalMap: sp.normal,
            rampMap: heroMaps.ramp,
            faceDataMap: style.isFace ? heroMaps.faceData : null,
            hairShiftMap: style.isHair ? heroMaps.hairShift : null,
            style,
            faceAtlasMode: this.faceAtlasMode,
            lighting: matchFigureLighting,
            depthRim: matchHeroDepthRim,
            teamColor: team,
            accentBounceColor: accentBounce,
            stageMode: false,
            faceY,
            ledCore: LED_CORE[tpl.id] ?? 0.68,
          });
          olMat = createHeroOutlineMaterial(sp.base, style, false, outlineUniforms, this.faceAtlasMode);
        } else {
          mat = createFigureMaterial({
            baseMap: sp.base,
            ledMap: sp.led,
            ormMap: sp.orm,
            normalMap: sp.normal,
            kind: sp.kind,
            teamColor: team,
            stageMode: false,
            faceY,
            ledCore: LED_CORE[tpl.id] ?? 0.68,
            laneRim: LANE_RIM[tpl.id] ?? 0,
          });
          olMat = createFigureOutlineMaterial(sp.base, sp.kind, outlineUniforms);
          if (tpl.id === "opal") {
            if (sp.kind !== "face") {
              const nm = m.name.toLowerCase();
              const isCrest = nm.includes("crest");
              const isAtom = nm.includes("atomiser");
              olMat.uniforms.widthScale.value = isCrest ? 0.72 : isAtom ? 0.78 : 1.12;
              olMat.uniforms.tintMix.value = 0.14;
            }
          } else if (tpl.id === "halo") {
            if (sp.kind !== "face") {
              const nm = m.name.toLowerCase();
              const isFineProp = nm.includes("headset") || nm.includes("mic") || nm.includes("wrist");
              const isCoif = nm.includes("coif");
              olMat.uniforms.widthScale.value = isFineProp || isCoif ? 0.72 : 1.08;
              olMat.uniforms.tintMix.value = isCoif ? 0.28 : 0.14;
            }
          } else if (tpl.id === "afk") {
            if (sp.kind !== "face") {
              const nm = m.name.toLowerCase();
              const isSmallProp = nm.includes("noodle") || nm.includes("phone");
              const isRig = nm.includes("arm_") || nm.includes("backpack");
              olMat.uniforms.widthScale.value = isSmallProp ? 0.72 : isRig ? 0.90 : sp.kind === "hair" ? 0.85 : 1.08;
              olMat.uniforms.tintMix.value = 0.16;
            }
          } else if (tpl.id === "lux") {
            // Match roster black cel ink while keeping slim hands, hair, PIP, and props crisp without pinching at far zoom.
            if (sp.kind !== "face") {
              const nm = `${m.name} ${sp.matName ?? ""}`.toLowerCase();
              const isHand = nm.includes("hand");
              const isThinProp = nm.includes("applicator") || nm.includes("compact");
              const isPip = nm.includes("pip");
              const isBoot = nm.includes("boot");
              olMat.uniforms.widthScale.value =
                isHand ? 0.52
                  : isThinProp ? 0.72
                    : isPip ? 0.78
                      : sp.kind === "hair" ? 0.82
                        : isBoot ? 0.96
                          : sp.kind === "skin" ? 0.88
                            : 0.92;
              olMat.uniforms.tintMix.value = isHand ? 0.36 : sp.kind === "skin" ? 0.28 : sp.kind === "hair" ? 0.24 : 0.18;
            }
          } else if (tpl.id === "oma") {
            if (sp.kind !== "face") {
              const nm = m.name.toLowerCase();
              const isGlasses = nm.includes("glass");
              const isCane = nm.includes("cane");
              const isHair = nm.includes("hair");
              const isSkin = sp.kind === "skin";
              olMat.uniforms.widthScale.value = isGlasses ? 0.0 : isSkin ? 0.44 : isHair ? 0.66 : isCane ? 0.85 : 1.08;
              olMat.uniforms.tintMix.value = isSkin ? 0.50 : isHair ? 0.46 : 0.16;
            }
          } else if (tpl.id === "hush" && sp.matName?.includes("visor_led")) {
            // Keep HUSH's 5 glowing visor Team-LED lenses unoccluded by backface outline extrusion at 24–33 m zoom.
            olMat.uniforms.widthScale.value = 0.0;
          }
        }
        this.mats.push(mat);
        createdMats.push(mat);
        this.outlineMats.push(olMat);
        createdOutlines.push(olMat);
        if (sp.kind === "face") {
          this.faceMats.push(mat, olMat);
        }
      }
      m.material = createdMats.length === 1 ? createdMats[0] : createdMats;
      if ((slotSpecs.length === 1 && slotSpecs[0].kind === "face") || (tpl.id === "oma" && m.name.toLowerCase().includes("glass"))) {
        const far = tpl.lod.get(src[i]);
        if (far && far !== m.geometry) this.detail.push({ meshes: [m], near: m.geometry, far });
        return;
      }
      const olMatProp = createdOutlines.length === 1 ? createdOutlines[0] : createdOutlines;
      const olPair = tpl.outlineGeo.get(src[i]);
      const olNear = olPair ? olPair.near : m.geometry;
      let ol: THREE.Mesh;
      const skinned = m as THREE.SkinnedMesh;
      if (skinned.isSkinnedMesh) {
        const sk = new THREE.SkinnedMesh(olNear, olMatProp);
        sk.bind(skinned.skeleton, skinned.bindMatrix);
        ol = sk;
      } else {
        ol = new THREE.Mesh(olNear, olMatProp);
      }
      ol.frustumCulled = false;
      this.outlines.push(ol);
      m.add(ol);
      const far = tpl.lod.get(src[i]);
      if (olPair) {
        if (far && far !== m.geometry) this.detail.push({ meshes: [m], near: m.geometry, far });
        if (olPair.far !== olNear) this.detail.push({ meshes: [ol], near: olNear, far: olPair.far });
      } else if (far && far !== m.geometry) {
        this.detail.push({ meshes: [m, ol], near: m.geometry, far });
      }
    });
    this.setDetail(false);
    this.object.add(this.model);
    this.spinnerBone = this.model.getObjectByName("tail_spinner") ?? null;
    this.recoilSpine = this.model.getObjectByName("spine") ?? null;
    this.recoilChest = this.model.getObjectByName("chest") ?? null;
    this.recoilHead = this.model.getObjectByName("head") ?? null;
    // A soft contact shadow, inside the team ring (which units.ts draws on top).
    this.shadow = new THREE.Mesh(SHADOW_GEO, SHADOW_MAT);
    this.shadow.position.y = 0.015;
    this.shadow.renderOrder = 1;
    this.object.add(this.shadow);
    this.mixer = new THREE.AnimationMixer(this.model);
    for (const [name, clip] of tpl.clips) this.actions.set(name, this.mixer.clipAction(clip));
    if (tpl.hitAdd) {
      const a = this.mixer.clipAction(tpl.hitAdd);
      a.blendMode = THREE.AdditiveAnimationBlendMode;
      this.hitAction = a;
    }
    for (const h of tpl.spec.helpers ?? []) {
      const hb = this.model.getObjectByName(h);
      const jb = this.model.getObjectByName(h.slice(0, -4));
      if (hb && jb) this.helpers.push([hb, jb]);
    }
    for (const [chainName, ch] of Object.entries(tpl.spec.springChains ?? {})) {
      const bones = ch.bones.map((b) => this.model.getObjectByName(b)).filter((b): b is THREE.Object3D => b !== undefined);
      if (bones.length < 2) continue;
      const cols = chainColliderSpecs(chainName, ch.colliderBones, tpl.spec.colliders ?? [])
        .map(([b, off, rad]) => ({ bone: this.model.getObjectByName(b) as THREE.Object3D, offset: new THREE.Vector3().fromArray(off), radius: rad }))
        .filter((c) => c.bone);
      this.springs.push(new SpringChain(bones, ch, cols));
    }
    const attackSync = basicAttackSyncFor(tpl.id);
    const attackMarkers = attackSync?.attackMarkers;
    let attackDurations: Record<string, number> | undefined;
    if (attackSync?.useGlbAttackDurations) {
      attackDurations = {};
      for (const [name, clip] of tpl.clips) {
        if (name.startsWith("attack_") && clip.duration > 0) attackDurations[name] = clip.duration;
      }
    }
    this.director = new ClipDirector(withClipDurations(table.clips, tpl.spec.clipDurations), {
      runSpeed: tpl.spec.runSpeed,
      attackVariants: tpl.attackVariants,
      attackMarkers,
      attackDurations,
      dashAnticipate: DASH_ANTICIPATION[tpl.id],
    });
  }

  /** Full meshes (close to the camera) or the far versions. */
  /** The ink outline on or off (off on a software renderer, where the second skinned pass costs a third of the frame). */
  setOutline(on: boolean): void {
    for (const o of this.outlines) o.visible = on;
  }

  /** Reuse the animated outline pass for the local silhouette behind opaque allies or scenery. */
  markLocal(): void {
    if (OPEN_LANE_OUTLINE.has(this.id) || this.isHero) {
      if (this.id === "lux") {
        // Also stamp stencil bit 2 on outline-free split primitives (lux_face) so occluded teal never bleeds across her cheek/jaw.
        this.model.traverse((o) => {
          const m = o as THREE.Mesh;
          if (!m.isMesh || this.outlines.includes(m)) return;
          for (const mat of Array.isArray(m.material) ? m.material : [m.material]) markSelfSurface(m, mat);
        });
      }
      // Preserve black cel ink outline in open lane view while adding a separate occluded-only pass.
      for (const mesh of this.outlines) {
        mesh.renderOrder = 10;
        const skin = mesh.parent as THREE.Mesh;
        for (const mat of Array.isArray(skin.material) ? skin.material : [skin.material]) markSelfSurface(skin, mat);
        const outlineList = Array.isArray(mesh.material) ? mesh.material : [mesh.material];
        // Write stencil bit 2 only where the visible black cel outline passes depth, suppressing any teal bleed in the open
        // while leaving occluded outline pixels at stencil 0 so the teal pass still draws cleanly behind walls and allies.
        for (const olMat of outlineList) {
          olMat.stencilWrite = true;
          olMat.stencilRef = 2;
          olMat.stencilWriteMask = 2;
          olMat.stencilZPass = THREE.ReplaceStencilOp;
          olMat.stencilZFail = THREE.KeepStencilOp;
        }
        // Skip occluded-silhouette rim on floor-flush boots so downward BackSide extrusion never pokes under asphalt.
        if (skin.name.toLowerCase().includes("boot")) continue;
        const occMats = outlineList.map((src) => {
          const m = (src as THREE.ShaderMaterial).clone();
          m.uniforms.widthPx = { value: 1.65 };
          m.uniforms.resolution = outlineUniforms.resolution;
          occludedSelf(m);
          if (this.id === "afk") {
            // Suppress floor-contact cyan sole rim on AFK's sneakers while keeping full occluded silhouette above 14 cm.
            m.vertexShader = m.vertexShader
              .replace("varying vec2 vUv;", "varying vec2 vUv;\nvarying float vOccY;")
              .replace("gl_Position = clip;", "vOccY = transformed.y;\ngl_Position = clip;");
            m.fragmentShader = `varying float vOccY;
      void main() {
        if (vOccY < 0.14) discard;
        gl_FragColor = vec4(0.17, 0.78, 0.69, 0.78);
        #include <colorspace_fragment>
      }`;
          } else {
            m.fragmentShader = `void main() {
        gl_FragColor = vec4(0.17, 0.78, 0.69, 0.78);
        #include <colorspace_fragment>
      }`;
          }
          m.needsUpdate = true;
          this.localOccMats.push(m);
          return m;
        });
        const occMatProp = occMats.length === 1 ? occMats[0] : occMats;
        let occ: THREE.Mesh;
        const skinned = skin as THREE.SkinnedMesh;
        if (skinned.isSkinnedMesh) {
          const sk = new THREE.SkinnedMesh(mesh.geometry, occMatProp);
          sk.bind(skinned.skeleton, skinned.bindMatrix);
          occ = sk;
        } else {
          occ = new THREE.Mesh(mesh.geometry, occMatProp);
        }
        occ.frustumCulled = false;
        occ.visible = true;
        occ.renderOrder = 12;
        skin.add(occ);
        const det = this.detail.find((d) => d.meshes.includes(mesh));
        if (det) det.meshes.push(occ);
      }
      return;
    }
    for (const mesh of this.outlines) {
      mesh.visible = true;
      mesh.renderOrder = 12;
      const skin = mesh.parent as THREE.Mesh;
      for (const mat of Array.isArray(skin.material) ? skin.material : [skin.material]) markSelfSurface(skin, mat);
    }
    for (const mat of this.outlineMats) {
      mat.uniforms.widthPx = { value: 1.65 };
      occludedSelf(mat);
      mat.fragmentShader = `void main() {
        gl_FragColor = vec4(0.17, 0.78, 0.69, 0.78);
        #include <colorspace_fragment>
      }`;
      mat.needsUpdate = true;
    }
  }

  setDetail(near: boolean): void {
    if (near === this.near) return;
    this.near = near;
    for (const d of this.detail) for (const m of d.meshes) m.geometry = near ? d.near : d.far;
  }

  setTeam(color: number): void {
    for (const m of this.mats) (m.uniforms.teamColor.value as THREE.Color).setHex(color);
  }

  /** Not drawn this frame (outside the view): the pose is not computed; springs start over when it comes back. */
  skip(): void {
    this.springReset = true;
  }

  /** Poses the figure for `now` (seconds). The group must already stand at its place for this frame. */
  update(now: number, dt: number, state: FigureState): void {
    const layers = this.director.update(now, state);
    const used = new Set<THREE.AnimationAction>();
    for (const l of layers) {
      const a = l.additive ? this.hitAction : this.actions.get(l.clip as ClipName);
      if (!a) continue;
      if (!this.running.has(a)) a.play();
      a.enabled = true;
      a.setEffectiveWeight(l.weight);
      a.time = l.time;
      used.add(a);
    }
    for (const a of this.running) if (!used.has(a)) a.stop();
    this.running = used;
    for (const s of this.springs) s.beforeMixer();
    this.mixer.update(0);
    // Crisp immediate physical recoil kick on impact (visible even at 55 px match zoom for every struck Operative).
    // Dampen on heavier/grounded silhouettes (see HIT_RECOIL_SCALE) so incoming hits read as a composed flinch.
    const recoil = (state.alive ? this.director.hitRecoil(now) : 0) * (HIT_RECOIL_SCALE[this.id] ?? 1);
    if (recoil > 0.001) {
      this.model.position.z = -0.10 * recoil;
      if (this.recoilSpine) {
        _recoilQ.setFromEuler(_recoilE.set(-0.26 * recoil, 0.14 * recoil, -0.08 * recoil));
        this.recoilSpine.quaternion.multiply(_recoilQ);
      }
      if (this.recoilChest) {
        _recoilQ.setFromEuler(_recoilE.set(-0.20 * recoil, 0.08 * recoil, 0));
        this.recoilChest.quaternion.multiply(_recoilQ);
      }
      if (this.recoilHead) {
        _recoilQ.setFromEuler(_recoilE.set(-0.22 * recoil, -0.10 * recoil, 0.06 * recoil));
        this.recoilHead.quaternion.multiply(_recoilQ);
      }
    } else if (this.model.position.z !== 0) {
      this.model.position.z = 0;
    }
    for (const s of this.springs) s.afterMixer();
    for (const [hb, jb] of this.helpers) hb.quaternion.identity().slerp(jb.quaternion, 0.5);
    const led = this.director.ledPower(now);
    const hf = this.director.hitFlash(now);
    if (this.isHero) {
      syncMatchLightingFromToon();
      const activeAction = state.channel === "uplink"
        || this.director.chosen.startsWith("cast_")
        || this.director.chosen.startsWith("attack_");
      const targetPulse = activeAction ? 1.48 : 1.0 + 0.10 * Math.sin(now * 2.6);
      this.pulseValue += (targetPulse - this.pulseValue) * Math.min(1, dt * 12);
    }
    for (const m of this.mats) {
      m.uniforms.ledPower.value = led;
      m.uniforms.hitFlash.value = hf;
      if (this.isHero && m.uniforms.emissivePulse) {
        m.uniforms.emissivePulse.value = this.pulseValue;
      }
    }
    if (this.faceMats.length > 0) {
      const slot = resolveHeroFaceSlot(this.director.expression(now), this.faceAtlasMode);
      for (const fm of this.faceMats) {
        if (fm.uniforms.exprScale) {
          (fm.uniforms.exprScale.value as THREE.Vector2).set(slot.scale[0], slot.scale[1]);
        }
        (fm.uniforms.exprOffset.value as THREE.Vector2).set(slot.offset[0], slot.offset[1]);
        if (fm.uniforms.eyeLookEnabled) {
          fm.uniforms.eyeLookEnabled.value = slot.eyesOpen ? 1.0 : 0.0;
        }
      }
    }
    if (this.spinnerBone) {
      const spinRate = state.channel === "uplink" ? 9.5 : this.director.chosen.startsWith("cast_") || this.director.chosen.startsWith("attack_") ? 14.0 : 2.6;
      this.spinnerAngle = (this.spinnerAngle + dt * spinRate) % (Math.PI * 2);
      this.spinnerBone.quaternion.setFromAxisAngle(SPINNER_AXIS, this.spinnerAngle);
    }
    if (this.springs.length > 0) {
      this.object.updateMatrixWorld(true);
      this.object.getWorldPosition(_pos);
      // A jump (respawn, blink, a large correction) would fling the tails: start them over in the new pose.
      if (this.springReset || _pos.distanceToSquared(this.lastPos) > 4) {
        for (const s of this.springs) s.reset();
        this.springReset = false;
      } else {
        let left = Math.min(dt, 0.1);
        while (left > 1e-6) {
          const h = Math.min(1 / 60, left);
          for (const s of this.springs) s.step(h);
          left -= h;
        }
      }
      this.lastPos.copy(_pos);
    } else if (this.isHero) {
      this.object.updateMatrixWorld(true);
    }
    if (this.isHero) {
      const headObj = this.recoilHead ?? this.model;
      headObj.getWorldQuaternion(_headQ);
      _headFwd.set(0, 0, 1).applyQuaternion(_headQ).normalize();
      _headLeft.set(1, 0, 0).applyQuaternion(_headQ).normalize();
      _headUp.set(0, 1, 0).applyQuaternion(_headQ).normalize();
      for (const m of this.mats) {
        if (m.uniforms.headForward) {
          (m.uniforms.headForward.value as THREE.Vector3).copy(_headFwd);
          (m.uniforms.headLeft.value as THREE.Vector3).copy(_headLeft);
          (m.uniforms.headUp.value as THREE.Vector3).copy(_headUp);
        }
      }
    }
  }

  setDim(d: number): void {
    for (const m of this.mats) m.uniforms.dim.value = d;
    for (const m of this.outlineMats) m.uniforms.dim.value = d;
  }

  /** Cached bone/socket lookup (avoids per-shot scene-graph traversal). */
  bone(name: string): THREE.Object3D | null {
    const hit = this.boneCache.get(name);
    if (hit !== undefined) return hit;
    const found = this.model.getObjectByName(name) ?? null;
    this.boneCache.set(name, found);
    return found;
  }

  /** Writes the current world-space position of a bone (plus optional bone-local offset) into `out` without allocating. */
  muzzleWorld(boneName: string, localOffset: readonly [number, number, number] | null, out: THREE.Vector3): boolean {
    const b = this.bone(boneName) ?? this.bone("socket_hand_r");
    if (!b) return false;
    b.updateWorldMatrix(true, false);
    if (localOffset && (localOffset[0] !== 0 || localOffset[1] !== 0 || localOffset[2] !== 0)) {
      out.set(localOffset[0], localOffset[1], localOffset[2]).applyMatrix4(b.matrixWorld);
    } else {
      out.setFromMatrixPosition(b.matrixWorld);
    }
    return true;
  }

  dispose(): void {
    this.mixer.stopAllAction();
    this.mixer.uncacheRoot(this.model);
    for (const m of this.mats) m.dispose();
    for (const m of this.outlineMats) m.dispose();
    for (const m of this.localOccMats) m.dispose();
    this.model.traverse((o) => {
      const m = o as THREE.Mesh;
      if (m.isMesh) {
        unregisterActorMesh(m);
        unregisterHeroDepthMesh(m);
        if (m.material !== undefined && !this.mats.includes(m.material as THREE.ShaderMaterial)) (m.material as THREE.Material).dispose();
      }
    });
  }
}

const SPINNER_AXIS = new THREE.Vector3(0, 0.1961, -0.9806).normalize();
const _recoilQ = new THREE.Quaternion();
const _recoilE = new THREE.Euler(0, 0, 0, "XYZ");
const _headQ = new THREE.Quaternion();
const _headFwd = new THREE.Vector3(0, 0, 1);
const _headLeft = new THREE.Vector3(1, 0, 0);
const _headUp = new THREE.Vector3(0, 1, 0);
const SHADOW_GEO = new THREE.PlaneGeometry(1.16, 1.16).rotateX(-Math.PI / 2);
// Strong grounding radial contact shadow inside the team ring so figures sit firmly on dark wet streets!
const SHADOW_MAT = new THREE.ShaderMaterial({
  vertexShader: /* glsl */ `
    varying vec2 vUv;
    void main() {
      vUv = uv;
      gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0);
    }`,
  fragmentShader: /* glsl */ `
    varying vec2 vUv;
    void main() {
      float d = length((vUv - 0.5) * 2.0);
      float a = smoothstep(1.0, 0.10, d);
      a = a * a * 0.78;
      gl_FragColor = vec4(0.01, 0.015, 0.03, a);
    }`,
  transparent: true,
  depthWrite: false,
});
