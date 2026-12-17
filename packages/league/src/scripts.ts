// Script packages as players of a headless match. A seat whose bot type is "lua:<package>" is played by that
// package of content/scripts, running in the script host exactly as it would in a player's client: it gets the
// seat's filtered view and nothing else, and its commands pass the host's level check before they are submitted.
//
// A session belongs to one match. Every script gets a fresh Lua runtime, so that a script's behaviour depends
// on the match and not on what ran in the process before.
import type { Bot, BotInit, BuildSpec } from "@cyberlane/botclient";
import { BUILDS, createBot, createBuildBot } from "@cyberlane/botclient";
import type { HaltReason, LuaRuntime, ScriptHost, ScriptPackage } from "@cyberlane/script-host";
import { createRuntime, startScriptHost } from "@cyberlane/script-host";
import { loadScript } from "@cyberlane/script-host/node";
import type { MatchContent } from "./content.ts";
import type { BotSpec, MatchOptions, MatchResult } from "./match.ts";
import { runMatch } from "./match.ts";

export const SCRIPT_PREFIX = "lua:";
/** "gen:<build>": the generic script package (content/scripts/bot-generic) playing a build it is handed. */
export const GENERIC_PREFIX = "gen:";
export const GENERIC_PACKAGE = "bot-generic";
/** "ts:<build>": the TypeScript build bot (generic tactic) playing a build that is not in the register. */
export const TS_PREFIX = "ts:";
/**
 * "ord:<script>:<build>": the example script bot-<script> with the purchase order of a build from the book in
 * place of its own (its kit and its tactics stay). This is how an order is tried before it is written down.
 */
export const ORDER_PREFIX = "ord:";

export function isScript(type: string): boolean {
  return type.startsWith(SCRIPT_PREFIX) || type.startsWith(GENERIC_PREFIX) || type.startsWith(ORDER_PREFIX);
}

/** Builds by name, for bot types that play a build given in full (`gen:<name>`, `ts:<name>`). */
export type BuildBook = Record<string, BuildSpec>;

/** The build a type names, if it names one: from the book, else from the register of @cyberlane/botclient. */
export function buildOf(type: string, book: BuildBook = {}): BuildSpec | null {
  const prefix = type.startsWith(GENERIC_PREFIX) ? GENERIC_PREFIX : type.startsWith(TS_PREFIX) ? TS_PREFIX : type.startsWith(ORDER_PREFIX) ? ORDER_PREFIX : null;
  if (prefix === null) return null;
  const name = type.slice(prefix.length).split(":")[prefix === ORDER_PREFIX ? 1 : 0];
  const build = book[name] ?? BUILDS[name];
  if (!build) throw new Error(`unknown build "${name}" in "${type}" (known: ${Object.keys(book).concat(Object.keys(BUILDS)).join(", ")})`);
  return build;
}

/** What a script did in a match, for the summary. */
export interface ScriptReport {
  seat: number;
  name: string;
  hash: string;
  /** Null if the script ran to the end of the match. */
  halted: HaltReason | null;
  windows: number;
  instructionsPeak: number;
  instructionsMean: number;
  memoryPeakBytes: number;
  commands: number;
  blocked: number;
  /** Measured time in seconds: packing views, and the Lua side (unpacking and the script). */
  packSeconds: number;
  luaSeconds: number;
  /** Lines the script printed: the first twenty, the last ten, and how many between them were dropped. */
  log: string[];
  logTail: string[];
  logDropped: number;
}

export interface ScriptSession {
  createBot(spec: BotSpec, init: BotInit): Bot;
  report(): ScriptReport[];
}

const packages = new Map<string, ScriptPackage>();

/**
 * "lua:<package>" or "lua:<package>:<variant>": the variant is a free word handed to the script as params.variant.
 * "gen:<build>" or "gen:<build>:<variant>" is the generic package; the build travels in the seat's BotSpec.
 */
function parseType(type: string): { name: string; variant: string | null } {
  if (type.startsWith(GENERIC_PREFIX)) return { name: GENERIC_PACKAGE, variant: type.slice(GENERIC_PREFIX.length).split(":")[1] ?? null };
  if (type.startsWith(ORDER_PREFIX)) {
    const [script, , variant] = type.slice(ORDER_PREFIX.length).split(":");
    return { name: "bot-" + script, variant: variant ?? null };
  }
  const [name, variant] = type.slice(SCRIPT_PREFIX.length).split(":");
  return { name, variant: variant ?? null };
}

function packageOf(type: string): ScriptPackage {
  const name = parseType(type).name;
  let pkg = packages.get(name);
  if (!pkg) {
    pkg = loadScript(name);
    packages.set(name, pkg);
  }
  return pkg;
}

