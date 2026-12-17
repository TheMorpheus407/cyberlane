import type { MapData } from "@cyberlane/protocol";
import { sampleField, type Field } from "./fields.ts";
import { clearOfBeds } from "./floorClearance.ts";
import type { Run, StreetPlan } from "./streetPlan.ts";

export interface AccessCover {
  kind: "grate" | "manhole";
  x: number; y: number; angle: number; width: number; depth: number;
}

export function accessPlan(map: MapData, routes: StreetPlan, walk: Field): AccessCover[] {
  const covers: AccessCover[] = [];
  function inBaseBay(x: number, y: number, pad: number): boolean {
    for (const b of map.bases) {
      const isA = b.team === "A";
      const cx = b.x + (isA ? -6.2 : 6.2);
      const cy = b.y - 3.4;
      const half = b.r * 1.24 * 0.5 + pad;
      if (Math.abs(x - cx) < half && Math.abs(y - cy) < half) return true;
    }
    return false;
  }
  function place(cover: AccessCover): void {
    const radius = Math.hypot(cover.width, cover.depth) / 2;
    if (sampleField(walk, cover.x, cover.y) > -radius - 0.15) return;
    if (!clearOfBeds(cover,radius,map.cover)) return;
    if (inBaseBay(cover.x, cover.y, radius + 0.5)) return;
    if (routes.sites.some(s=>Math.hypot(s.x-cover.x,s.y-cover.y)<s.radius+radius+.46)) return;
    if (map.bases.some(b=>b.spawns.some(s=>Math.hypot(s.x-cover.x,s.y-cover.y)<1.55+radius))) return;
    if (covers.some(c => Math.hypot(c.x - cover.x, c.y - cover.y) < 2.3)) return;
    covers.push(cover);
  }
  function gutter(run: Run, along: number, across: number, width: number): void {
    const c = Math.cos(run.angle), s = Math.sin(run.angle);
    place({
      kind: "grate", angle: run.angle, width, depth: width * 0.39,
      x: run.x + c * along - s * across, y: run.y + s * along + c * across
    });
  }
  for (const lane of routes.lanes) {
    for (let along = 5 - lane.station % 14; along < lane.length - 0.5; along += 14) {
      if (along < 0.5) continue;
      const side = Math.floor((lane.station + along) / 14) % 2 ? 1 : -1;
      gutter(lane, along, side * (lane.radius - 1.7), 2.1);
    }
  }
  for (const alley of routes.services) {
    if (alley.length > 6) gutter(alley, alley.length * 0.59, alley.radius - 1.42, 1.65);
    if (alley.length > 10) {
      const c = Math.cos(alley.angle), s = Math.sin(alley.angle);
      const along = alley.length * 0.28;
      place({
        kind: "manhole", x: alley.x + c * along, y: alley.y + s * along,
        width: 1.05, depth: 1.05, angle: alley.angle
      });
    }
  }
  // Architectural deck drainage grates cleanly OUTSIDE the teal arrival bay (which has its own built-in perimeter drains).
  for (const base of map.bases) {
    const dir = base.team === "A" ? 1 : -1;
    const baseGrates: readonly [number, number, number][] = [
      [base.x + dir * 10.6, base.y - 6.2, 0.0],
      [base.x + dir * 10.6, base.y + 6.2, 0.0],
      [base.x + dir * 3.2, base.y + 11.8, 0.0],
    ];
    for (const [gx, gy, ang] of baseGrates) {
      if (routes.shops.some(s => Math.hypot(s.x - gx, s.y - gy) < 3.4)) continue;
      place({ kind: "grate", x: gx, y: gy, angle: ang, width: 2.05, depth: 0.78 });
    }
  }
  // Keep starting base plazas free of stray sewer manholes; place utility manholes along outer lane shoulders when no alleys exist.
  if (!covers.some(c => c.kind === "manhole")) {
    for (const lane of routes.lanes) {
      const c = Math.cos(lane.angle), s = Math.sin(lane.angle);
      for (const frac of [0.22, 0.78]) {
        const along = lane.length * frac;
        const across = lane.radius - 2.35;
        place({
          kind: "manhole",
          x: lane.x + c * along - s * across,
          y: lane.y + s * along + c * across,
          width: 1.05, depth: 1.05, angle: lane.angle
        });
      }
    }
  }
  return covers;
}
