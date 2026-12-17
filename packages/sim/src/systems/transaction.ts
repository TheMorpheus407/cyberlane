// The shop. A transaction replaces the whole build (Augments and Programs together): it is checked as a unit
// and booked as a unit, and it costs max(0, P(E_new) - P(E_old)) (v2 sections 6 and 7). P is the price function
// in pricing/price.ts.
//
// E is the equipped build plus every Program and cast-time Augment level that still funds an unresolved effect
// (reservations):
// - Every effect that outlives its cast reserves its Program and snapshotted Augments until all descendants have
//   resolved: queued/delayed events, projectiles and homing shots in flight, finite zones/traps/telegraphs/walls/
//   barriers/portals/smokes/brushes/time-stop domes, remote wards, summons, and finite statuses (including finite
//   effects spawned by a standing zone, and Programs within `credits.usedProgramLockSeconds`).
// - Always-on standing statuses (until >= FOREVER), standing zones (until >= FOREVER), and orbiting Sensors end
//   immediately on sell and do not reserve once stopped.
// - A Program that is still equipped unchanged is not counted twice.
// - Releasing a reservation pays nothing; the smaller E is simply the new baseline.
// - Purchases only inside the own base or while dead.
// - A rebuild does not wash away spent charges (programs/runtime.ts, equipPrograms).
// - Changing a maximum does not refill: current Integrity, Bandwidth and Energy keep their absolute value and
//   are clamped to a lower maximum (v2 section 6). This replaces the M1 decision 21.
import type { Rules } from "../content/rules.ts";
import { MAX_AUGMENT_LEVEL, augmentBonus, fullSteps } from "../content/statLimits.ts";
import type { MatchContext } from "../context.ts";
import type { PriceBreakdown } from "../pricing/price.ts";
import { priceBuild } from "../pricing/price.ts";
import { BLOCKS } from "../programs/registry.ts";
import { repriceCopy } from "../programs/blocks/interference.ts";
import { equipPrograms } from "../programs/runtime.ts";
import { deriveStats } from "../programs/status.ts";
import type { CompiledProgram, Exec, ProgramDef } from "../programs/types.ts";
import { FOREVER } from "../programs/types.ts";
import { checkBuild, compileProgram } from "../programs/validate.ts";
import type { Build, Entity, Player, World } from "../types.ts";
import { getEntity } from "../world/entity.ts";
import { isLockedProgramUpgrade, lockedAugmentFloors, programSellLockUntil } from "./sellLock.ts";

export { dependentAugments, lockedAugmentFloors, programSellLockUntil } from "./sellLock.ts";
import { emitPrivate } from "./events.ts";
import { resolveWalls } from "./movement.ts";
import { inOwnBase } from "./respawn.ts";

export interface Quote {
  ok: boolean;
  /** Credits the transaction costs; 0 if the build itself is invalid or cheaper. */
  cost: number;
  /** Credits paid back when the new build is cheaper than the current one; 0 otherwise. */
  refund: number;
  /** Why it would be refused, or null. */
  reason: string | null;
  /** P(E_new) in Credits, reservations included. 0 if the build is invalid. */
  price: number;
  /** The player's build revision this quote was made for. A commit can demand that it still holds. */
  revision: number;
  /** For an invalid build: every reason, each naming the Program and the place in its tree. */
  errors: string[];
}

/** What a commit may say about the quote it relies on. */
export interface QuoteRef {
  revision: number;
  cost: number;
  refund?: number;
}

export interface NormalisedBuild {
  augments: Record<string, number>;
  programs: CompiledProgram[];
}

export interface BuildProblem {
  reason: string;
  errors: string[];
}

