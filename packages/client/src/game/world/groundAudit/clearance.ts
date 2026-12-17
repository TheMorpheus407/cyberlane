// The ground audit's clearance of the street kit, from the drawn models' own vertices: how deep a lamp, lantern, street
// piece, bench, planter, van, booth or sign reaches into what stands beside it (the part of a kerb wall, rail or corner
// post above the deck, a building, a hero front, the base's and the camps' kit, another piece), and how close two lamp
// posts of any rule stand. The layout's clearance pass (streetClearance.ts settleStreetKit) keeps these at zero; this
// measures what is drawn, independently of the table the pass reads.
import { ROOF_Y } from "../fields.ts";
import { FREE_STANDING, hangsOn, isBooth, LAMP_SPACING } from "../streetClearance.ts";
import { frame, type Placed } from "./placed.ts";
import type { ModelShape } from "./shape.ts";

/** What a placed object is to the clearance. kit: what this audit measures; the rest are bodies it must keep out of. */
export type ClearanceRole = "lamp" | "piece" | "furniture" | "booth" | "sign" | "wall" | "building" | "body";

const LAMPS = new Set(["quay-lantern", "street_lamp_neon", "street_bollard_lamp"]);

export function clearanceRole(p: Placed): ClearanceRole | null {
  const { family, name } = p.object;
  if (LAMPS.has(name) && (family === "lantern" || family === "street")) return "lamp";
  if (family === "wall") return "wall";
  if (family === "furniture") return "furniture";
  if (family === "building") return isBooth(name) ? "booth" : "building";
  if (family === "street") return name.startsWith("sign_") ? "sign" : FREE_STANDING.has(name) ? "piece" : "body";
  if (family === "camp" || family === "base") return "body";
  return null;
}

/** An oriented box on the map between two heights: a slab of a model, or the part of a wall above the deck. */
interface Slab { x: number; y: number; c: number; s: number; hw: number; hd: number; h0: number; h1: number }
/** A slab in model space: x, z extent and the model heights it spans. */
interface ModelSlab { x0: number; x1: number; z0: number; z1: number; y0: number; y1: number }

const SLABS = 8;
const modelSlabs = new WeakMap<ModelShape, Map<string, ModelSlab[]>>();

/** The model's vertices in `count` slabs of its height, or (count 0) those above model height `above` as one slab. */
function slabsOf(shape: ModelShape, count: number, above = -Infinity): ModelSlab[] {
  const key = `${count}:${above.toFixed(4)}`;
  let byKey = modelSlabs.get(shape);
  if (!byKey) modelSlabs.set(shape, (byKey = new Map()));
  const known = byKey.get(key);
  if (known) return known;
  const span = shape.max[1] - shape.min[1];
  const n = count || 1;
  const out: ModelSlab[] = Array.from({ length: n }, (_, i) => ({
    x0: Infinity, x1: -Infinity, z0: Infinity, z1: -Infinity,
    y0: count ? shape.min[1] + (span * i) / n : above, y1: count ? shape.min[1] + (span * (i + 1)) / n : shape.max[1],
  }));
  const p = shape.positions;
  for (let i = 0; i < p.length; i += 3) {
    const y = p[i + 1];
    if (y <= above) continue;
    const k = count ? Math.min(n - 1, Math.floor(((y - shape.min[1]) / Math.max(1e-9, span)) * n)) : 0;
    const s = out[k];
    s.x0 = Math.min(s.x0, p[i]); s.x1 = Math.max(s.x1, p[i]);
    s.z0 = Math.min(s.z0, p[i + 2]); s.z1 = Math.max(s.z1, p[i + 2]);
  }
  const kept = out.filter(s => Number.isFinite(s.x0));
  byKey.set(key, kept);
  return kept;
}

/** The slabs of a placed object on the map; of a wall, the part of it above the deck. */
function placedSlabs(p: Placed): Slab[] {
  const { install } = p.object;
  const { scale, pivot, lift } = frame(install, p.shape);
  const above = clearanceRole(p) === "wall" ? (ROOF_Y + 0.005 - lift) / scale[1] + pivot[1] : -Infinity;
  const c = Math.cos(install.yaw), s = Math.sin(install.yaw);
  return slabsOf(p.shape, clearanceRole(p) === "wall" ? 0 : SLABS, above).map(m => {
    const lx = ((m.x0 + m.x1) / 2 - pivot[0]) * scale[0], lz = ((m.z0 + m.z1) / 2 - pivot[2]) * scale[2];
    return {
      x: install.x + lx * c + lz * s, y: install.y - lx * s + lz * c, c, s,
      hw: (Math.abs(m.x1 - m.x0) * Math.abs(scale[0])) / 2, hd: (Math.abs(m.z1 - m.z0) * Math.abs(scale[2])) / 2,
      h0: (m.y0 - pivot[1]) * scale[1] + lift, h1: (m.y1 - pivot[1]) * scale[1] + lift,
    };
  });
}

