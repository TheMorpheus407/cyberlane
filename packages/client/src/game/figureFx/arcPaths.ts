// Pure polyline generators for sweeping weapon/limb motion trails and multi-hop jumping chain arcs (zero three.js).
import type { ActiveTrail, ChainArc } from "./types.ts";

/** Figures whose trailing ribbon endpoint keeps its analytical sweep instead of blending back toward the last bone sample. */
const SKIP_CHORD_SNAP: ReadonlySet<string> = new Set(["mvp", "magpie", "halo", "oma", "hush"]);

/** Writes `segs + 1` world points for an active motion trail into pre-allocated scratch arrays. */
export function sampleTrailPath(
  tr: ActiveTrail,
  age: number,
  segs: number,
  ptsX: Float32Array,
  ptsH: Float32Array,
  ptsY: Float32Array,
): number {
  if ((tr.figureId === "sudo" && tr.bone === "spring_tail_end") || tr.trackBone) {
    const n = tr.sampleCount;
    if (n <= 3) {
      const count = Math.min(segs + 1, n);
      const start = n - count;
      for (let i = 0; i < count; i++) {
        ptsX[i] = tr.samplesX[start + i];
        ptsH[i] = tr.samplesH[start + i];
        ptsY[i] = tr.samplesY[start + i];
      }
      return count;
    }
    // Smooth Catmull-Rom interpolation across live tail-spinner samples so rapid arcs stay curved instead of faceted chords.
    const count = Math.min(segs + 1, (n - 1) * 3 + 1);
    const maxIdx = n - 1;
    for (let i = 0; i < count; i++) {
      const u = (i / (count - 1)) * maxIdx;
      const seg = Math.min(maxIdx - 1, Math.floor(u));
      const t = u - seg;
      const t2 = t * t;
      const t3 = t2 * t;
      const i0 = Math.max(0, seg - 1);
      const i1 = seg;
      const i2 = Math.min(maxIdx, seg + 1);
      const i3 = Math.min(maxIdx, seg + 2);
      ptsX[i] = 0.5 * (
        2 * tr.samplesX[i1]
        + (-tr.samplesX[i0] + tr.samplesX[i2]) * t
        + (2 * tr.samplesX[i0] - 5 * tr.samplesX[i1] + 4 * tr.samplesX[i2] - tr.samplesX[i3]) * t2
        + (-tr.samplesX[i0] + 3 * tr.samplesX[i1] - 3 * tr.samplesX[i2] + tr.samplesX[i3]) * t3
      );
      ptsH[i] = 0.5 * (
        2 * tr.samplesH[i1]
        + (-tr.samplesH[i0] + tr.samplesH[i2]) * t
        + (2 * tr.samplesH[i0] - 5 * tr.samplesH[i1] + 4 * tr.samplesH[i2] - tr.samplesH[i3]) * t2
        + (-tr.samplesH[i0] + 3 * tr.samplesH[i1] - 3 * tr.samplesH[i2] + tr.samplesH[i3]) * t3
      );
      ptsY[i] = 0.5 * (
        2 * tr.samplesY[i1]
        + (-tr.samplesY[i0] + tr.samplesY[i2]) * t
        + (2 * tr.samplesY[i0] - 5 * tr.samplesY[i1] + 4 * tr.samplesY[i2] - tr.samplesY[i3]) * t2
        + (-tr.samplesY[i0] + 3 * tr.samplesY[i1] - 3 * tr.samplesY[i2] + tr.samplesY[i3]) * t3
      );
    }
    return count;
  }
  const count = segs + 1;
  const fx = tr.dirX;
  const fy = tr.dirY;
  // Left vector in map space (x, z) perpendicular to facing (fx, fy): (+fy, -fx) in glTF (+X left, +Z fwd).
  const lx = fy;
  const ly = -fx;
  const ox = tr.originX;
  const oy = tr.originY;
  const r = tr.arcRadius;
  const h0 = tr.arcHeight;
  const span = tr.arcSpanRad;
  const sweepProgress = Math.min(1, age * 4.2 + 0.35);

  for (let i = 0; i < count; i++) {
    const frac = (i / segs) * sweepProgress;
    let px = ox;
    let ph = h0;
    let py = oy;

    if (tr.sweepMode === "overhead") {
      // High over-the-shoulder whip/flourish: starts behind (+158 deg), peaks overhead (+90 deg), snaps forward (+4 deg).
      const startAng = Math.PI * 0.88;
      const ang = startAng - frac * Math.min(Math.PI * 0.86, span);
      const along = Math.cos(ang) * r;
      const lift = Math.sin(ang) * r * 0.92;
      const side = tr.sideBias * (1.2 - 0.65 * frac);
      px = ox + fx * along + lx * side;
      py = oy + fy * along + ly * side;
      ph = Math.max(0.65, h0 + lift * 0.82);
    } else if (tr.sweepMode === "horizontal" || tr.sweepMode === "fan") {
      const ang = -span * 0.52 + frac * span;
      const c = Math.cos(ang);
      const s = Math.sin(ang);
      const rad = tr.sweepMode === "fan" ? r * (0.85 + 0.25 * Math.sin(frac * Math.PI)) : r;
      px = ox + (fx * c + lx * s) * rad + lx * tr.sideBias * 0.35;
      py = oy + (fy * c + ly * s) * rad + ly * tr.sideBias * 0.35;
      ph = h0 + 0.14 * Math.sin(frac * Math.PI);
    } else if (tr.sweepMode === "slam") {
      const ang = Math.PI * 0.68 - frac * span * 0.62;
      const along = Math.cos(ang) * r;
      const lift = Math.sin(ang) * r * 0.85;
      px = ox + fx * (along + 0.22) + lx * tr.sideBias;
      py = oy + fy * (along + 0.22) + ly * tr.sideBias;
      ph = Math.max(0.18, 0.95 + lift);
    } else if (tr.sweepMode === "halo") {
      const ang = frac * span;
      px = ox + (fx * Math.cos(ang) + lx * Math.sin(ang)) * r;
      py = oy + (fy * Math.cos(ang) + ly * Math.sin(ang)) * r;
      ph = h0 + 0.28 * Math.sin(frac * Math.PI);
    } else if (tr.sweepMode === "dash") {
      const back = -0.15 - (1.0 - frac) * r * 1.45;
      px = ox + fx * back + lx * tr.sideBias;
      py = oy + fy * back + ly * tr.sideBias;
      ph = h0 + 0.18 * frac;
    } else {
      const along = -0.25 + frac * (r * 1.25);
      const bow = Math.sin(frac * Math.PI) * 0.22;
      px = ox + fx * along + lx * (tr.sideBias + bow);
      py = oy + fy * along + ly * (tr.sideBias + bow);
      ph = h0 + 0.12 * Math.sin(frac * Math.PI);
    }

    if (!SKIP_CHORD_SNAP.has(tr.figureId) && tr.sampleCount > 0 && i === count - 1) {
      const last = tr.sampleCount - 1;
      px = px * 0.35 + tr.samplesX[last] * 0.65;
      ph = ph * 0.35 + tr.samplesH[last] * 0.65;
      py = py * 0.35 + tr.samplesY[last] * 0.65;
    }

    ptsX[i] = px;
    ptsH[i] = ph;
    ptsY[i] = py;
  }
  return count;
}

