// Fixtures for Program tests: equipping builds, casting, and reading what happened.
import assert from "node:assert/strict";
import type { CompiledProgram, DamageInstance, Entity, PriceBreakdown, PricingData, ProgramDef, SimEvent } from "../src/index.ts";
import { BLOCKS, commitBuild, compileProgram, createPriceContext, DEFAULT_PRICING, lineageOf, priceBuild, step } from "../src/index.ts";
import type { Scene } from "./helpers.ts";
import { aliasFor, operative, place, scene, send } from "./helpers.ts";

/** Recharge that plays no part in a test: one charge per ten seconds (tests refill charges by hand). */
export const QUICK = { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 10 }] };

/** An active Program with the given children, on a quick recharge. */
export function active(id: string, children: unknown[], extra: Record<string, unknown> = {}): ProgramDef {
  return { id, root: { block: "act.active", charges: QUICK, do: children, ...extra } };
}

/** A targeted Program with the given effects. */
export function targeted(id: string, effects: unknown[], range = 10, extra: Record<string, unknown> = {}): ProgramDef {
  return active(id, [{ block: "del.target_enemy", range, effects }], extra);
}

export const HIT_50 = { block: "dmg.direct", amount: 50, type: "override" };

/** Compiles a definition and fails the test with the reasons if it is not valid. */
export function compiled(def: unknown): CompiledProgram {
  const s = scene();
  const r = compileProgram(def, BLOCKS, s.ctx.rules.programs);
  assert.ok(r.program, "expected a valid Program, got: " + r.errors.join(" | "));
  return r.program;
}

/** The reasons for which a definition is rejected (empty if it is valid). */
export function errorsOf(def: unknown): string[] {
  const s = scene();
  return compileProgram(def, BLOCKS, s.ctx.rules.programs).errors;
}

/**
 * Buys a build for a seat with plenty of Credits and, unless told otherwise, fills every charge: a newly bought
 * Program starts empty, which most tests do not want to wait for.
 */
export function equip(s: Scene, seat: number, programs: ProgramDef[], augments: Record<string, number> = {}, fill = true, credits = 1_000_000): void {
  const p = s.world.players[seat];
  p.credits = credits;
  const e = operative(s, seat);
  // Purchases are legal only in the base: the Operative is put there for the moment of the transaction.
  const x = e.x;
  const y = e.y;
  const spawn = s.ctx.bases[p.team].spawns[p.slot];
  e.x = spawn.x;
  e.y = spawn.y;
  const q = commitBuild(s.ctx, s.world, seat, { augments, programs });
  e.x = x;
  e.y = y;
  assert.ok(q.ok, `build refused (${q.reason}): ${q.errors.join(" | ")}`);
  e.hp = e.maxHp;
  e.bw = e.bwMax;
  e.en = e.enMax;
  if (fill) recharge(s, seat);
}

export function recharge(s: Scene, seat: number): void {
  for (const ps of s.world.players[seat].programs) {
    ps.charges = ps.prog.maxCharges;
    ps.fill = 0;
  }
}

export function programState(s: Scene, seat: number, id: string): Scene["world"]["players"][number]["programs"][number] {
  const ps = s.world.players[seat].programs.find((p) => p.prog.id === id);
  assert.ok(ps, `seat ${seat} has no Program ${id}`);
  return ps;
}

export interface CastOptions {
  target?: Entity;
  x?: number;
  y?: number;
}

export interface CastResult {
  /** Why the cast was refused, or null. */
  reason: string | null;
  /** Authoritative events from the command until `after` ticks past the tick in which it was applied. */
  log: SimEvent[];
}

/**
 * Sends a cast command, runs until it has been applied, and then `after` more ticks. The tick in which the
 * command is applied is simulated in full, so an instant effect has landed when this returns.
 */
export function cast(s: Scene, seat: number, program: string, o: CastOptions = {}, after = 0): CastResult {
  const cmd: Record<string, unknown> = { type: "cast", program };
  if (o.target) cmd.target = aliasFor(s, seat, o.target);
  if (o.x !== undefined) {
    cmd.x = o.x;
    cmd.y = o.y;
  }
  assert.ok(send(s, seat, cmd as never), "cast command accepted into the buffer");
  let log: SimEvent[] = [];
  for (let i = 0; i < 4 * s.ctx.windowTicks && s.world.commandBuffer.length > 0; i++) log = log.concat(runLog(s, 1));
  assert.equal(s.world.commandBuffer.length, 0, "the command was applied");
  const rejected = s.world.seatEvents[seat].filter((e) => e.type === "rejected" && e.command === "cast");
  const reason = rejected.length > 0 ? (rejected[rejected.length - 1] as { reason: string }).reason : null;
  if (after > 0) log = log.concat(runLog(s, after));
  return { reason, log };
}