/** Heights two bodies share by less than this are a touch (a sign's foot on a kerb's cap), not a clash: the layout's pass
 *  reads them the same way. */
const TOUCH_HEIGHT = 0.02;

/** How deep the deepest of up to `limit` vertices of `a` (which fills the heights `range`) stands inside one of the slabs. */
function reach(a: Placed, range: [number, number], slabs: Slab[], limit = 2500): number {
  let deepest = 0;
  const shared = slabs.filter(b => Math.min(range[1], b.h1) - Math.max(range[0], b.h0) > TOUCH_HEIGHT);
  if (!shared.length) return 0;
  const count = a.shape.positions.length / 3;
  const stride = Math.max(1, Math.floor(count / limit));
  for (let i = 0; i < count; i += stride) {
    const [x, h, y] = a.point(i);
    for (const b of shared) {
      if (h < b.h0 || h > b.h1) continue;
      const dx = x - b.x, dy = y - b.y;
      const u = b.hw - Math.abs(dx * b.c - dy * b.s), v = b.hd - Math.abs(dx * b.s + dy * b.c);
      if (u > 0 && v > 0) deepest = Math.max(deepest, Math.min(u, v));
    }
  }
  return deepest;
}

/** Whether two slab sets come near each other at all (boxes within 5 cm, heights overlapping). */
function near(a: Slab[], b: Slab[]): boolean {
  for (const p of a) for (const q of b) {
    if (Math.min(p.h1, q.h1) - Math.max(p.h0, q.h0) <= 0) continue;
    if (Math.hypot(p.x - q.x, p.y - q.y) <= Math.hypot(p.hw, p.hd) + Math.hypot(q.hw, q.hd) + 0.05) return true;
  }
  return false;
}

/** Whether the audit measures `role` against a body of role `other`: signs hang on houses and fronts, bodies stand still. */
function measured(role: ClearanceRole, other: ClearanceRole): boolean {
  if (role === "sign") return other === "wall" || other === "lamp" || other === "piece" || other === "furniture";
  return role === "lamp" || role === "piece" || role === "furniture" || role === "booth";
}

export interface ClearanceMeasure {
  /** How deep its drawn geometry reaches into a neighbour's (or the neighbour's into it), metres; and that neighbour. */
  clash: number;
  clashWith: string;
  /** A lamp post: the distance to the nearest other lamp post, the room the lamps of every rule keep, and that lamp. */
  lampGap: number;
  lampRoom: number;
  lampWith: string;
}

/** The clearance of every placed object, by index (empty values for what it does not measure). */
export function measureClearance(placed: Placed[], neighbours: (p: Placed) => Iterable<Placed>): ClearanceMeasure[] {
  const slabs = new Map<Placed, Slab[]>();
  const of = (p: Placed): Slab[] => {
    let s = slabs.get(p);
    if (!s) slabs.set(p, (s = placedSlabs(p)));
    return s;
  };
  const lamps = placed.filter(p => clearanceRole(p) === "lamp");
  /** The heights an object fills; a wall, those of its part above the deck. */
  const range = (p: Placed): [number, number] => {
    const own = of(p);
    return own.length ? [Math.min(...own.map(s => s.h0)), Math.max(...own.map(s => s.h1))] : [0, 0];
  };
  const footprint = (p: Placed) => ({ x: p.box.x, y: p.box.y, yaw: p.box.yaw, width: 2 * p.box.halfWidth, depth: 2 * p.box.halfDepth });
  return placed.map(p => {
    const out: ClearanceMeasure = { clash: 0, clashWith: "", lampGap: Infinity, lampRoom: 0, lampWith: "" };
    const role = clearanceRole(p);
    if (!role || role === "wall" || role === "building" || role === "body") return out;
    for (const q of neighbours(p)) {
      const other = q === p ? null : clearanceRole(q);
      if (!other || !measured(role, other) || (role === "sign" && other === "sign")) continue;
      // A booth's own sign hangs on its front.
      if (role === "booth" && other === "sign" && hangsOn(footprint(q), footprint(p))) continue;
      if (!near(of(p), of(q))) continue;
      const depth = Math.max(reach(p, range(p), of(q)), reach(q, range(q), of(p)));
      if (depth > out.clash) { out.clash = depth; out.clashWith = q.label; }
    }
    if (role === "lamp") {
      // The lamp that stands nearest for the room it needs (a lamp of another kind needs more).
      let short = -Infinity;
      for (const q of lamps) {
        if (q === p) continue;
        const d = Math.hypot(q.object.install.x - p.object.install.x, q.object.install.y - p.object.install.y);
        const room = q.object.name === p.object.name ? LAMP_SPACING.same : LAMP_SPACING.other;
        if (room - d > short) {
          short = room - d;
          out.lampGap = d;
          out.lampRoom = room;
          out.lampWith = q.label;
        }
      }
    }
    return out;
  });
}