/** Returns a complete, canonical, compiled copy of the build, or the reasons why it is not a legal build. */
export function normaliseBuild(rules: Rules, build: unknown): NormalisedBuild | BuildProblem {
  const bad = (reason: string, errors: string[] = []): BuildProblem => ({ reason, errors });
  if (typeof build !== "object" || build === null || Array.isArray(build)) return bad("malformedBuild");
  for (const k of Object.keys(build as Record<string, unknown>)) {
    if (k !== "augments" && k !== "programs") return bad("malformedBuild", [`unexpected field "${k}" in build`]);
  }
  const raw = (build as { augments?: unknown }).augments;
  if (typeof raw !== "object" || raw === null || Array.isArray(raw)) return bad("malformedBuild");
  const levels = raw as Record<string, unknown>;
  for (const key of Object.keys(levels)) {
    if (!Object.prototype.hasOwnProperty.call(rules.augments, key)) return bad("unknownAugment", [`unknown Augment "${key}"`]);
  }
  const augments: Record<string, number> = {};
  for (const id of rules.augmentIds) {
    const level = Object.prototype.hasOwnProperty.call(levels, id) ? levels[id] : 0;
    if (typeof level !== "number" || !Number.isInteger(level) || level < 0) return bad("invalidLevel", [`Augment "${id}": the level must be a whole number of 0 or more`]);
    if (level > MAX_AUGMENT_LEVEL) return bad("aboveMaxLevel", [`Augment "${id}": the highest level is ${MAX_AUGMENT_LEVEL}`]);
    augments[id] = level;
  }
  const list = (build as { programs?: unknown }).programs;
  const innate = innatePrograms(rules);
  let programs: CompiledProgram[] = [];
  if (list !== undefined) {
    if (!Array.isArray(list)) return bad("malformedBuild", ["programs must be a list"]);
    if (list.length > rules.programs.maxProgramsPerBuild + innate.length) {
      return bad("invalidProgram", [`a build may hold at most ${rules.programs.maxProgramsPerBuild} Programs on this server; this one has ${list.length}`]);
    }
    const errors: string[] = [];
    for (const def of list) {
      const r = compileProgram(def, BLOCKS, rules.programs);
      if (r.program !== null) programs.push(r.program);
      else for (const e of r.errors) errors.push(e);
    }
    if (innate.length > 0) {
      // What every Operative holds is not bought: a build may list it (a view's build does) and that entry is
      // dropped here; anything else under its id is refused, because the id belongs to the innate Program.
      const purchased: CompiledProgram[] = [];
      for (const p of programs) {
        const own = innate.find((q) => q.id === p.id);
        if (own === undefined) purchased.push(p);
        else if (own.key !== p.key) errors.push(`Program "${p.id}": this id is reserved for the ${own.name} every Operative has; a Program of your own needs another id`);
      }
      programs = purchased;
    }
    if (errors.length === 0) for (const e of checkBuild(programs, rules.programs)) errors.push(e);
    if (errors.length > 0) return bad("invalidProgram", errors);
  }
  // The innate Programs are equipped with every build, whatever the request says: they cannot be sold. They
  // stand after the purchased ones, so that a purchased Program keeps the place it would have without them.
  return { augments, programs: innate.length > 0 ? programs.concat(innate) : programs };
}

/** Definitions of the Programs a player has bought: what it holds, without the innate ones. */
function purchasedPrograms(player: Player): ProgramDef[] {
  const out: ProgramDef[] = [];
  for (const ps of player.programs) if (ps.prog.innate !== true) out.push(ps.prog.def);
  return out;
}

const innateByRules = new WeakMap<Rules, CompiledProgram[]>();

/**
 * The Programs every Operative holds without buying them (content/balance.json, `innateUplink`), compiled once
 * per set of rules and marked `innate`: the price function leaves them out, and `normaliseBuild` puts them
 * into every build. Empty when the switch is off.
 */
export function innatePrograms(rules: Rules): CompiledProgram[] {
  let list = innateByRules.get(rules);
  if (list === undefined) {
    list = [];
    for (const def of rules.innate) {
      const r = compileProgram(def, BLOCKS, rules.programs);
      if (r.program === null) throw new Error(`balance: the innate Program is not a legal Program: ${r.errors.join("; ")}`);
      list.push({ ...r.program, innate: true });
    }
    innateByRules.set(rules, list);
  }
  return list;
}

