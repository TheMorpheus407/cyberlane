// Match unit rendering, figure instances, streamed field models and their first-frame LODs.
import { RING_ELEVATION } from "./world/sceneryCutaway.ts";
import { teamRingMaterial } from "./world/teamRing.ts";
import { fallDirection } from "./contactBeat.ts";
import { BodyContact } from "./bodyContact.ts";
import { drawnSpeed, newSpeedTrack } from "./drawnSpeed.ts";
import type { SpeedTrack } from "./drawnSpeed.ts";
import type { BodyOffset } from "./sudoFx/bodyMotion.ts";
import { maceContact } from "./maceContact.ts";
import { hitScale } from "./hitFeedbackModel.ts";
import * as THREE from "three";
import type { BalanceData, EntityView, MapData, StructureView, TeamName } from "@cyberlane/protocol";
import { boltGeometry, boltMaterial } from "./vfxBolt.ts";
import { figureBoltGeometry, figureBoltMaterial } from "./figureFx/boltShader.ts";
import { figureFxOf } from "./figureFx/catalog.ts";
import { openingActor } from "./vfxOpeningActor.ts";
import { FieldKit } from "./field/fieldKit.ts";
import { applyHologramEffect } from "./field/hologram.ts";
import { approach } from "./concealModel.ts";
import { concealClock, ConcealLook } from "./concealLook.ts";
import { chassisScale, fieldActor } from "./field/objects.ts";
import { fieldOpening } from "./fieldOpening.ts";
import { fitStructureFootprint } from "./world/structureFootprint.ts";
import { summonBar } from "./world/programs/objects.ts";
import { BarLayer } from "./bars.ts";
import { DRONE_COLOR, TEAM_COLOR } from "./colors.ts";
import type { AttackClip, CastClip, FigureState } from "./figureAnim.ts";
import { attackClipFor } from "./figureAnim.ts";
import type { FigureInstance, FigureLibrary } from "./figures.ts";
import { FallenBody } from "./vfxFallenBody.ts";
import { StructureDirector } from "./structureDirector.ts";
import type { StructureTemplate } from "./structureModels.ts";
import { specOf, STRUCTURE_MODEL, StructureModel } from "./structureModels.ts";
import { UnitAnimator } from "./unitAnim.ts";
import type { UnitModelLayer, UnitTemplate } from "./unitModels.ts";
import { STRUCTURE_TABLE, UNIT_MODEL, UNIT_TABLE } from "./worldLibrary.ts";

type Team = "A" | "B" | "N";

/** Per-figure moderated yaw turn rates (rad/s factor) when entering or channelling Uplink (default 14). */
const UPLINK_YAW_RATE: Readonly<Record<string, number>> = {
  halo: 5.5,
  oma: 6,
};


// ---------------------------------------------------------------------------------------------------------------
// Shapes

interface Shape {
  geometry?: THREE.BufferGeometry;
  /** Height of the health bar above the ground. */
  barHeight: number;
  barWidth: number;
}

function merged(parts: THREE.BufferGeometry[]): THREE.BufferGeometry {
  // A small merge for non-indexed copies, to keep one draw call per unit.
  const geos = parts.map((p) => (p.index ? p.toNonIndexed() : p));
  let count = 0;
  for (const g of geos) count += g.getAttribute("position").count;
  const pos = new Float32Array(count * 3);
  const nor = new Float32Array(count * 3);
  let o = 0;
  for (const g of geos) {
    g.computeVertexNormals();
    pos.set(g.getAttribute("position").array as Float32Array, o * 3);
    nor.set(g.getAttribute("normal").array as Float32Array, o * 3);
    o += g.getAttribute("position").count;
  }
  const out = new THREE.BufferGeometry();
  out.setAttribute("position", new THREE.BufferAttribute(pos, 3));
  out.setAttribute("normal", new THREE.BufferAttribute(nor, 3));
  return out;
}

function makeShapes(): Record<string, Shape> {
  const op = merged([
    new THREE.CylinderGeometry(0.4, 0.44, 1.25, 14).translate(0, 0.62, 0),
    new THREE.SphereGeometry(0.27, 14, 10).translate(0, 1.5, 0),
    // Visor: shows where the Operative faces.
    new THREE.BoxGeometry(0.36, 0.12, 0.2).translate(0, 1.52, 0.2),
    new THREE.BoxGeometry(0.14, 0.14, 0.5).translate(0.36, 0.95, 0.22),
  ]);
  return {
    operative: { geometry: op, barHeight: 2.35, barWidth: 1.5 },
    melee: { barHeight: 1.15, barWidth: 0.85 },
    ranged: { barHeight: 1.3, barWidth: 0.85 },
    siege: { barHeight: 1.6, barWidth: 1.1 },
    strays: { barHeight: 1.1, barWidth: 0.9 },
    discs: { barHeight: 1.7, barWidth: 0.8 },
    hounds: { barHeight: 1.75, barWidth: 0.95 },
    vendor: { barHeight: 2.35, barWidth: 1.2 },
    relay: { barHeight: 5.8, barWidth: 2 },
    wrecker: { barHeight: 5.75, barWidth: 2.8 },
    mech: { barHeight: 4.75, barWidth: 2.3 },
    sensor: { barHeight: 1.95, barWidth: 0.6 },
    ward: { barHeight: 2.05, barWidth: 0.72 },
    turret: { barHeight: 1.95, barWidth: 1.05 },
    pickup: { barHeight: 0, barWidth: 0 },
    projectile: { geometry: boltGeometry(), barHeight: 0, barWidth: 0 },
  };
}

export function shapeKey(e: EntityView): string {
  if (e.kind === "operative") return "operative";
  if (e.kind === "sensor") return fieldActor(e) ?? "sensor";
  // The mech of a taken Wrecker is a Drone of its team (subtype "wrecker").
  if (e.kind === "drone") return fieldActor(e) ?? (e.subtype === "ranged" ? "ranged" : e.subtype === "siege" ? "siege" : e.subtype === "wrecker" ? "mech" : "melee");
  if (e.kind === "neutral") return ["strays", "discs", "hounds", "vendor", "relay", "wrecker"].includes(e.subtype) ? e.subtype : "strays";
  return e.kind;
}

// ---------------------------------------------------------------------------------------------------------------
// Units


/** LED colour of neutral models: cool white (the units proof's neutral). */
export const NEUTRAL_LED = 0xdcefff;
/** LED colour of the neutral Pit Wrecker: warm industrial hazard amber (distinct from Team A pink & Team B lime). */
export const WRECKER_NEUTRAL_LED = 0xffa812;

function unitLedHex(key: string, team: Team): number {
  if (team === "N") return key === "wrecker" ? WRECKER_NEUTRAL_LED : NEUTRAL_LED;
  return TEAM_COLOR[team];
}

/** Size of each model against its authored size: lane Drones & camp creatures tuned for clear readability at 19–33 m. */
const MODEL_SCALE: Record<string, number> = { melee: 1.15, ranged: 1.32, siege: 1.0, strays: 1.18, discs: 1.28, hounds: 1.35, vendor: 0.95, wrecker: 1.3, mech: 1.02, sensor: 0.85 };
/**
 * Models that stand on a part of the world: the Relay on its plinth (sunk to a 16 cm step). Sensors float higher
 * than the camp's discs (their model hovers at 0.95 m), at the height of an Operative's shoulders.
 */
const MODEL_LIFT: Record<string, number> = { relay: 0.16, sensor: 0.95 };
/** BITE's burn on a basic shot: an ember around the team-coloured ball. */
const BITE_EMBER = 0xff6a2a;

