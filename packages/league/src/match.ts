// Runs one match in-process with bots, as fast as the machine allows. The bots sit behind the same filter a
// remote client would: they receive `buildPlayerView` and nothing else, and they answer with commands.
import type { Bot, BotInit, BuildSpec } from "@cyberlane/botclient";
import { createBot, createBuildBot } from "@cyberlane/botclient";
import type { CommandEnvelope, MatchContext, SimEvent, World } from "@cyberlane/sim";
import { buildPlayerView, createContext, createWorld, hashWorld, step, submitCommand, teamEarned, teamName, WINNER_DRAW, WINNER_NONE } from "@cyberlane/sim";
import type { MatchContent } from "./content.ts";
import type { MatchLog } from "./log.ts";
import { LOG_FORMAT, logWindow } from "./log.ts";
import type { SeatTelemetry, TeamTelemetry } from "./telemetry.ts";
import { createTelemetry } from "./telemetry.ts";

export interface BotSpec {
  /** A bot of @cyberlane/botclient by name, or "lua:<package>" for a script package (see scripts.ts). */
  type: string;
  lane: string;
  /** A build that is not in the register (the league's search): the bot plays it; `type` is then only a label. */
  build?: BuildSpec;
  /** Script packages only: the role to play, "lane" (default) or "jungle". */
  role?: string;
}

/** An observer of the match loop: `tick` after every step, `window` at every boundary before the events are cleared, and once at the end. */
export interface MatchObserver {
  tick(world: World): void;
  window(world: World): void;
}

export interface MatchOptions {
  seed: number;
  /** One entry per seat of a team; both teams use the same roster unless `rosterB` is given. Defaults to the mode's roster. */
  roster?: BotSpec[];
  /** Roster of team B, if it differs from team A's. */
  rosterB?: BotSpec[];
  /** Safety limit in minutes of match time. Reaching it counts as a failed run. */
  maxMinutes?: number;
  /** Match times in minutes at which every player's build price is noted (for the build comparison). */
  sampleMinutes?: number[];
  /** Count what every player did (hits, last hits, metres, damage by class); see telemetry.ts. */
  telemetry?: boolean;
  /** Keep the command log. Off, the log holds only its header and end: the league's search needs no replays. */
  keepLog?: boolean;
  /** Watches the match loop beside the telemetry (feel.ts): made once the world exists, called like `telemetry`. */
  observe?: (ctx: MatchContext, world: World) => MatchObserver;
  /** Makes the bot of a seat. Default: the bots of @cyberlane/botclient by type. Script packages come in here. */
  createBot?: (spec: BotSpec, init: BotInit) => Bot;
}

/** Build prices of all seats at one moment of the match: P(E) of the equipped build, in Credits. */
export interface PriceSample {
  minute: number;
  prices: number[];
}

export interface PlayerSummary {
  seat: number;
  team: string;
  bot: string;
  lane: string;
  credits: number;
  creditsEarned: number;
  creditsSpent: number;
  kills: number;
  deaths: number;
  assists: number;
  lastHits: number;
  denies: number;
  campKills: number;
  build: Record<string, number>;
  /** Ids of the Programs in the final build, and P(E) of that build. */
  programs: string[];
  buildPrice: number;
  /** Casts the player made. */
  casts: number;
}

export interface StructureEvent {
  structure: string;
  change: string;
  tick: number;
  time: string;
}

/** One neutral objective that a team got (M5), with the Credit lead it had at that moment. */
export interface ObjectiveEvent {
  /** camp: a camp cleared. buff: a pickup collected. steal: a pickup collected that the other team had made. relay, wrecker: taken. */
  kind: "camp" | "buff" | "steal" | "relay" | "wrecker";
  /** 0 or 1. */
  team: number;
  tick: number;
  /** Credits earned by that team minus Credits earned by the other, when it happened. */
  lead: number;
  /** Buff name, or the lane of the Wrecker's mech. */
  detail: string;
}

/** What the teams did with the neutral objectives (M5). Index 0 is team A, 1 is team B. */
export interface ObjectiveSummary {
  camps: [number, number];
  buffs: [number, number];
  steals: [number, number];
  relayCaptures: [number, number];
  /** Seconds each team held the Relay, and the Credits it paid the team. */
  relaySeconds: [number, number];
  relayCredits: [number, number];
  wreckers: [number, number];
  /** Relay and Wrecker takes and steals in order; camps and plain pickups are only counted. */
  events: ObjectiveEvent[];
  /** Credits earned by team A minus team B at every full minute of the match. */
  leadByMinute: number[];
}

