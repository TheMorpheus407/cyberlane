// The fog of war as drawn: which ground the own team sees, on a 1 m field. It is computed from the own team's
// units in the latest view (radius and line of sight over walls, cover seen only from inside, like the core's
// vision), so it shows the area, never units: those come only from the view. The field fades towards each new
// result so that its edge moves smoothly.
//
// Two sources of M5 follow the core's rule in systems/vision.ts: an own source with `detects` (a Sensor of ESCORT)
// sees into every cover patch (the target's patch counts as its own), and while the own team holds the Relay its
// area (the map's walkable shapes with the Relay's vision tags) is seen without a line of sight, except inside cover
// patches. Tested against the core in test/objectivesFog.test.ts.
import type { MapData, PlayerView } from "@cyberlane/protocol";
import { sourceSees, visionCover } from "@cyberlane/sim";
import type { Nav } from "./nav.ts";

type WalkShape = MapData["walkable"][number];

/** The core's shape test of the Relay's area (systems/objectives.ts, inShape): a disc or a capsule. */
export function inWalkShape(s: WalkShape, x: number, y: number): boolean {
  if (s.shape === "disc") {
    const dx = x - s.x;
    const dy = y - s.y;
    return dx * dx + dy * dy <= s.r * s.r;
  }
  const abx = s.bx - s.ax;
  const aby = s.by - s.ay;
  const len2 = abx * abx + aby * aby;
  let t = len2 > 0 ? ((x - s.ax) * abx + (y - s.ay) * aby) / len2 : 0;
  t = Math.max(0, Math.min(1, t));
  const dx = x - (s.ax + abx * t);
  const dy = y - (s.ay + aby * t);
  return dx * dx + dy * dy <= s.r * s.r;
}

/** The Relay's area on a map: its walkable shapes with one of the vision tags (none while the Relay is off). */
export function relayArea(map: MapData, visionTags: readonly string[] | undefined, on = true): WalkShape[] {
  if (!on || !visionTags) return [];
  return map.walkable.filter((s) => s.tag !== undefined && visionTags.includes(s.tag));
}

const CELL = 1;
const FADE_PER_SECOND = 7;

interface Source {
  x: number;
  y: number;
  r: number;
  cover: number;
  /** Sees into every cover patch (a Sensor of ESCORT). */
  detects: boolean;
}

export class FogField {
  readonly cols: number;
  readonly rows: number;
  /** 0 = unseen, 1 = seen; what the texture shows, eased towards `target`. */
  readonly value: Float32Array;
  /** Texture bytes, 0..255. */
  readonly bytes: Uint8Array;
  private readonly target: Uint8Array;
  private readonly fading: Uint32Array;
  private fadingCount = 0;
  private newTarget = true;
  private readonly cellCover: Int16Array;
  private readonly cellOpen: Uint8Array;
  /** 1 where the Relay shows its holder the ground: its area, outside cover. */
  private readonly cellRelay: Uint8Array;
  private readonly nav: Nav;
  /** Whether the last result included the Relay's area (the own team held it). */
  relayOpen = false;
  /** Number of vision sources in the last view (diagnostics). */
  sources = 0;
  /** Set when the bytes changed since the texture was last uploaded. */
  dirty = true;
  /** Monotonic revision incremented whenever any cell byte changes. */
  version = 0;

  constructor(nav: Nav, width: number, height: number, relayShapes: readonly WalkShape[] = []) {
    this.nav = nav;
    this.cols = Math.ceil(width / CELL);
    this.rows = Math.ceil(height / CELL);
    const n = this.cols * this.rows;
    this.value = new Float32Array(n);
    this.bytes = new Uint8Array(n);
    this.target = new Uint8Array(n);
    this.fading = new Uint32Array(n);
    this.cellCover = new Int16Array(n);
    this.cellOpen = new Uint8Array(n);
    this.cellRelay = new Uint8Array(n);
    for (let j = 0; j < this.rows; j++) {
      for (let i = 0; i < this.cols; i++) {
        const x = (i + 0.5) * CELL;
        const y = (j + 0.5) * CELL;
        const c = j * this.cols + i;
        this.cellCover[c] = nav.cover(x, y);
        this.cellOpen[c] = nav.isOpen(x, y) ? 1 : 0;
        // The core shows the holder what stands in the area and is not hidden in cover.
        if (this.cellOpen[c] === 1 && this.cellCover[c] === -1 && relayShapes.some((s) => inWalkShape(s, x, y))) this.cellRelay[c] = 1;
      }
    }
  }