/** Runs ticks and returns every authoritative event of that time (the per-window list is cleared as it goes). */
export function runLog(s: Scene, ticks: number): SimEvent[] {
  const log: SimEvent[] = [];
  let seen = s.world.events.length;
  for (let i = 0; i < ticks; i++) {
    if (s.world.tick % s.ctx.windowTicks === 0) seen = 0;
    step(s.ctx, s.world);
    for (let k = seen; k < s.world.events.length; k++) log.push(s.world.events[k]);
    seen = s.world.events.length;
  }
  return log;
}

export function damageTo(log: SimEvent[], target: Entity): { amount: number; instance: DamageInstance }[] {
  const out: { amount: number; instance: DamageInstance }[] = [];
  for (const ev of log) if (ev.type === "damage" && ev.targetId === target.id) out.push({ amount: ev.amount, instance: ev.instance });
  return out;
}

export function totalDamage(log: SimEvent[], target: Entity): number {
  let sum = 0;
  for (const d of damageTo(log, target)) sum += d.amount;
  return sum;
}

/** Block chains of all damage a unit took, for lineage assertions. */
export function chains(log: SimEvent[], target: Entity): string[] {
  return damageTo(log, target).map((d) => lineageOf(d.instance)?.chain.join(" > ") ?? "none");
}

// ---- prices -----------------------------------------------------------------------------------------------------

export interface PriceOptions {
  /** Team size of the mode the price is for; without it the price is that of a duel (team size 1). */
  teamSize?: number;
  /** Patch on top of balance.json for the rules the price reads (the wave rules, for example). */
  balance?: Record<string, unknown>;
  /** Coefficients that replace the shipped ones, by name (to switch on a mechanism that ships switched off). */
  coefficients?: Record<string, number>;
}

/** The shipped pricing data with some coefficients replaced. Unknown names are refused, to catch typos. */
export function withCoefficients(values: Record<string, number>): PricingData {
  const coefficients = { ...DEFAULT_PRICING.coefficients };
  for (const name of Object.keys(values)) {
    const old = coefficients[name];
    if (!old) throw new Error(`pricing data has no coefficient "${name}"`);
    coefficients[name] = { ...old, value: values[name] };
  }
  return { ...DEFAULT_PRICING, coefficients };
}

/** P(E) of a build with the shipped pricing data in the scripted mode (3-tick windows). */
export function price(programs: unknown[], augments: Record<string, number> = {}, o: PriceOptions = {}): PriceBreakdown {
  const s = o.balance ? scene({ balance: o.balance }) : scene();
  const pricing = o.coefficients ? withCoefficients(o.coefficients) : DEFAULT_PRICING;
  const pc = createPriceContext(s.ctx.rules, pricing, 3, o.teamSize ?? 1);
  const list = programs.map((p) => compiled(p));
  const levels: Record<string, number> = {};
  for (const id of s.ctx.rules.augmentIds) levels[id] = augments[id] ?? 0;
  return priceBuild(pc, levels, list);
}

export function total(programs: unknown[], augments: Record<string, number> = {}, o: PriceOptions = {}): number {
  return price(programs, augments, o).total;
}

/** Term of the burst lines: Program damage on Operatives per fight, squared, across the build. */
export const BURST = "burst: Program damage per fight, squared";

/** Credits of every line of a breakdown whose term is `term`. */
export function termCredits(b: PriceBreakdown, term: string): number {
  let sum = 0;
  for (const p of b.programs) for (const l of p.lines) if (l.term === term) sum += l.credits;
  return sum;
}

/**
 * P(E) without the burst term and before rounding: the stat terms plus every line of every Program except the
 * burst lines. The burst term is convex in the build's damage, so statements of the kind "twice the damage, twice
 * the price" hold for this figure only.
 */
export function withoutBurst(programs: unknown[], augments: Record<string, number> = {}, o: PriceOptions = {}): number {
  const b = price(programs, augments, o);
  let sum = b.augments;
  for (const p of b.programs) for (const l of p.lines) if (l.term !== BURST) sum += l.credits;
  return sum;
}

/** Credits booked on one block of one Program, summed over its lines (looked up by a part of the path). */
export function lineCredits(b: PriceBreakdown, program: string, block: string): number {
  let sum = 0;
  for (const p of b.programs) {
    if (p.id !== program) continue;
    for (const l of p.lines) if (l.block === block) sum += l.credits;
  }
  return sum;
}

/**
 * Two Operatives facing each other on the lane of the test map: seat 0 (team A) at (36, 17), seat 2 (team B)
 * `gap` metres to its right. The other two stand in their bases. Clear of structures and of the cover patch.
 */
export function duel(gap = 8, options: Parameters<typeof scene>[0] = {}): Scene {
  const s = scene(options);
  place(s, operative(s, 0), 36, 17);
  place(s, operative(s, 2), 36 + gap, 17);
  return s;
}

export const A = 0;
export const B = 2;
