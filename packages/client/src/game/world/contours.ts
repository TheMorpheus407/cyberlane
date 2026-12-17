import type { Field } from "./fields.ts";
import { sampleField } from "./fields.ts";

/** Closed loops of the field's zero line (marching squares with linear interpolation, saddles split). */
export function traceLoops(f: Field): number[][] {
  const { cols, rows, step } = f;
  const at = (i: number, j: number): number => (i < 0 || j < 0 || i >= cols || j >= rows ? f.range : f.d[j * cols + i]);
  const W = cols + 2;
  // Edge ids: horizontal edge from sample (i, j) to (i + 1, j), vertical from (i, j) to (i, j + 1); i, j from -1.
  const hId = (i: number, j: number): number => ((j + 1) * W + (i + 1)) * 2;
  const vId = (i: number, j: number): number => ((j + 1) * W + (i + 1)) * 2 + 1;
  const point = new Map<number, [number, number]>();
  const segs: [number, number][] = [];
  const lerp = (a: number, b: number): number => (a === b ? 0.5 : a / (a - b));
  const px = (i: number): number => (i + 0.5) * step;
  for (let j = -1; j < rows; j++) {
    for (let i = -1; i < cols; i++) {
      const tl = at(i, j);
      const tr = at(i + 1, j);
      const br = at(i + 1, j + 1);
      const bl = at(i, j + 1);
      const code = (tl < 0 ? 8 : 0) | (tr < 0 ? 4 : 0) | (br < 0 ? 2 : 0) | (bl < 0 ? 1 : 0);
      if (code === 0 || code === 15) continue;
      const T = hId(i, j);
      const B = hId(i, j + 1);
      const L = vId(i, j);
      const R = vId(i + 1, j);
      if (!point.has(T)) point.set(T, [px(i) + lerp(tl, tr) * step, px(j)]);
      if (!point.has(B)) point.set(B, [px(i) + lerp(bl, br) * step, px(j + 1)]);
      if (!point.has(L)) point.set(L, [px(i), px(j) + lerp(tl, bl) * step]);
      if (!point.has(R)) point.set(R, [px(i + 1), px(j) + lerp(tr, br) * step]);
      const centre = (tl + tr + br + bl) / 4;
      switch (code) {
        case 1:
        case 14:
          segs.push([L, B]);
          break;
        case 2:
        case 13:
          segs.push([B, R]);
          break;
        case 3:
        case 12:
          segs.push([L, R]);
          break;
        case 4:
        case 11:
          segs.push([T, R]);
          break;
        case 6:
        case 9:
          segs.push([T, B]);
          break;
        case 7:
        case 8:
          segs.push([L, T]);
          break;
        case 5:
          // tr and bl inside: joined through the middle if the centre is inside too.
          if (centre < 0) segs.push([L, T], [B, R]);
          else segs.push([L, B], [T, R]);
          break;
        case 10:
          if (centre < 0) segs.push([T, R], [L, B]);
          else segs.push([L, T], [B, R]);
          break;
      }
    }
  }
  const byPoint = new Map<number, number[]>();
  segs.forEach(([a, b], k) => {
    for (const p of [a, b]) {
      const list = byPoint.get(p);
      if (list) list.push(k);
      else byPoint.set(p, [k]);
    }
  });
  const used = new Uint8Array(segs.length);
  const loops: number[][] = [];
  for (let s0 = 0; s0 < segs.length; s0++) {
    if (used[s0]) continue;
    used[s0] = 1;
    const ids = [segs[s0][0], segs[s0][1]];
    let cur = segs[s0][1];
    for (;;) {
      const next = (byPoint.get(cur) ?? []).find((k) => !used[k]);
      if (next === undefined) break;
      used[next] = 1;
      const [a, b] = segs[next];
      cur = a === cur ? b : a;
      if (cur === ids[0]) break;
      ids.push(cur);
    }
    if (ids.length < 3) continue;
    const loop: number[] = [];
    for (const id of ids) loop.push(...(point.get(id) as [number, number]));
    loops.push(loop);
  }
  // Orientation: walkable on the right-hand side (map x right, y down: the right of (1, 0) is (0, 1)).
  for (const loop of loops) {
    // Probe the side of the first segment.
    const ax = loop[0];
    const ay = loop[1];
    const bx = loop[2];
    const by = loop[3];
    const l = Math.hypot(bx - ax, by - ay) || 1;
    const rx = -(by - ay) / l;
    const ry = (bx - ax) / l;
    const right = sampleField(f, (ax + bx) / 2 + rx * 0.1, (ay + by) / 2 + ry * 0.1);
    const left = sampleField(f, (ax + bx) / 2 - rx * 0.1, (ay + by) / 2 - ry * 0.1);
    if (right > left) reverseLoop(loop);
  }
  return loops;
}

function reverseLoop(loop: number[]): void {
  const n = loop.length / 2;
  for (let a = 0, b = n - 1; a < b; a++, b--) {
    const x = loop[a * 2];
    const y = loop[a * 2 + 1];
    loop[a * 2] = loop[b * 2];
    loop[a * 2 + 1] = loop[b * 2 + 1];
    loop[b * 2] = x;
    loop[b * 2 + 1] = y;
  }
}

/** Douglas-Peucker on a closed loop; keeps the two points farthest apart and every point off the line by > tol. */
export function simplifyLoop(loop: number[], tol: number): number[] {
  const n = loop.length / 2;
  if (n <= 4) return loop.slice();
  // Split at point 0 and the point farthest from it.
  let far = 0;
  let farD = -1;
  for (let k = 1; k < n; k++) {
    const d = Math.hypot(loop[k * 2] - loop[0], loop[k * 2 + 1] - loop[1]);
    if (d > farD) {
      farD = d;
      far = k;
    }
  }
  const keep = new Uint8Array(n);
  keep[0] = 1;
  keep[far] = 1;
  const stack: [number, number][] = [
    [0, far],
    [far, n],
  ];
  while (stack.length > 0) {
    const [a, b] = stack.pop() as [number, number];
    if (b - a < 2) continue;
    const ax = loop[a * 2];
    const ay = loop[a * 2 + 1];
    const bx = loop[(b % n) * 2];
    const by = loop[(b % n) * 2 + 1];
    const lx = bx - ax;
    const ly = by - ay;
    const len = Math.hypot(lx, ly) || 1e-9;
    let best = -1;
    let bestD = tol;
    for (let k = a + 1; k < b; k++) {
      const d = Math.abs((loop[k * 2] - ax) * ly - (loop[k * 2 + 1] - ay) * lx) / len;
      if (d > bestD) {
        bestD = d;
        best = k;
      }
    }
    if (best >= 0) {
      keep[best] = 1;
      stack.push([a, best], [best, b]);
    }
  }
  const out: number[] = [];
  for (let k = 0; k < n; k++) if (keep[k]) out.push(loop[k * 2], loop[k * 2 + 1]);
  return out;
}
