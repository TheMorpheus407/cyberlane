// What happens to AFK and around him rather than what he casts: his Programs' contact on a target, taking a hit, a
// kill, his death, re-entry and Uplink. His chest display speaks for him: the same 8 by 8 glyphs appear over the
// scene (an alert, a smile, crossed-out eyes, the play triangle).
import type { BoneWorld } from "../heroFx/heroKit.ts";
import type { FxKit } from "../sudoFx/fxKit.ts";
import { CORE_WHITE } from "../sudoFx/fxKit.ts";
import { SparkKind } from "../sudoFx/sparks.ts";
import type { ActiveUplinkChannel, UplinkTransition } from "../uplinkState.ts";
import * as THREE from "three";
import { keyChips } from "./basicAttack.ts";
import { AFK_BRICK, AFK_KEY_WHITE, aimOf, Emote, FACE_CAMERA_RX, KEYCAPS, PIXELS, PixelMode, PlateMode, PLATES, RailMode, RAILS } from "./palette.ts";

const BREAK_RED = 0xff3b4a;
/** The display's glyphs stand beside the figure, clear of its bar and name. */
const EMOTE_HEIGHT = 2.15;
const EMOTE_ASIDE = 1.0;
const bone = new THREE.Vector3();

function emote(fx: FxKit, now: number, x: number, h: number, z: number, glyph: number, half: number, life: number, teamHex: number): void {
  fx.emit(PIXELS, now, life, x, h, z, teamHex, AFK_KEY_WHITE, { sx0: half * 0.4, sz0: half * 0.4, sx1: half, sz1: half, vy: 0.25, rx: FACE_CAMERA_RX, p1: PixelMode.Emote, p2: 1.9, ex0: glyph, easePower: 6 });
}

/** One of his Programs deals damage to one target: brackets snap on it and a key is pressed. */
export function programHit(fx: FxKit, now: number, targetId: number, tx: number, th: number, ty: number, dx: number, dy: number, teamHex: number, shapeKind: string | undefined, ultimate: boolean): void {
  const { ux, uy, yaw } = aimOf(dx, dy);
  const heavy = ultimate || shapeKind === "line" || shapeKind === "circle";
  const size = heavy ? 1.2 : 1;
  fx.emit(PLATES, now, 0.36, tx, th, ty, teamHex, AFK_BRICK, { sx0: 0.8 * size, sz0: 0.8 * size, rx: FACE_CAMERA_RX, p1: PlateMode.Brackets, p2: 1.9, ex0: 0.56, ex1: 3.5, ex2: 0.5 });
  fx.emit(KEYCAPS, now, 0.26, tx - ux * 0.34, th, ty - uy * 0.34, teamHex, AFK_KEY_WHITE, { sx0: 0.44 * size, sy0: 0.44 * size, sz0: 0.44 * size, sy1: 0.15 * size, vx: ux * 0.8, vz: uy * 0.8, ry: yaw, rx: -0.5, p2: 1.5, easePower: 4 });
  fx.sparks.starFlare(now, tx - ux * 0.34, th, ty - uy * 0.34, CORE_WHITE, 0.9 * size, 0.1, 2.2);
  keyChips(fx, now, tx, th, ty, ux, uy, heavy ? 12 : 8, heavy ? 6.5 : 5, teamHex);
  fx.lights.burst(now, tx, th, ty, teamHex, 2.8, heavy ? 1.9 : 1.4, 0.3, 0.012, 3);
  fx.motion.push(targetId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.22 : 0.12, tilt: heavy ? 0.16 : 0.08, life: 0.26, attack: 0.2 });
  fx.triggerHitStop(targetId, now, heavy ? 0.05 : 0.03);
}

/** A hit on him from (`dx`, `dy`): a panel of pixels in the attacker's colour on the struck side; a heavy hit raises an alert. */
export function takeHit(fx: FxKit, now: number, unitId: number, sx: number, sh: number, sy: number, dx: number, dy: number, attackerHex: number, heavy: boolean): void {
  const { ux, uy } = aimOf(dx, dy);
  // His hit clip throws the arms up; the effect layer adds the slide away from the attacker.
  fx.motion.push(unitId, now, { dirX: ux, dirZ: uy, slide: heavy ? 0.18 : 0.1, life: 0.26, attack: 0.2 });
  const size = heavy ? 0.52 : 0.42;
  fx.emit(PIXELS, now, 0.26, sx - ux * 0.7, sh + 0.1, sy - uy * 0.7, attackerHex, CORE_WHITE, { sx0: size, sz0: size, rx: Math.PI / 2 - 0.35, ry: Math.atan2(-ux, -uy), p1: PixelMode.Grid, p2: 1.6, p3: now, ex0: 5 });
  keyChips(fx, now, sx - ux * 0.5, sh, sy - uy * 0.5, ux, uy, heavy ? 7 : 4, 4, attackerHex);
  if (heavy) emote(fx, now, sx + EMOTE_ASIDE, EMOTE_HEIGHT, sy, Emote.Alert, 0.3, 0.5, attackerHex);
  fx.lights.burst(now, sx - ux * 0.6, sh, sy - uy * 0.6, attackerHex, 2.0, 1.1, 0.22, 0.012, 2);
}

