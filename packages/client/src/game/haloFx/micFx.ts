// What stays on HALO's microphone, drawn every frame he is on screen: the coiled cable from his wrist deck to
// the mic (taut and bright while the mic is thrown in a whip or dropped, a thin slack coil while it is in his fist),
// and the harmonic ribbon the mic's head leaves while an attack or a cast swings it. Events ask for the ribbon;
// this module remembers per unit where the mic is, so events can also hang their bursts on the real mic head.
import * as THREE from "three";
import type { BoneWorld } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { cablePiece, waveBetween } from "./draw.ts";
import type { Point3 } from "./draw.ts";
import { WAVE } from "./shaders.ts";

/** Bones of the installed figure: the mic's head (grille), its grip end, and the hand the wrist deck sits behind. */
const HEAD_BONE = "socket_hand_r";
const GRIP_BONE = "mic";
const WRIST_BONE = "rightHand";
/** Length of the cable, metres: further apart than this the two ends cannot be, nearer and it sags. */
export const CABLE_LENGTH = 1.7;
/** Wrist and grip nearer than this: the mic is in his fist and the cable is the short coil at his wrist. */
export const IN_FIST = 0.25;
/** The ribbon is laid in pieces at least this long, so a resting mic lays none. */
const RIBBON_STEP = 0.05;
const RIBBON_LIFE = 0.24;
/** A remembered mic position older than this is not where the mic is any more. */
const FRESH = 0.25;

interface MicState {
  seenAt: number;
  /** Where he stands. */
  x: number;
  y: number;
  head: Point3;
  /** Where the ribbon's last piece ended. */
  laid: Point3;
  laidAt: number;
  ribbonUntil: number;
  ribbonWidth: number;
  /** When a wind-up charge was last drawn: his own client saw the draw, so the release need not invent it. */
  prepAt: number;
}

const mics = new Map<number, MicState>();
const scratch = [new THREE.Vector3(), new THREE.Vector3(), new THREE.Vector3()] as const;

function put(to: Point3, from: Point3): void {
  to.x = from.x;
  to.y = from.y;
  to.z = from.z;
}

function stateOf(unitId: number): MicState {
  let s = mics.get(unitId);
  if (!s) {
    s = { seenAt: -Infinity, x: 0, y: 0, head: { x: 0, y: 0, z: 0 }, laid: { x: 0, y: 0, z: 0 }, laidAt: -Infinity, ribbonUntil: -Infinity, ribbonWidth: 0.3, prepAt: -Infinity };
    mics.set(unitId, s);
  }
  return s;
}

/** How far the middle of a cable of `length` hangs below the straight line between ends `apart` metres from each other. */
export function cableSag(apart: number, length = CABLE_LENGTH): number {
  if (apart >= length) return 0;
  // Half the slack hangs as a shallow curve; a free-hanging cable would drop further than reads at this size.
  return Math.min(0.32, 0.5 * Math.sqrt(length * length - apart * apart) * 0.4);
}

/** Asks for the ribbon behind the mic's head for the next `seconds`. */
export function swingRibbon(unitId: number, now: number, seconds: number, width = 0.3): void {
  const s = stateOf(unitId);
  s.ribbonUntil = Math.max(s.ribbonUntil, now + seconds);
  s.ribbonWidth = width;
}

/** Notes that the wind-up charge was drawn this frame (the viewer sees this HALO's draw). */
export function notePrep(unitId: number, now: number): void {
  stateOf(unitId).prepAt = now;
}

export function sawPrep(unitId: number, now: number): boolean {
  return now - stateOf(unitId).prepAt < 0.4;
}

/** The mic's head as last drawn, or null when this unit's mic was not seen in the last frames. */
export function micHeadOf(unitId: number, now: number): Point3 | null {
  const s = mics.get(unitId);
  return s && now - s.seenAt < FRESH ? s.head : null;
}

/** The mic's head of the HALO standing nearest to a ground point (an event that names a place, not a unit). */
export function micHeadNear(x: number, y: number, now: number, within = 1.2): Point3 | null {
  let best: MicState | null = null;
  let bestD = within;
  for (const s of mics.values()) {
    if (now - s.seenAt >= FRESH) continue;
    const d = Math.hypot(s.x - x, s.y - y);
    if (d < bestD) {
      bestD = d;
      best = s;
    }
  }
  return best ? best.head : null;
}

/** Every frame HALO is drawn. */
export function micFrame(kit: FxKit, now: number, unitId: number, x: number, y: number, teamHex: number, boneWorld: BoneWorld): void {
  const [head, grip, wrist] = scratch;

  if (!boneWorld(unitId, HEAD_BONE, head)) return;
  const s = stateOf(unitId);
  const fresh = now - s.seenAt < FRESH;
  s.seenAt = now;
  s.x = x;
  s.y = y;

  if (now < s.ribbonUntil && fresh) {
    const moved = Math.hypot(head.x - s.laid.x, head.y - s.laid.y, head.z - s.laid.z);
    if (now - s.laidAt > FRESH) put(s.laid, s.head);
    else if (moved >= RIBBON_STEP) {
      waveBetween(kit, now, RIBBON_LIFE, s.laid, head, s.ribbonWidth, teamHex, { mode: WAVE.pluck, perMetre: 2.2, amp: 0.75, hdr: 1.2 });
      put(s.laid, head);
    }
    s.laidAt = now;
  }
  put(s.head, head);

  if (!boneWorld(unitId, GRIP_BONE, grip) || !boneWorld(unitId, WRIST_BONE, wrist)) return;
  const apart = Math.hypot(grip.x - wrist.x, grip.y - wrist.y, grip.z - wrist.z);
  const thrown = Math.max(0, Math.min(1, (apart - IN_FIST) / 0.5));
  if (apart < 0.06) return;
  const sag = cableSag(apart) * (0.35 + 0.65 * thrown);
  const mid = { x: (grip.x + wrist.x) / 2, y: Math.max(0.05, (grip.y + wrist.y) / 2 - sag), z: (grip.z + wrist.z) / 2 };
  const taut = apart / CABLE_LENGTH;
  const hdr = 0.8 + 0.5 * thrown;
  cablePiece(kit, now, wrist, mid, teamHex, 7000 + unitId * 2, 0.15 + 0.85 * Math.max(thrown, taut), hdr);
  cablePiece(kit, now, mid, grip, teamHex, 7001 + unitId * 2, 0.15 + 0.85 * Math.max(thrown, taut), hdr);
}
