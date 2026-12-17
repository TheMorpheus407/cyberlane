import type { MapData } from "@cyberlane/protocol";
import drawnTable from "../../../../../art/world/kit_drawn.json" with { type: "json" };
import type { BuildingPlace } from "./buildings/layout.ts";
import { pocketDimensions } from "./buildings/catalog.ts";
import { isStreetFurniture } from "./buildings/lodFiles.ts";
import { objectiveLandmarkDimensions } from "./buildings/objectiveLandmarks.ts";
import { openDrop, overDrop } from "./drawnGround.ts";
import { exactDistance } from "./fields.ts";
import type { LampSite } from "./lampSites.ts";
import { boxInOverlook, inOverlook, southOverlook } from "./overlook.ts";
import type { KitDims, Placement } from "./placements.ts";
import { bayBounds, bayPoint, type StreetVolume } from "./shopPlan.ts";
import { kitVolume, occupiedCells, sceneryGrid } from "./solidFootprints.ts";

/** A footprint on the map: centre, size along its own axes, heading. */
export interface Footprint { x: number; y: number; width: number; depth: number; yaw: number }

/** The pieces that stand free on a pavement and can step aside: lamps, machines, boards, bikes. */
export const FREE_STANDING = new Set(["street_lamp_neon", "street_bollard_lamp", "vending_glow", "neon_signboard", "street_bike"]);
/** Two footprints may touch this deep before one has to move (surveyed boxes are a little larger than the bodies). */
const TOUCH = 0.1;
/** How far a piece steps aside before it is left out instead. */
const REACH = 3.2;

function axes(f: Footprint): [number, number][] {
  const c = Math.cos(f.yaw), s = Math.sin(f.yaw);
  return [[c, -s], [s, c]];
}

function extent(f: Footprint, [ax, ay]: [number, number]): number {
  const [[ux, uy], [vx, vy]] = axes(f);
  return Math.abs(ux * ax + uy * ay) * f.width / 2 + Math.abs(vx * ax + vy * ay) * f.depth / 2;
}

/** How deep two rotated footprints reach into each other: the smallest overlap over their four axes, 0 when apart. */
export function penetration(a: Footprint, b: Footprint): number {
  let least = Infinity;
  for (const axis of [...axes(a), ...axes(b)]) {
    const apart = Math.abs((b.x - a.x) * axis[0] + (b.y - a.y) * axis[1]);
    const overlap = extent(a, axis) + extent(b, axis) - apart;
    if (overlap <= 0) return 0;
    least = Math.min(least, overlap);
  }
  return least;
}

/**
 * No free-standing street piece stands in a house front, a tower, a lantern, a bench or another piece. A piece that
 * does steps aside by the shortest way (up to 3.2 m, sixteen directions) to ground it may stand on, or is left out:
 * a lamp inside a shop window is worse than one lamp fewer. Everything else keeps its place and order.
 */
export function clearStreetPieces(pieces: readonly Placement[], kit: Record<string, KitDims>, bodies: readonly Footprint[],
  mayStand: (p: Placement, moved: boolean) => boolean): Placement[] {
  const fixed: Footprint[] = [...bodies];
  // Signs hang on their fronts; what stands on the ground and is no free piece (shop bays, towers) is a body too.
  for (const p of pieces) {
    if (!FREE_STANDING.has(p.part) && !p.part.startsWith("sign_") && kit[p.part]) fixed.push(kitVolume(p, kit[p.part]));
  }
  const placed: Footprint[] = [];
  const free = (p: Placement): boolean => {
    const own = kitVolume(p, kit[p.part]);
    return [...fixed, ...placed].every(other => penetration(own, other) <= TOUCH);
  };
  const out: Placement[] = [];
  for (const p of pieces) {
    if (!FREE_STANDING.has(p.part) || !kit[p.part]) {
      out.push(p);
      continue;
    }
    let stands: Placement | null = mayStand(p, false) && free(p) ? p : null;
    for (let r = 0.4; !stands && r <= REACH + 1e-9; r += 0.4) {
      for (let k = 0; !stands && k < 16; k++) {
        const moved = { ...p, x: p.x + r * Math.sin(k * Math.PI / 8), y: p.y + r * Math.cos(k * Math.PI / 8) };
        if (mayStand(moved, true) && free(moved)) stands = moved;
      }
    }
    if (!stands) continue;
    placed.push(kitVolume(stands, kit[stands.part]));
    out.push(stands);
  }
  return out;
}

