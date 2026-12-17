import { clearOfTransients, type ScreenBounds } from "./hud/transientLayoutModel.ts";

/** Move bar and name together at the viewport and HUD edges. */
export function clampUnitPlate(x: number, y: number, half: number, above: number, below: number,
  width: number, height: number, hud: readonly ScreenBounds[], margin = 2) {
  const m = Math.max(2, margin);
  const cx = Math.max(half + m, Math.min(width - half - m, x));
  const cy = Math.max(above + m, Math.min(height - below - m, y));
  const box = (px: number, py: number) => ({ left: px - half, right: px + half, top: py - above, bottom: py + below });
  let best = { x: cx, y: cy };
  if (!clearOfTransients(box(cx, cy), hud)) {
    let distance = Infinity;
    const xs = [cx, ...hud.flatMap((r) => [r.left - half - 2, r.right + half + 2])];
    const ys = [cy, ...hud.flatMap((r) => [r.top - below - 2, r.bottom + above + 2])];
    for (const px of xs) for (const py of ys) {
      const d = (px - x) ** 2 + (py - y) ** 2;
      if (d >= distance || px < half + m || px > width - half - m || py < above + m || py > height - below - m) continue;
      if (clearOfTransients(box(px, py), hud)) { best = { x: px, y: py }; distance = d; }
    }
  }
  return { x: best.x - x, y: best.y - y, box: box(best.x, best.y) };
}

/** Sacrifice a crowded secondary label before it becomes detached from its body. */
export function attachedPlate(x: number, y: number, half: number, above: number, below: number,
  height: number, limit: number, occupied: ScreenBounds[], fixed: number, essential: boolean): number | null {
  const near = occupied.filter((r) => r.left < x + half && r.right > x - half);
  const offsets = [0, above - y, height - below - y, ...near.flatMap((r) => [r.top - below - y - 2, r.bottom + above - y + 2])]
    .filter((d) => Math.abs(d) <= limit).sort((a, b) => Math.abs(a) - Math.abs(b));
  for (const blockers of essential ? [near, occupied.slice(0, fixed)] : [near]) {
    for (const dy of offsets) {
      const box = { left: x - half, right: x + half, top: y + dy - above, bottom: y + dy + below };
      if (box.top < 0 || box.bottom > height || !clearOfTransients(box, blockers)) continue;
      occupied.push(box);
      return dy;
    }
  }
  return null;
}

export interface CombatPlate {
  x: number;
  y: number;
  box: ScreenBounds;
  priority: number;
}

export interface SeparationOptions {
  /** Horizontal lead distance (px) before plates touch at which vertical separation ramps in. */
  leadX?: number;
  /** Vertical lead distance (px) before plates touch at which vertical separation ramps in. */
  leadY?: number;
  /** Maximum vertical displacement (px) for non-local operatives (defaults to `limit`). */
  operativeLimit?: number;
  /** Viewport edge margin (px) enforced for structure bars after avoidance. */
  structureMargin?: number;
  /** Previous frame's chosen vertical side (-1 up, +1 down) per plate key for hysteresis. */
  sides?: Map<number, -1 | 1>;
}

const smoothstep = (t: number): number => { const c = Math.max(0, Math.min(1, t)); return c * c * (3 - 2 * c); };
const horizGap = (a: ScreenBounds, b: ScreenBounds): number => Math.max(a.left - b.right, b.left - a.right);
const vertGap = (a: ScreenBounds, b: ScreenBounds): number => Math.max(a.top - b.bottom, b.top - a.bottom);
const approachRamp = (a: ScreenBounds, b: ScreenBounds, lx: number, ly: number): number => {
  const gx = lx > 0 ? Math.max(0, horizGap(a, b)) / lx : horizGap(a, b) < 0 ? 0 : 1;
  const gy = ly > 0 ? Math.max(0, vertGap(a, b)) / ly : vertGap(a, b) < 2 ? 0 : 1;
  return smoothstep(1 - Math.max(gx, gy));
};

function movePlate(p: CombatPlate, dx: number, dy: number): void {
  p.x += dx;
  p.y += dy;
  p.box = { left: p.box.left + dx, right: p.box.right + dx, top: p.box.top + dy, bottom: p.box.bottom + dy };
}

/**
 * Resolves overlap between combat plates (local player, focus target, operatives, structures).
 * Starts separating operatives smoothly inside a 2D lead zone before boxes collide,
 * gives lower-priority operatives full plate-height clearance, and keeps structure bars clear
 * of overlapping operatives and strictly inside viewport margins.
 */