export interface MatchSummary {
  map: string;
  mode: string;
  seed: number;
  /** True if a Core was destroyed. False means the safety limit stopped the match: a failed run. */
  finished: boolean;
  aborted: boolean;
  winner: string | null;
  durationTicks: number;
  durationSeconds: number;
  duration: string;
  players: PlayerSummary[];
  structures: StructureEvent[];
  windows: number;
  commands: number;
  finalHash: string;
  /** Wall-clock time of the simulation loop including the bots, and the resulting speed. */
  wallSeconds: number;
  gameMinutesPerSecond: number;
  /** Build prices at the requested match times (only those the match reached). */
  priceSamples: PriceSample[];
  /** Per seat, if the match was run with `telemetry`. */
  telemetry?: SeatTelemetry[];
  /** Per team, with `telemetry`: where damage to structures and Drones came from, and who stood at structures. */
  teamTelemetry?: TeamTelemetry[];
  /** Neutral objectives (M5): who got what, when, and with which lead. */
  objectives: ObjectiveSummary;
}

function emptyObjectives(): ObjectiveSummary {
  return { camps: [0, 0], buffs: [0, 0], steals: [0, 0], relayCaptures: [0, 0], relaySeconds: [0, 0], relayCredits: [0, 0], wreckers: [0, 0], events: [], leadByMinute: [] };
}

/** Reads the objective events of a window into the summary. Called at every window boundary. */
function collectObjectives(ctx: MatchContext, world: World, into: ObjectiveSummary): void {
  const lead = (team: number): number => teamEarned(world, team) - teamEarned(world, 1 - team);
  for (const ev of world.events) {
    if (ev.type === "camp" && ev.seat >= 0) {
      into.camps[world.players[ev.seat].team]++;
    } else if (ev.type === "pickup") {
      const team = world.players[ev.seat].team;
      into.buffs[team]++;
      if (ev.originTeam >= 0 && ev.originTeam !== team) {
        into.steals[team]++;
        into.events.push({ kind: "steal", team, tick: ev.tick, lead: lead(team), detail: ev.buff });
      }
    } else if (ev.type === "objective" && ev.change === "captured") {
      into.relayCaptures[ev.team]++;
      into.events.push({ kind: "relay", team: ev.team, tick: ev.tick, lead: lead(ev.team), detail: "" });
    } else if (ev.type === "objective" && ev.change === "taken") {
      into.wreckers[ev.team]++;
      into.events.push({ kind: "wrecker", team: ev.team, tick: ev.tick, lead: lead(ev.team), detail: ctx.laneIds[ev.lane] ?? "" });
    }
  }
  if (world.relay.owner >= 0) into.relaySeconds[world.relay.owner] += ctx.windowTicks / ctx.rules.tickRate;
  const minute = 60 * ctx.rules.tickRate;
  while (world.tick >= (into.leadByMinute.length + 1) * minute) into.leadByMinute.push(lead(0));
}

export interface MatchResult {
  log: MatchLog;
  summary: MatchSummary;
}

export function formatTime(ticks: number, tickRate: number): string {
  const seconds = Math.floor(ticks / tickRate);
  const m = Math.floor(seconds / 60);
  const s = seconds % 60;
  return `${m}:${s < 10 ? "0" : ""}${s}`;
}

export function winnerName(world: World): string | null {
  if (world.winner === WINNER_NONE) return null;
  return world.winner === WINNER_DRAW ? "draw" : teamName(world.winner);
}

function collectStructureEvents(ctx: MatchContext, events: SimEvent[], into: StructureEvent[]): void {
  for (const ev of events) {
    if (ev.type !== "structure") continue;
    into.push({ structure: ev.mapId, change: ev.change, tick: ev.tick, time: formatTime(ev.tick, ctx.rules.tickRate) });
  }
}