/** Opens a session with `count` fresh runtimes (one per seat that a script will play). */
export async function openScripts(count: number): Promise<ScriptSession> {
  const runtimes: LuaRuntime[] = [];
  for (let i = 0; i < count; i++) runtimes.push(await createRuntime());
  const hosts: { seat: number; team: string; name: string; host: ScriptHost; log: string[]; tail: string[]; dropped: { n: number } }[] = [];
  return {
    createBot(spec, init) {
      if (!isScript(spec.type)) return spec.build ? createBuildBot(JSON.parse(JSON.stringify(spec.build)) as BuildSpec)(init) : createBot(spec.type, init);
      const runtime = runtimes.pop();
      if (!runtime) throw new Error("more script seats than runtimes were prepared");
      const log: string[] = [];
      const tail: string[] = [];
      const dropped = { n: 0 };
      const host = startScriptHost(runtime, {
        package: packageOf(spec.type),
        params: {
          lane: spec.lane,
          role: spec.role ?? "lane",
          ...(parseType(spec.type).variant ? { variant: parseType(spec.type).variant } : {}),
          // The generic package plays what it is handed: purchase order and Augment cycles, nothing else.
          ...(spec.build ? { build: { name: spec.build.name, opening: spec.build.opening, plans: spec.build.plans, ...(spec.build.style ? { style: spec.build.style } : {}) } } : {}),
        },
        init: {
          seat: init.seat,
          team: init.team,
          slot: init.slot,
          teamSize: init.teamSize,
          tickRate: init.tickRate,
          windowTicks: init.windowTicks,
          map: init.map,
          balance: init.balance,
          mode: init.mode,
          pricing: init.pricing,
        },
        // A script's random stream, like a TypeScript bot's persona, follows the match seed and the seat.
        seed: (init.seed * 7919 + init.seat * 104729 + 17) | 0,
        modeAutomation: init.mode.automation,
        // The safety net for a batch: a script that needs ten seconds for one window is stopped. The example
        // bots need under a millisecond, so this never shapes a match that a replay has to reproduce.
        limits: { millisecondsPerWindow: 10_000 },
        onLog: (line) => {
          if (log.length < 20) {
            log.push(line);
            return;
          }
          tail.push(line);
          if (tail.length > 10) {
            tail.shift();
            dropped.n++;
          }
        },
      });
      const entry = { seat: init.seat, team: init.team, name: spec.type.slice(SCRIPT_PREFIX.length), host, log, tail, dropped };
      hosts.push(entry);
      return {
        onWindow(view) {
          const result = host.onWindow(view);
          // Pings and team messages are not commands of the rules core yet: the session carries them to the
          // scripts of the same team, where they arrive as events of the next window.
          if (result.pings.length > 0 || result.messages.length > 0) {
            for (const other of hosts) {
              if (other === entry || other.team !== entry.team) continue;
              for (const ping of result.pings) other.host.deliver({ type: "ping", ...ping });
              for (const message of result.messages) other.host.deliver({ type: "say", ...message });
            }
          }
          return result.commands;
        },
      };
    },
    report() {
      return hosts
        .map((h) => ({
          seat: h.seat,
          name: h.name,
          hash: h.host.hash,
          halted: h.host.haltReason,
          windows: h.host.stats.windows,
          instructionsPeak: h.host.stats.instructionsPeak,
          instructionsMean: h.host.stats.windows > 0 ? h.host.stats.instructionsTotal / h.host.stats.windows : 0,
          memoryPeakBytes: h.host.stats.memoryPeakBytes,
          commands: h.host.stats.commands,
          blocked: h.host.stats.blocked,
          packSeconds: h.host.stats.packMs / 1000,
          luaSeconds: h.host.stats.luaMs / 1000,
          log: h.log,
          logTail: h.tail,
          logDropped: h.dropped.n,
        }))
        .sort((a, b) => a.seat - b.seat);
    },
  };
}

export interface ScriptMatchResult extends MatchResult {
  scripts: ScriptReport[];
}

/** The roster a match will use, as runMatch works it out. */
function rosters(content: MatchContent, options: MatchOptions): BotSpec[] {
  const a = options.roster ?? content.mode.defaultBots ?? [];
  return a.concat(options.rosterB ?? a);
}

/** runMatch for rosters that may name script packages. Without any, it is runMatch. */
export async function runScriptMatch(content: MatchContent, options: MatchOptions): Promise<ScriptMatchResult> {
  const count = rosters(content, options).filter((s) => isScript(s.type)).length;
  if (count === 0) return { ...runMatch(content, options), scripts: [] };
  const session = await openScripts(count);
  const result = runMatch(content, { ...options, createBot: (spec, init) => session.createBot(spec, init) });
  return { ...result, scripts: session.report() };
}

/**
 * A team of one bot type on the lanes of the mode's default roster. For script packages the seat that the
 * default roster gives to a jungler plays the jungle; every other seat plays its lane.
 */
export function teamOf(content: MatchContent, type: string, book: BuildBook = {}): BotSpec[] {
  const build = buildOf(type, book);
  return (content.mode.defaultBots ?? []).map((d) => ({ type, lane: d.lane, role: d.type === "jungler" ? "jungle" : "lane", ...(build ? { build } : {}) }));
}

/** One line per script that did not run to the end, empty if all did. */
export function haltLines(scripts: ScriptReport[]): string[] {
  return scripts.filter((s) => s.halted !== null).map((s) => `seat ${s.seat} (${s.name}) halted at tick ${s.halted?.tick}: ${s.halted?.message} ${s.halted?.detail.split("\n")[0]}`);
}