export function separateCombatPlates(
  plates: Map<number, CombatPlate>, width: number, height: number,
  hud: readonly ScreenBounds[], limit: number, opts: SeparationOptions = {},
): void {
  const leadX = opts.leadX ?? 0;
  const leadY = opts.leadY ?? Math.round(leadX * 0.75);
  const opLimit = opts.operativeLimit ?? limit;
  const structMargin = Math.max(2, opts.structureMargin ?? 2);
  const sides = opts.sides;
  const entries = [...plates.entries()].sort((a, b) => b[1].priority - a[1].priority || a[0] - b[0]);
  const occupied: ScreenBounds[] = [];
  const protectedBoxes: ScreenBounds[] = [];
  const shifted = (b: ScreenBounds, dy: number): ScreenBounds => ({ ...b, top: b.top + dy, bottom: b.bottom + dy });

  for (let i = 0; i < entries.length; i++) {
    const [id, p] = entries[i];
    const b = p.box;

    if (p.priority === 0) {
      // Structure bars: prefer rising cleanly above overlapping operative plates, strictly clamped inside margins.
      const half = (b.right - b.left) / 2;
      const halfH = (b.bottom - b.top) / 2;
      const cx = Math.max(half + structMargin, Math.min(width - half - structMargin, (b.left + b.right) / 2));
      const cy = Math.max(halfH + structMargin, Math.min(height - halfH - structMargin, (b.top + b.bottom) / 2));
      const clampedDx = cx - (b.left + b.right) / 2;
      const clampedDy = cy - (b.top + b.bottom) / 2;
      if (clampedDx !== 0 || clampedDy !== 0) movePlate(p, clampedDx, clampedDy);
      const near = occupied.filter((q) => horizGap(p.box, q) < leadX && vertGap(p.box, q) < Math.max(2, leadY));
      if (near.length > 0) {
        const ramp = Math.max(...near.map((q) => approachRamp(p.box, q, leadX, leadY)));
        const blockers = [...hud, ...occupied];
        const legalBox = (px: number, py: number): boolean => {
          const cand = { left: px - half, right: px + half, top: py - halfH, bottom: py + halfH };
          return cand.left >= structMargin && cand.right <= width - structMargin
            && cand.top >= structMargin && cand.bottom <= height - structMargin
            && clearOfTransients(cand, blockers);
        };
        const upY = Math.min(...near.map((q) => q.top)) - halfH - 4;
        const downY = Math.max(...near.map((q) => q.bottom)) + halfH + 4;
        const prevSide = sides?.get(id);
        // Prefer above operatives so yellow Node bars clear heads and turret rims; honour hysteresis if already below.
        const order: [number, -1 | 1][] = prevSide === 1 ? [[downY, 1], [upY, -1]] : [[upY, -1], [downY, 1]];
        const chosen = order.find(([py]) => legalBox(cx, py));
        if (chosen) {
          movePlate(p, 0, (chosen[0] - cy) * ramp);
          sides?.set(id, chosen[1]);
        } else {
          const clear = clampUnitPlate(cx, cy, half, halfH, halfH, width, height, blockers, structMargin);
          movePlate(p, clear.x * ramp, clear.y * ramp);
          if (Math.abs(clear.y) > 1) sides?.set(id, clear.y < 0 ? -1 : 1);
        }
      } else {
        sides?.delete(id);
      }
      continue;
    }

    const legal = (dy: number): boolean => {
      const box = shifted(b, dy);
      return box.top >= 1 && box.bottom <= height - 1 && clearOfTransients(box, hud);
    };

    if (i === 0 && p.priority === 3) {
      // Local player: split vertical clearance early with approaching melee neighbours.
      const near = entries.slice(1).map(([, q]) => q)
        .filter((q) => q.priority > 0 && horizGap(b, q.box) < leadX && vertGap(b, q.box) < Math.max(2, leadY));
      if (near.length > 0) {
        const ramp = Math.max(...near.map((q) => approachRamp(b, q.box, leadX, leadY)));
        const closest = near.reduce((a, c) => (approachRamp(b, a.box, leadX, leadY) >= approachRamp(b, c.box, leadX, leadY) ? a : c));
        const up = Math.min(limit, Math.max(0, (b.bottom - closest.box.top + 4) / 2));
        const down = Math.min(limit, Math.max(0, (closest.box.bottom - b.top + 4) / 2));
        const prevSide = sides?.get(id);
        const offsets = prevSide === 1 ? [down, -up] : prevSide === -1 ? [-up, down] : (up <= down + 8 ? [-up, down] : [down, -up]);
        const dy = offsets.find(legal);
        if (dy !== undefined && dy !== 0) {
          movePlate(p, 0, dy * ramp);
          sides?.set(id, dy < 0 ? -1 : 1);
        }
      } else {
        sides?.delete(id);
      }
    } else {
      const near = occupied.filter((q) => horizGap(b, q) < leadX && vertGap(b, q) < Math.max(2, leadY));
      if (near.length > 0) {
        const ramp = Math.max(...near.map((q) => approachRamp(b, q, leadX, leadY)));
        const touching = near.some((q) => horizGap(b, q) <= 0 && vertGap(b, q) <= 2);
        const padBoxes = occupied.map((q) => ({ left: q.left - leadX, right: q.right + leadX, top: q.top, bottom: q.bottom }));
        const prevSide = sides?.get(id);
        const candidates = occupied.flatMap((q) => [q.top - b.bottom - 4, q.bottom - b.top + 4])
          .filter((d) => Math.abs(d) <= opLimit && legal(d));
        candidates.sort((a, c) => {
          const sa = a < 0 ? -1 : 1;
          const sc = c < 0 ? -1 : 1;
          const penA = (prevSide && sa !== prevSide ? 28 : 0) + (sa > 0 ? 6 : 0);
          const penC = (prevSide && sc !== prevSide ? 28 : 0) + (sc > 0 ? 6 : 0);
          return Math.abs(a) + penA - (Math.abs(c) + penC);
        });
        const dy = candidates.find((d) => clearOfTransients(shifted(b, d), touching ? occupied : padBoxes))
          ?? candidates.find((d) => clearOfTransients(shifted(b, d), occupied))
          ?? candidates.find((d) => clearOfTransients(shifted(b, d), protectedBoxes));
        if (dy !== undefined) {
          movePlate(p, 0, dy * ramp);
          if (dy !== 0) sides?.set(id, dy < 0 ? -1 : 1);
        } else if (p.priority === 2) {
          const cx = (b.left + b.right) / 2;
          const cy = (b.top + b.bottom) / 2;
          const free = clampUnitPlate(cx, cy, cx - b.left, cy - b.top, b.bottom - cy, width, height, [...hud, ...occupied]);
          movePlate(p, free.x * ramp, free.y * ramp);
          if (Math.abs(free.y) > 1) sides?.set(id, free.y < 0 ? -1 : 1);
        } else {
          const overlap = (offset: number) => occupied.reduce((area, q) => area
            + Math.max(0, Math.min(b.right, q.right) - Math.max(b.left, q.left))
            * Math.max(0, Math.min(b.bottom + offset, q.bottom) - Math.max(b.top + offset, q.top)), 0);
          const best = [0, -opLimit, opLimit].filter(legal).sort((a, c) => overlap(a) - overlap(c))[0];
          if (best) {
            movePlate(p, 0, best * ramp);
            sides?.set(id, best < 0 ? -1 : 1);
          }
        }
      } else {
        sides?.delete(id);
      }
    }
    occupied.push(p.box);
    if (p.priority >= 2) protectedBoxes.push(p.box);
  }
}