/** What the scene draws of the kit (art/world/kit_drawn.json, written by packages/client/scripts/groundAudit/kitDrawn.ts). */
export interface KitDrawn {
  _doc: string;
  /** The deck's height over the street floor: what stands on the bank stands at this height. */
  deck: number;
  /** Parts whose delivered model has other bounds than the kit table records. */
  parts: Record<string, { glb: string; bbox_min: [number, number, number]; bbox_max: [number, number, number] }>;
  /** Of each free-standing piece and sign, its drawn model's extent (local x, z) in slabs of its height (model y). */
  slabs: Record<string, { y: [number, number]; min: [number, number]; max: [number, number] }[]>;
  /** Of each wall piece, the extent (local x, z) of its model above the deck; null where nothing rises above it. */
  aboveDeck: Record<string, { min: [number, number]; max: [number, number] } | null>;
  /** Buildings, furniture and the quay lantern, fitted into their plots by one scale: the drawn model's bounds and slabs. */
  boxed: Record<string, { glb: string; min: [number, number, number]; max: [number, number, number]; slabs: KitDrawn["slabs"][string] }>;
}
const DRAWN = drawnTable as unknown as KitDrawn;

/** A part's box as the scene draws it: the delivered model's bounds where they differ from the kit table's. */
export function drawnDims(part: string, k: KitDims): KitDims {
  const d = DRAWN.parts[part];
  if (!d) return k;
  return { dims: [d.bbox_max[0] - d.bbox_min[0], d.bbox_max[1] - d.bbox_min[1], d.bbox_max[2] - d.bbox_min[2]], bbox_min: d.bbox_min, bbox_max: d.bbox_max };
}

/** How far two footprints reach into each other (separating axes): positive is the depth, negative the gap between them. */
export function reachInto(a: Footprint, b: Footprint): number {
  let least = Infinity;
  for (const axis of [...axes(a), ...axes(b)]) {
    const apart = Math.abs((b.x - a.x) * axis[0] + (b.y - a.y) * axis[1]);
    least = Math.min(least, extent(a, axis) + extent(b, axis) - apart);
  }
  return least;
}

/** wall: the part of a kerb, rail or corner post above the deck. booth, furniture, lamp, piece: what the pass places. */
export type SolidKind = "wall" | "building" | "booth" | "front" | "sign" | "kit" | "furniture" | "lamp" | "piece";

/** A body on the map: its footprint, the heights it fills and what it is. */
export interface Solid extends Footprint {
  bottom: number;
  top: number;
  what: SolidKind;
}

/** The part of a wall piece that something standing on the deck could stand in: what rises above the deck. */
export function wallSolid(p: Placement, k: KitDims): Solid | null {
  const top = p.elev + k.bbox_max[1] * p.sy;
  if (top <= DRAWN.deck + 0.005) return null;
  const band = DRAWN.aboveDeck[p.part];
  // A scaled or raised piece shows more of itself above the deck than the delivered one on the floor: all of it counts.
  const exact = band !== undefined && Math.abs(p.sy - 1) < 0.02 && Math.abs(p.elev) < 0.02;
  if (exact && band === null) return null;
  const [x0, z0] = exact && band ? band.min : [k.bbox_min[0], k.bbox_min[2]];
  const [x1, z1] = exact && band ? band.max : [k.bbox_max[0], k.bbox_max[2]];
  return { ...localSolid(p, x0, z0, x1, z1, 0, k.bbox_max[1], "wall"), bottom: Math.max(p.elev, DRAWN.deck) };
}

/** A local box of a placed part on the map, between two of its model heights. */
function localSolid(p: Placement, x0: number, z0: number, x1: number, z1: number, y0: number, y1: number, what: SolidKind): Solid {
  const c = Math.cos(p.yaw), s = Math.sin(p.yaw);
  const lx = ((x0 + x1) / 2) * p.sx, lz = ((z0 + z1) / 2) * p.sz;
  return {
    x: p.x + lx * c + lz * s, y: p.y - lx * s + lz * c, yaw: p.yaw, width: (x1 - x0) * p.sx, depth: (z1 - z0) * p.sz,
    bottom: p.elev + y0 * p.sy, top: p.elev + y1 * p.sy, what,
  };
}

/** A kit part's drawn box. */
export function kitSolid(p: Placement, k: KitDims, what: SolidKind): Solid {
  const d = drawnDims(p.part, k);
  return localSolid(p, d.bbox_min[0], d.bbox_min[2], d.bbox_max[0], d.bbox_max[2], d.bbox_min[1], d.bbox_max[1], what);
}