/** A Drone or neutral drawn as its model: the template, its clip state, its size. */
interface UnitModelState {
  tpl: UnitTemplate;
  anim: UnitAnimator;
  scale: number;
  lift: number;
  color: THREE.Color;
  colorFrom?: THREE.Color;
  colorTarget?: THREE.Color;
  colorBlend?: number;
}

/** A projectile that leaves from a muzzle: the offset from its body, shrinking as it closes on its target. */
interface ShotFx {
  offset: THREE.Vector3;
  startDist: number;
  born: number;
  bolt: boolean;
  amplified?: boolean;
}

export interface UnitVisual {
  group: THREE.Group;
  /** Placeholder mesh, or a group holding the figure. */
  body: THREE.Object3D;
  /** Drones and neutrals as their instanced model (null: the placeholder). */
  um: UnitModelState | null;
  /** Operatives (and holographic clone/decoy projections): the figure of the seat or caster, and its id. */
  figure: FigureInstance | null;
  figureId: string | null;
  /** Non-null when this visual is a holographic projection of a caster's figure (`clone` or `decoy`). */
  holoMode: "clone" | "decoy" | null;
  bornAt: number;
  ring: THREE.Mesh | null;
  shape: Shape;
  key: string;
  team: Team;
  stamp: number;
  yaw: number;
  releaseFacingUntil?: number;
  contact: BodyContact;
  /** True while an effect-layer body offset is applied, so that it is taken back when it ends. */
  offsetByEffect?: boolean;
  /** Interpolated position this frame. */
  x: number;
  y: number;
  /** Drawn ground speed this frame (`drawnSpeed.ts`) and the step it was drawn with. */
  speed: number;
  stepX: number;
  stepY: number;
  speedTrack: SpeedTrack;
  seenAt: number;
  e: EntityView;
  shot: ShotFx | null;
  /** How concealed the figure shows (0 to 1, faded), and its patched materials once it first showed it. */
  concealShown: number;
  conceal: ConcealLook | null;
}

export interface UnitDrawInfo {
  amplified?: boolean;
  e: EntityView;
  x: number;
  y: number;
  dx: number;
  dy: number;
}

/** What the unit layer needs to draw Operatives as their figures. */
export interface FigureHooks {
  lib: FigureLibrary;
  /** The figure a seat plays, or null. */
  figureOf(seat: number): string | null;
  /** The figure state of a drawn unit; `speed` is its drawn ground speed this frame. */
  state(e: EntityView, speed: number): FigureState;
}

/** What the unit layer needs to draw Drones and neutrals as their models. */
export interface WorldUnitHooks {
  layer: UnitModelLayer;
  /** The baked model, once loaded. */
  template(model: string): UnitTemplate | null;
  /** Seconds between two attacks of a unit (0 if not known). */
  period(e: EntityView): number;
  /** World position a projectile of this source leaves from (structures), or null. */
  muzzle(sourceId: number): THREE.Vector3 | null;
}

/** Height and radius of the sphere around a figure that must touch the view for it to be posed and drawn. */
const FIGURE_CULL = { y: 1.1, r: 1.7 };
const _sphere = new THREE.Sphere();
const _v = new THREE.Vector3();
const _offset: BodyOffset = { x: 0, z: 0, lift: 0, tiltX: 0, tiltZ: 0 };

export class UnitLayer {
  readonly fieldKit: FieldKit;
  readonly visuals = new Map<number, UnitVisual>();
  private readonly shapes = makeShapes();
  private readonly materials = new Map<string, THREE.Material>();
  private readonly ringQuad = new THREE.PlaneGeometry(2.2, 2.2).rotateX(-Math.PI / 2);
  private stamp = 0;
  private readonly scene: THREE.Scene;
  private readonly balance: BalanceData;
  /** Drones and neutrals as models (null: placeholders throughout). */
  private readonly world: WorldUnitHooks | null;
  /** Ground-impact moments fired when a falling Wrecker body hits the floor. */
  readonly landings: { x: number; y: number }[] = [];
  /** Despawn moments fired when a fallen Wrecker carcass powers down and clears. */
  readonly despawns: { x: number; y: number }[] = [];
  /** Units whose death clip still plays after they left the view. */
  private readonly corpses: { group: THREE.Group; um: UnitModelState; key: string; x: number; y: number; yaw: number; facing: number; left: number; total: number; fadeSec: number; landAt: number | null; boss: boolean; drone: boolean }[] = [];
  private readonly fallen: FallenBody[] = [];
  get hasFallenOperative(): boolean { return this.fallen.length > 0; }
  private readonly figures: FigureHooks | null;
  /** Respawns announced before their unit was drawn again: handle -> time (seconds). */
  private readonly pendingRespawn = new Map<number, number>();
  /** Clock of the last sync (seconds), for triggers between frames. */
  private now = 0;
  /** Figures posed and figures skipped (outside the view) in the last frame. */
  readonly figureFrame = { posed: 0, skipped: 0, placeholders: 0 };
  /** Figures drawn with their full meshes (the camera is close), else with the far versions. */
  figureNear = false;
  fieldNear = false;
  /** Draw the placeholders of M2 instead of the models (the smoke run's before/after; the figures stay). */
  graybox = false;
  /** Handles of seen Operatives that hold BITE: their basic shots carry an ember (set by the game each frame). */
  readonly biteSources = new Set<number>();
  private readonly emberGeo = new THREE.SphereGeometry(0.3, 12, 8);
  private readonly emberTailGeo = new THREE.ConeGeometry(0.16, 0.7, 8).rotateX(-Math.PI / 2).translate(0, 0, -0.45);
  private readonly emberMat = new THREE.MeshBasicMaterial({ color: BITE_EMBER, transparent: true, opacity: 0.6, blending: THREE.AdditiveBlending, depthWrite: false });

  constructor(scene: THREE.Scene, balance: BalanceData, world: WorldUnitHooks | null = null, figures: FigureHooks | null = null) {
    this.fieldKit = new FieldKit(scene);
    this.scene = scene;
    this.balance = balance;
    this.world = world;
    this.figures = figures;
  }

  private material(key: string, team: Team): THREE.Material {
    const id = `${key}:${team}`;
    let m = this.materials.get(id);
    if (!m) {
      if (key === "projectile") {
        m = boltMaterial(TEAM_COLOR[team]);
      } else if (key === "pickup") {
        m = new THREE.MeshBasicMaterial({ color: 0x9ff6ff });
      } else {
        const color = key === "operative" || team === "N" ? TEAM_COLOR[team] : DRONE_COLOR[team];
        const lam = new THREE.MeshLambertMaterial({ color });
        if (key === "operative") lam.emissive = new THREE.Color(TEAM_COLOR[team]).multiplyScalar(0.25);
        if (key === "relay" || key === "wrecker") lam.color.setHex(0x6b7280);
        m = lam;
      }
      this.materials.set(id, m);
    }
    return m;
  }

  private unitModel(key: string, e: EntityView): UnitModelState | null {
    const name = UNIT_MODEL[key];
    const tpl = name && this.world ? this.world.template(name) : null;
    if (!tpl) return null;
    const team = e.team as Team;
    return {
      tpl,
      anim: new UnitAnimator(tpl.entry, this.now, (e.id * 0.37) % 3),
      scale: key === "relay" ? fitStructureFootprint(UNIT_TABLE.relay.radius, e.radius) : MODEL_SCALE[key] ?? 1,
      lift: MODEL_LIFT[key] ?? 0,
      color: new THREE.Color(unitLedHex(key, team)),
    };
  }