export function runMatch(content: MatchContent, options: MatchOptions): MatchResult {
  const ctx = createContext(content.map, content.balance, content.mode, content.pricing);
  const world = createWorld(ctx, options.seed);
  const roster = options.roster ?? content.mode.defaultBots ?? [];
  const rosterB = options.rosterB ?? roster;
  if (roster.length !== ctx.teamSize || rosterB.length !== ctx.teamSize) {
    throw new Error(`roster needs ${ctx.teamSize} bots per team, got ${roster.length}${options.rosterB ? " and " + rosterB.length : ""}`);
  }
  const specOf = (seat: number): BotSpec => (seat < ctx.teamSize ? roster : rosterB)[seat % ctx.teamSize];
  const bots: Bot[] = [];
  const casts: number[] = new Array<number>(ctx.seats).fill(0);
  const sampleTicks = (options.sampleMinutes ?? []).map((m) => Math.round(m * 60 * ctx.rules.tickRate));
  const priceSamples: PriceSample[] = [];
  for (let seat = 0; seat < ctx.seats; seat++) {
    const spec = specOf(seat);
    const init: BotInit = {
      seat,
      team: teamName(world.players[seat].team),
      slot: world.players[seat].slot,
      teamSize: ctx.teamSize,
      seed: options.seed,
      tickRate: ctx.rules.tickRate,
      windowTicks: ctx.windowTicks,
      // Each bot gets its own copy of the public content, so that no bot can change what another one reads.
      map: structuredCloneJson(content.map),
      balance: structuredCloneJson(ctx.balance),
      mode: structuredCloneJson(content.mode),
      pricing: structuredCloneJson(content.pricing),
      lane: spec.lane,
    };
    // A custom factory sees every seat (script packages take their build as a parameter); without one a seat
    // with a build of its own is played by the TypeScript build bot.
    bots.push(options.createBot ? options.createBot(spec, init) : spec.build ? createBuildBot(structuredCloneJson(spec.build))(init) : createBot(spec.type, init));
  }
  const telemetry = options.telemetry ? createTelemetry(ctx, world) : null;
  const observer = options.observe ? options.observe(ctx, world) : null;
  const keepLog = options.keepLog !== false;
  const maxTicks = Math.round((options.maxMinutes ?? 90) * 60 * ctx.rules.tickRate);
  const log: MatchLog = {
    header: {
      type: "header",
      format: LOG_FORMAT,
      map: content.mapId,
      mode: content.modeId,
      seed: options.seed,
      tickRate: ctx.rules.tickRate,
      windowTicks: ctx.windowTicks,
      content: content.fingerprint,
    },
    windows: [],
    end: { type: "end", tick: 0, h: "", winner: null, aborted: false },
  };
  const structures: StructureEvent[] = [];
  const objectives = emptyObjectives();
  let commands = 0;
  const started = process.hrtime.bigint();
  while (world.winner === WINNER_NONE && world.tick < maxTicks) {
    // Window boundary: the events of the window that just ended are complete, the state is hashed, and every bot
    // answers the snapshot. Its commands take effect at the next boundary.
    collectStructureEvents(ctx, world.events, structures);
    collectObjectives(ctx, world, objectives);
    for (const ev of world.events) if (ev.type === "cast") casts[ev.seat]++;
    while (priceSamples.length < sampleTicks.length && world.tick >= sampleTicks[priceSamples.length]) {
      priceSamples.push({ minute: (options.sampleMinutes as number[])[priceSamples.length], prices: world.players.map((p) => p.price) });
    }
    telemetry?.window(world);
    observer?.window(world);
    const hash = keepLog ? hashWorld(world) : "";
    const envelopes: CommandEnvelope[] = [];
    for (let seat = 0; seat < ctx.seats; seat++) {
      const cmds = bots[seat].onWindow(buildPlayerView(ctx, world, seat));
      for (const cmd of cmds) {
        const env = submitCommand(ctx, world, seat, cmd);
        if (env) envelopes.push(env);
      }
    }
    commands += envelopes.length;
    if (keepLog) log.windows.push(logWindow(Math.floor(world.tick / ctx.windowTicks), hash, envelopes));
    for (let i = 0; i < ctx.windowTicks && world.winner === WINNER_NONE; i++) {
      step(ctx, world);
      telemetry?.tick(world);
      observer?.tick(world);
    }
  }
  const wallSeconds = Number(process.hrtime.bigint() - started) / 1e9;
  // The events of the last window were not picked up by a boundary any more.
  telemetry?.window(world);
  observer?.window(world);
  collectStructureEvents(ctx, world.events, structures);
  collectObjectives(ctx, world, objectives);
  for (const p of world.players) objectives.relayCredits[p.team] += p.relayCredits;
  for (const ev of world.events) if (ev.type === "cast") casts[ev.seat]++;
  const finished = world.winner !== WINNER_NONE;
  const endTick = finished ? world.endTick + 1 : world.tick;
  const finalHash = hashWorld(world);
  log.end = { type: "end", tick: world.tick, h: finalHash, winner: winnerName(world), aborted: !finished };
  const summary: MatchSummary = {
    map: content.mapId,
    mode: content.modeId,
    seed: options.seed,
    finished,
    aborted: !finished,
    winner: winnerName(world),
    durationTicks: endTick,
    durationSeconds: endTick / ctx.rules.tickRate,
    duration: formatTime(endTick, ctx.rules.tickRate),
    players: world.players.map((p) => ({
      seat: p.seat,
      team: teamName(p.team),
      bot: specOf(p.seat).type,
      lane: specOf(p.seat).lane,
      credits: p.credits,
      creditsEarned: p.earned,
      creditsSpent: p.spent,
      kills: p.kills,
      deaths: p.deaths,
      assists: p.assists,
      lastHits: p.lastHits,
      denies: p.denies,
      campKills: p.campKills,
      build: { ...p.build.augments },
      programs: p.build.programs.map((d) => d.id),
      buildPrice: p.price,
      casts: casts[p.seat],
    })),
    structures,
    windows: log.windows.length,
    commands,
    finalHash,
    wallSeconds,
    gameMinutesPerSecond: wallSeconds > 0 ? endTick / ctx.rules.tickRate / 60 / wallSeconds : 0,
    priceSamples,
    objectives,
  };
  if (telemetry) {
    summary.telemetry = telemetry.result();
    summary.teamTelemetry = telemetry.teams();
  }
  return { log, summary };
}

