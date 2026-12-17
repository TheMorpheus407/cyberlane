// What a script draws for its own player: texts, rings, lines and markers with a colour and a lifetime. Drawings
// are the client's business alone. They never go to the server, never reach another player and never touch the
// rules core or its hash; the host only checks them and caps them, and the client draws them under its own
// rings, telegraphs and health bars and drops them when the script stops.

export type ScreenAnchor = "top" | "center" | "bottom";
/** Where a drawing is: a place on the screen (texts only), a unit by its handle (the drawing follows it), a point of the map. */
export type DrawAnchor = { screen: ScreenAnchor } | { unit: number } | { x: number; y: number };

export interface Drawing {
  kind: "text" | "ring" | "line" | "marker";
  /** A drawing with a key replaces the live drawing with the same key. */
  key: string | null;
  /** text and ring: where; line: from; marker: the unit. */
  at: DrawAnchor;
  /** line: to. */
  to?: DrawAnchor;
  text?: string;
  /** ring: metres. */
  radius?: number;
  /** "#rrggbb". */
  color: string;
  /** The tick from which it is gone. */
  until: number;
}

export type DrawOp = Drawing | { kind: "clear"; key: string | null };

export const DRAW_LIMITS = {
  /** New drawings one window may send; the rest is refused. */
  perWindow: 12,
  /** Drawings alive at once in the client; a new one beyond it pushes out the oldest. */
  live: 32,
  textChars: 40,
  keyChars: 24,
  radius: 30,
  seconds: 10,
  defaultSeconds: 0.5,
};

/** The colours a script may name; anything else is "#rrggbb" or white. */
export const DRAW_COLORS: Record<string, string> = {
  white: "#f2f4f8",
  cyan: "#4fd8ff",
  green: "#6cf08a",
  yellow: "#ffe066",
  orange: "#ffa040",
  red: "#ff5a5a",
  violet: "#b38cff",
};

const SCREEN = new Set<string>(["top", "center", "bottom"]);
const HEX = /^#[0-9a-fA-F]{6}$/;

function finite(v: unknown): v is number {
  return typeof v === "number" && Number.isFinite(v);
}

function anchorOf(raw: unknown, screen: boolean): DrawAnchor | null {
  if (typeof raw !== "object" || raw === null) return null;
  const a = raw as { screen?: unknown; unit?: unknown; x?: unknown; y?: unknown };
  if (screen && typeof a.screen === "string" && SCREEN.has(a.screen)) return { screen: a.screen as ScreenAnchor };
  if (finite(a.unit) && Number.isInteger(a.unit)) return { unit: a.unit };
  if (finite(a.x) && finite(a.y)) return { x: a.x, y: a.y };
  return null;
}

function colorOf(raw: unknown): string {
  if (typeof raw !== "string") return DRAW_COLORS.white;
  return DRAW_COLORS[raw] ?? (HEX.test(raw) ? raw.toLowerCase() : DRAW_COLORS.white);
}

function keyOf(raw: unknown): string | null {
  return typeof raw === "string" && raw.length > 0 ? raw.slice(0, DRAW_LIMITS.keyChars) : null;
}

function drawingOf(raw: Record<string, unknown>, tick: number, tickRate: number): Drawing | null {
  const kind = raw.kind;
  if (kind !== "text" && kind !== "ring" && kind !== "line" && kind !== "marker") return null;
  const at = anchorOf(raw.at, kind === "text");
  if (at === null || (kind === "marker" && !("unit" in at))) return null;
  const seconds = finite(raw.seconds) ? Math.min(DRAW_LIMITS.seconds, Math.max(0.1, raw.seconds)) : DRAW_LIMITS.defaultSeconds;
  const d: Drawing = { kind, key: keyOf(raw.key), at, color: colorOf(raw.color), until: tick + Math.round(seconds * tickRate) };
  if (kind === "text") {
    if (typeof raw.text !== "string") return null;
    // Text is shown as text (never markup); line breaks and other control characters become spaces.
    d.text = Array.from(raw.text.replace(/[\u0000-\u001f\u007f]/g, " ")).slice(0, DRAW_LIMITS.textChars).join("");
  } else if (kind === "ring") {
    if (!finite(raw.radius) || raw.radius <= 0) return null;
    d.radius = Math.min(DRAW_LIMITS.radius, raw.radius);
  } else if (kind === "line") {
    const to = anchorOf(raw.to, false);
    if (to === null) return null;
    d.to = to;
  }
  return d;
}

/**
 * Reads what the script drew in one window, in order. A clear passes always; drawings pass up to the window's
 * share. Returns the operations and how many drawings were refused as malformed or as too many.
 */
export function readDraws(raw: unknown, tick: number, tickRate: number): { ops: DrawOp[]; malformed: number; tooMany: number } {
  const out = { ops: [] as DrawOp[], malformed: 0, tooMany: 0 };
  if (!Array.isArray(raw)) return out;
  let drawn = 0;
  for (const item of raw) {
    if (typeof item !== "object" || item === null) {
      out.malformed++;
      continue;
    }
    const r = item as Record<string, unknown>;
    if (r.kind === "clear") {
      out.ops.push({ kind: "clear", key: keyOf(r.key) });
      continue;
    }
    const d = drawingOf(r, tick, tickRate);
    if (d === null) out.malformed++;
    else if (drawn >= DRAW_LIMITS.perWindow) out.tooMany++;
    else {
      drawn++;
      out.ops.push(d);
    }
  }
  return out;
}