/** A free-standing piece as the scene draws it: its slabs by height where the table has them (a lamp's foot is not its arm). */
export function pieceSolids(p: Placement, k: KitDims, what: SolidKind): Solid[] {
  const slabs = DRAWN.slabs[p.part];
  if (!slabs?.length) return [kitSolid(p, k, what)];
  return slabs.map(s => localSolid(p, s.min[0], s.min[1], s.max[0], s.max[1], s.y[0], s.y[1], what));
}

/** A building's or a piece of furniture's plot: the drawn model is fitted into it, so the plot is never smaller. */
function plotSolid(b: StreetVolume & { bottom: number }, what: SolidKind): Solid {
  return { x: b.x, y: b.y, yaw: b.yaw, width: b.width, depth: b.depth, bottom: b.bottom, top: b.bottom + b.height, what };
}

/** The drawn model of a building, a piece of furniture or a lantern in its plot (fitted by one scale, its bottom centre
 *  on the plot's): the slabs of `part` between model heights, or its whole box; the plot where the model is not known. */
export function boxedSolids(b: StreetVolume & { bottom: number }, kind: string, what: SolidKind, whole = false): Solid[] {
  const m = DRAWN.boxed[kind];
  if (!m?.slabs.length) return [plotSolid(b, what)];
  const s = Math.min(b.width / Math.max(1e-6, m.max[0] - m.min[0]), b.height / Math.max(1e-6, m.max[1] - m.min[1]), b.depth / Math.max(1e-6, m.max[2] - m.min[2]));
  const cx = (m.min[0] + m.max[0]) / 2, cz = (m.min[2] + m.max[2]) / 2;
  const c = Math.cos(b.yaw), sn = Math.sin(b.yaw);
  const parts = whole ? [{ y: [m.min[1], m.max[1]], min: [m.min[0], m.min[2]], max: [m.max[0], m.max[2]] }] : m.slabs;
  return parts.map(p => {
    const lx = ((p.min[0] + p.max[0]) / 2 - cx) * s, lz = ((p.min[1] + p.max[1]) / 2 - cz) * s;
    return {
      x: b.x + lx * c + lz * sn, y: b.y - lx * sn + lz * c, yaw: b.yaw, width: (p.max[0] - p.min[0]) * s, depth: (p.max[1] - p.min[1]) * s,
      bottom: b.bottom + (p.y[0] - m.min[1]) * s, top: b.bottom + (p.y[1] - m.min[1]) * s, what,
    };
  });
}

/** The lamps of every rule share one list: a lamp keeps this much room to any other (metres between posts). */
export const LAMP_SPACING = { same: 2.5, other: 3 } as const;
/** Lamps and free-standing pieces keep this far to either side of the middle of a front: its doorway. */
export const DOOR_CLEAR = 1.2;
/** How far out from its front a doorway is kept clear. */
const DOOR_DEPTH = 1.6;
/** lamp: a neon mast; post: a slim lamp (a quay lantern, a bollard). */
type Role = "booth" | "furniture" | "lamp" | "post" | "piece";
/** The gap a thing that the pass places keeps to each kind of body (metres; walls: to their part above the deck). */
const GAP: Record<Role, Partial<Record<SolidKind, number>> & { other: number }> = {
  booth: { wall: 0.03, building: 0.2, booth: 0.2, front: 0.2, other: 0.05 },
  furniture: { wall: 0.03, building: 0.3, booth: 0.3, front: 0.3, furniture: 0.1, other: 0.05 },
  lamp: { wall: 0.03, other: 0.05 },
  // Behind a bench's back a slim post 0.1 m away rises out of it at the match camera.
  post: { wall: 0.03, furniture: 0.35, other: 0.05 },
  piece: { wall: 0.03, other: 0.05 },
};
/** World height up to which a figure (1.7 to 2.3 m tall) could walk into something: what is higher may reach over the street. */
const FIGURE_REACH = 2.3;
/** How far a thing steps aside before it is left out (a booth keeps its place instead). A lamp may go further along its
 *  kerb: the rules' rhythms are no measure, and every lamp kept is light the street keeps. */
const SETTLE_REACH: Record<Role, number> = { booth: 1.2, furniture: 1.2, lamp: 3, post: 3, piece: 1.6 };
/** A lamp that steps aside stays by the street: its post within this distance of the walkable ground, or no farther
 *  from it than where it stood. */