  modelMuzzle(id: number, out: THREE.Vector3): boolean {
    const source = this.visuals.get(id);
    if (!source) return false;
    if (source.figure && source.figureId) {
      const profile = figureFxOf(source.figureId);
      if (profile && source.figure.muzzleWorld(profile.muzzle.bone, profile.muzzle.localOffset, out)) return true;
    }
    if (source.key === "turret") return this.fieldKit.turretMuzzle(source.body, out);
    const m = source.um?.tpl.entry.muzzle;
    if (!source.um || !m) return false;
    const c = Math.cos(source.yaw), s = Math.sin(source.yaw);
    const scale = source.um.scale;
    out.set(source.x + (m[0]*c + m[2]*s)*scale, m[1]*scale + source.um.lift, source.y + (-m[0]*s + m[2]*c)*scale);
    return true;
  }

  /** Resolves the caster Operative's figure id for an ally holographic `clone` or `decoy`. */
  private casterFigureId(e: EntityView): string | null {
    if (!this.figures) return null;
    if (e.sourceId !== null) {
      const src = this.visuals.get(e.sourceId);
      if (src?.figureId) return src.figureId;
    }
    let bestId: string | null = null;
    let bestD = 3.5;
    for (const v of this.visuals.values()) {
      if (v.key !== "operative" || v.team !== e.team || !v.figureId) continue;
      const d = Math.hypot(v.x - e.x, v.y - e.y);
      if (d < bestD) {
        bestD = d;
        bestId = v.figureId;
      }
    }
    return bestId;
  }

  private create(e: EntityView, selfId: number, origin: UnitDrawInfo): UnitVisual {
    const key = shapeKey(e);
    const summon = fieldActor(e);
    const shape = summon && summon !== "ward" ? { ...this.shapes[summon === "decoy" || summon === "clone" ? "operative" : "melee"], barHeight: summonBar[summon] } : this.shapes[key];
    const team = e.team as Team;
    const group = new THREE.Group();
    const holoMode: "clone" | "decoy" | null = summon === "clone" || summon === "decoy" ? summon : null;
    const figureId = key === "operative" && this.figures
      ? this.figures.figureOf(e.seat)
      : holoMode ? this.casterFigureId(e) : null;
    let figure: FigureInstance | null = null;
    if (figureId && this.figures) {
      figure = this.figures.lib.create(figureId, TEAM_COLOR[team]);
      if (figure && holoMode) applyHologramEffect(figure.object, holoMode, TEAM_COLOR[team], this.fieldKit.clock);
      // Not loaded yet: the placeholder or fallback summon stands in and is swapped once the figure is there.
      if (!figure) void this.figures.lib.request(figureId);
    }
    let body: THREE.Object3D;
    if (figure) {
      body = new THREE.Group();
      if (e.id === selfId) figure.markLocal();
      body.add(figure.object);
    } else if (key === "projectile" && e.subtype === "basic" && e.sourceId !== null) {
      const src = this.visuals.get(e.sourceId);
      const srcFig = src?.figureId ?? null;
      if (srcFig && figureFxOf(srcFig)) {
        body = new THREE.Mesh(figureBoltGeometry(), figureBoltMaterial(srcFig, TEAM_COLOR[team]));
      } else {
        body = new THREE.Mesh(shape.geometry, this.material(key, team));
      }
    } else if (summon) {
      body = this.fieldKit.actor(summon, team);
    } else if (key === "pickup" || UNIT_MODEL[key]) {
      const name = key === "pickup" ? "pickup_" + e.subtype.toLowerCase() : UNIT_MODEL[key];
      body = new THREE.Group();
      const pose = fieldOpening(name, unitLedHex(key, team));
      pose.scale.setScalar(key === "relay" ? fitStructureFootprint(UNIT_TABLE.relay.radius, e.radius) : MODEL_SCALE[key] ?? 1);
      pose.position.y = MODEL_LIFT[key] ?? 0;
      body.add(pose);
    } else {
      const pose = figureId && this.figures ? openingActor(figureId, TEAM_COLOR[team], this.figures.lib.outlines) : null;
      body = pose ?? new THREE.Mesh(shape.geometry, this.material(key, team));
    }
    group.add(body);
    let shot: ShotFx | null = null;
    if (key === "projectile" && e.sourceId !== null) {
      const muzzle = this.world ? this.world.muzzle(e.sourceId) : null;
      if (muzzle) {
        // A structure's shot: a bolt from the muzzle, not a ball from the middle of the tower.
        const t = e.targetId !== null ? this.visuals.get(e.targetId) : undefined;
        shot = { offset: muzzle.clone().sub(_v.set(origin.x, 1.0, origin.y)), startDist: t ? Math.hypot(t.x - origin.x, t.y - origin.y) : 0, born: this.now, bolt: true };
      } else {
        const src = this.visuals.get(e.sourceId);
        const profile = src?.figureId ? figureFxOf(src.figureId) : null;
        const anchored = src?.figure && profile
          ? src.figure.muzzleWorld(profile.muzzle.bone, profile.muzzle.localOffset, _v)
          : this.modelMuzzle(e.sourceId, _v);
        if (anchored) {
          const t = e.targetId !== null ? this.visuals.get(e.targetId) : undefined;
          shot = { offset: new THREE.Vector3(_v.x - origin.x, _v.y - 1.0, _v.z - origin.y),
            startDist: t ? Math.hypot(t.x-origin.x, t.y-origin.y) : 0, born:this.now, bolt:false, amplified: origin.amplified };
        }
      }
    }
    if (key === "projectile" && e.subtype === "basic" && e.sourceId !== null && this.biteSources.has(e.sourceId)) {
      // BITE: the shot of a holder burns (an ember around the ball, a short flame behind it).
      const ember = new THREE.Group();
      ember.add(new THREE.Mesh(this.emberGeo, this.emberMat), new THREE.Mesh(this.emberTailGeo, this.emberMat));
      ember.name = "bite";
      // The group turns to the direction of travel, so the flame (towards -z) trails behind.
      body.add(ember);
    }
    let ring: THREE.Mesh | null = null;
    if (key === "operative") {
      const own = e.id === selfId;
      ring = new THREE.Mesh(this.ringQuad, teamRingMaterial(TEAM_COLOR[team], own));
      ring.position.y = RING_ELEVATION;
      ring.renderOrder = own ? 13 : 2;
      group.add(ring);
    }
    this.scene.add(group);
    const respawnAt = this.pendingRespawn.get(e.id);
    if (figure && respawnAt !== undefined && this.now - respawnAt < 1.5) figure.director.respawn(respawnAt);
    this.pendingRespawn.delete(e.id);
    const um = key === "operative" || key === "projectile" || key === "pickup" ? null : this.unitModel(key, e);
    // Shots face their target from the start (the BITE flame trails behind); units face the enemy side.
    const t = key === "projectile" && e.targetId !== null ? this.visuals.get(e.targetId) : undefined;
    const yaw = t ? Math.atan2(t.x - e.x, t.y - e.y) : team === "B" ? -Math.PI / 2 : Math.PI / 2;
    const contact = new BodyContact();
    if (key !== "projectile" && key !== "pickup") contact.attach(body, !figure);
    return { group, body, um, figure, figureId, holoMode, bornAt: this.now, ring, shape, key, team, stamp: 0, yaw, contact, x: e.x, y: e.y, speed: 0, stepX: 0, stepY: 0, speedTrack: newSpeedTrack(), seenAt: this.now, e, shot, concealShown: 0, conceal: null };
  }