/** Purchases only inside the own base or while dead (spec v3 section 6). */
export function canShop(ctx: MatchContext, world: World, player: Player): boolean {
  const e = getEntity(world, player.entityId) as Entity;
  return !e.alive || inOwnBase(ctx, e);
}

function reservesStatus(kind: string): boolean {
  // Game-rule markers and bare stack counters do not reserve; every live effect status reserves until resolved.
  return kind !== "fatigue" && kind !== "portal_cd" && kind !== "stack";
}

/** Collects every unresolved execution of `seat` (including borrowed-copy descendants via `copySource`) that reserves its Program and Augments. */
function collectActiveReservations(world: World, seat: number, visit: (prog: CompiledProgram, augments: Record<string, number>) => void): void {
  const fromExec = (x: Exec): void => {
    if (x.seat !== seat) return;
    const prog = x.copySource ?? (x.granted ? undefined : x.prog);
    if (!prog || prog.innate === true) return;
    visit(prog, x.augments);
  };
  for (let i = 0; i < world.fxQueue.length; i++) if (!world.fxQueue[i].exec.standing) fromExec(world.fxQueue[i].exec);
  for (let i = 0; i < world.fxDelayed.length; i++) fromExec(world.fxDelayed[i].exec);
  for (let i = 0; i < world.statuses.length; i++) {
    const s = world.statuses[i];
    if (s.until < FOREVER && s.until > world.tick && reservesStatus(s.kind)) fromExec(s.exec);
  }
  for (let i = 0; i < world.entities.length; i++) {
    const e = world.entities[i];
    if (e.removed || !e.alive || e.obj === null) continue;
    const o = e.obj;
    if (o.type === "shot" || o.type === "homing" || o.type === "summon" || o.type === "ward") {
      fromExec(o.exec);
    } else if (o.type === "zone" && o.until < FOREVER) {
      fromExec(o.exec);
    }
  }
  const player = world.players[seat];
  if (player && player.copy && player.copy.until > world.tick && player.copy.source.innate !== true) {
    visit(player.copy.source, player.build.augments);
  }
}

/**
 * Programs of a player that are not part of `equipped` but still fund unresolved effects,
 * each once, in deterministic order.
 */
export function retainedPrograms(world: World, seat: number, equipped: CompiledProgram[]): CompiledProgram[] {
  const out: CompiledProgram[] = [];
  collectActiveReservations(world, seat, (prog) => {
    for (const p of equipped) if (p.key === prog.key) return;
    for (const p of out) if (p.key === prog.key) return;
    out.push(prog);
  });
  return out;
}

/**
 * Effective Augment levels of a player including snapshotted Augment levels reserved by unresolved executions
 * AND active post-use Program locks (`usedLocks[i].augments`), taken coordinate-wise maximum so selling
 * stats while cast descendants live or a scaling Program is locked cannot extract synergy refunds.
 */
export function reservedAugments(world: World, seat: number, base: Record<string, number>): Record<string, number> {
  const out: Record<string, number> = { ...base };
  const bump = (aug: Record<string, number>): void => {
    for (const id of Object.keys(aug)) {
      const lv = aug[id] ?? 0;
      if (lv > (out[id] ?? 0)) out[id] = lv;
    }
  };
  collectActiveReservations(world, seat, (_prog, aug) => bump(aug));
  const player = world.players[seat];
  if (player) {
    for (let i = 0; i < player.usedLocks.length; i++) {
      const lock = player.usedLocks[i];
      if (lock.until > world.tick && lock.prog.innate !== true) bump(lock.augments);
    }
  }
  return out;
}

function equippedPrograms(player: Player): CompiledProgram[] {
  return player.programs.map((ps) => ps.prog);
}

/** A live definition is already funded by an equipped, locked upgrade of the same Program. */
function pricedReservations(ctx: MatchContext, world: World, seat: number, augments: Record<string, number>, equipped: CompiledProgram[]): CompiledProgram[] {
  const retained = retainedPrograms(world, seat, equipped);
  if (ctx.rules.credits.usedProgramLockTicks === 0) return retained;
  return retained.filter(old => !equipped.some(next => next.id === old.id && isLockedProgramUpgrade(ctx, augments, old, next)));
}

