// The ground audit's measurements of every placed object against the drawn ground, the walkable area and its
// neighbours. Pure: the models come in as shapes, the ground as the surfaces drawn at a point (drawnGround.ts).
import type { MapData } from "@cyberlane/protocol";
import { exactDistance } from "../fields.ts";
import type { GroundKind, Surface } from "../drawnGround.ts";
import { measureClearance, type ClearanceMeasure } from "./clearance.ts";
import type { Family } from "./inventory.ts";
import { inBox, penetration, type Box, type Placed } from "./placed.ts";

/** What is under a foot: a drawn surface, the body of a neighbour, or nothing (an open drop). */
export type Under = GroundKind | "object" | "drop";

export interface Measure extends ClearanceMeasure {
  label: string;
  family: Family;
  name: string;
  model: string;
  x: number;
  y: number;
  /** Height of the lowest foot above what is under it: positive floats, negative is sunk (metres). */
  lift: number;
  under: Under;
  /** Deepest foot below the surface it stands in (metres, 0 when none is). */
  sink: number;
  /** Share of the feet that hang more than STAND above what is under them. */
  hanging: number;
  /** Height of the highest-hanging foot above what is under it (Infinity over an open drop), and what that is. */
  reach: number;
  reachOver: Under;
  /** For a sign: the gap to the nearest body beside it (it hangs on a facade and needs no ground); Infinity otherwise. */
  mountGap: number;
  /** Size of the largest part of the model that hangs in the air with nothing under or beside it (metres, 0 if none). */
  loose: number;
  /** How far the model reaches into the walkable area below a figure's height (metres). */
  intrusion: number;
  /** The deepest overlap with a neighbour's footprint at the same height (metres) and that neighbour. */
  overlap: number;
  overlapWith: string;
  /** Drawn height (metres). */
  height: number;
  /** For pieces with a street front: the walkable distance in front of it and behind it. */
  front: number;
  back: number;
  /** The drawn model's box (its front is local +Z). */
  box: Box;
}

/** A foot counts as standing within this much of the surface under it. */
export const STAND = 0.03;
/** A foot this far under a surface stands in it; deeper, it belongs to a surface below (the promenade under the deck). */
const BURIED = 0.5;
/** Heights a figure fills (figures are 1.7 to 2.3 m tall). */
const FIGURE_REACH = 2.3;
/** Families that carry a street front on local +Z. */
const FRONTED = new Set<Family>(["building", "furniture"]);
/** Families whose footprints must not run into each other. */
const BODIES = new Set<Family>(["building", "furniture", "lantern", "street", "camp", "base", "structure"]);
/** Families with solid, box-like bodies that carry what stands on or in them (a lantern foot in a wall coping). */
const CARRIERS = new Set<Family>(["wall", "foundation", "camp", "base", "objective"]);
/** Families that may stand in the walkable area or are part of its edge. */
const ON_FLOOR = new Set<Family>(["wall", "guide", "mount", "structure", "objective", "foundation", "camp", "base", "lower"]);

class Cells {
  private readonly cells = new Map<string, Placed[]>();
  private readonly size: number;
  constructor(size: number) {
    this.size = size;
  }
  private span(b: Box, f: (key: string) => void): void {
    const r = Math.hypot(b.halfWidth, b.halfDepth);
    for (let i = Math.floor((b.x - r) / this.size); i <= Math.floor((b.x + r) / this.size); i++) {
      for (let j = Math.floor((b.y - r) / this.size); j <= Math.floor((b.y + r) / this.size); j++) f(`${i},${j}`);
    }
  }
  add(p: Placed): void {
    this.span(p.box, key => {
      const list = this.cells.get(key);
      if (list) list.push(p);
      else this.cells.set(key, [p]);
    });
  }
  near(b: Box): Set<Placed> {
    const out = new Set<Placed>();
    this.span(b, key => { for (const p of this.cells.get(key) ?? []) out.add(p); });
    return out;
  }
}

/** Points of a model below `reach` metres, at most `limit` of them. */
function lowPoints(p: Placed, reach: number, limit = 1500): [number, number, number][] {
  const count = p.shape.positions.length / 3;
  const stride = Math.max(1, Math.floor(count / limit));
  const out: [number, number, number][] = [];
  for (let i = 0; i < count; i += stride) {
    const q = p.point(i);
    if (q[1] < reach) out.push(q);
  }
  return out;
}