  /** A placeholder whose figure has finished loading takes the figure. */
  private upgrade(v: UnitVisual, own: boolean): void {
    if (v.figure || !v.figureId || !this.figures || this.figures.lib.state(v.figureId) !== "ready") return;
    const figure = this.figures.lib.create(v.figureId, TEAM_COLOR[v.team]);
    if (!figure) return;
    if (v.holoMode) applyHologramEffect(figure.object, v.holoMode, TEAM_COLOR[v.team], this.fieldKit.clock);
    v.group.remove(v.body);
    const body = new THREE.Group();
    body.add(figure.object);
    v.group.add(body);
    v.body = body;
    v.figure = figure;
    if (own) figure.markLocal();
    v.contact.attach(body);
  }

  /**
   * An attack starts on screen (the shot leaves now): the model's attack clip with its hit now, or the figure's
   * ranged attack with its `fire` marker now (the strike when the target stands within reach). `predicted`: the own
   * Operative's predicted shot.
   */
  attackStart(id: number, targetId: number | null, predicted = false, time = this.now, clipOverride?: AttackClip): void {
    const v = this.visuals.get(id);
    if (!v) return;
    if (v.figure) {
      const t = targetId !== null ? this.visuals.get(targetId) : undefined;
      const clip: AttackClip = clipOverride ?? (t ? attackClipFor(Math.hypot(t.x - v.x, t.y - v.y), v.e.radius, t.e.radius) : "attack_ranged");
      v.figure.director.attack(time, clip, predicted);
    } else if (v.um) {
      if (v.e.subtype === "wrecker") v.um.anim.prepareSlam(time);
      else v.um.anim.attack(time, this.world?.period(v.e) ?? 0);
    } else if (fieldActor(v.e)) {
      this.fieldKit.triggerAttack(v.body, time, targetId);
    }
  }

  /** A cast starts: the figure's cast clip, its `cast` marker when the wind-up ends (`windup` seconds from now). */
  castStart(id: number, clip: CastClip | "dash", windup: number, predicted = false): void {
    const f = this.visuals.get(id)?.figure;
    if (!f) return;
    if (clip === "dash") f.director.dash(this.now + Math.max(0, windup));
    else f.director.cast(this.now, clip, windup, predicted);
  }

  /** Smoothly retimes an active cast wind-up so its `cast` marker lands on the authoritative server hit frame. */
  retimeCast(id: number, clip: CastClip, remaining: number, time = this.now, predicted = true): void {
    this.visuals.get(id)?.figure?.director.retimeCast(time, clip, remaining, predicted);
  }

  /** Smoothly holds pre-launch dash coil anticipation until high-speed dash travel starts on screen. */
  retimeDash(id: number, remaining: number, time = this.now): void {
    this.visuals.get(id)?.figure?.director.retimeDash(time, remaining);
  }

  /** The own predicted cast was refused: the figure goes back to its base state. */
  takeBack(id: number): void {
    this.visuals.get(id)?.figure?.director.takeBack(this.now);
  }

  /** The unit comes back (respawn event); a figure plays getting up, now or when it is drawn again. */
  respawn(id: number): void {
    const f = this.visuals.get(id)?.figure;
    if (f) f.director.respawn(this.now);
    else this.pendingRespawn.set(id, this.now);
    if (this.pendingRespawn.size > 50) this.pendingRespawn.delete(this.pendingRespawn.keys().next().value as number);
  }

  /** Plays the Uplink arrival landing pose when an Operative completes its teleport onto the base pad. */
  uplinkArrive(id: number): void {
    this.visuals.get(id)?.figure?.director.uplinkArrive(this.now);
  }

  /** The figure of a unit (tests and the smoke run). */
  figureOf(id: number): FigureInstance | null {
    return this.visuals.get(id)?.figure ?? null;
  }

  /** The figure id of an Operative unit, or null. */
  figureIdOf(id: number): string | null {
    return this.visuals.get(id)?.figureId ?? null;
  }

  /** Writes the world-space position of a unit's bone into `out` without allocating. */
  boneWorld(id: number, boneName: string, out: THREE.Vector3, localOffset: readonly [number, number, number] | null = null): boolean {
    const f = this.visuals.get(id)?.figure;
    return f ? f.muzzleWorld(boneName, localOffset, out) : false;
  }

  /** Pre-coils a foreseen repeated basic attack wind-up (never delays the shot). */
  prepAttack(id: number, targetId: number | null, readyIn: number, time = this.now, clipOverride?: AttackClip): void {
    const v = this.visuals.get(id);
    if (!v?.figure) return;
    const t = targetId !== null ? this.visuals.get(targetId) : undefined;
    const clip: AttackClip = clipOverride ?? (t ? attackClipFor(Math.hypot(t.x - v.x, t.y - v.y), v.e.radius, t.e.radius) : "attack_ranged");
    v.figure.director.prepAttack(time, clip, readyIn);
  }

  /** Smoothly retimes an active pre-release wind-up onto an updated target release/strike time. */
  retimePrepAttack(id: number, targetId: number | null, readyIn: number, time = this.now, clipOverride?: AttackClip): void {
    const v = this.visuals.get(id);
    if (!v?.figure) return;
    const t = targetId !== null ? this.visuals.get(targetId) : undefined;
    const clip: AttackClip = clipOverride ?? (t ? attackClipFor(Math.hypot(t.x - v.x, t.y - v.y), v.e.radius, t.e.radius) : "attack_ranged");
    v.figure.director.retimePrepAttack(time, clip, readyIn);
  }

  /** Cancels an active pre-release attack wind-up if the pending strike was aborted. */
  cancelPrepAttack(id: number): void {
    this.visuals.get(id)?.figure?.director.cancelPrepAttack();
  }

  /** The attack clip of a unit's model (placeholders show the muzzle flash only). */
  attackAnim(id: number): void {
    this.attackStart(id, null);
  }

  /** Keep the last visible pose at the site of a confirmed death. */
  slam(id: number, time: number): void {
    const v = this.visuals.get(id);
    v?.um?.anim.landSlam(time, this.world?.period(v.e) ?? 0);
  }

  kill(id: number, time = this.now): void {
    const v = this.visuals.get(id);
    if (!v) return;
    if (v.key === "operative") {
      if (v.ring?.renderOrder === 13) v.figure?.setOutline(false);
      if (v.ring) {
        v.group.remove(v.ring);
        (v.ring.material as THREE.Material).dispose();
      }
      this.fallen.push(new FallenBody(v.group, v.body, v.figure, time, TEAM_COLOR[v.team], v.contact));
      this.visuals.delete(id);
      return;
    }
    if (!v.um || v.um.anim.deathSeconds <= 0 || this.graybox) return;
    v.um.anim.death(this.now);
    this.scene.remove(v.group);
    const boss = v.e.subtype === "wrecker";
    const isWrecker = boss || v.key === "wrecker" || v.key === "mech";
    const drone = v.e.kind === "drone" && !boss;
    const fadeSec = isWrecker ? 0.65 : drone ? 0.35 : 0.25;
    const holdSec = isWrecker ? v.um.anim.deathSeconds * 0.72 : v.um.anim.deathSeconds;
    const total = holdSec + fadeSec;
    const yaw = boss ? fallDirection(v.x, v.y, [...this.visuals.values()].filter(u => u.key === "operative"), v.yaw) : v.yaw;
    this.corpses.push({
      group: v.group,
      um: v.um,
      key: v.key,
      x: v.x,
      y: v.y,
      yaw,
      facing: v.yaw,
      left: total,
      total,
      fadeSec,
      landAt: boss ? this.now + v.um.anim.deathSeconds * 0.68 : null,
      boss,
      drone,
    });
    this.visuals.delete(id);
  }

