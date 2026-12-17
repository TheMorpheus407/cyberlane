// What the oracle asks of a rules core, and the two cores it knows: the TypeScript game ("sim") and the toy core
// that exists in TypeScript and in C++ so that recorder, replayer and explainer can be tested before the real
// core is translated. native/oracle/core.h is the same interface in C++.
import { createHash } from "node:crypto";
import { readdirSync, readFileSync, statSync } from "node:fs";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";

export const REPO = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "..");

/** One field the state hash fed: the expression it was read from, how it was fed, and its value. */
export interface TraceEntry {
  label: string;
  kind: "int" | "num" | "bool" | "str";
  value: number | boolean | string;
}

export interface Reference {
  readonly seats: number;
  readonly windowTicks: number;
  readonly tickRate: number;
  tick(): number;
  /** Null while the match runs; "A", "B" or "draw". */
  winner(): string | null;
  /** A command as a seat sent it, untrusted: the core checks, stamps and buffers it, or drops it. */
  submit(seat: number, command: unknown): void;
  step(): void;
  hash(): string;
  /** The fields behind `hash()`, in the order they were fed. */
  trace(): TraceEntry[];
  /** What the seat may know at this moment (plain JSON data). */
  view(seat: number): unknown;
  /** The authoritative events of the window so far (plain JSON data). */
  events(): unknown[];
  /** The object and property a trace entry was read from, if it is a plain property (for the write trap of the explainer). */
  locate(entries: TraceEntry[], index: number): { object: object; property: string } | null;
}

/** What a recording says about its match; enough to build the same core again. */
export interface MatchSetup {
  core: "sim" | "toy";
  map: string;
  mode: string;
  seed: number;
  /** JSON patches laid over balance.json and over the coefficients of pricing.json (empty: none). */
  balancePatch?: string;
  pricingPatch?: string;
}

// ---- content version -------------------------------------------------------------------------------------------

function walk(dir: string, out: string[]): void {
  for (const name of readdirSync(dir).sort()) {
    const path = join(dir, name);
    if (statSync(path).isDirectory()) walk(path, out);
    else out.push(path);
  }
}

/**
 * The version of content/: the SHA-256 of the lines "<sha256 of the file>  <path>\n" for every file below content/,
 * sorted by path. The same value comes out of
 *   (cd <repo> && find content -type f | LC_ALL=C sort | xargs sha256sum | sha256sum)
 */
export function contentVersion(): string {
  const files: string[] = [];
  walk(join(REPO, "content"), files);
  const rel = files.map((f) => relative(REPO, f).split("\\").join("/")).sort((a, b) => (a < b ? -1 : a > b ? 1 : 0));
  const all = createHash("sha256");
  for (const path of rel) all.update(createHash("sha256").update(readFileSync(join(REPO, path))).digest("hex") + "  " + path + "\n");
  return all.digest("hex");
}

// ---- the TypeScript game ---------------------------------------------------------------------------------------

interface Tap {
  on: boolean;
  out: unknown[];
}

function tap(): Tap {
  const g = globalThis as unknown as { __oracleTap?: Tap };
  if (!g.__oracleTap) throw new Error("the oracle's module hooks are not registered: start through port/oracle/lib/start.ts");
  return g.__oracleTap;
}

// The anchors that say which entity, status or player a field belongs to: the trace is flat, and the entry with one
// of these labels before a field names its owner.
const ANCHORS: Record<string, string> = { e: "e.id", o: "e.id", ivs: "e.id", s: "s.id", p: "p.seat", ps: "p.seat", cps: "p.seat", lock: "p.seat", seen: "p.seat", b: "p.seat", ev: "ev.seq", env: "env.seq", cmd: "env.seq", c: "c.respawnTick", l: "", t: "" };