function structuredCloneJson<T>(value: T): T {
  return JSON.parse(JSON.stringify(value)) as T;
}

export function formatSummary(s: MatchSummary): string {
  const lines: string[] = [];
  const result = s.finished ? `winner ${s.winner}` : "ABORTED by the safety limit (failed run)";
  lines.push(`${s.map} ${s.mode} seed ${s.seed}: ${result}, match time ${s.duration}`);
  lines.push(`  ${s.windows} windows, ${s.commands} commands, final hash ${s.finalHash}`);
  lines.push(`  speed ${s.gameMinutesPerSecond.toFixed(1)} game minutes per second (${s.wallSeconds.toFixed(2)} s)`);
  lines.push("  seat team bot      lane    credits earned  spent   K  D  A  last hits denies camps build");
  for (const p of s.players) {
    const augments = Object.keys(p.build)
      .filter((k) => p.build[k] > 0)
      .map((k) => `${k} ${p.build[k]}`)
      .join(", ");
    const programs = p.programs.length > 0 ? `; Programs ${p.programs.join(", ")} (${p.casts} casts)` : "";
    const build = `${augments}${programs}; P(E) ${p.buildPrice}`;
    lines.push(
      "  " +
        [
          String(p.seat).padStart(4),
          p.team.padEnd(4),
          p.bot.padEnd(8),
          p.lane.padEnd(7),
          String(p.credits).padStart(7),
          String(p.creditsEarned).padStart(6),
          String(p.creditsSpent).padStart(6),
          String(p.kills).padStart(3),
          String(p.deaths).padStart(2),
          String(p.assists).padStart(2),
          String(p.lastHits).padStart(10),
          String(p.denies).padStart(6),
          String(p.campKills).padStart(5),
          build,
        ].join(" "),
    );
  }
  lines.push("  structures:");
  if (s.structures.length === 0) lines.push("    none");
  for (const e of s.structures) lines.push(`    ${e.time.padStart(6)}  ${e.structure.padEnd(16)} ${e.change}`);
  const o = s.objectives;
  const pair = (v: [number, number]): string => `${Math.round(v[0])}:${Math.round(v[1])}`;
  lines.push(`  objectives (A:B): camps ${pair(o.camps)}, buffs collected ${pair(o.buffs)} (stolen ${pair(o.steals)}), Relay captures ${pair(o.relayCaptures)}, held ${pair(o.relaySeconds)} s, paid ${pair(o.relayCredits)}, Wreckers ${pair(o.wreckers)}`);
  const tickRate = s.durationSeconds > 0 ? s.durationTicks / s.durationSeconds : 30;
  for (const e of o.events) {
    lines.push(`    ${formatTime(e.tick, tickRate).padStart(6)}  ${e.kind.padEnd(8)} team ${e.team === 0 ? "A" : "B"}${e.detail ? " (" + e.detail + ")" : ""}, Credit lead ${e.lead >= 0 ? "+" : ""}${e.lead}`);
  }
  return lines.join("\n");
}