  /**
   * The own figure shows as hidden from the enemy (the game's concealModel.ts: the core's flag, flipped at once by
   * an own attack or cast). Allies show the core's flag of their entity; enemies never carry it.
   */
  selfConcealed = false;

  /** A figure hidden from the enemy shows it: a ghosted body with a tinted outline and a dashed ring. */
  private drawConcealment(v: UnitVisual, hidden: boolean, seconds: number): void {
    v.concealShown = approach(v.concealShown, hidden ? 1 : 0, seconds);
    const shown = v.concealShown;
    if (shown > 0 && v.figure && v.conceal?.root !== v.figure.object) v.conceal = new ConcealLook(v.figure.object);
    if (v.conceal && v.conceal.root === v.figure?.object) v.conceal.set(shown);
    if (v.ring) (v.ring.material as THREE.ShaderMaterial).uniforms.conceal.value = shown;
  }

  /** Optional predicate pausing a figure's animation pose briefly during visual-only hit-stop (never alters sim timing). */
  isHitStopped: ((id: number, time: number) => boolean) | null = null;
  /** Extra offset of a unit's drawn body from the effect layer (lunge, recoil, hop); fills `out`, false when none. */
  bodyOffset: ((id: number, time: number, out: BodyOffset) => boolean) | null = null;

  /**
   * Draws the given entities; visuals of entities not given are removed. `frustum`: the camera's view, figures and
   * models outside it are neither posed nor drawn.
   */
  sync(list: UnitDrawInfo[], selfId: number, seconds: number, time: number, frustum: THREE.Frustum | null = null): void {
    this.stamp++;
    this.now = time;
    concealClock.value = time;
    this.figureFrame.posed = 0;
    this.figureFrame.skipped = 0;
    this.figureFrame.placeholders = 0;
    const models = this.world?.layer ?? null;
    models?.begin(this.fieldNear);
    for (const s of list) {
      let v = this.visuals.get(s.e.id);
      // Relay capture transitions its LED colour smoothly without dropping the model or snapping its sweep.
      if (v && v.key === "relay" && shapeKey(s.e) === "relay" && v.team !== s.e.team && v.um) {
        v.team = s.e.team as Team;
        v.um.colorFrom = v.um.color.clone();
        v.um.colorTarget = new THREE.Color(unitLedHex("relay", v.team));
        v.um.colorBlend = 0;
      } else if (v && (v.key !== shapeKey(s.e) || v.team !== s.e.team)) {
        this.drop(s.e.id, v);
        v = undefined;
      }
      if (!v) {
        v = this.create(s.e, selfId, s);
        this.visuals.set(s.e.id, v);
      }
      v.stamp = this.stamp;
      v.e = s.e;
      // The step is divided by the time that really passed: `seconds` is capped after a stalled frame.
      v.stepX = s.x - v.x;
      v.stepY = s.y - v.y;
      const speed = drawnSpeed(v.speedTrack, Math.hypot(v.stepX, v.stepY), Math.max(seconds, time - v.seenAt));
      v.speed = speed;
      v.seenAt = time;
      if (v.figureId && !v.figure) {
        this.upgrade(v, s.e.id === selfId);
        if (!v.figure) this.figureFrame.placeholders++;
      }
      // A model that arrived after the unit was first drawn takes over now.
      if (!v.um && this.world && v.key !== "operative" && v.key !== "projectile" && v.key !== "pickup") v.um = this.unitModel(v.key, s.e);
      v.x = s.x;
      v.y = s.y;
      v.contact.update(time);
      v.group.position.set(s.x, 0, s.y);
      const sizeScale = chassisScale(v.key,s.e.radius,this.balance.operative.radius);
      if (v.ring) v.ring.scale.setScalar(sizeScale);
      this.drawConcealment(v, s.e.id === selfId ? this.selfConcealed : s.e.hidden, seconds);
      const victim = v.e.subtype === "wrecker" && v.e.targetId !== null ? this.visuals.get(v.e.targetId) : undefined;
      const mace = victim && v.um ? maceContact(s, { x: victim.x, y: victim.y, radius: victim.e.radius }, v.um.scale) : null;
      if (mace) {
        v.yaw = mace.yaw;
      } else if ((v.releaseFacingUntil ?? -Infinity) <= time && (s.dx !== 0 || s.dy !== 0)) {
        const want = Math.atan2(s.dx, s.dy);
        let d = want - v.yaw;
        while (d > Math.PI) d -= 2 * Math.PI;
        while (d < -Math.PI) d += 2 * Math.PI;
        const uplinkRate = v.figureId ? UPLINK_YAW_RATE[v.figureId] : undefined;
        const slowUplinkTurn = uplinkRate !== undefined
          && (v.figure?.director.chosen === "uplink" || this.figures?.state(s.e, speed).channel === "uplink");
        v.yaw += d * Math.min(1, seconds * (slowUplinkTurn ? uplinkRate : 14));
      }
      v.group.rotation.y = v.yaw;
      if (v.contact.dx || v.contact.dy || v.body.position.x || v.body.position.z) {
        const c = Math.cos(v.yaw), sin = Math.sin(v.yaw);
        v.body.position.x = c * v.contact.dx - sin * v.contact.dy;
        v.body.position.z = sin * v.contact.dx + c * v.contact.dy;
      }
      if (this.bodyOffset?.(s.e.id, time, _offset)) {
        const c = Math.cos(v.yaw), sin = Math.sin(v.yaw);
        v.body.position.x += c * _offset.x - sin * _offset.z;
        v.body.position.z += sin * _offset.x + c * _offset.z;
        v.body.position.y = _offset.lift;
        v.body.rotation.x = sin * _offset.tiltX + c * _offset.tiltZ;
        v.body.rotation.z = sin * _offset.tiltZ - c * _offset.tiltX;
        v.offsetByEffect = true;
      } else if (v.offsetByEffect) {
        v.body.position.y = 0;
        v.body.rotation.x = 0;
        v.body.rotation.z = 0;
        v.offsetByEffect = false;
      }
      if (v.figure && this.figures) {
        if (v.holoMode) {
          this.fieldKit.clock.value = time;
          const u = Math.max(0, Math.min(1, (time - v.bornAt) / 0.24));
          const matY = Math.max(0.1, 1 - (1 - u) ** 3);
          const matXZ = 0.84 + 0.16 * matY;
          v.body.scale.set(sizeScale * matXZ, sizeScale * matY, sizeScale * matXZ);
        } else {
          v.body.scale.setScalar(sizeScale);
        }
        _sphere.center.set(s.x, FIGURE_CULL.y * sizeScale, s.y);
        _sphere.radius = FIGURE_CULL.r * sizeScale;
        const inView = frustum === null || frustum.intersectsSphere(_sphere);
        v.body.visible = inView;
        if (inView) {
          v.figure.setDetail(this.figureNear);
          if (!v.contact.holdPose(time) && !this.isHitStopped?.(s.e.id, time)) {
            v.figure.update(time, seconds, this.figures.state(s.e, speed));
          }
          this.figureFrame.posed++;
        } else {
          v.figure.skip();
          this.figureFrame.skipped++;
        }
        continue;
      }
      if (v.um && models && !this.graybox) {
        v.body.visible = false;
        if (v.um.colorTarget && v.um.colorFrom && v.um.colorBlend !== undefined) {
          v.um.colorBlend = Math.min(1, v.um.colorBlend + seconds / 0.38);
          const k = v.um.colorBlend;
          const smooth = k * k * (3 - 2 * k);
          v.um.color.copy(v.um.colorFrom).lerp(v.um.colorTarget, smooth);
          if (k >= 1) {
            v.um.colorFrom = undefined;
            v.um.colorTarget = undefined;
            v.um.colorBlend = undefined;
          }
        }
        const h = v.um.tpl.entry.height * v.um.scale;
        _sphere.center.set(s.x, h * 0.5, s.y);
        _sphere.radius = Math.max(1, h);
        // Units outside the view are neither animated nor drawn.
        if (frustum === null || frustum.intersectsSphere(_sphere)) {
          const pose = v.um.anim.update(time, speed);
          const stride = mace && pose.clip === "attack" ? Math.max(0, 1 - Math.abs(pose.time - 0.8) / 0.25) : 0;
          const sway = pose.clip === "move" && v.e.kind === "drone" && v.e.subtype !== "wrecker"
            ? Math.sin(pose.time * Math.PI * 2 / v.um.tpl.entry.clips.move.duration) * 0.075 * pose.mix : 0;
          models.draw(v.um.tpl, s.x + v.contact.dx + (mace?.stepX ?? 0) * stride + Math.cos(v.yaw) * sway,
            s.y + v.contact.dy + (mace?.stepY ?? 0) * stride - Math.sin(v.yaw) * sway,
            v.yaw, v.um.scale, pose, v.um.color, v.um.lift, v.contact.light.value, v.contact.color.value);
        } else {
          models.skip();
        }
        continue;
      }
      v.body.visible = true;
      const summon = fieldActor(s.e);
      if (summon) {
        const recentTarget = summon === "turret" && ((v.body.userData.targetUntil as number | undefined) ?? -1) > time
          ? (v.body.userData.targetId as number | null | undefined) ?? null
          : null;
        const tid = s.e.targetId ?? recentTarget;
        const target = summon === "turret" && tid !== null ? this.visuals.get(tid) : undefined;
        const yaw = target ? Math.atan2(target.x - s.x, target.y - s.y) - v.yaw : 0;
        if (this.fieldKit.dress(v.body, summon, v.team, yaw, this.fieldNear, { speed, dt: seconds, now: time, hasTarget: target !== undefined })) {
          v.contact.attach(v.body, true);
        }
      }
      if (v.key === "pickup") v.body.rotation.y = time * 2;
      if (v.key === "projectile") {
        v.group.position.y = 1.0;
        const fx = v.shot;
        if (fx) {
          const t = v.e.targetId !== null ? this.visuals.get(v.e.targetId) : undefined;
          const k = fx.startDist > 0 && t ? Math.min(1, Math.hypot(t.x - s.x, t.y - s.y) / fx.startDist) : Math.max(0, 1 - (time - fx.born) / 0.3);
          v.group.position.set(s.x + fx.offset.x * k, 1.0 + fx.offset.y * k, s.y + fx.offset.z * k);
          if (t) v.group.lookAt(t.x, fx.bolt ? 0.9 : 0.65, t.y);
        }
      }
      v.body.scale.setScalar(sizeScale);
      if (v.shot && !v.shot.bolt) v.body.scale.z *= Math.min(1, 0.12 + (time-v.shot.born)*14);
      if (v.shot?.amplified) { v.body.scale.x *= 1.65; v.body.scale.y *= 1.65; }
    }
    for (const [id, v] of this.visuals) if (v.stamp !== this.stamp) this.drop(id, v);
    for (let i = this.fallen.length - 1; i >= 0; i--) {
      if (!this.fallen[i].draw(time, seconds, this.figureNear)) {
        this.fallen[i].dispose();
        this.fallen.splice(i, 1);
      }
    }
    for (let i = this.corpses.length - 1; i >= 0; i--) {
      const c = this.corpses[i];
      c.left -= seconds;
      if (c.landAt !== null && time >= c.landAt) {
        this.landings.push({ x: c.x + Math.sin(c.yaw) * 1.45, y: c.y + Math.cos(c.yaw) * 1.45 });
        c.landAt = null;
      }
      if (c.left <= 0) {
        if (c.boss) this.despawns.push({ x: c.x, y: c.y });
        this.scene.remove(c.group);
        this.corpses.splice(i, 1);
        continue;
      }
      if (models) {
        _sphere.center.set(c.x, 0.5, c.y);
        _sphere.radius = 2.0;
        if (frustum === null || frustum.intersectsSphere(_sphere)) {
          const age = c.total - c.left;
          const turn = Math.atan2(Math.sin(c.yaw - c.facing), Math.cos(c.yaw - c.facing));
          const facing = c.facing + turn * Math.min(1, age / 0.58);
          const isWrecker = c.boss || c.key === "wrecker" || c.key === "mech";
          const fade = c.left < c.fadeSec ? Math.max(0, c.left / c.fadeSec) : 1;
          const ease = 1 - fade * fade;
          const sink = ease * (isWrecker ? 2.4 : 0.42);
          const scale = c.um.scale * (c.drone ? fade : isWrecker ? (0.35 + 0.65 * fade) : (0.65 + 0.35 * fade));
          models.draw(c.um.tpl, c.x, c.y, facing, scale, c.um.anim.update(time, 0), c.um.color, c.um.lift - sink);
        }
      }
    }
    models?.end();
  }