/** The root name of a label: "e" for "e.payload.amount", "world" for "world.relay.owner". */
export function labelRoot(label: string): string {
  const m = /^[A-Za-z_]+/.exec(label.replace(/^\(?\s*/, ""));
  return m ? m[0] : "";
}

/** The owner of trace entry `index` as text: "entity 57 (drone melee)", "player seat 3", or "". */
export function ownerOf(entries: TraceEntry[], index: number): string {
  const anchor = ANCHORS[labelRoot(entries[index].label)];
  if (!anchor) return "";
  for (let i = index; i >= 0; i--) {
    if (entries[i].label !== anchor) continue;
    if (anchor === "e.id") return `entity ${entries[i].value} (${entries[i + 1]?.value} ${entries[i + 2]?.value})`.replace(/ \)$/, ")");
    if (anchor === "s.id") return `status ${entries[i].value}`;
    if (anchor === "p.seat") return `player seat ${entries[i].value}`;
    if (anchor === "ev.seq") return `queued effect seq ${entries[i].value}`;
    if (anchor === "env.seq") return `buffered command seq ${entries[i].value}`;
    return "";
  }
  return "";
}

export async function createSimReference(setup: MatchSetup): Promise<Reference & { ctx: unknown; world: unknown; content: unknown }> {
  // Loaded here and not at the top: the hooks must be registered before the rules core is first imported.
  const sim = await import("@cyberlane/sim");
  const league = await import("@cyberlane/league");
  const before = { b: process.env.CYBERLANE_BALANCE, p: process.env.CYBERLANE_PRICING };
  process.env.CYBERLANE_BALANCE = setup.balancePatch ?? "";
  process.env.CYBERLANE_PRICING = setup.pricingPatch ?? "";
  const content = league.loadContent(setup.map, setup.mode);
  if (before.b === undefined) delete process.env.CYBERLANE_BALANCE;
  else process.env.CYBERLANE_BALANCE = before.b;
  if (before.p === undefined) delete process.env.CYBERLANE_PRICING;
  else process.env.CYBERLANE_PRICING = before.p;
  const ctx = sim.createContext(content.map, content.balance, content.mode, content.pricing);
  const world = sim.createWorld(ctx, setup.seed);
  return {
    ctx,
    world,
    content,
    seats: ctx.seats,
    windowTicks: ctx.windowTicks,
    tickRate: ctx.rules.tickRate,
    tick: () => world.tick,
    winner: () => (world.winner === sim.WINNER_NONE ? null : world.winner === sim.WINNER_DRAW ? "draw" : sim.teamName(world.winner)),
    submit(seat, command) {
      sim.submitCommand(ctx, world, seat, command);
    },
    step() {
      sim.step(ctx, world);
    },
    hash: () => sim.hashWorld(world),
    trace() {
      const t = tap();
      t.out = [];
      t.on = true;
      try {
        sim.hashWorld(world);
      } finally {
        t.on = false;
      }
      const flat = t.out;
      t.out = [];
      const entries: TraceEntry[] = [];
      for (let i = 0; i < flat.length; i += 3) entries.push({ label: flat[i] as string, kind: flat[i + 1] as TraceEntry["kind"], value: flat[i + 2] as TraceEntry["value"] });
      return entries;
    },
    view: (seat) => sim.buildPlayerView(ctx, world, seat),
    events: () => world.events,
    locate(entries, index) {
      const label = entries[index].label;
      const m = /^([a-z]+)((?:\.[A-Za-z_]+)+)$/.exec(label);
      if (!m) return null;
      const root = m[1];
      const path = m[2].slice(1).split(".");
      let object: unknown = null;
      const owner = (anchor: string): number | null => {
        for (let i = index; i >= 0; i--) if (entries[i].label === anchor) return entries[i].value as number;
        return null;
      };
      if (root === "world") object = world;
      else if (root === "e") object = world.entities.find((e) => e.id === owner("e.id")) ?? null;
      else if (root === "o") object = world.entities.find((e) => e.id === owner("e.id"))?.obj ?? null;
      else if (root === "s") object = world.statuses.find((s) => s.id === owner("s.id")) ?? null;
      else if (root === "p") object = world.players[owner("p.seat") ?? -1] ?? null;
      for (let i = 0; i < path.length - 1 && object !== null && object !== undefined; i++) object = (object as Record<string, unknown>)[path[i]];
      const property = path[path.length - 1];
      if (object === null || object === undefined || typeof object !== "object" || property === "length") return null;
      return { object: object as object, property };
    },
  };
}