const LAMP_STREET = 3;
/** Turns a lantern or a bollard may take while it steps aside (its round head looks the same). */
const TURNS = [0, Math.PI / 4];
/** The lamps among the free-standing pieces; the quay lanterns are lamps too. */
const LAMP_PARTS = new Set(["street_lamp_neon", "street_bollard_lamp"]);
/** Small street buildings that may step aside when no sign hangs on them: kiosks, booths, lockers, service windows. */
const BOOTHS = new Set<string>(["kiosk", "transit-booth", ...Object.keys(pocketDimensions).filter(k => k !== "stair-hall")]);
export const isBooth = (kind: string): boolean => BOOTHS.has(kind);
/** A sign hangs on the body its middle stands at: within the body's footprint grown by 0.4 m. */
export function hangsOn(sign: Footprint, body: Footprint): boolean {
  const dx = sign.x - body.x, dy = sign.y - body.y, c = Math.cos(body.yaw), s = Math.sin(body.yaw);
  return Math.abs(dx * c - dy * s) <= body.width / 2 + 0.4 && Math.abs(dx * s + dy * c) <= body.depth / 2 + 0.4;
}
/** Camp and objective machines (the salvage winch, the wash line, ...): no door and no sign. */
export const isMachine = (kind: string): boolean => Object.hasOwn(objectiveLandmarkDimensions, kind);

/** Bodies by the 4 m cells their footprints touch. */
class Solids {
  private readonly cells = new Map<string, Solid[]>();
  private span(f: Footprint, visit: (key: string) => void): void {
    const r = Math.hypot(f.width, f.depth) / 2;
    for (let i = Math.floor((f.x - r) / 4); i <= Math.floor((f.x + r) / 4); i++) {
      for (let j = Math.floor((f.y - r) / 4); j <= Math.floor((f.y + r) / 4); j++) visit(`${i},${j}`);
    }
  }
  add(s: Solid): void {
    this.span(s, key => {
      const list = this.cells.get(key);
      if (list) list.push(s);
      else this.cells.set(key, [s]);
    });
  }
  near(f: Footprint): Set<Solid> {
    const out = new Set<Solid>();
    this.span(f, key => { for (const s of this.cells.get(key) ?? []) out.add(s); });
    return out;
  }
}

/** What the clearance pass settles: the buildings and furniture, the quay lanterns, the street pieces of streetSigns.ts. */
export interface StreetKit {
  streetscape: BuildingPlace[];
  lanterns: LampSite[];
  pieces: Placement[];
}

/** What the pass did to one thing, for the reports. */
export interface Settled {
  what: string;
  x: number;
  y: number;
  /** Metres it stepped aside; null when it was left out (or, for a booth, kept its place). */
  moved: number | null;
  /** What it stood in, or the lamp it stood too near. */
  reason: string;
}

/**
 * One clearance pass after every rule has placed (streetDressing.ts). No lamp, bench, planter, van, kiosk or street
 * piece stands in the part of a kerb wall, rail or corner post above the deck, in a building, a hero front, the base's
 * and the camps' kit, a sign or another piece, or before a door; and the lamps of every rule (quay lanterns, neon
 * masts, bollards) share one spacing. Each rule placed without seeing the others; here they meet in this order: booths,
 * furniture, the neon masts, the quay lanterns, then the other street pieces in their own order. One that stands in
 * something steps aside by the shortest way to free ground it may stand on, or is left out: a lamp inside a wall or a
 * second lamp at one corner is worse than one lamp fewer. A booth that cannot step aside keeps its place. The bodies
 * are what the scene draws (kit_drawn.json): kit parts by their delivered models, buildings, furniture and lanterns by
 * their models fitted into their plots, all in slabs of their height where that matters (a mast's arm is not its foot).
 */