interface SmoothedEntry {
  x: number;
  y: number;
  anchorX: number;
  anchorY: number;
}

/** Smooths plate separation offsets over time while strictly preserving viewport margins. */
export class PlateSmoother {
  readonly sides = new Map<number, -1 | 1>();
  private readonly state = new Map<number, SmoothedEntry>();

  apply(plates: Map<number, CombatPlate>, dt: number, width: number, height: number, structureMargin: number): void {
    const seen = new Set<number>();
    const step = Math.max(0, Math.min(0.1, dt));
    for (const [id, plate] of plates) {
      seen.add(id);
      const anchorX = (plate.box.left + plate.box.right) / 2 - plate.x;
      const anchorY = (plate.box.top + plate.box.bottom) / 2 - plate.y;
      const prev = this.state.get(id);
      const jump = prev ? Math.hypot(anchorX - prev.anchorX, anchorY - prev.anchorY) > 140 : true;
      let sx = plate.x;
      let sy = plate.y;
      if (prev && !jump && step > 0) {
        const structure = plate.priority === 0;
        const separating = Math.hypot(plate.x, plate.y) > Math.hypot(prev.x, prev.y);
        const tau = structure ? 0.08 : separating ? 0.025 : 0.08;
        const alpha = 1 - Math.exp(-step / tau);
        sx = prev.x + (plate.x - prev.x) * alpha;
        sy = prev.y + (plate.y - prev.y) * alpha;
        if (Math.abs(plate.x - sx) < 0.2) sx = plate.x;
        if (Math.abs(plate.y - sy) < 0.2) sy = plate.y;
      }
      // Enforce viewport margin strictly after smoothing so structure bars never clip even mid-glide.
      if (plate.priority === 0) {
        const half = (plate.box.right - plate.box.left) / 2;
        const halfH = (plate.box.bottom - plate.box.top) / 2;
        const m = Math.max(2, structureMargin);
        const cx = Math.max(half + m, Math.min(width - half - m, anchorX + sx));
        const cy = Math.max(halfH + m, Math.min(height - halfH - m, anchorY + sy));
        sx = cx - anchorX;
        sy = cy - anchorY;
      }
      if (sx !== plate.x || sy !== plate.y) movePlate(plate, sx - plate.x, sy - plate.y);
      this.state.set(id, { x: sx, y: sy, anchorX, anchorY });
    }
    for (const id of this.state.keys()) if (!seen.has(id)) {
      this.state.delete(id);
      this.sides.delete(id);
    }
  }
}
