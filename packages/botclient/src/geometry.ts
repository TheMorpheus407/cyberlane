// Small geometry helpers for bots. Same arithmetic restrictions as the rules core (no trigonometry).
import type { MapData, Point, TeamName } from "@cyberlane/sim";

export function dist(ax: number, ay: number, bx: number, by: number): number {
  const dx = ax - bx;
  const dy = ay - by;
  return Math.sqrt(dx * dx + dy * dy);
}

/** A lane as a polyline from the own base to the enemy base, with arc lengths. */
export interface LaneLine {
  id: string;
  pts: Point[];
  /** Arc length at each point. */
  cum: number[];
  length: number;
}

export function laneLine(map: MapData, laneId: string, team: TeamName): LaneLine {
  const lane = map.lanes.find((l) => l.id === laneId) ?? map.lanes[0];
  const own = map.bases.find((b) => b.team === team);
  const enemy = map.bases.find((b) => b.team !== team);
  const mid = team === "A" ? lane.waypoints.slice() : lane.waypoints.slice().reverse();
  const pts: Point[] = [];
  if (own) pts.push({ x: own.x, y: own.y });
  for (const p of mid) pts.push({ x: p.x, y: p.y });
  if (enemy) pts.push({ x: enemy.x, y: enemy.y });
  const cum: number[] = [0];
  for (let i = 1; i < pts.length; i++) cum.push(cum[i - 1] + dist(pts[i - 1].x, pts[i - 1].y, pts[i].x, pts[i].y));
  return { id: lane.id, pts, cum, length: cum[cum.length - 1] };
}

/** Arc length of the point on the lane line closest to (x, y): "how far down the lane is this". */
export function progressOf(line: LaneLine, x: number, y: number): number {
  let best = 0;
  let bestD = Infinity;
  for (let i = 1; i < line.pts.length; i++) {
    const a = line.pts[i - 1];
    const b = line.pts[i];
    const vx = b.x - a.x;
    const vy = b.y - a.y;
    const len2 = vx * vx + vy * vy;
    let t = len2 > 0 ? ((x - a.x) * vx + (y - a.y) * vy) / len2 : 0;
    t = Math.max(0, Math.min(1, t));
    const d = dist(x, y, a.x + vx * t, a.y + vy * t);
    if (d < bestD) {
      bestD = d;
      best = line.cum[i - 1] + t * (line.cum[i] - line.cum[i - 1]);
    }
  }
  return best;
}

/** Distance from (x, y) to the lane line. */
export function distanceToLane(line: LaneLine, x: number, y: number): number {
  const p = pointAt(line, progressOf(line, x, y));
  return dist(x, y, p.x, p.y);
}

/** Point on the lane line at arc length s (clamped to the line). */
export function pointAt(line: LaneLine, s: number): Point {
  const c = Math.max(0, Math.min(line.length, s));
  for (let i = 1; i < line.pts.length; i++) {
    if (c <= line.cum[i]) {
      const seg = line.cum[i] - line.cum[i - 1];
      const t = seg > 0 ? (c - line.cum[i - 1]) / seg : 0;
      const a = line.pts[i - 1];
      const b = line.pts[i];
      return { x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t };
    }
  }
  const last = line.pts[line.pts.length - 1];
  return { x: last.x, y: last.y };
}