// ---- the toy core ----------------------------------------------------------------------------------------------
//
// Not a game: a few seats that walk towards a point and buy, with everything the oracle has to carry (a hash per
// tick over ints, doubles, booleans and strings, views per seat, events, commands that are refused). Its arithmetic
// uses only what the real core uses (sqrt, min, floor), so C++ gives the same bits. native/oracle/toy_core.cpp is
// this, line for line.

interface ToySeat {
  x: number;
  y: number;
  goalX: number;
  goalY: number;
  moving: boolean;
  credits: number;
  items: string[];
  nextSeq: number;
}

interface ToyCommand {
  seat: number;
  seq: number;
  cmd: { type: string; x?: number; y?: number; item?: string };
}

export function createToyReference(setup: MatchSetup): Reference {
  const seats = setup.mode === "duo" ? 2 : 4;
  const windowTicks = 3;
  const speed = 0.15;
  const players: ToySeat[] = [];
  for (let i = 0; i < seats; i++) players.push({ x: 10 + 7.5 * i + (setup.seed % 7) * 0.1, y: 20 - 3.25 * i, goalX: 0, goalY: 0, moving: false, credits: 0, items: [], nextSeq: 0 });
  let tick = 0;
  let winner: string | null = null;
  let buffer: ToyCommand[] = [];
  let events: Record<string, unknown>[] = [];
  const seatEvents: Record<string, unknown>[][] = players.map(() => []);
  const PRICES: Record<string, number> = { boots: 40, blade: 90, crown: 400 };

  function feedState(h: { int(v: number, l: string): void; num(v: number, l: string): void; bool(v: boolean, l: string): void; str(v: string, l: string): void }): void {
    h.int(tick, "world.tick");
    h.int(setup.seed, "world.seed");
    h.str(winner ?? "", "world.winner");
    h.int(players.length, "world.players.length");
    for (const p of players) {
      h.int(players.indexOf(p), "p.seat");
      h.num(p.x, "p.x");
      h.num(p.y, "p.y");
      h.bool(p.moving, "p.moving");
      h.num(p.goalX, "p.goalX");
      h.num(p.goalY, "p.goalY");
      h.int(p.credits, "p.credits");
      h.int(p.nextSeq, "p.nextSeq");
      h.int(p.items.length, "p.items.length");
      for (const item of p.items) h.str(item, "item");
    }
    h.int(buffer.length, "world.commandBuffer.length");
    for (const env of buffer) {
      h.int(env.seat, "env.seat");
      h.int(env.seq, "env.seq");
      h.str(env.cmd.type, "cmd.type");
    }
  }

  function hashWith(out: TraceEntry[] | null): string {
    const f64 = new Float64Array(1);
    const u32 = new Uint32Array(f64.buffer);
    let h1 = 0x811c9dc5;
    let h2 = 0x01000193;
    const word = (w: number): void => {
      h1 = Math.imul(h1 ^ w, 0x01000193);
      h2 = Math.imul((h2 ^ w) + 0x9e3779b9, 0x85ebca6b);
      h2 ^= h2 >>> 15;
    };
    feedState({
      int(v, label) {
        out?.push({ label, kind: "int", value: v });
        word(v | 0);
      },
      num(v, label) {
        out?.push({ label, kind: "num", value: v });
        f64[0] = v === 0 ? 0 : v;
        word(u32[0]);
        word(u32[1]);
      },
      bool(v, label) {
        out?.push({ label, kind: "bool", value: v });
        word(v ? 1 : 0);
      },
      str(v, label) {
        out?.push({ label, kind: "str", value: v });
        word(v.length);
        for (let i = 0; i < v.length; i++) word(v.charCodeAt(i));
      },
    });
    return (h1 >>> 0).toString(16).padStart(8, "0") + (h2 >>> 0).toString(16).padStart(8, "0");
  }

  function apply(env: ToyCommand): void {
    const p = players[env.seat];
    const c = env.cmd;
    if (c.type === "move") {
      p.goalX = c.x as number;
      p.goalY = c.y as number;
      p.moving = true;
    } else if (c.type === "stop") {
      p.moving = false;
    } else if (c.type === "buy") {
      const price = PRICES[c.item as string];
      if (price === undefined || p.credits < price) {
        seatEvents[env.seat].push({ type: "rejected", tick, seq: env.seq, reason: price === undefined ? "unknownItem" : "tooExpensive" });
        return;
      }
      p.credits -= price;
      p.items.push(c.item as string);
      events.push({ type: "purchase", tick, seat: env.seat, item: c.item, cost: price });
      if (c.item === "crown") {
        winner = env.seat % 2 === 0 ? "A" : "B";
        events.push({ type: "matchEnd", tick, winner });
      }
    }
  }

  return {
    seats,
    windowTicks,
    tickRate: 30,
    tick: () => tick,
    winner: () => winner,
    submit(seat, command) {
      const p = players[seat];
      if (!p || winner !== null) return;
      const seq = p.nextSeq++;
      const c = command as { type?: unknown; x?: unknown; y?: unknown; item?: unknown } | null;
      const ok =
        typeof c === "object" &&
        c !== null &&
        ((c.type === "move" && typeof c.x === "number" && typeof c.y === "number") || c.type === "stop" || (c.type === "buy" && typeof c.item === "string"));
      if (!ok) {
        seatEvents[seat].push({ type: "rejected", tick, seq, reason: "malformed" });
        return;
      }
      buffer.push({ seat, seq, cmd: c as ToyCommand["cmd"] });
    },
    step() {
      if (winner !== null) return;
      if (tick % windowTicks === 0) {
        events = [];
        for (const list of seatEvents) list.length = 0;
        const waiting = buffer;
        buffer = [];
        for (const env of waiting) if (winner === null) apply(env);
      }
      for (let i = 0; i < players.length; i++) {
        const p = players[i];
        if (p.moving) {
          const dx = p.goalX - p.x;
          const dy = p.goalY - p.y;
          const d = Math.sqrt(dx * dx + dy * dy);
          if (d <= speed) {
            p.x = p.goalX;
            p.y = p.goalY;
            p.moving = false;
            events.push({ type: "arrived", tick, seat: i });
          } else {
            p.x += (dx / d) * speed;
            p.y += (dy / d) * speed;
          }
        }
        if (tick % 30 === 29) p.credits += 10 + Math.floor(p.x / 8);
      }
      tick++;
    },
    hash: () => hashWith(null),
    trace() {
      const out: TraceEntry[] = [];
      hashWith(out);
      return out;
    },
    view(seat) {
      const me = players[seat];
      return {
        tick,
        seat,
        winner,
        self: { x: me.x, y: me.y, moving: me.moving, credits: me.credits, items: me.items.slice() },
        // Others are seen only within 12 m, to two decimals.
        others: players
          .map((p, i) => ({ p, i }))
          .filter(({ p, i }) => i !== seat && Math.sqrt((p.x - me.x) * (p.x - me.x) + (p.y - me.y) * (p.y - me.y)) <= 12)
          .map(({ p, i }) => ({ seat: i, x: Math.floor(p.x * 100) / 100, y: Math.floor(p.y * 100) / 100 })),
        events: seatEvents[seat].slice(),
      };
    },
    events: () => events,
    locate(entries, index) {
      const m = /^p\.([A-Za-z]+)$/.exec(entries[index].label);
      if (!m || m[1] === "seat") return null;
      for (let i = index; i >= 0; i--) if (entries[i].label === "p.seat") return { object: players[entries[i].value as number], property: m[1] };
      return null;
    },
  };
}

export async function createReference(setup: MatchSetup): Promise<Reference> {
  return setup.core === "toy" ? createToyReference(setup) : createSimReference(setup);
}