/** A kill of his, drawn at the fallen: crossed-out eyes over the body, a square front on the road, keys scattered. */
export function kill(fx: FxKit, now: number, vx: number, vy: number, teamHex: number): void {
  emote(fx, now, vx + EMOTE_ASIDE, 1.9, vy, Emote.Dead, 0.4, 1.0, teamHex);
  fx.emit(PLATES, now, 0.6, vx, 0.07, vy, teamHex, AFK_BRICK, { sx0: 0.5, sz0: 0.5, sx1: 2.0, sz1: 2.0, ry: Math.PI / 4, p1: PlateMode.SquareRing, p2: 1.7, ex0: 4, ex1: 10, ex2: 1, ex3: 1, easePower: 3 });
  for (let i = 0; i < 4; i++) {
    const a = (i * Math.PI) / 2 + 0.4;
    keyChips(fx, now, vx, 0.6, vy, Math.sin(a), Math.cos(a), 4, 4.5, teamHex);
  }
  fx.lights.burst(now, vx, 1.0, vy, teamHex, 3.0, 1.6, 0.5, 0.02, 3);
}

/** His death: the display shows crossed-out eyes, the floor's pixels drop out, the pieces fall. */
export function death(fx: FxKit, now: number, sx: number, sy: number, teamHex: number): void {
  emote(fx, now, sx + EMOTE_ASIDE, 1.7, sy, Emote.Dead, 0.4, 1.3, teamHex);
  fx.emit(PIXELS, now, 1.1, sx, 0.05, sy, teamHex, BREAK_RED, { sx0: 1.6, sz0: 1.6, p1: PixelMode.Grid, p2: 1.0, p3: 8, ex0: 10, ex1: 2, ex2: 1 });
  fx.emit(PLATES, now, 0.7, sx, 0.07, sy, BREAK_RED, AFK_BRICK, { sx0: 1.5, sz0: 1.5, sx1: 0.7, sz1: 0.7, p1: PlateMode.SquareRing, p2: 1.2, ex0: 2, ex1: 12, ex2: -1.5 });
  for (let i = 0; i < 4; i++) {
    const a = (i * Math.PI) / 2;
    keyChips(fx, now, sx, 1.3, sy, Math.sin(a), Math.cos(a), 5, 3, teamHex);
  }
  fx.lights.burst(now, sx, 0.9, sy, BREAK_RED, 2.6, 1.2, 0.6, 0.02, 2);
}

/** Arrival on a pad (re-entry, Uplink's far end): a column comes down, brackets close, the display smiles. */
export function arrive(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  fx.emit(RAILS, now, 0.4, x, 9, y, teamHex, AFK_BRICK, { sx0: 0.7, sy0: 0.7, sz0: 9, rx: Math.PI / 2, p1: RailMode.Solid, p2: 1.9, ex0: 9, ex1: 0.8, ex2: 40, ex3: 5 });
  fx.emit(PLATES, now, 0.7, x, 0.07, y, teamHex, AFK_BRICK, { sx0: 1.8, sz0: 1.8, p1: PlateMode.Brackets, p2: 1.7, ex0: 0.55, ex1: 3.5, ex2: 0.45 });
  fx.emit(PIXELS, now, 0.5, x, 0.06, y, teamHex, AFK_BRICK, { sx0: 1.5, sz0: 1.5, p1: PixelMode.Grid, p2: 1.3, p3: 9, ex0: 10, ex2: 1 });
  emote(fx, now, x + EMOTE_ASIDE, EMOTE_HEIGHT, y, Emote.Smile, 0.3, 0.8, teamHex);
  fx.lights.burst(now, x, 1.2, y, teamHex, 3.4, 2.0, 0.5, 0.012, 4);
}

