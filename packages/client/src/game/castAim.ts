// Quick cast at the cursor: from a Program, the caster, the cursor and the unit under it, what the preview shows
// and which command a release sends. Pure, so that it runs the same in the frame loop and in tests. The checks
// mirror the core's cast checks (runtime.ts castProgram) where the client can know them; the server decides.
import type { Command } from "@cyberlane/protocol";
import type { ProgramInfo, StageInfo } from "../programs/model.ts";
import type { HoloShape } from "./holograms.ts";

export interface AimUnit {
  id: number;
  x: number;
  y: number;
  radius: number;
  team: string;
  kind: string;
}

export interface AimInput {
  info: ProgramInfo;
  /** The caster (the predicted own Operative). */
  sx: number;
  sy: number;
  selfId: number;
  selfRadius: number;
  myTeam: string;
  /** Ground point under the cursor. */
  cx: number;
  cy: number;
  /** Unit under the cursor (any team), or null. */
  hovered: AimUnit | null;
  charges: number;
  bandwidth: number;
  energy: number;
  integrity: number;
  /** Own Credits, for Programs that cost Credits per use. */
  credits: number;
  disabled: boolean;
  rooted: boolean;
  busy: boolean;
  /** Recast stage the cast would be (0 = the first cast; further stages need no charge and no cost). */
  stage?: number;
}

export interface AimResult {
  /** The command a release sends, or null if the client already knows the cast would be refused. */
  cmd: Extract<Command, { type: "cast" }> | null;
  /** Why it cannot be cast now (shown as the locked state and as a toast on release), or null. */
  reason: string | null;
  /** What the preview draws; `main` carries the pattern, the others are guides (range rings, markers). */
  shapes: { shape: HoloShape; main: boolean }[];
  /** Unit the cast names, if any (drawn with a target marker). */
  target: AimUnit | null;
}

/** Plain words for the reasons a cast is refused, the core's and the client's. */
export const CAST_REASON_TEXT: Record<string, string> = {
  noCharge: "No charge",
  noBandwidth: "Not enough Bandwidth",
  noEnergy: "Not enough Energy",
  noIntegrity: "Not enough Integrity",
  noCredits: "Not enough Credits",
  silenced: "Silenced",
  disabled: "Stunned",
  rooted: "Rooted",
  busy: "Already casting",
  needsTarget: "No target under the cursor",
  outOfRange: "Out of range",
  wrongSide: "Wrong target",
  wrongClass: "Cannot target that",
  notVisible: "Target not visible",
  invalidTarget: "Invalid target",
  invulnerable: "Target is invulnerable",
  notSelf: "Cannot target yourself",
  passive: "Passive: always on",
  unknownProgram: "Program not owned",
  dead: "Offline",
  needsPoint: "Needs a point",
};

function unitDir(sx: number, sy: number, x: number, y: number, fallbackX: number): { dx: number; dy: number; d: number } {
  const dx = x - sx;
  const dy = y - sy;
  const d = Math.sqrt(dx * dx + dy * dy);
  return d > 1e-4 ? { dx: dx / d, dy: dy / d, d } : { dx: fallbackX, dy: 0, d: 0 };
}

/** The aim, range and shape of the cast `i` describes: the first cast or the pending recast stage. */
export function stageOf(i: AimInput): StageInfo {
  const stages = i.info.stages;
  return stages[Math.max(0, Math.min(i.stage ?? 0, stages.length - 1))];
}

/** Readiness the client can check before sending: charge, resources, control, an ongoing cast. */
export function readiness(i: AimInput): string | null {
  const info = i.info;
  if (info.kind === "passive") return "passive";
  if (i.busy) return "busy";
  if (i.disabled) return "disabled";
  // A further stage of a recast is free: no charge, no cost (runtime.ts castProgram).
  const first = (i.stage ?? 0) === 0;
  if (first && info.maxCharges > 0 && i.charges < 1) return "noCharge";
  if (first && i.bandwidth < info.cost.bandwidth) return "noBandwidth";
  if (first && i.energy < info.cost.energy) return "noEnergy";
  if (first && info.cost.integrity > 0 && i.integrity <= info.cost.integrity) return "noIntegrity";
  if (first && info.cost.credits > 0 && i.credits < info.cost.credits) return "noCredits";
  const st = stageOf(i);
  if (i.rooted && st.shape.kind === "move" && !st.shape.blink) return "rooted";
  return null;
}