/** Writes `subs + 1` world points for hop `hopIndex` of a jumping chain arc into pre-allocated scratch arrays. */
export function sampleChainHop(
  arc: ChainArc,
  hopIndex: number,
  age: number,
  subs: number,
  ptsX: Float32Array,
  ptsH: Float32Array,
  ptsY: Float32Array,
): number {
  const ax = arc.hopsX[hopIndex], ah = arc.hopsH[hopIndex], ay = arc.hopsY[hopIndex];
  const bx = arc.hopsX[hopIndex + 1], bh = arc.hopsH[hopIndex + 1], by = arc.hopsY[hopIndex + 1];
  const dx = bx - ax, dy = by - ay;
  const dist = Math.hypot(dx, dy) || 1;
  const px = -dy / dist, py = dx / dist;
  const count = subs + 1;
  for (let i = 0; i < count; i++) {
    const u = i / subs;
    const env = Math.sin(u * Math.PI);
    const s = Math.sin(u * 23.7 + arc.seed * 61.3 + hopIndex * 7.1 + age * 14.0);
    const j = s * arc.jitter * env;
    ptsX[i] = ax + dx * u + px * j;
    ptsH[i] = ah + (bh - ah) * u + env * 0.28 + Math.cos(u * 19.1 + arc.seed * 31.0) * arc.jitter * 0.35 * env;
    ptsY[i] = ay + dy * u + py * j;
  }
  return count;
}