function depart(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  fx.emit(RAILS, now, 0.42, x, 0.1, y, teamHex, AFK_BRICK, { sx0: 0.8, sy0: 0.8, sz0: 10, rx: -Math.PI / 2, p1: RailMode.Solid, p2: 2.0, ex0: 10, ex1: 0.8, ex2: 46, ex3: 6 });
  fx.emit(PLATES, now, 0.5, x, 0.07, y, teamHex, AFK_BRICK, { sx0: 1.3, sz0: 1.3, sx1: 2.2, sz1: 2.2, p1: PlateMode.SquareRing, p2: 1.8, ex0: 4, ex3: 1, easePower: 3 });
  for (let i = 0; i < 4; i++) {
    fx.emit(KEYCAPS, now, 0.5, x + (i % 2 === 0 ? 0.9 : -0.9), 0.3, y + (i < 2 ? 0.9 : -0.9), teamHex, AFK_KEY_WHITE, { sx0: 0.34, sy0: 0.34, sz0: 0.34, vy: 6, vry: Math.PI * 2, p2: 1.5 });
  }
  fx.sparks.starFlare(now, x, 1.6, y, CORE_WHITE, 1.4, 0.14, 2.4);
  fx.lights.burst(now, x, 1.4, y, teamHex, 3.6, 2.3, 0.45, 0.012, 4);
}

function breakOff(fx: FxKit, now: number, x: number, y: number, teamHex: number): void {
  fx.emit(PLATES, now, 0.4, x, 0.07, y, BREAK_RED, AFK_BRICK, { sx0: 1.3, sz0: 1.3, sx1: 1.7, sz1: 1.7, p1: PlateMode.SquareRing, p2: 1.6, ex0: 4, ex1: 12, ex2: 3 });
  emote(fx, now, x + EMOTE_ASIDE, EMOTE_HEIGHT, y, Emote.Alert, 0.3, 0.5, BREAK_RED);
  keyChips(fx, now, x, 1.6, y, 0, 1, 6, 3, teamHex);
}

export function uplinkMoteInterval(progress: number, anticipation: number): number {
  return Math.max(0.05, 0.2 - 0.11 * progress - 0.05 * anticipation);
}

/**
 * A running Uplink: a progress frame on the road that fills clockwise with the channel, the two heads of his rig
 * sending dotted lines up as an antenna pair, squares rising from the frame.
 */
export function uplinkChannel(fx: FxKit, now: number, ch: ActiveUplinkChannel, boneWorld: BoneWorld, mote: boolean): void {
  const lit = 1.1 + 0.6 * ch.progress + 0.5 * ch.anticipation;
  fx.emit(PLATES, now, 0.1, ch.x, 0.07, ch.y, ch.teamColor, AFK_BRICK, { sx0: 1.3, sz0: 1.3, p1: PlateMode.Progress, p2: lit, ex0: ch.progress, ex1: 3, tag: 2000 + ch.unitId });
  let k = 0;
  for (const socket of ["socket_muzzle", "socket_screen"]) {
    if (!boneWorld(ch.unitId, socket, bone)) continue;
    const reach = 1.2 + 2.2 * ch.progress + 3 * ch.anticipation;
    fx.emit(RAILS, now, 0.1, bone.x, bone.y, bone.z, ch.teamColor, AFK_BRICK, { sx0: 0.1, sy0: 0.1, sz0: reach, rx: -Math.PI / 2, p1: RailMode.Dotted, p2: lit, ex0: reach, ex1: 0.3, ex2: 4 + 10 * ch.progress, tag: 2100 + ch.unitId * 2 + k });
    k++;
  }
  fx.lights.hold(now, 2000 + ch.unitId, ch.x, 1.4, ch.y, ch.teamColor, 2.8, 0.5 + 0.8 * ch.progress, 0.1, 2);
  if (!mote) return;
  const side = Math.floor(Math.random() * 4);
  const along = (Math.random() * 2 - 1) * 1.25;
  const px = side < 2 ? along : side === 2 ? 1.25 : -1.25;
  const pz = side < 2 ? (side === 0 ? 1.25 : -1.25) : along;
  fx.sparks.emit(now, SparkKind.Diamond, ch.x + px, 0.1, ch.y + pz, 0, 1.6 + 2.2 * ch.progress, 0, Math.random() < 0.3 ? AFK_KEY_WHITE : ch.teamColor, 0.08, 0.7, 1.6, { gravity: -0.5, drag: 0.4, vRot: 5 });
}

export function uplinkTransition(fx: FxKit, now: number, tr: UplinkTransition): void {
  if (tr.kind === "depart") depart(fx, now, tr.x, tr.y, tr.teamColor);
  else if (tr.kind === "arrive") arrive(fx, now, tr.x, tr.y, tr.teamColor);
  else breakOff(fx, now, tr.x, tr.y, tr.teamColor);
}