export function settleStreetKit(map: MapData, placements: readonly Placement[], kit: Record<string, KitDims>, street: StreetKit,
  report?: Settled[]): StreetKit {
  const grid = sceneryGrid(map);
  const overlook = southOverlook(map);
  const open = openDrop(map);
  const solids = new Solids();
  for (const p of placements) {
    const k = kit[p.part];
    if (!k) continue;
    if (p.layer === "wall" || p.layer === "edge") {
      const w = wallSolid(p, k);
      if (w) solids.add(w);
    } else if ((p.layer === "base" || p.layer === "camp" || p.layer === "objective" || p.layer === "scenery") && p.solid) {
      solids.add(kitSolid(p, k, "kit"));
    }
  }
  // Signs hang on fronts; towers, hero fronts and shop bays stand where they were laid out: bodies, as are the houses.
  // A sign that stands on the deck itself (Backstreet's kerb-top boards) is a street piece and steps aside like one.
  const standing = (p: Placement): boolean => p.part.startsWith("sign_") && p.elev >= DRAWN.deck - 0.2 && p.elev <= DRAWN.deck + 0.05;
  const movable = (p: Placement): boolean => !!kit[p.part] && (FREE_STANDING.has(p.part) || standing(p));
  const signs = street.pieces.filter(p => p.part.startsWith("sign_") && kit[p.part] && !standing(p)).map(p => kitSolid(p, kit[p.part], "sign"));
  for (const p of street.pieces) {
    if (!FREE_STANDING.has(p.part) && !p.part.startsWith("sign_") && kit[p.part]) solids.add(kitSolid(p, kit[p.part], "front"));
  }
  for (const s of signs) solids.add(s);
  const carriesSign = (b: BuildingPlace): boolean => signs.some(s => hangsOn(s, b));
  const mobile = new Set(street.streetscape.filter(b => isStreetFurniture(b.kind) || (BOOTHS.has(b.kind) && !carriesSign(b))));
  for (const b of street.streetscape) if (!mobile.has(b)) for (const slab of boxedSolids(b, b.kind, "building")) solids.add(slab);

  // Doorways: the middle of every front with its sign over the door, of the hero fronts and of the shop bays, facing the street.
  const doors: Footprint[] = [];
  const doorway = (v: Footprint): void => {
    const [x, y] = bayPoint({ ...v, height: 0 }, 0, v.depth / 2 + DOOR_DEPTH / 2);
    if (exactDistance(map, x, y) > DOOR_DEPTH + 1) return;
    doors.push({ x, y, yaw: v.yaw, width: 2 * DOOR_CLEAR, depth: DOOR_DEPTH });
  };
  for (const b of street.streetscape) if (!isStreetFurniture(b.kind) && !isMachine(b.kind) && carriesSign(b)) doorway(boxedSolids(b, b.kind, "building", true)[0]);
  for (const p of street.pieces) if ((p.part.startsWith("hero_") || p.part === "base_shop_bay") && kit[p.part]) doorway(kitVolume(p, kit[p.part]));

  const lamps: { x: number; y: number; kind: string }[] = [];
  /** Why a thing of `role` (its boxes, its post at `at`) does not fit, or null where it does. */
  const blocked = (shape: Solid[], at: { x: number; y: number }, role: Role, lamp: string | null): string | null => {
    for (const box of shape) {
      for (const s of solids.near(box)) {
        if (Math.min(box.top, s.top) - Math.max(box.bottom, s.bottom) <= 0.02) continue;
        if (reachInto(box, s) > -(GAP[role][s.what] ?? GAP[role].other)) return s.what;
      }
    }
    if (lamp) {
      for (const l of lamps) {
        const room = l.kind === lamp ? LAMP_SPACING.same : LAMP_SPACING.other;
        if ((l.x - at.x) ** 2 + (l.y - at.y) ** 2 < room * room) return `near ${l.kind}`;
      }
    }
    if (role !== "booth" && role !== "furniture") for (const d of doors) if (shape.some(box => reachInto(box, d) > 0)) return "door";
    return null;
  };
  /**
   * Where it fits: its own place, else the nearest (0.1 m steps, sixteen directions) free one within reach, else null.
   * A lamp's round head looks the same turned by an eighth: it may turn so its square foot fits beside a corner.
   */
  function settle<T extends { x: number; y: number; yaw: number }>(thing: T, role: Role, lamp: string | null, shape: (t: T) => Solid[],
    stands: (t: T, moved: boolean) => boolean, label: string, turns: readonly number[] = [0]): T | null {
    const reason = blocked(shape(thing), thing, role, lamp);
    if (reason === null && stands(thing, false)) return thing;
    for (let r = 0; r <= SETTLE_REACH[role] + 1e-9; r += 0.1) {
      for (let k = 0; k < (r ? 16 : 1); k++) {
        for (const turn of turns) {
          if (!r && !turn) continue;
          const moved = { ...thing, x: thing.x + r * Math.sin(k * Math.PI / 8), y: thing.y + r * Math.cos(k * Math.PI / 8), yaw: thing.yaw + turn };
          if (stands(moved, true) && blocked(shape(moved), moved, role, lamp) === null) {
            report?.push({ what: label, x: thing.x, y: thing.y, moved: Math.round(r * 10) / 10, reason: reason ?? "ground" });
            return moved;
          }
        }
      }
    }
    report?.push({ what: label, x: thing.x, y: thing.y, moved: null, reason: reason ?? "ground" });
    return null;
  }
  /** On the deck, not over an opening; one that moves stays off the walkable ground with what a figure could walk into. */
  const onDeck = (v: StreetVolume, moved: boolean, low: readonly Footprint[] = [v]): boolean => {
    if (moved && low.some(f => occupiedCells(grid, f, "open").length)) return false;
    return !overDrop(open, v) && !inOverlook(overlook, v.x, v.y);
  };
  const plotStands = (b: BuildingPlace, moved: boolean): boolean => {
    if (!moved) return true;
    const a = bayBounds(b);
    return a.top >= 0 && a.bottom <= map.height && !boxInOverlook(overlook, a) && onDeck(b, true);
  };
  /** A street piece's foot on the deck; of its slabs, those a figure could walk into stay off the walkable ground (a
   *  neon mast's arm reaches over the kerb above their heads). */
  const byStreet = (from: { x: number; y: number }) => (v: { x: number; y: number }): boolean =>
    exactDistance(map, v.x, v.y) <= Math.max(LAMP_STREET, exactDistance(map, from.x, from.y));
  const pieceStands = (v: Placement, moved: boolean): boolean => {
    const slabs = pieceSolids(v, kit[v.part], "piece");
    return onDeck({ ...slabs[0], height: 0 }, moved, slabs.filter(s => s.bottom < FIGURE_REACH));
  };

  // Booths first (they are buildings), then the furniture laid out with them; both in their order.
  const plots = new Map<BuildingPlace, BuildingPlace | null>();
  for (const role of ["booth", "furniture"] as const) {
    for (const b of street.streetscape) {
      if (!mobile.has(b) || (role === "booth") !== BOOTHS.has(b.kind)) continue;
      const kept = settle(b, role, null, v => boxedSolids(v, v.kind, role), plotStands, b.kind) ?? (role === "booth" ? b : null);
      plots.set(b, kept);
      if (kept) for (const slab of boxedSolids(kept, kept.kind, role)) solids.add(slab);
    }
  }
  const streetscape = street.streetscape.flatMap(b => {
    const kept = plots.has(b) ? plots.get(b) : b;
    return kept ? [kept] : [];
  });
  const lanternSolids = (v: LampSite): Solid[] => boxedSolids(v, "quay-lantern", "lamp");
  // The street pieces in their order, the neon masts of the base rims and the lanes before the quay lanterns of the
  // kerbs: the masts are few and carry the cyan; where a lantern doubles one, the lantern yields.
  const settledPieces = new Map<Placement, Placement | null>();
  const placePiece = (p: Placement): void => {
    const lamp = LAMP_PARTS.has(p.part) ? p.part : null;
    const role: Role = p.part === "street_lamp_neon" ? "lamp" : lamp ? "post" : "piece";
    const near = byStreet(p);
    const stands = (v: Placement, moved: boolean): boolean => (!moved || !lamp || near(v)) && pieceStands(v, moved);
    const done = settle(p, role, lamp, v => pieceSolids(v, kit[v.part], lamp ? "lamp" : "piece"), stands, p.part, p.part === "street_bollard_lamp" ? TURNS : [0]);
    settledPieces.set(p, done);
    if (!done) return;
    for (const slab of pieceSolids(done, kit[done.part], lamp ? "lamp" : "piece")) solids.add(slab);
    if (lamp) lamps.push({ x: done.x, y: done.y, kind: lamp });
  };
  const free = street.pieces.filter(movable);
  for (const p of free) if (p.part === "street_lamp_neon") placePiece(p);
  const lanterns: LampSite[] = [];
  for (const l of street.lanterns) {
    const near = byStreet(l);
    const done = settle(l, "post", "quay-lantern", lanternSolids, (v, moved) => (!moved || near(v)) && onDeck(v, moved), "quay-lantern", TURNS);
    if (!done) continue;
    lanterns.push(done);
    for (const slab of lanternSolids(done)) solids.add(slab);
    lamps.push({ x: done.x, y: done.y, kind: "quay-lantern" });
  }
  for (const p of free) if (p.part !== "street_lamp_neon") placePiece(p);
  const pieces = street.pieces.flatMap(p => {
    const kept = settledPieces.has(p) ? settledPieces.get(p) : p;
    return kept ? [kept] : [];
  });
  return { streetscape, lanterns, pieces };
}