  /** A hit taken: the figure flinches, a placeholder squashes briefly. */
  hit(id: number, hit = hitScale(1, 10, "observed", false), dx = 0, dy = 1, color = 0xffffff): void {
    const v = this.visuals.get(id);
    if (!v) return;
    v.contact.strike(performance.now() / 1000, hit, dx, dy, color);
    if (v.figure && hit.displacement > 0) v.figure.director.hit(performance.now() / 1000, hit.heavy, hit.hold);
  }

  face(id: number, x: number, y: number, release = false): void {
    const v = this.visuals.get(id);
    if (!v) return;
    const dx = x - v.x;
    const dy = y - v.y;
    if (dx * dx + dy * dy <= 1e-4) return;
    v.yaw = Math.atan2(dx, dy);
    if (release) {
      v.group.rotation.y = v.yaw;
      v.releaseFacingUntil = performance.now() / 1000 + 0.14;
    }
  }

  private drop(id: number, v: UnitVisual): void {
    this.scene.remove(v.group);
    if (v.ring) (v.ring.material as THREE.Material).dispose();
    v.figure?.dispose();
    this.visuals.delete(id);
  }

  /** Health bars of all units, plus the last-hit mark on enemy Drones when `ownDamage` is given. */
  bars(layer: BarLayer, myTeam: TeamName, selfId: number, ownDamage: number | null, focus: number | null = null): void {
    const ordered = [...this.visuals.values()].filter(v => v.shape.barWidth > 0);
    const priority = (v: UnitVisual) => v.e.id === selfId ? 3 : v.e.id === focus ? 2 : v.key === "operative" ? 1 : 0;
    ordered.sort((a,b) => priority(a) - priority(b) || a.e.id - b.e.id);
    for (const v of ordered) {
      const e = v.e;
      if (e.inert) continue;
      const frac = e.maxIntegrity > 0 ? e.integrity / e.maxIntegrity : 0;
      let mark = -1;
      if (ownDamage !== null && e.kind === "drone" && e.team !== myTeam) {
        const type = this.balance.drones.types[e.subtype as "melee" | "ranged" | "siege"];
        const dealt = (ownDamage * 100) / (100 + (type?.plating ?? 0));
        mark = dealt / e.maxIntegrity;
      }
      const own = e.id === selfId;
      const op = e.kind === "operative";
      const sizeScale = chassisScale(v.key, e.radius, this.balance.operative.radius);
      const barH = v.shape.barHeight * sizeScale + (v.figure?.barLift ?? 0);
      const barW = v.shape.barWidth * (own ? 1.25 : 1) * (1 + (sizeScale - 1) * 0.3);
      layer.add(v.x, barH, v.y, barW, own ? 0.28 : op ? 0.2 : 0.11, frac, TEAM_COLOR[v.team], mark, 1, { key: e.id, segments: op ? Math.round(e.maxIntegrity / 100) : 0, own });
    }
  }

