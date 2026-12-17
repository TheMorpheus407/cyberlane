// What an ability's effect code needs from the effect manager: pooled meshes by name, sparks, lights, hit-stop.
// Ability modules draw through this, so each ability lives in its own file.
import type { FxLightPool } from "../fxLights.ts";
import type { BodyMotion } from "./bodyMotion.ts";
import type { HologramGhostPool } from "./ghostSnapshot.ts";
import type { SudoSparkPool } from "./sparks.ts";

export type FxPool =
  | "slashes"
  | "arcLines"
  | "spirals"
  | "domeArcs"
  | "fanBlades"
  | "wisps"
  | "cornerBrackets"
  | "spinners"
  | "starbursts"
  | "domes"
  | "columns"
  | "lances"
  | "helices"
  | "whips"
  | "seals"
  | "dashRibbons";

/** Motion and shader parameters of one pooled mesh over its life; anything left out keeps its start value. */
export interface FxMeshConfig {
  vx?: number;
  vy?: number;
  vz?: number;
  sx0?: number;
  sy0?: number;
  sz0?: number;
  sx1?: number;
  sy1?: number;
  sz1?: number;
  rx?: number;
  ry?: number;
  rz?: number;
  vrx?: number;
  vry?: number;
  vrz?: number;
  p1?: number;
  p2?: number;
  p3?: number;
  ex0?: number;
  ex1?: number;
  ex2?: number;
  ex3?: number;
  easePower?: number;
  tag?: number;
  /**
   * Rides a point of a unit (a socket of its skeleton) instead of standing in the world: the mesh's position is
   * then an offset from that point, read every frame. `anchorX/Y/Z` is where the point is taken to be until the
   * skeleton answers.
   */
  anchorUnit?: number;
  anchorKey?: string;
  anchorX?: number;
  anchorY?: number;
  anchorZ?: number;
  /** Turns the mesh's +Z toward this world point every frame and scales its length to the distance. */
  aimX?: number;
  aimY?: number;
  aimZ?: number;
  /** Faces the camera; `rz` then spins it in the screen plane. */
  billboard?: boolean;
}

export interface FxKit {
  readonly lights: FxLightPool;
  readonly sparks: SudoSparkPool;
  /** Afterimages of a drawn figure. */
  readonly ghosts: HologramGhostPool;
  /** Runs `fn` on the first frame at or after `dueAt` (seconds on the effect clock): staggered parts of one effect. */
  schedule(dueAt: number, fn: (now: number) => void): void;
  /** `pool`: one of the shared pools (`FxPool`) or a pool that the kit of a figure in this match declares. */
  emit(pool: FxPool | (string & {}), now: number, life: number, x: number, y: number, z: number, teamHex: number, accentHex: number, cfg: FxMeshConfig): void;
  /** Particle count after the density budget of a crowded fight. */
  scaledCount(n: number): number;
  triggerHitStop(unitId: number, now: number, durationSec: number): void;
  /** Lunge, recoil and hop of drawn bodies. */
  readonly motion: BodyMotion;
  /** A camera kick along a ground direction, if `unitId` is the viewer's own Operative and the settings allow it. */
  kick(unitId: number, dirX: number, dirZ: number, strengthPx: number, durationMs: number): void;
}

/** SUDO's warm apricot second colour (`docs/characters/sudo.md`). */
export const SUDO_APRICOT = 0xffb482;
/** The hot core of an impact; small on purpose. */
export const CORE_WHITE = 0xfff3e2;

/**
 * Events stamp their effects with the time they are handled; the frame animates on its own timestamp, which can
 * lie a frame or two behind. An effect born that little "in the future" is new, so only beyond this many seconds
 * is it dropped as stale.
 */
export const CLOCK_SLACK = 0.25;