/** P(E) of what the player holds right now, reservations included, with its breakdown. */
export function currentPrice(ctx: MatchContext, world: World, seat: number): PriceBreakdown {
  const player = world.players[seat];
  const equipped = equippedPrograms(player);
  const aug = reservedAugments(world, seat, player.build.augments);
  return priceBuild(ctx.pricing, aug, equipped, pricedReservations(ctx, world, seat, aug, equipped));
}

/** P(E) of a build on its own, without any reservations: what a preview or a bot's plan works with. */
export function buildPrice(ctx: MatchContext, build: unknown): number {
  const next = normaliseBuild(ctx.rules, build);
  if ("reason" in next) return 0;
  return priceBuild(ctx.pricing, next.augments, next.programs).total;
}

/** The breakdown of a build on its own, or the reasons why it is not a legal build. */
export function explainBuild(ctx: MatchContext, build: unknown): PriceBreakdown | BuildProblem {
  const next = normaliseBuild(ctx.rules, build);
  if ("reason" in next) return next;
  return priceBuild(ctx.pricing, next.augments, next.programs);
}

interface Checked {
  quote: Quote;
  next: NormalisedBuild | null;
}

function check(ctx: MatchContext, world: World, seat: number, build: unknown): Checked {
  const player = world.players[seat];
  if (!player) return { quote: { ok: false, cost: 0, refund: 0, reason: "unknownSeat", price: 0, revision: 0, errors: [] }, next: null };
  const next = normaliseBuild(ctx.rules, build);
  if ("reason" in next) {
    return { quote: { ok: false, cost: 0, refund: 0, reason: next.reason, price: 0, revision: player.revision, errors: next.errors }, next: null };
  }
  const before = currentPrice(ctx, world, seat).total;
  const canTrade = canShop(ctx, world, player);
  const afterAug = reservedAugments(world, seat, next.augments);
  if (canTrade && ctx.rules.credits.usedProgramLockTicks > 0) {
    const locks = programSellLockUntil(world, seat);
    let lockedName = "";
    let lockedUntil = 0;
    let lockedReason = "";
    for (const ps of player.programs) {
      if (ps.prog.innate === true) continue;
      const until = locks.get(ps.prog.id) ?? 0;
      if (until <= world.tick) continue;
      const replacement = next.programs.find((prog) => prog.id === ps.prog.id);
      const violated =
        replacement === undefined
        || (replacement.key !== ps.prog.key && !isLockedProgramUpgrade(ctx, afterAug, ps.prog, replacement));
      if (violated && until > lockedUntil) {
        lockedUntil = until;
        lockedName = ps.prog.name;
        lockedReason = `${lockedName} cannot be sold, downgraded, or reshaped`;
      }
    }
    const augFloors = lockedAugmentFloors(world, seat);
    for (const [augId, info] of augFloors) {
      const nextLv = next.augments[augId] ?? 0;
      if (nextLv < info.minLevel && info.until > lockedUntil) {
        lockedUntil = info.until;
        lockedName = info.programName;
        lockedReason = `${augId} cannot be lowered while ${info.programName} is locked`;
      }
    }
    if (lockedUntil > world.tick) {
      const seconds = Math.ceil((lockedUntil - world.tick) / ctx.rules.tickRate);
      const errors = [`${lockedReason} for another ${seconds}s.`];
      return { quote: { ok: false, cost: 0, refund: 0, reason: "programSellLocked", price: before, revision: player.revision, errors }, next: null };
    }
  }
  const after = priceBuild(ctx.pricing, afterAug, next.programs, pricedReservations(ctx, world, seat, afterAug, next.programs)).total;
  const cost = Math.max(0, after - before);
  const refund = before > after ? Math.floor(ctx.rules.credits.sellRefund * (before - after)) : 0;
  const quote: Quote = { ok: true, cost, refund, reason: null, price: after, revision: player.revision, errors: [] };
  if (!canTrade) {
    quote.ok = false;
    quote.reason = "notInBase";
  } else if (cost > player.credits) {
    quote.ok = false;
    quote.reason = "insufficientCredits";
  }
  return { quote, next };
}