  dispose(): void {
    this.fieldKit.dispose();
    for (const [id, v] of this.visuals) this.drop(id, v);
    for (const body of this.fallen) body.dispose();
    this.fallen.length = 0;
    for (const c of this.corpses) this.scene.remove(c.group);
    this.corpses.length = 0;
    this.landings.length = 0;
    this.despawns.length = 0;
    for (const m of this.materials.values()) m.dispose();
    for (const s of Object.values(this.shapes)) s.geometry?.dispose();
    this.emberGeo.dispose();
    this.emberTailGeo.dispose();
    this.emberMat.dispose();
  }
}

// ---------------------------------------------------------------------------------------------------------------
// Structures

interface StructureVisual {
  group: THREE.Group;
  /** The graybox body (kept for the before/after and as the stand-in while the model loads or if it fails). */
  placeholder: THREE.Group;
  opening: THREE.Mesh | null;
  upper: THREE.Group;
  accent: THREE.MeshLambertMaterial;
  shell: THREE.MeshLambertMaterial;
  kind: MapData["structures"][number]["kind"];
  team: "A" | "B";
  barHeight: number;
  /** Last Integrity the team saw, shown while the structure is in fog. */
  known: number;
  model: StructureModel | null;
  director: StructureDirector | null;
  id: number;
  x: number;
  y: number;
  /** Aim: yaw relative to the structure and pitch below the horizon, eased towards the target. */
  aim: number;
  pitch: number;
  /** Next muzzle (two-barrel structures alternate). */
  barrel: number;
  /** What the director made of the state (smoke report). */
  state: string;
}

/** What the structure layer needs from the match. */
export interface StructureHooks {
  fracture?(x: number, y: number): void;
  /** Loaded model of `node`, `gate` or `core`, or null. */
  template(model: string): StructureTemplate | null;
  /** Drawn position of a unit by handle, or null. */
  pos(id: number): { x: number; y: number } | null;
  /** The render tick and the tick rate (the Gate's recharge). */
  tick(): number;
  tickRate: number;
  outlines: boolean;
  /** Draw the structures' reduced meshes (a software renderer). */
  lowDetail?: boolean;
  /** Does a sphere at (x, h / 2, y) of radius r touch the view? Structures outside it are neither posed nor drawn. */
  inView?(x: number, y: number, r: number): boolean;
}

const AIM_RATE = 5;

export class StructureLayer {
  readonly visuals: StructureVisual[] = [];
  private readonly scene: THREE.Scene;
  private readonly balance: BalanceData;
  private readonly hooks: StructureHooks | null;
  /** Draw the graybox bodies instead of the models (the smoke run's before/after). */
  graybox = false;

  constructor(scene: THREE.Scene, map: MapData, balance: BalanceData, hooks: StructureHooks | null = null) {
    this.scene = scene;
    this.balance = balance;
    this.hooks = hooks;
    for (const s of map.structures) {
      const team = s.team;
      const r = balance.structures[s.kind].radius;
      const group = new THREE.Group();
      group.position.set(s.x, 0, s.y);
      const placeholder = new THREE.Group();
      group.add(placeholder);
      const shell = new THREE.MeshLambertMaterial({ color: 0x4a5266 });
      const accent = new THREE.MeshLambertMaterial({ color: TEAM_COLOR[team], emissive: new THREE.Color(TEAM_COLOR[team]).multiplyScalar(0.5) });
      const upper = new THREE.Group();
      const base = new THREE.Mesh(new THREE.CylinderGeometry(r, r, 0.5, s.kind === "core" ? 8 : 16).translate(0, 0.25, 0), shell);
      placeholder.add(base);
      let barHeight = 6;
      if (s.kind === "outer" || s.kind === "middle") {
        const tall = s.kind === "middle" ? 5.4 : 4.8;
        upper.add(new THREE.Mesh(new THREE.CylinderGeometry(0.35, 0.55, tall, 10).translate(0, tall / 2, 0), shell));
        upper.add(new THREE.Mesh(new THREE.TorusGeometry(0.75, 0.12, 8, 24).rotateX(Math.PI / 2).translate(0, tall - 0.6, 0), accent));
        upper.add(new THREE.Mesh(new THREE.OctahedronGeometry(0.45).translate(0, tall + 0.2, 0), accent));
        barHeight = tall + 1.4;
      } else if (s.kind === "gate") {
        upper.add(new THREE.Mesh(new THREE.BoxGeometry(0.7, 3.6, 0.7).translate(-1.2, 2.3, 0), shell));
        upper.add(new THREE.Mesh(new THREE.BoxGeometry(0.7, 3.6, 0.7).translate(1.2, 2.3, 0), shell));
        upper.add(new THREE.Mesh(new THREE.BoxGeometry(3.4, 1.4, 2.4).translate(0, 4.6, 0), shell));
        upper.add(new THREE.Mesh(new THREE.BoxGeometry(3.5, 0.3, 2.5).translate(0, 4.3, 0), accent));
        upper.add(new THREE.Mesh(new THREE.BoxGeometry(0.5, 0.5, 1.6).translate(0, 4.6, 1.6), accent));
        barHeight = 6.6;
      } else {
        upper.add(new THREE.Mesh(new THREE.CylinderGeometry(2.5, 3.0, 2.6, 8).translate(0, 1.8, 0), shell));
        upper.add(new THREE.Mesh(new THREE.OctahedronGeometry(1.5).translate(0, 4.6, 0), accent));
        upper.add(new THREE.Mesh(new THREE.TorusGeometry(2.6, 0.15, 8, 32).rotateX(Math.PI / 2).translate(0, 3.1, 0), accent));
        barHeight = 7.2;
      }
      placeholder.add(upper);
      scene.add(group);
      // At rest a structure looks down its lane, towards the enemy.
      const aim = team === "A" ? Math.PI / 2 : -Math.PI / 2;
      const opening = s.kind === "core" && hooks && !hooks.template("core") ? openingActor("core", TEAM_COLOR[team], hooks.outlines) : null;
      if (opening) {
        const scale = fitStructureFootprint(STRUCTURE_TABLE.core.radius, r);
        opening.scale.setScalar(scale);
        barHeight = STRUCTURE_TABLE.core.height * scale + 0.9;
        opening.rotation.y = team === "B" ? Math.PI : 0;
        group.add(opening);
      }
      this.visuals.push({ group, placeholder, opening, upper, accent, shell, kind: s.kind, team, barHeight, known: balance.structures[s.kind].integrity, model: null, director: null, id: 0, x: s.x, y: s.y, aim, pitch: 0, barrel: 0, state: "" });
    }
  }

  /** Takes models that have arrived. */
  private upgrade(v: StructureVisual): void {
    if (v.model || !this.hooks) return;
    const name = STRUCTURE_MODEL[v.kind];
    const tpl = name ? this.hooks.template(name) : null;
    if (!tpl) return;
    v.model = new StructureModel(tpl, new THREE.Color(TEAM_COLOR[v.team]), this.hooks.outlines, this.hooks.lowDetail ?? false);
    const scale = fitStructureFootprint(tpl.entry.radius, this.balance.structures[v.kind].radius);
    v.model.object.scale.setScalar(scale);
    v.director = new StructureDirector(specOf(tpl.entry));
    v.group.add(v.model.object);
    // Health bar above the model's top.
    v.barHeight = tpl.entry.height * scale + (v.kind === "core" ? 0.9 : 1.1);
  }