/** Height of a foot above what carries it: the highest surface it is not buried under, or a neighbour's body. */
function footGap(x: number, h: number, y: number, surfaces: Surface[], near: Placed[]): { gap: number; under: Under } {
  const surface = surfaces.find(s => s.y <= h + BURIED) ?? surfaces[surfaces.length - 1];
  let best: { gap: number; under: Under } = surface ? { gap: h - surface.y, under: surface.kind } : { gap: Infinity, under: "drop" };
  for (const q of near) {
    if (!CARRIERS.has(q.object.family) || !inBox(q.box, x, y, 0.02) || h < q.box.bottom - STAND) continue;
    const top = Math.max(0, h - q.box.top);
    if (top < best.gap) best = { gap: top, under: "object" };
  }
  return best;
}

export function measureAll(map: MapData, placed: Placed[], ground: (x: number, y: number) => Surface[]): Measure[] {
  const cells = new Cells(4);
  for (const p of placed) cells.add(p);
  const clearance = measureClearance(placed, p => cells.near(p.box));
  return placed.map((p, index) => {
    const { object, shape, box } = p;
    const near = [...cells.near(box)].filter(q => q !== p);
    let lift = Infinity, sink = 0, hanging = 0, reach = -Infinity;
    let under: Under = "drop", reachOver: Under = "drop";
    for (const i of shape.feet) {
      const [x, h, y] = p.point(i);
      const foot = footGap(x, h, y, ground(x, y), near);
      if (foot.gap < lift) ({ gap: lift, under } = foot);
      // A foot hangs where the ground falls away under it, not where the model's sole is a little higher.
      const fall = foot.gap - (h - box.bottom);
      if (fall > reach) ({ gap: reach, under: reachOver } = { gap: fall, under: foot.under });
      sink = Math.max(sink, -foot.gap);
      if (fall > STAND) hanging++;
    }
    const scale = (box.top - box.bottom) / Math.max(1e-6, shape.max[1] - shape.min[1]);
    const loose = Math.max(0, ...shape.loose.map(l => Math.hypot(l.max[0] - l.min[0], l.max[1] - l.min[1], l.max[2] - l.min[2]) * scale));
    let intrusion = 0;
    if (!ON_FLOOR.has(object.family)) {
      for (const [x, , y] of lowPoints(p, FIGURE_REACH)) intrusion = Math.max(intrusion, -exactDistance(map, x, y));
    }
    let overlap = 0, overlapWith = "";
    if (BODIES.has(object.family) && !object.name.startsWith("sign_")) {
      for (const q of near) {
        if (!BODIES.has(q.object.family) || q.object.name.startsWith("sign_")) continue;
        if (q.box.bottom >= box.top || box.bottom >= q.box.top) continue;
        const depth = penetration(p.footing, q.footing);
        if (depth > overlap) {
          overlap = depth;
          overlapWith = q.label;
        }
      }
    }
    // A sign hangs on a facade: how far it stands from the nearest body beside it.
    let mountGap = Infinity;
    if (object.name.startsWith("sign_")) {
      for (const q of near) {
        if (q.object.family === "guide" || q.object.family === "mount" || q.box.bottom >= box.top || box.bottom >= q.box.top) continue;
        mountGap = Math.min(mountGap, Math.max(0, -penetration(box, q.box)));
      }
    }
    let front = NaN, back = NaN;
    if (FRONTED.has(object.family)) {
      const fx = Math.sin(box.yaw), fy = Math.cos(box.yaw), ahead = box.halfDepth + 1;
      front = exactDistance(map, box.x + fx * ahead, box.y + fy * ahead);
      back = exactDistance(map, box.x - fx * ahead, box.y - fy * ahead);
    }
    return {
      label: p.label, family: object.family, name: object.name, model: object.model, x: box.x, y: box.y,
      lift, under, sink, hanging: shape.feet.length ? hanging / shape.feet.length : 0, reach, reachOver, mountGap, loose,
      intrusion, overlap, overlapWith, height: box.top - box.bottom, front, back, box, ...clearance[index],
    };
  });
}