  /**
   * Recomputes what the own team sees from the vision sources in `view`: every own unit and structure with a
   * vision radius (the view carries them since the M2/M3 merge), judged by the core's own rule (`sourceSees`), so
   * the field matches the core's vision at every cell centre up to the 0.01 m rounding of positions.
   */
  compute(view: PlayerView): void {
    const sources: Source[] = [];
    const grid = this.nav.grid;
    for (const e of view.entities) {
      if (e.vision > 0) sources.push({ x: e.x, y: e.y, r: e.vision, cover: visionCover(grid, e.kind, true, e.x, e.y), detects: e.detects === true });
    }
    for (const s of view.structures) if (s.vision > 0) sources.push({ x: s.x, y: s.y, r: s.vision, cover: -1, detects: false });
    this.sources = sources.length;

    const t = this.target;
    t.fill(0);
    const cols = this.cols;
    for (const s of sources) {
      const i0 = Math.max(0, Math.floor((s.x - s.r) / CELL));
      const i1 = Math.min(cols - 1, Math.floor((s.x + s.r) / CELL));
      const j0 = Math.max(0, Math.floor((s.y - s.r) / CELL));
      const j1 = Math.min(this.rows - 1, Math.floor((s.y + s.r) / CELL));
      const r2 = s.r * s.r;
      for (let j = j0; j <= j1; j++) {
        const cy = (j + 0.5) * CELL;
        for (let i = i0; i <= i1; i++) {
          const c = j * cols + i;
          if (t[c] === 255 || this.cellOpen[c] === 0) continue;
          const cx = (i + 0.5) * CELL;
          const dx = cx - s.x;
          const dy = cy - s.y;
          if (dx * dx + dy * dy > r2) continue;
          // A detecting source sees into the target's cover patch: for it that patch counts as its own.
          const cover = this.cellCover[c];
          if (sourceSees(grid, s.x, s.y, s.r, s.detects ? cover : s.cover, cx, cy, cover)) t[c] = 255;
        }
      }
    }
    // The Relay: its holder sees its area without a line of sight, except inside cover.
    const relay = view.objectives?.find((o) => o.type === "relay");
    this.relayOpen = relay !== undefined && relay.owner === view.team;
    if (this.relayOpen) {
      const cr = this.cellRelay;
      for (let c = 0; c < t.length; c++) if (cr[c] === 1) t[c] = 255;
    }
    // Light the first metre of wall next to seen ground, so that walls at the edge of sight are not black.
    for (let j = 1; j < this.rows - 1; j++) {
      for (let i = 1; i < cols - 1; i++) {
        const c = j * cols + i;
        if (this.cellOpen[c] === 1 || t[c] !== 0) continue;
        if (t[c - 1] === 255 || t[c + 1] === 255 || t[c - cols] === 255 || t[c + cols] === 255) t[c] = 200;
      }
    }
    this.newTarget = true;
  }

  /** Eases the drawn field towards the latest result. `first` jumps straight there. */
  ease(seconds: number, first = false): void {
    const k = first ? 1 : Math.min(1, seconds * FADE_PER_SECOND);
    const v = this.value;
    const t = this.target;
    const out = this.bytes;
    // Between snapshots only the moving edges still need interpolation. Compare in storage
    // precision so the partially lit wall cells can settle as well as open ground.
    const count = this.newTarget ? v.length : this.fadingCount;
    let active = 0;
    let changed = false;
    for (let i = 0; i < count; i++) {
      const c = this.newTarget ? i : this.fading[i];
      const goal = Math.fround(t[c] / 255);
      const cur = v[c];
      if (cur === goal) continue;
      let next = cur + (goal - cur) * k;
      if (Math.abs(goal - next) < 0.01) next = goal;
      v[c] = next;
      if (v[c] !== goal) this.fading[active++] = c;
      const byte = Math.round(next * 255);
      if (out[c] !== byte) {
        out[c] = byte;
        changed = true;
      }
    }
    if (changed) {
      this.dirty = true;
      this.version++;
    }
    this.fadingCount = active;
    this.newTarget = false;
  }

  /** Visibility (0..1) of the ground at a point, for dimming structures in fog. */
  at(x: number, y: number): number {
    const i = Math.floor(x / CELL);
    const j = Math.floor(y / CELL);
    if (i < 0 || j < 0 || i >= this.cols || j >= this.rows) return 0;
    return this.value[j * this.cols + i];
  }
}
