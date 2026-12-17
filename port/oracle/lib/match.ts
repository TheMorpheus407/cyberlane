// Plays one match on the reference core and writes its recording. The loop is the league's (packages/league/src/
// match.ts): at every window boundary each seat's player gets its view and answers with commands, then the window's
// ticks are stepped. What differs is what is kept: the hash after every tick instead of every window, the hash of
// every view and of the window's events, and the commands as the players sent them, refused ones included.
import { closeSync, openSync, writeSync } from "node:fs";
import type { Reference } from "./core.ts";
import { contentVersion, createReference } from "./core.ts";
import { valueHash } from "./hash.ts";
import type { Player, PlayerSpec } from "./players.ts";
import { createPlayers, resolveSpec } from "./players.ts";
import type { RecordingHeader } from "./recording.ts";
import { RecordingWriter } from "./recording.ts";
import { SHOP_STATS } from "./shopper.ts";

export interface MatchSpec {
  name: string;
  core?: "sim" | "toy";
  map: string;
  mode: string;
  seed: number;
  /** Limit in minutes of match time (default 60). A match that reaches it is recorded as stopped, which is fine. */
  maxMinutes?: number;
  /** Team A's seats, then team B's; `rosterB` missing: both teams the same. Missing: the mode's default bots. */
  roster?: PlayerSpec[];
  rosterB?: PlayerSpec[];
  balancePatch?: unknown;
  pricingPatch?: unknown;
  /** Seats whose full views and commands are also written, as files of their own (see streams in the README). */
  streams?: number[];
  /** Windows a stream holds (default 1200, two minutes of a scripted mode). */
  streamWindows?: number;
  /** What this match is in the set for. */
  why?: string;
}

type Counts = Record<string, number>;

export interface Coverage {
  commands: Counts;
  simEvents: Counts;
  viewEvents: Counts;
  refusals: Counts;
  quotes: Counts;
  castEnded: Counts;
  casts: Counts;
  blocksCast: Counts;
  programsOwned: Counts;
  blocksOwned: Counts;
  entities: Counts;
  objects: Counts;
  statuses: Counts;
  structureChanges: Counts;
  objectiveChanges: Counts;
  buffs: Counts;
  damageSources: Counts;
  shopSteps: Counts;
  shopFields: Counts;
  shopRefusalsSent: Counts;
  commandsBySeat: Counts[];
}

export interface MatchRecord {
  name: string;
  file: string;
  ticks: number;
  windows: number;
  finalHash: string;
  winner: string | null;
  stopped: boolean;
  lines: number;
  seconds: number;
  streams: string[];
  coverage: Coverage | null;
}

const bump = (t: Counts, k: string, n = 1): void => {
  t[k] = (t[k] ?? 0) + n;
};

function blocksOf(node: unknown, into: Set<string>): void {
  if (Array.isArray(node)) {
    for (const k of node) blocksOf(k, into);
  } else if (node !== null && typeof node === "object") {
    const n = node as Record<string, unknown>;
    if (typeof n.block === "string") into.add(n.block);
    for (const key of Object.keys(n)) blocksOf(n[key], into);
  }
}

// The toy core's player, the same in native/oracle/toy_core.cpp: a fixed function of the view.
function toyPlayer(): Player {
  return {
    onWindow(raw) {
      const view = raw as { tick: number; seat: number; winner: unknown; self: { moving: boolean; credits: number }; others: unknown[] };
      const out: unknown[] = [];
      if (view.winner !== null) return out;
      const t = view.tick;
      if (!view.self.moving) {
        const k = Math.floor(t / 3) + view.seat * 7;
        out.push({ type: "move", x: 5 + ((k * 37) % 60), y: 5.5 + ((k * 11) % 30) });
      }
      if (t > 0 && t % 300 === 0) out.push({ type: "buy", item: ["boots", "blade", "hat"][(t / 300 + view.seat) % 3] });
      if (view.seat === 1 && t % 300 === 150) out.push({ type: "dance" });
      if (view.self.credits >= 400) out.push({ type: "buy", item: "crown" });
      if (view.others.length > 0 && t % 60 === 30) out.push({ type: "stop" });
      return out;
    },
  };
}

interface SimWorld {
  players: { seat: number; team: number; slot: number; build: { programs: { id: string; root: unknown }[] } }[];
  entities: { kind: string; subtype: string; removed: boolean; obj: { type: string; mode?: string; role?: string } | null }[];
  statuses: { kind: string; stat: string }[];
}

