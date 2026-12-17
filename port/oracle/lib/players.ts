// Who plays a seat of a recorded match. The built-in bots and the script packages are made exactly as the league
// makes them (packages/league/src/match.ts and scripts.ts); beside them stand players that exist only here, to reach
// what no bot does by itself:
//
//   type                        played by
//   laner, jungler, denier      the default bots of packages/botclient
//   poke, burst, ... (BUILDS)   the build bots of packages/botclient; "<name>.kit" with the hand-written kit
//   build                       the TypeScript build bot (generic tactic) with the build given in `build`
//   cat                         the same, with a build made here from `programs` (ids of content/catalogue.json or
//                               "ex:<file>:<id>" for a Program of content/programs/examples) and the Augment `plan`
//   lua:<package>[:<variant>]   a script package of content/scripts in the script host
//   gen:<build>                 the generic script package playing a build of BUILDS (or the build given in `build`)
//   assist:<package>            a script package beside a hand: the bot `pilot` plays, of its commands only the types
//                               in `hand` are sent (and told to the host as commands by hand), the script adds its own
//   shopper                     a scripted player that stays in its base and walks through the shop (see shopper.ts)
//
// A header carries every seat's resolved spec, so the C++ side can make the same player from it. "shopper" seats are
// scripted input only: they are replayed from their recorded commands and never made again in C++.
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { REPO } from "./core.ts";
import { createShopper } from "./shopper.ts";

export interface PlayerSpec {
  type: string;
  lane: string;
  role?: string;
  /** A whole BuildSpec of packages/botclient (JSON data only). */
  build?: Record<string, unknown>;
  programs?: string[];
  /** "cat" only: Program definitions given in full, bought after `programs`. */
  defs?: Record<string, unknown>[];
  plan?: string[];
  dodge?: boolean;
  pilot?: string;
  hand?: string[];
  /**
   * Ticks after a window boundary at which this seat's commands reach the core (default 0: at the boundary, as in
   * the league). A real client's commands arrive at any tick; only a late command's refusal at arrival (malformed,
   * too many) is still in the seat's events when its next view is built.
   */
  late?: number;
  /** Shopper only: its own parameters. */
  shopper?: Record<string, unknown>;
}

/** What went into and came out of a script host in one window, beyond the view and the commands. */
export interface ScriptIo {
  delivered: unknown[];
  manual: unknown[];
  pings: unknown[];
  messages: unknown[];
  halted: unknown;
}

export interface Player {
  onWindow(view: unknown): unknown[];
  /** Script seats: the host's other inputs and outputs of the window just played, for the script stream. */
  io?(): ScriptIo;
  /** Script seats: what `startScriptHost` was given, for the script stream's header. */
  start?: Record<string, unknown>;
}

interface Catalogue {
  programs: { id: string; def: Record<string, unknown> }[];
}

let catalogue: Catalogue | null = null;
let examples: Map<string, Record<string, unknown>> | null = null;

export function catalogueIds(): string[] {
  catalogue ??= JSON.parse(readFileSync(join(REPO, "content", "catalogue.json"), "utf8")) as Catalogue;
  return catalogue.programs.map((p) => p.id);
}

/** Every Program of content/programs/examples as "ex:<file without .json>:<id>". */
export function exampleIds(): string[] {
  if (examples === null) {
    examples = new Map();
    const dir = join(REPO, "content", "programs", "examples");
    for (const file of readdirSync(dir).sort()) {
      if (!file.endsWith(".json")) continue;
      const data = JSON.parse(readFileSync(join(dir, file), "utf8")) as { programs?: Record<string, unknown>[] };
      for (const def of data.programs ?? []) examples.set(`ex:${file.slice(0, -5)}:${String(def.id)}`, def);
    }
  }
  return [...examples.keys()];
}

/** The definition behind an id of catalogueIds() or exampleIds(). */
export function programDefOf(id: string): Record<string, unknown> {
  if (id.startsWith("ex:")) {
    exampleIds();
    const def = (examples as Map<string, Record<string, unknown>>).get(id);
    if (!def) throw new Error(`unknown example Program "${id}"`);
    return def;
  }
  catalogueIds();
  const entry = (catalogue as Catalogue).programs.find((p) => p.id === id);
  if (!entry) throw new Error(`unknown catalogue Program "${id}"`);
  return entry.def;
}

const DEFAULT_PLAN = ["compute", "integrity", "weapon", "bandwidth", "plating", "fireRate"];

/** Fills in what a spec only names, so that the header says everything: a "cat" seat gets its whole build. */
export function resolveSpec(spec: PlayerSpec): PlayerSpec {
  if (spec.type !== "cat") return spec;
  const plan = spec.plan ?? DEFAULT_PLAN;
  const opening: unknown[] = [];
  const defs = (spec.programs ?? []).map(programDefOf).concat(spec.defs ?? []);
  // One Program, then two Augment levels, and so on: the bot has something to cast early and still grows.
  for (let i = 0; i < defs.length; i++) {
    opening.push({ program: defs[i] });
    opening.push({ augment: plan[(2 * i) % plan.length] }, { augment: plan[(2 * i + 1) % plan.length] });
  }
  const { defs: _defs, ...rest } = spec;
  return {
    ...rest,
    type: "build",
    build: { name: "cat-" + defs.map((d) => String(d.id)).join("+"), idea: "oracle coverage", opening, kit: [], plans: [plan], dodge: spec.dodge === true, uplink: null },
  };
}