  /** Seconds between two shots of a structure (the Core fires more slowly while both Gates are down). */
  private period(v: StructureVisual, structures: StructureView[]): number {
    const data = this.balance.structures[v.kind as "outer"];
    let aps = data?.attack.attacksPerSecond ?? 1;
    if (v.kind === "core") {
      const gates = structures.filter((s) => s.team === v.team && s.kind === "gate");
      const factor = (this.balance.structures.core as { allGatesDownAttackRateFactor?: number }).allGatesDownAttackRateFactor ?? 1;
      if (gates.length >= 2 && gates.every((g) => g.status !== "up")) aps *= factor;
    }
    return aps > 0 ? 1 / aps : 0;
  }

  private latest: StructureView[] = [];

  /** The attack of a structure, by its handle: the shot leaves now. */
  attackAnim(id: number, now = performance.now() / 1000): void {
    for (const v of this.visuals) {
      if (v.id !== id) continue;
      v.director?.attack(now, this.period(v, this.latest));
      v.barrel++;
    }
  }

  /** Where the next shot of a structure leaves (its muzzle), or null without a model. */
  muzzleOf(id: number): THREE.Vector3 | null {
    for (const v of this.visuals) {
      if (v.id !== id || !v.model || this.graybox) continue;
      return v.model.muzzle(v.barrel, new THREE.Vector3());
    }
    return null;
  }

  /** The aim of a structure as drawn (for the aim line): its muzzle and its target's position. */
  aimOf(id: number): { from: THREE.Vector3; kind: string } | null {
    for (const v of this.visuals) if (v.id === id) {
      const from = v.model && !this.graybox ? v.model.muzzle(v.barrel, new THREE.Vector3()) : new THREE.Vector3(v.x, v.barHeight - 1.5, v.y);
      if (v.kind === "gate") from.y += 0.6;
      return { from, kind: v.kind };
    }
    return null;
  }

  /** State names as the director made them (smoke report). */
  states(): Record<string, string> {
    const out: Record<string, string> = {};
    for (const v of this.visuals) out[`${v.team}.${v.kind}.${v.x}.${v.y}`] = v.state;
    return out;
  }

  /**
   * Status from the view (public), Integrity while seen, the last seen Integrity in fog. `visibility` is the
   * fog field's value at the structure (0..1), which dims the graybox bodies the team does not see (the models take
   * the fog per pixel).
   */
  update(structures: StructureView[], visibility: (x: number, y: number) => number, bars: BarLayer, time: number, seconds = 0, clearBar = (_x: number, h: number, _y: number) => h): void {
    this.latest = structures;
    for (let i = 0; i < this.visuals.length && i < structures.length; i++) {
      const v = this.visuals[i];
      const s = structures[i];
      v.id = s.id;
      if (s.integrity !== null) v.known = s.integrity;
      const up = s.status === "up";
      this.upgrade(v);
      v.group.position.set(s.x, 0, s.y);
      if (v.opening) v.opening.visible = !v.model && !this.graybox && up && !s.vulnerable;
      const frac = s.maxIntegrity > 0 ? v.known / s.maxIntegrity : 0;
      if (v.model && v.director && !this.graybox && this.hooks) {
        v.placeholder.visible = false;
        v.model.object.visible = true;
        const gate = this.balance.structures.gate as { downSeconds?: number; returnIntegrityFraction?: number };
        const downTicks = (gate.downSeconds ?? 0) * this.hooks.tickRate;
        const recharge = s.status === "down" && s.backOnlineTick !== null && downTicks > 0 ? 1 - (s.backOnlineTick - this.hooks.tick()) / downTicks : null;
        const pose = v.director.update({ now: time, status: s.status, vulnerable: s.vulnerable, integrity: frac, recharge, returnLevel: gate.returnIntegrityFraction ?? 0.5, hasTarget: s.targetId !== null });
        if ((v.kind === "outer" || v.kind === "middle") && v.state === "intact" && pose.state === "damaged" && s.visible) this.hooks.fracture?.(v.x, v.y);
        v.state = pose.state;
        // Turn to the target (eased), hold the last aim without one; a Gate that is down keeps its aim.
        const t = s.targetId !== null && up ? this.hooks.pos(s.targetId) : null;
        if (t) {
          const want = Math.atan2(t.x - s.x, t.y - s.y);
          let d = want - v.aim;
          while (d > Math.PI) d -= 2 * Math.PI;
          while (d < -Math.PI) d += 2 * Math.PI;
          v.aim += Math.sign(d) * Math.min(Math.abs(d), AIM_RATE * Math.max(seconds, 1 / 120));
          const pitch = v.model.pitchTo(Math.hypot(t.x - s.x, t.y - s.y), 0.6);
          v.pitch += (pitch - v.pitch) * Math.min(1, seconds * 8);
        } else if (!up) {
          v.pitch *= Math.max(0, 1 - seconds * 2);
        }
        const e = v.model.tpl.entry;
        const seen = this.hooks.inView ? this.hooks.inView(s.x, s.y, Math.max(e.radius, e.height * 0.6)) : true;
        v.model.object.visible = seen;
        if (seen) v.model.apply(pose, v.aim, v.pitch);
        if (up) bars.add(s.x, clearBar(s.x, v.barHeight, s.y), s.y, v.kind === "core" ? 4 : v.kind === "gate" ? 3 : 2, 0.3, up ? frac : 0, TEAM_COLOR[v.team], -1, s.visible ? 1 : 0.45, { key: 1e6 + s.id });
        continue;
      }
      if (v.model) v.model.object.visible = false;
      v.placeholder.visible = !v.opening?.visible;
      const lit = 0.35 + 0.65 * visibility(s.x, s.y);
      v.upper.visible = up || (v.kind === "gate" && s.status === "down");
      const accentColor = new THREE.Color(TEAM_COLOR[v.team]);
      if (!up) accentColor.multiplyScalar(0.25);
      v.accent.color.copy(accentColor).multiplyScalar(lit);
      v.accent.emissive.copy(accentColor).multiplyScalar(up ? 0.5 * lit * (s.vulnerable ? 1 : 0.6) : 0.05);
      v.shell.color.setHex(s.vulnerable || !up ? 0x4a5266 : 0x3a4152).multiplyScalar(lit);
      if (s.status === "down") v.upper.position.y = -1.2 + Math.sin(time * 2) * 0.05;
      else v.upper.position.y = 0;
      if (!up) continue;
      const fallbackHeight = v.kind === "outer" || v.kind === "middle" ? (v.kind === "middle" ? 6.8 : 6.2) : v.kind === "gate" ? 6.6 : 7.2;
      const height = v.opening?.visible ? v.barHeight : fallbackHeight;
      bars.add(s.x, clearBar(s.x, height, s.y), s.y, v.kind === "core" ? 4 : v.kind === "gate" ? 3 : 2, 0.3, up ? frac : 0, TEAM_COLOR[v.team], -1, s.visible ? 1 : 0.45, { key: 1e6 + s.id });
    }
  }

  dispose(): void {
    for (const v of this.visuals) {
      this.scene.remove(v.group);
      v.placeholder.traverse((o) => {
        if (o instanceof THREE.Mesh) o.geometry.dispose();
      });
      v.model?.dispose();
    }
  }
}