export async function recordMatch(spec: MatchSpec, outDir: string): Promise<MatchRecord> {
  const started = process.hrtime.bigint();
  const core = spec.core ?? "sim";
  const setup = {
    core,
    map: spec.map,
    mode: spec.mode,
    seed: spec.seed,
    ...(spec.balancePatch !== undefined ? { balancePatch: JSON.stringify(spec.balancePatch) } : {}),
    ...(spec.pricingPatch !== undefined ? { pricingPatch: JSON.stringify(spec.pricingPatch) } : {}),
  };
  const ref: Reference = await createReference(setup);
  const sim = ref as unknown as { ctx?: { teamSize: number; balance: unknown }; world?: SimWorld; content?: { map: unknown; mode: { automation?: string; defaultBots?: PlayerSpec[] }; pricing: unknown } };
  const teamSize = core === "toy" ? ref.seats / 2 : (sim.ctx as { teamSize: number }).teamSize;

  let specs: PlayerSpec[];
  let players: Player[];
  if (core === "toy") {
    // In the four-seat toy match the last seat's commands arrive two ticks into the window, so that the tools are
    // tested with commands inside a window too.
    specs = Array.from({ length: ref.seats }, (_, i) => ({ type: "toy", lane: "", ...(i === 3 ? { late: 2 } : {}) }));
    players = specs.map(() => toyPlayer());
  } else {
    const world = sim.world as SimWorld;
    const content = sim.content as { map: unknown; mode: { automation?: string; defaultBots?: PlayerSpec[] }; pricing: unknown };
    const a = spec.roster ?? content.mode.defaultBots ?? [];
    const b = spec.rosterB ?? a;
    if (a.length !== teamSize || b.length !== teamSize) throw new Error(`${spec.name}: a roster needs ${teamSize} seats per team, got ${a.length} and ${b.length}`);
    specs = a.concat(b).map(resolveSpec);
    players = await createPlayers(specs, {
      seats: ref.seats,
      teamSize,
      tickRate: ref.tickRate,
      windowTicks: ref.windowTicks,
      seed: spec.seed,
      seat: (seat) => ({ team: world.players[seat].team === 0 ? "A" : "B", slot: world.players[seat].slot }),
      content,
      balance: (sim.ctx as { balance: unknown }).balance,
    });
  }

  const maxTicks = Math.round((spec.maxMinutes ?? 60) * 60 * ref.tickRate);
  const header: RecordingHeader = { name: spec.name, ...setup, content: contentVersion(), seats: ref.seats, teamSize, tickRate: ref.tickRate, windowTicks: ref.windowTicks, maxTicks, players: specs };
  const file = `${outDir}/${spec.name}.rec`;
  const out = new RecordingWriter(file, header);
  out.line(`I ${ref.hash()}`);

  // Streams: a seat's whole views and what its player did with them, one JSON line per window.
  const streamWindows = spec.streamWindows ?? 1200;
  const streams = new Map<number, { fd: number; path: string }>();
  for (const seat of spec.streams ?? []) {
    const path = `${outDir}/${spec.name}.seat${seat}.stream.jsonl`;
    const fd = openSync(path, "w");
    writeSync(fd, JSON.stringify({ stream: 1, recording: spec.name, seat, header, start: players[seat].start ?? null }) + "\n");
    streams.set(seat, { fd, path });
  }

  const cov: Coverage | null =
    core === "sim"
      ? { commands: {}, simEvents: {}, viewEvents: {}, refusals: {}, quotes: {}, castEnded: {}, casts: {}, blocksCast: {}, programsOwned: {}, blocksOwned: {}, entities: {}, objects: {}, statuses: {}, structureChanges: {}, objectiveChanges: {}, buffs: {}, damageSources: {}, shopSteps: {}, shopFields: {}, shopRefusalsSent: {}, commandsBySeat: specs.map(() => ({})) }
      : null;
  const ownedSeen = new Set<string>();

  const noteEvents = (events: unknown[]): void => {
    if (!cov) return;
    const world = sim.world as SimWorld;
    for (const raw of events) {
      const ev = raw as { type: string; seat?: number; program?: string; change?: string; objective?: string; buff?: string; instance?: { sourceKind?: string; type?: string } };
      bump(cov.simEvents, ev.type);
      if (ev.type === "cast" && ev.seat !== undefined && ev.program !== undefined) {
        bump(cov.casts, ev.program);
        const def = world.players[ev.seat].build.programs.find((p) => p.id === ev.program);
        const blocks = new Set<string>();
        if (def) blocksOf(def.root, blocks);
        for (const b of blocks) bump(cov.blocksCast, b);
      } else if (ev.type === "structure") bump(cov.structureChanges, String(ev.change));
      else if (ev.type === "objective") bump(cov.objectiveChanges, `${ev.objective}:${ev.change}`);
      else if (ev.type === "pickup" || ev.type === "buff") bump(cov.buffs, `${ev.type}:${ev.buff}${ev.change ? ":" + ev.change : ""}`);
      else if (ev.type === "damage") bump(cov.damageSources, `${ev.instance?.sourceKind}:${ev.instance?.type}`);
    }
  };

  const noteWorld = (): void => {
    if (!cov) return;
    const world = sim.world as SimWorld;
    for (const e of world.entities) {
      if (e.removed) continue;
      bump(cov.entities, `${e.kind}:${e.subtype}`);
      if (e.obj !== null) bump(cov.objects, e.obj.type + (e.obj.mode !== undefined ? ":" + e.obj.mode : "") + (e.obj.role !== undefined ? ":" + e.obj.role : ""));
    }
    for (const s of world.statuses) bump(cov.statuses, s.stat ? `${s.kind}:${s.stat}` : s.kind);
    for (const p of world.players) {
      for (const def of p.build.programs) {
        const key = `${p.seat}:${def.id}`;
        if (ownedSeen.has(key)) continue;
        ownedSeen.add(key);
        bump(cov.programsOwned, def.id);
        const blocks = new Set<string>();
        blocksOf(def.root, blocks);
        for (const b of blocks) bump(cov.blocksOwned, b);
      }
    }
  };

  const noteView = (view: unknown): void => {
    if (!cov) return;
    for (const raw of (view as { events?: unknown[] }).events ?? []) {
      const ev = raw as { type: string; command?: string; reason?: string | null; ok?: boolean };
      bump(cov.viewEvents, ev.type);
      if (ev.type === "rejected") bump(cov.refusals, `${ev.command}:${ev.reason}`);
      else if (ev.type === "quote") bump(cov.quotes, ev.ok ? "ok" : String(ev.reason));
      else if (ev.type === "castEnded") bump(cov.castEnded, String(ev.reason));
    }
  };

  /** Commands of seats that are `late`: submitted after that many ticks of the window. */
  let waiting: { after: number; seat: number; text: string; wire: unknown }[] = [];

  const boundary = (last: boolean): void => {
    const window = Math.floor(ref.tick() / ref.windowTicks);
    out.line(`W ${window} ${ref.tick()}`);
    const events = ref.events();
    out.line(`E ${events.length} ${valueHash(events)}`);
    noteEvents(events);
    noteWorld();
    for (let seat = 0; seat < ref.seats; seat++) {
      const view = ref.view(seat);
      out.line(`V ${seat} ${valueHash(view)}`);
      noteView(view);
      if (last) continue;
      const answered = players[seat].onWindow(view);
      const sent: unknown[] = [];
      const late = Math.min(specs[seat].late ?? 0, ref.windowTicks - 1);
      for (const cmd of answered) {
        // The command is played as the recording carries it: what JSON does not keep is not part of the match.
        const text = JSON.stringify(cmd) ?? "null";
        const wire = JSON.parse(text) as unknown;
        if (late > 0) {
          waiting.push({ after: late, seat, text, wire });
        } else {
          out.line(`S ${seat} ${text}`);
          ref.submit(seat, wire);
        }
        sent.push(wire);
        if (cov) {
          const type = typeof wire === "object" && wire !== null && typeof (wire as { type?: unknown }).type === "string" ? (wire as { type: string }).type : "(not a command)";
          bump(cov.commands, type);
          bump(cov.commandsBySeat[seat], type);
        }
      }
      const stream = streams.get(seat);
      if (stream && window < streamWindows) {
        const io = players[seat].io?.();
        writeSync(stream.fd, JSON.stringify({ w: window, tick: ref.tick(), view, ...(io ? { delivered: io.delivered, manual: io.manual, pings: io.pings, messages: io.messages, halted: io.halted } : {}), commands: sent }) + "\n");
      }
    }
  };

  let windows = 0;
  while (ref.winner() === null && ref.tick() < maxTicks) {
    boundary(false);
    windows++;
    for (let i = 0; i < ref.windowTicks && ref.winner() === null; i++) {
      ref.step();
      out.line(`T ${ref.hash()}`);
      for (const w of waiting) {
        if (w.after !== i + 1) continue;
        out.line(`S ${w.seat} ${w.text}`);
        ref.submit(w.seat, w.wire);
        w.after = 0;
      }
    }
    // The match ended before a late command's tick: it still arrives (and the core, being over, ignores it), so
    // that the recording holds everything the players answered.
    for (const w of waiting) {
      if (w.after === 0) continue;
      out.line(`S ${w.seat} ${w.text}`);
      ref.submit(w.seat, w.wire);
    }
    waiting = [];
  }
  boundary(true);
  const finalHash = ref.hash();
  out.line(`X ${ref.tick()} ${finalHash} ${ref.winner() ?? "-"}`);
  out.close();
  for (const s of streams.values()) closeSync(s.fd);
  if (cov) {
    cov.shopSteps = { ...SHOP_STATS.steps };
    cov.shopFields = { ...SHOP_STATS.fields };
    cov.shopRefusalsSent = { ...SHOP_STATS.refusals };
  }
  return {
    name: spec.name,
    file,
    ticks: ref.tick(),
    windows,
    finalHash,
    winner: ref.winner(),
    stopped: ref.winner() === null,
    lines: out.lines,
    seconds: Number(process.hrtime.bigint() - started) / 1e9,
    streams: [...streams.values()].map((s) => s.path),
    coverage: cov,
  };
}
