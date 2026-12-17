// What the player's own script drew (script-host draw.ts), kept from window to window and turned into what one
// frame shows: outlines on the ground and texts. Pure: units are looked up through a function handed in, so a
// drawing on a unit follows the unit as the frame draws it and waits while the unit is out of sight.
import type { DrawAnchor, Drawing, DrawOp, ScreenAnchor } from "@cyberlane/script-host/draw";
import { DRAW_LIMITS } from "@cyberlane/script-host/draw";

export interface OverlayBody {
  x: number;
  y: number;
  radius: number;
}

/** The outline shapes of the hologram layer (game/holograms.ts) a script's drawing becomes. */
export type GroundShape =
  | { kind: "range"; x: number; y: number; radius: number }
  | { kind: "line"; x: number; y: number; dx: number; dy: number; length: number; width: number }
  | { kind: "target"; x: number; y: number; radius: number };

export interface OverlayText {
  text: string;
  /** "#rrggbb". */
  color: string;
  /** A place on the screen; null for a text on the map at x, y. */
  screen: ScreenAnchor | null;
  x: number;
  y: number;
}

export interface OverlayFrame {
  ground: { shape: GroundShape; color: number }[];
  texts: OverlayText[];
}

/** Metres: a line is a thin stroke, not an area. */
const LINE_WIDTH = 0.12;
/** Metres between a unit's edge and a text that follows it: the text stands below the unit's ring, not on it. */
const UNDER_GAP = 0.9;

function locate(a: DrawAnchor, body: (handle: number) => OverlayBody | null): OverlayBody | null {
  if ("unit" in a) return body(a.unit);
  if ("x" in a) return { x: a.x, y: a.y, radius: 0 };
  return null;
}

export class ScriptOverlay {
  private live: Drawing[] = [];

  /** Takes a window's drawings in order: a clear removes, a key replaces, the oldest gives way beyond the cap. */
  apply(ops: readonly DrawOp[]): void {
    for (const op of ops) {
      if (op.kind === "clear") {
        this.live = op.key === null ? [] : this.live.filter((d) => d.key !== op.key);
        continue;
      }
      if (op.key !== null) this.live = this.live.filter((d) => d.key !== op.key);
      this.live.push(op);
      if (this.live.length > DRAW_LIMITS.live) this.live.shift();
    }
  }

  /** The script stopped, paused or the match ended: nothing of it stays on the screen. */
  clear(): void {
    this.live = [];
  }

  get size(): number {
    return this.live.length;
  }

  /** What to show at `tick` (the tick of the newest view); drawings whose time is over are dropped. */
  frame(tick: number, body: (handle: number) => OverlayBody | null): OverlayFrame {
    this.live = this.live.filter((d) => d.until > tick);
    const out: OverlayFrame = { ground: [], texts: [] };
    for (const d of this.live) {
      if (d.kind === "text" && "screen" in d.at) {
        out.texts.push({ text: d.text ?? "", color: d.color, screen: d.at.screen, x: 0, y: 0 });
        continue;
      }
      const at = locate(d.at, body);
      if (!at) continue;
      const color = Number.parseInt(d.color.slice(1), 16);
      if (d.kind === "text") out.texts.push({ text: d.text ?? "", color: d.color, screen: null, x: at.x, y: "unit" in d.at ? at.y + at.radius + UNDER_GAP : at.y });
      else if (d.kind === "ring") out.ground.push({ shape: { kind: "range", x: at.x, y: at.y, radius: d.radius ?? 1 }, color });
      else if (d.kind === "marker") out.ground.push({ shape: { kind: "target", x: at.x, y: at.y, radius: at.radius }, color });
      else {
        const to = d.to ? locate(d.to, body) : null;
        const length = to ? Math.hypot(to.x - at.x, to.y - at.y) : 0;
        if (!to || length < 0.05) continue;
        out.ground.push({ shape: { kind: "line", x: at.x, y: at.y, dx: (to.x - at.x) / length, dy: (to.y - at.y) / length, length, width: LINE_WIDTH }, color });
      }
    }
    return out;
  }
}
