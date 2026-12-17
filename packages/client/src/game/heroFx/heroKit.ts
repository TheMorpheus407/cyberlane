// What one figure's ability effects are to the effect manager: a kit of handlers, one per beat of its kit
// (basic attack, casts, reactions, Uplink), drawn through the shared substrate (`sudoFx/fxKit.ts`: pooled meshes,
// sparks, lights, hit-stop, body motion). SUDO's kit was the first; every figure adds its own under its own
// directory and one line in `heroFx/registry.ts`.
import type * as THREE from "three";
import type { CastKind } from "../figureFx/types.ts";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { CutInLook } from "../sudoFx/cutIn.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../uplinkState.ts";

/** A pool of meshes a kit brings along (its own shapes and shaders); built only in matches the figure plays in. */
export interface HeroPoolSpec {
  geometry: () => THREE.BufferGeometry;
  fragment: string;
  count: number;
  renderOrder: number;
  /** Whether the fragment shader samples the shared flow texture `uNoise`. */
  noise: boolean;
  /** A ground decal: `uParam.w` carries a hold-then-fade over the mesh's life instead of the config's `p3`. */
  groundFade?: boolean;
  /** Vertex shader, if the shape needs more than `SUDO_MESH_VERT` hands on. */
  vertex?: string;
}

export interface HeroCast {
  kind: CastKind;
  shape: CastShape;
  ultimate: boolean;
  /** Distance a "move" cast covers. */
  dashLength: number;
  /** The caster's drawn figure, for afterimages of a "move" cast. */
  sourceRoot: THREE.Object3D | null;
}

export type BoneWorld = (unitId: number, bone: string, out: THREE.Vector3) => boolean;

export interface HeroFxKit {
  /** Bone that carries the charge while a basic attack winds up (`null`: no charge is drawn). */
  prepBone: string | null;
  /** Illustration of the ultimate's cut-in banner and the tag printed above the Program's name (`null`: no cut-in). */
  cutIn: CutInLook | null;
  /** Pools of the kit's own, by name; `FxKit.emit` reaches them under these names. */
  pools: Readonly<Record<string, HeroPoolSpec>>;

  basicPrep(fx: FxKit, now: number, unitId: number, mx: number, mh: number, my: number, teamHex: number, progress: number): void;
  basicRangedRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, mx: number, mh: number, my: number, dx: number, dy: number, teamHex: number, comboStep: number): void;
  /** The own figure's melee wind-up, `releaseIn` seconds before the release the attack clip is timed to. */
  basicMeleeWindup(fx: FxKit, now: number, unitId: number, dx: number, dy: number, releaseIn: number): void;
  /** `stepped`: the wind-up was seen, so the body is already moving into the strike. */
  basicMeleeRelease(fx: FxKit, now: number, unitId: number, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, stepped: boolean): void;
  /** Called on the server's hit tick; the time of this call is the truth the effect hangs on. */
  basicHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, comboStep: number, melee: boolean, sx?: number, sy?: number): void;

  /** Key press: anticipation. The release follows `cast.shape.windup` seconds later, when the server releases. */
  castAnticipation(fx: FxKit, now: number, cast: HeroCast): void;
  castRelease(fx: FxKit, now: number, cast: HeroCast): void;
  /** Every frame a Program shot of the figure is visible; `sx`,`sy` is where it was first seen, `shed` paces sparks. */
  projectileFrame(fx: FxKit, now: number, projId: number, sx: number, sy: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, shed: boolean): void;
  /** Every frame the figure moves at dash speed; `emit` paces the trail. */
  dashFrame(fx: FxKit, now: number, unitId: number, x: number, y: number, ux: number, uy: number, teamHex: number, emit: boolean): void;
  /** Per-target contact when one of the figure's Programs deals damage. */
  programHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void;

  /** Seconds between two motes of a running Uplink channel. */
  uplinkMoteInterval(progress: number, anticipation: number): number;
  uplinkChannel(fx: FxKit, now: number, ch: ActiveUplinkChannel, boneWorld: BoneWorld, mote: boolean): void;
  uplinkTransition(fx: FxKit, now: number, tr: UplinkTransition): void;

  takeHit(fx: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void;
  kill(fx: FxKit, now: number, vx: number, vy: number, teamHex: number): void;
  death(fx: FxKit, now: number, sx: number, sy: number, teamHex: number): void;
  /** Re-entry on the base pad. */
  respawn(fx: FxKit, now: number, bx: number, by: number, teamHex: number): void;

  /** The build's shared effects this kit draws its own version of; they are left out for the figure. */
  replaces?: readonly SharedEffect[];
  /** Every frame a basic shot of the figure is in flight, at its head; the hit follows through `basicHit`. */
  basicShotFrame?(fx: FxKit, now: number, shotId: number, x: number, h: number, y: number, ux: number, uy: number, teamHex: number, comboStep: number): void;
  /** Every frame the figure is drawn: for what has to stay on a hand or a prop (`boneWorld` reads its bones). */
  figureFrame?(fx: FxKit, now: number, unitId: number, x: number, y: number, teamHex: number, boneWorld: BoneWorld): void;
  /**
   * Every frame of the own figure's basic-attack wind-up, ranged or melee, from the moment its attack clip starts:
   * `releaseIn` seconds remain until the release (ranged) or the hit (melee) the clip is timed to.
   */
  basicWindupFrame?(fx: FxKit, now: number, unitId: number, melee: boolean, releaseIn: number): void;
  /**
   * Once as the own figure's basic-attack wind-up starts, ranged or melee (for melee after `basicMeleeWindup`):
   * where it stands, toward what, its team colour and the step of its combo; `releaseIn` as there.
   */
  basicWindupStart?(fx: FxKit, now: number, unitId: number, melee: boolean, ox: number, oy: number, dx: number, dy: number, teamHex: number, comboStep: number, releaseIn: number): void;
  /**
   * What the kit keeps per match beyond its pools: objects of its own, memory per unit, meshes that ride its sockets.
   * Built with the pools in a match the figure plays in, stepped after them every frame, disposed with the manager.
   * `boneWorld` reports false for a bone the skeleton does not have, so the stage can fall back by name.
   */
  stage?(scene: THREE.Scene, host: KitStageHost, boneWorld: BoneWorld): HeroKitStage;
}

/** The effect manager as a kit's stage sees it: the substrate and the density budget. */
export interface KitStageHost extends FxKit {
  /** In [0.45, 1]: with many effects alive, secondary particles and brightness come down. */
  readonly budgetScale: number;
}

export interface HeroKitStage {
  /** Animates the stage's own things; returns how many are alive, for the density budget. */
  update(now: number, camera: THREE.PerspectiveCamera): number;
  dispose(): void;
}

/** The build's shared effects a kit may take the place of (`HeroFxKit.replaces`). */
export type SharedEffect =
  /** The bolt or ball of a basic shot in flight. */
  | "shotBolt"
  /** The ribbons the build draws behind the attacking or casting hand (`figureFx` trails). */
  | "handTrails"
  /** The column on the base pad at re-entry. */
  | "respawnColumn"
  /** The older layer's impact of a basic attack on its target (`figureFx`). */
  | "basicImpact"
  /** The patterned fill of the own figure's cast telegraphs (aim preview, confirmation flash, cast in flight); their outline stays. */
  | "telegraphFill";