/** Checks a transaction against the current state without changing anything. */
export function quoteBuild(ctx: MatchContext, world: World, seat: number, build: unknown): Quote {
  return check(ctx, world, seat, build).quote;
}

/**
 * Validates the transaction again and books it atomically: either Credits and build both change, or nothing does.
 * A build that is worth less than the current one pays back `sellRefund * (P(old) - P(new))`.
 *
 * With `expect` the commit is bound to a quote: it is refused if the player's build has changed since
 * (`staleQuote`) or if the price is no longer the one quoted (`priceChanged`, for example because a
 * reservation ended or began). It is never silently charged at a different price (v2 section 48).
 */
export function commitBuild(ctx: MatchContext, world: World, seat: number, build: unknown, expect?: QuoteRef): Quote {
  const { quote, next } = check(ctx, world, seat, build);
  if (next === null || quote.reason === "notInBase") return quote;
  if (expect !== undefined) {
    if (expect.revision !== quote.revision) return { ...quote, ok: false, reason: "staleQuote" };
    const expectRefund = expect.refund ?? 0;
    if (expect.cost !== quote.cost || expectRefund !== quote.refund) {
      return { ...quote, ok: false, reason: "priceChanged" };
    }
  }
  if (!quote.ok) return quote;
  const player = world.players[seat];
  player.credits = player.credits - quote.cost + quote.refund;
  player.spent = Math.max(0, player.spent + quote.cost - quote.refund);
  player.build = { augments: next.augments, programs: [] };
  player.revision++;
  const e = getEntity(world, player.entityId) as Entity;
  equipPrograms({ ctx, world }, player, next.programs);
  // Keep any active post-use lock attached to the upgraded Program definition.
  for (let i = 0; i < player.usedLocks.length; i++) {
    const lock = player.usedLocks[i];
    const upgraded = player.programs.find((ps) => ps.prog.id === lock.prog.id)?.prog;
    if (upgraded) lock.prog = upgraded;
  }
  // The Programs in use are the ones the runtime kept (an unchanged Program keeps its earlier compilation).
  // The build is what was bought: an innate Program is held and can be cast, and is not part of the build.
  player.build.programs = purchasedPrograms(player);
  // Reprice any held borrowed copy against the updated full build; drop it if no longer legal.
  if (player.copy) repriceCopy(ctx, player);
  player.price = priceBuild(ctx.pricing, next.augments, next.programs).total;
  applyBuild(ctx, world, e, player.build);
  world.events.push({ type: "purchase", tick: world.tick, seat, cost: quote.cost, refund: quote.refund });
  emitPrivate(world, seat, { type: "purchase", tick: world.tick, cost: quote.cost, refund: quote.refund, credits: player.credits, price: quote.price, revision: player.revision });
  return { ...quote, revision: player.revision };
}

/**
 * Derives an Operative's base stats from the regulation Operative and its Augments, then its current stats
 * from those and its statuses. Current pools keep their absolute value and are clamped to a lower maximum.
 */
