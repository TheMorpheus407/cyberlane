// Fixtures for the script host's tests: a host for a seat of a staged scene, and running windows through it.
// The scenes themselves come from the rules core's test helpers (a small hand-made map, placing units).
import type { MatchContext, World } from "@cyberlane/sim";
import { buildPlayerView, DEFAULT_PRICING, step, submitCommand, teamName } from "@cyberlane/sim";
import type { AutomationLevel, HostLimits, KeyAction, ScriptHost, ScriptInit, ScriptPackage, WindowResult } from "../src/index.ts";
import { createScriptHost } from "../src/index.ts";

export interface SceneLike {
  ctx: MatchContext;
  world: World;
}

export function initFor(s: SceneLike, seat: number): ScriptInit {
  const p = s.world.players[seat];
  return {
    seat,
    team: teamName(p.team),
    slot: p.slot,
    teamSize: s.ctx.teamSize,
    tickRate: s.ctx.rules.tickRate,
    windowTicks: s.ctx.windowTicks,
    map: JSON.parse(JSON.stringify(s.ctx.map)) as ScriptInit["map"],
    balance: JSON.parse(JSON.stringify(s.ctx.balance)) as ScriptInit["balance"],
    mode: { maps: [s.ctx.map.id], teamSize: s.ctx.teamSize, windowTicks: s.ctx.windowTicks, automation: "scripted" },
    pricing: DEFAULT_PRICING,
  };
}

export interface HostSetup {
  level?: AutomationLevel;
  /** Module file name to source. */
  modules?: Record<string, string>;
  params?: unknown;
  limits?: Partial<HostLimits>;
  /** Lines the script prints are appended here. */
  log?: string[];
  seed?: number;
  /** Key actions of the manifest. */
  keys?: KeyAction[];
}

export function packageOf(main: string, setup: HostSetup = {}): ScriptPackage {
  const modules = setup.modules ?? {};
  return {
    manifest: { name: "test", api: 1, automation: setup.level ?? "full", modules: Object.keys(modules), ...(setup.keys ? { keys: setup.keys } : {}) },
    files: { "main.lua": main, ...modules },
  };
}

export function hostFor(s: SceneLike, seat: number, main: string, setup: HostSetup = {}): Promise<ScriptHost> {
  return createScriptHost({
    package: packageOf(main, setup),
    params: setup.params,
    init: initFor(s, seat),
    limits: setup.limits,
    seed: setup.seed,
    onLog: setup.log ? (line) => (setup.log as string[]).push(line) : undefined,
  });
}

/** A host that is not attached to any scene: for tests of the sandbox and of the Lua side alone. */
export async function bareHost(main: string, setup: HostSetup = {}): Promise<ScriptHost> {
  const { scene } = await import("../../sim/test/helpers.ts");
  return hostFor(scene(), 0, main, setup);
}

/** One window for one seat: the view goes to the script, its commands go to the rules core. */
export function windowFor(s: SceneLike, host: ScriptHost, seat: number): WindowResult {
  const result = host.onWindow(buildPlayerView(s.ctx, s.world, seat));
  for (const cmd of result.commands) submitCommand(s.ctx, s.world, seat, cmd);
  return result;
}

/** Runs `windows` command windows with the given hosts (seat to host); other seats do nothing. */
export function play(s: SceneLike, hosts: Record<number, ScriptHost>, windows: number): void {
  for (let w = 0; w < windows; w++) {
    for (const seat of Object.keys(hosts)) windowFor(s, hosts[Number(seat)], Number(seat));
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
}

/** Runs the script once against the current view and returns what it printed. */
export async function printed(main: string, setup: HostSetup = {}): Promise<string[]> {
  const log: string[] = [];
  const { scene } = await import("../../sim/test/helpers.ts");
  const s = scene();
  const host = await hostFor(s, 0, main, { ...setup, log });
  const check = (): void => {
    const halted = host.haltReason;
    if (halted) throw new Error(halted.detail);
  };
  check();
  host.onWindow(buildPlayerView(s.ctx, s.world, 0));
  check();
  return log;
}