export interface PlayerWorld {
  seats: number;
  teamSize: number;
  tickRate: number;
  windowTicks: number;
  seed: number;
  /** Team name and slot of a seat. */
  seat(seat: number): { team: string; slot: number };
  content: { map: unknown; mode: { automation?: string }; pricing: unknown };
  balance: unknown;
}

const clone = <T>(v: T): T => JSON.parse(JSON.stringify(v)) as T;

export async function createPlayers(specs: PlayerSpec[], w: PlayerWorld): Promise<Player[]> {
  const botclient = await import("@cyberlane/botclient");
  const scripted = specs.some((s) => /^(lua|gen|assist):/.test(s.type));
  const host = scripted ? await import("@cyberlane/script-host") : null;
  const hostNode = scripted ? await import("@cyberlane/script-host/node") : null;
  const hosts: { team: string; deliver(event: unknown): void }[] = [];
  const players: Player[] = [];

  const initOf = (seat: number, lane: string): Record<string, unknown> => ({
    seat,
    team: w.seat(seat).team,
    slot: w.seat(seat).slot,
    teamSize: w.teamSize,
    seed: w.seed,
    tickRate: w.tickRate,
    windowTicks: w.windowTicks,
    map: clone(w.content.map),
    balance: clone(w.balance),
    mode: clone(w.content.mode),
    pricing: clone(w.content.pricing),
    lane,
  });

  const botOf = (type: string, build: Record<string, unknown> | undefined, seat: number, lane: string): Player => {
    const init = initOf(seat, lane) as never;
    const bot = build ? botclient.createBuildBot(clone(build) as never)(init) : botclient.createBot(type, init);
    return { onWindow: (view) => bot.onWindow(view as never) };
  };

  for (let seat = 0; seat < specs.length; seat++) {
    const spec = specs[seat];
    const kind = spec.type.split(":")[0];
    if (kind === "shopper") {
      players.push(await createShopper(initOf(seat, spec.lane), spec.shopper ?? {}));
      continue;
    }
    if (kind !== "lua" && kind !== "gen" && kind !== "assist") {
      players.push(botOf(spec.type, spec.type === "build" ? spec.build : undefined, seat, spec.lane));
      continue;
    }
    if (!host || !hostNode) throw new Error("unreachable");
    // As packages/league/src/scripts.ts: package, params, init, seed and limits of a script seat.
    const parts = spec.type.slice(kind.length + 1).split(":");
    const packageName = kind === "gen" ? "bot-generic" : parts[0];
    const variant = parts[1] ?? null;
    const build = kind === "gen" ? (spec.build ?? (botclient.BUILDS[parts[0]] as unknown as Record<string, unknown>)) : undefined;
    if (kind === "gen" && !build) throw new Error(`unknown build "${parts[0]}" in "${spec.type}"`);
    const init = initOf(seat, spec.lane);
    const start = {
      package: hostNode.loadScript(packageName),
      params: {
        lane: spec.lane,
        role: spec.role ?? "lane",
        ...(variant ? { variant } : {}),
        ...(build ? { build: { name: build.name, opening: build.opening, plans: build.plans, ...(build.style ? { style: build.style } : {}) } } : {}),
      },
      init: { seat, team: init.team, slot: init.slot, teamSize: init.teamSize, tickRate: init.tickRate, windowTicks: init.windowTicks, map: init.map, balance: init.balance, mode: init.mode, pricing: init.pricing },
      seed: (w.seed * 7919 + seat * 104729 + 17) | 0,
      modeAutomation: w.content.mode.automation,
      limits: { millisecondsPerWindow: 10_000 },
    };
    const runtime = await host.createRuntime();
    const script = host.startScriptHost(runtime, clone(start) as never);
    const pilot = kind === "assist" ? botOf(spec.pilot ?? "laner", undefined, seat, spec.lane) : null;
    const hand = new Set(spec.hand ?? []);
    const pendingIn: unknown[] = [];
    let io: ScriptIo = { delivered: [], manual: [], pings: [], messages: [], halted: null };
    const entry = {
      team: w.seat(seat).team,
      deliver(event: unknown): void {
        pendingIn.push(event);
        script.deliver(event as never);
      },
    };
    hosts.push(entry);
    let manualNext: unknown[] = [];
    players.push({
      start: { ...start, package: packageName, hash: script.hash },
      onWindow(view) {
        const delivered = pendingIn.splice(0);
        // What the hand did in the last window is told to the host before it sees this one, as a client does.
        const manual = manualNext;
        manualNext = [];
        for (const cmd of manual) script.noteManual(cmd as never);
        const result = script.onWindow(view as never);
        if (result.pings.length > 0 || result.messages.length > 0) {
          for (const other of hosts) {
            if (other === entry || other.team !== entry.team) continue;
            for (const ping of result.pings) other.deliver({ type: "ping", ...ping });
            for (const message of result.messages) other.deliver({ type: "say", ...message });
          }
        }
        io = { delivered, manual, pings: clone(result.pings), messages: clone(result.messages), halted: script.haltReason };
        const commands: unknown[] = [];
        if (pilot) {
          for (const cmd of pilot.onWindow(view)) {
            if (!hand.has((cmd as { type: string }).type)) continue;
            commands.push(cmd);
            manualNext.push(cmd);
          }
        }
        for (const cmd of result.commands) commands.push(cmd);
        return commands;
      },
      io: () => io,
    });
  }
  return players;
}