export function applyBuild(ctx: MatchContext, world: World, e: Entity, build: Build): void {
  const rules = ctx.rules;
  const base = rules.operative;
  let maxHp = base.maxHp;
  let regenPerTick = base.regen;
  let damage = base.attack.damage;
  let attackRange = base.attack.range;
  let projSpeedPerSecond = base.attack.projSpeed * rules.tickRate;
  let plating = base.plating;
  let firewall = base.firewall;
  let radius = base.radius;
  let resilience = 0;
  let critChance = 0;
  let lifesteal = 0;
  let kineticPen = 0;
  let techPen = 0;
  let healPower = 0;
  let rechargeHaste = 0;
  let attacksPerSecond = rules.operativeAttacksPerSecond;
  let speedPerSecond = rules.operativeSpeedPerSecond;
  let visionRange = base.vision;
  let compute = rules.operativeCompute;
  let bwMax = rules.bandwidth.max;
  let bwRegen = rules.bandwidth.regen;
  let enMax = rules.energy.max;
  let enRegen = rules.energy.regen;
  for (const id of rules.augmentIds) {
    const a = rules.augments[id];
    const level = build.augments[id] ?? 0;
    const bonus = augmentBonus(rules, a, level);
    const regen = (level * (a.regenPerLevel ?? 0)) / rules.tickRate;
    if (a.stat === "integrity") maxHp += bonus;
    else if (a.stat === "regen") regenPerTick += bonus / rules.tickRate;
    else if (a.stat === "attackDamage") damage += bonus;
    else if (a.stat === "attackRange") attackRange += bonus;
    else if (a.stat === "projectileSpeed") projSpeedPerSecond += bonus;
    else if (a.stat === "critChance") critChance += bonus;
    else if (a.stat === "lifesteal") lifesteal += bonus;
    else if (a.stat === "kineticPen") kineticPen += bonus;
    else if (a.stat === "techPen") techPen += bonus;
    else if (a.stat === "healPower") healPower += bonus;
    else if (a.stat === "rechargeHaste") rechargeHaste += bonus;
    else if (a.stat === "plating") plating += bonus;
    else if (a.stat === "firewall") firewall += bonus;
    else if (a.stat === "radius") {
      radius += bonus;
      maxHp += fullSteps(a, level, bonus) * (a.integrityPerLevel ?? 0);
    } else if (a.stat === "resilience") resilience += bonus;
    else if (a.stat === "attacksPerSecond") attacksPerSecond += bonus;
    else if (a.stat === "moveSpeed") speedPerSecond += bonus;
    else if (a.stat === "visionRange") visionRange += bonus;
    else if (a.stat === "compute") compute += bonus;
    else if (a.stat === "bandwidth") {
      bwMax += bonus;
      bwRegen += regen;
    } else if (a.stat === "bandwidthRegen") bwRegen += bonus / rules.tickRate;
    else if (a.stat === "energy") {
      enMax += bonus;
      enRegen += regen;
    } else if (a.stat === "energyRegen") enRegen += bonus / rules.tickRate;
  }
  const prevRadius = e.radius;
  e.maxHp = maxHp;
  if (e.hp > maxHp) e.hp = maxHp;
  e.bwMax = bwMax;
  if (e.bw > bwMax) e.bw = bwMax;
  e.bwRegen = bwRegen;
  e.enMax = enMax;
  if (e.en > enMax) e.en = enMax;
  e.enRegen = enRegen;
  e.radius = radius;
  e.resilience = Math.min(80, Math.max(0, resilience));
  e.critChance = Math.min(1, Math.max(0, critChance / 100));
  if (e.critChance === 0) e.critAcc = 0;
  e.baseLifesteal = Math.min(0.8, Math.max(0, lifesteal / 100));
  e.kineticPen = Math.min(0.6, Math.max(0, kineticPen / 100));
  e.techPen = Math.min(0.6, Math.max(0, techPen / 100));
  e.healPower = Math.min(2, Math.max(0, healPower / 100));
  e.baseRechargeHaste = Math.min(2, Math.max(0, rechargeHaste / 100));
  e.atkRange = attackRange;
  e.projSpeed = projSpeedPerSecond / rules.tickRate;
  e.vision = visionRange;
  e.baseRegen = regenPerTick;
  e.baseAtkDamage = damage;
  e.basePlating = plating;
  e.baseFirewall = firewall;
  e.baseAps = attacksPerSecond;
  e.baseSpeed = speedPerSecond / rules.tickRate;
  e.baseCompute = compute;
  deriveStats({ ctx, world }, e);
  if (e.alive && radius > prevRadius) resolveWalls(ctx.grid, e);
}