export function aimCast(i: AimInput): AimResult {
  const info = i.info;
  const st = stageOf(i);
  const shape = st.shape;
  const aimDef = info.prog.aims[Math.min(i.stage ?? 0, info.prog.aims.length - 1)];
  const facing = i.myTeam === "A" ? 1 : -1;
  const dir = unitDir(i.sx, i.sy, i.cx, i.cy, facing);
  const shapes: AimResult["shapes"] = [];
  let reason = readiness(i);
  let target: AimUnit | null = null;
  const cmd: Extract<Command, { type: "cast" }> = { type: "cast", program: info.id };

  if (st.aim === "enemy" || st.aim === "ally") {
    const range = st.castRange;
    shapes.push({ shape: { kind: "range", x: i.sx, y: i.sy, radius: range }, main: false });
    const h = i.hovered;
    const classes = aimDef.classes;
    if (st.aim === "enemy") {
      if (h && h.team !== i.myTeam && classes.includes(h.kind)) target = h;
    } else if (h && h.team === i.myTeam && classes.includes(h.kind)) {
      target = h;
    }
    if (target && target.id === i.selfId && !aimDef.includeSelf) target = null;
    if (!target && st.aim === "ally" && aimDef.includeSelf) {
      target = { id: i.selfId, x: i.sx, y: i.sy, radius: i.selfRadius, team: i.myTeam, kind: "operative" };
    }
    if (!target) {
      reason ??= "needsTarget";
    } else {
      const dx = target.x - i.sx;
      const dy = target.y - i.sy;
      const reach = range + target.radius;
      if (target.id !== i.selfId && dx * dx + dy * dy > reach * reach) reason ??= "outOfRange";
      shapes.push({ shape: { kind: "target", x: target.x, y: target.y, radius: target.radius }, main: true });
      if (target.id !== i.selfId) cmd.target = target.id;
    }
    // A targeted cast also carries the cursor as its aim point (direction of dashes below it).
    cmd.x = i.cx;
    cmd.y = i.cy;
    return { cmd: reason === null ? cmd : null, reason, shapes, target };
  }

  cmd.x = i.cx;
  cmd.y = i.cy;
  switch (shape.kind) {
    case "line":
      shapes.push({ shape: { kind: "line", x: i.sx, y: i.sy, dx: dir.dx, dy: dir.dy, length: shape.length, width: shape.width }, main: true });
      break;
    case "cone":
      shapes.push({ shape: { kind: "cone", x: i.sx, y: i.sy, dx: dir.dx, dy: dir.dy, range: shape.range, angle: shape.angle }, main: true });
      break;
    case "circle": {
      const d = Math.min(dir.d, shape.range);
      shapes.push({ shape: { kind: "range", x: i.sx, y: i.sy, radius: shape.range }, main: false });
      shapes.push({ shape: { kind: "circle", x: i.sx + dir.dx * d, y: i.sy + dir.dy * d, radius: shape.radius }, main: true });
      break;
    }
    case "nova":
      shapes.push({ shape: { kind: "circle", x: i.sx, y: i.sy, radius: shape.radius }, main: true });
      break;
    case "move": {
      if (shape.blink) {
        const d = Math.min(dir.d, shape.distance);
        shapes.push({ shape: { kind: "range", x: i.sx, y: i.sy, radius: shape.distance }, main: false });
        shapes.push({ shape: { kind: "circle", x: i.sx + dir.dx * d, y: i.sy + dir.dy * d, radius: i.selfRadius + 0.2 }, main: true });
      } else {
        shapes.push({ shape: { kind: "line", x: i.sx, y: i.sy, dx: dir.dx, dy: dir.dy, length: shape.distance, width: i.selfRadius * 2 }, main: true });
      }
      break;
    }
    case "target":
    case "self":
      shapes.push({ shape: { kind: "ring", x: i.sx, y: i.sy, inner: i.selfRadius + 0.15, outer: i.selfRadius + 0.5 }, main: true });
      break;
  }
  return { cmd: reason === null ? cmd : null, reason, shapes, target };
}
