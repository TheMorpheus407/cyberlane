// What LUX's ability modules draw through: her pooled shapes, ribbons that follow her sockets, her afterimage,
// and the shared sparks, lights, body motion and hit-stop. Each ability lives in its own file and only sees this.
import type * as THREE from "three";
import type { CastShape } from "../sudoFx/castShape.ts";
import type { FxKit, FxMeshConfig } from "../sudoFx/fxKit.ts";
import type { SocketTrailSpec } from "./socketTrail.ts";
import type { LuxSocket } from "./sockets.ts";

export type LuxPool =
  /** Signs on quads that stand in the world or face the camera (`glyphShader.ts`). */
  | "glyphs"
  /** The same signs lying flat: on the road, or as the crown above her head. */
  | "flatGlyphs"
  /** The S-curve. */
  | "ribbons"
  /** Light on the road (`groundShader.ts`). */
  | "ground"
  | "cones"
  | "blades"
  | "beams";

/** The shared substrate (`sudoFx/fxKit.ts`) with her own pools and afterimage in place of the shared ones. */
export interface LuxKit extends Omit<FxKit, "emit" | "ghosts"> {
  emit(pool: LuxPool, now: number, life: number, x: number, y: number, z: number, teamHex: number, accentHex: number, cfg: FxMeshConfig): void;
  /** Starts or extends a ribbon that follows one of her sockets. */
  trail(now: number, spec: SocketTrailSpec): void;
  /** Runs `fn` in the first frame at or after `dueAt`, for a beat that follows another within one ability. */
  schedule(dueAt: number, fn: (now: number) => void): void;
  /**
   * Where one of her sockets is now; a figure that is not drawn is taken to stand at (`x`, `y`) on the ground.
   * The point is the kit's scratch value: read it before the next call.
   */
  socketPoint(unitId: number, socket: LuxSocket, x: number, y: number): Readonly<{ x: number; y: number; z: number }>;
  /** Freezes the figure's pose into an afterimage. */
  ghost(now: number, sourceRoot: THREE.Object3D | null | undefined, teamHex: number, life: number): void;
}

/** The part of a mesh config that makes it ride a socket; `x`, `y`, `z` is where the socket is taken to be at first. */
export function onSocket(unitId: number, socket: LuxSocket, x: number, y: number, z: number): Pick<FxMeshConfig, "anchorUnit" | "anchorKey" | "anchorX" | "anchorY" | "anchorZ"> {
  return { anchorUnit: unitId, anchorKey: socket, anchorX: x, anchorY: y, anchorZ: z };
}

/** A Program cast as her effects see it: the shared shape (its muzzle is the Applicator's tip) and PIP's lens. */
export interface LuxCast extends CastShape {
  px: number;
  ph: number;
  pz: number;
}

/** A cast direction on the ground: unit vector, the unit vector to its right, and the yaw of a mesh whose +Z runs along it. */
export interface Aim {
  ux: number;
  uy: number;
  nx: number;
  ny: number;
  yaw: number;
}

export function aimOf(dx: number, dy: number): Aim {
  const l = Math.hypot(dx, dy) || 1;
  const ux = dx / l;
  const uy = dy / l;
  return { ux, uy, nx: uy, ny: -ux, yaw: Math.atan2(ux, uy) };
}
