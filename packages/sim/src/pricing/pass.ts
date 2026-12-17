// Per-Program pricing pass and per-operation memo cache (`PriceBuildCache`).
import { BODY_SCALE_STATS, amountScalePotential, capAmountScaled, nodeScalePotential, pricingStatValue, resolveScaledNodeForPricing } from "../programs/scaling.ts";
import type { Amount, CNode, CompiledProgram, PriceEnv, Pricer, Standing } from "../programs/types.ts";
import type { PriceContext } from "./stats.ts";
import { TIMED_STAT_CAP, addStat, coefficient, gOf, sameStanding, softMin, statOf, statTerms, statValueAt, sumTerms } from "./stats.ts";

/** Snapshot of a base build's pricing state for O(1) single-Program delta pricing in `buildCatalogue`. */
export interface PriceBaseSnapshot {
  programs: CompiledProgram[];
  stats: Standing;
  fightStats: Standing;
  heldValueOfProg: number[];
  passes: ProgramPass[];
  workPasses: ProgramPass[];
  augmentCredits: number;
  programCredits: number[];
  programTotal: number;
  total: number;
  hasSelfSilence: boolean;
  needsActiveSummary: boolean;
  activeCount: number;
  activeUses: number;
  activeG: number;
  directHitG: number;
}

/** Per-operation memo cache for repeated `priceBuild` calls over related builds (e.g. `buildCatalogue`). */
export interface PriceBuildCache {
  recording: boolean;
  baseAugments?: Record<string, number>;
  basePurchased?: Standing;
  baseSnapshot?: PriceBaseSnapshot;
  pass1: Map<CompiledProgram, CachedPass1Slot>;
  pass2: Map<CompiledProgram, CachedPass2Slot>;
  activeRate: Map<CompiledProgram, CachedRateSlot>;
}

export interface CachedPass1 {
  standingAdds: { stat: string; amount: number }[];
  timedAdds: { stat: string; amount: number; uptime: number }[];
}

interface CachedPass1Slot {
  stats: Standing;
  activeCount: number;
  activeUses: number;
  activeG: number;
  directHitG: number;
  val: CachedPass1;
}

interface CachedPass2Slot {
  stats: Standing;
  baseStats: Standing;
  standingOnly: Standing;
  activeCount: number;
  activeUses: number;
  activeG: number;
  directHitG: number;
  val: ProgramPass;
}

interface CachedRateSlot {
  stats: Standing;
  uses: number;
  g: number;
  directHit: boolean;
}

export function createPriceCache(): PriceBuildCache {
  return { recording: true, pass1: new Map(), pass2: new Map(), activeRate: new Map() };
}

export interface RawLine {
  path: string;
  block: string;
  term: string;
  /** Value units: per use, or per minute if `flat`. */
  units: number;
  flat: boolean;
}

export interface ProgramPass {
  prog: CompiledProgram;
  retained: boolean;
  uses: number;
  g: number;
  g1: number;
  perUse: number;
  wavePerUse: number;
  flat: number;
  drawbackPerUse: number;
  drawbackFlat: number;
  hits: number;
  lines: RawLine[];
  losses: { gate: number; units: number; damage: boolean }[];
  controls: { gate: number; weight: number }[];
  boosts: { path: string; scope: string; secs: number; fill: number; applications: number; flat: boolean; needsTarget: boolean }[];
  /** `held`: held without end by the Program's always-on part (not inside a zone), which speeds accelerators too. */
  rechargeBoosts: { path: string; pct: number; seconds: number; sustained: boolean; held: boolean; weight: number }[];
  lifesteals: { path: string; pct: number; sources: string[]; uptime: number }[];
  echos: { path: string; pct: number; window: number; arrives: number; w: number; flat: boolean }[];
  holdPerUse: number;
  holdFlat: number;
  damagePerUse: number;
  damageFlat: number;
  nonEchoDmgPerUse: number;
  nonEchoDmgFlat: number;
  directDmgPerUse: number;
  directDmgFlat: number;
  dotDmgPerUse: number;
  dotDmgFlat: number;
  uptime: { immune: number; stealth: number; revive: number; summon: number };
  uptimeFlat: { immune: number; stealth: number; revive: number; summon: number };
  selfSilence: { path: string; block: string; seconds: number }[];
  busy: number;
  computePotential: number;
  scalePotential: number;
}

/** Charges per minute the sources of a Program can deliver at most in play. Never zero for a valid charged Program. */
function chargeRate(pr: Pricer, prog: CompiledProgram): number {
  let others = 0;
  for (const src of prog.sources) if (!src.spec.feedback && src.spec.rate) others += src.spec.rate(pr, src, prog, 0);
  let total = others;
  for (const src of prog.sources) if (src.spec.feedback && src.spec.rate) total += src.spec.rate(pr, src, prog, others);
  return prog.maxCharges > 0 ? Math.max(0.05, total) : total;
}

export function usesActiveSummary(prog: CompiledProgram): boolean {
  const t = prog.trigger;
  return t !== null && (t.block === "trg.on_cast" || t.block === "trg.on_program_hit" || (t.block === "trg.chance" && t.p.on === "program_hit"));
}

/** Computes a single active Program's contribution to the build-wide active cast/hit summary. */
export function computeActiveRate(
  pc: PriceContext,
  stats: Standing,
  baseStats: Standing,
  p: CompiledProgram,
): { uses: number; g: number; directHit: boolean } {
  const k = (name: string): number => coefficient(pc, name);
  const minCycle = k("minCycleSeconds");
  const fightShare = k("fightShare");
  const F = k("fightsPerMinute");
  const r = p.nodes[0];
  const pBusy = p.castSeconds + (p.kind === "channel" ? (r.p.seconds as number) : 0);
  let pRate = 0;
  if (p.maxCharges > 0) {
    const prRate = { rules: pc.rules, k, stats, baseStats, reaction: pc.reaction, foes: pc.allies + 1 } as Pricer;
    pRate = chargeRate(prRate, p);
  }
  const pUses = Math.min(pRate, 60 / (pBusy + minCycle));
  const pG = gOf(pUses, p.maxCharges, F, fightShare);
  const stages = 1 + (p.recast ? p.recast.kids.stages.length : 0);
  const uses = pUses * stages;
  const g = pG * stages;
  const directHit = p.nodes.some((nd) => nd.spec.countsAsHit === true);
  return { uses, g, directHit };
}

function computeDaemonUses(
  k: (name: string) => number,
  stats: Standing,
  prog: CompiledProgram,
  rate: number,
  F: number,
  activeProgCount: number,
  sumActiveUses: number,
  sumActiveG: number,
  sumDirectHitG: number,
  cur: ProgramPass,
): void {
  const trig = prog.trigger;
  if (trig === null) return;
  if (trig.block === "trg.on_attack_hit") {
    const rawFires = (stats.fireRate * 60) / (trig.p.every as number);
    if (prog.maxCharges > 0) {
      const fires = softMin(rawFires, rate);
      cur.uses = fires;
      cur.g = softMin(rawFires * k("attackOnOperatives"), gOf(fires, prog.maxCharges, F, k("fightShare")));
      cur.g1 = softMin(rawFires * k("attackOnOperatives"), gOf(fires, 1, F, k("fightShare")));
    } else {
      cur.uses = rawFires;
      cur.g = rawFires * k("attackOnOperatives");
      cur.g1 = cur.g;
    }
  } else if (trig.block === "trg.on_damage_taken") {
    const sources = trig.p.sources as string[];
    const opFires =
      (sources.indexOf("basicAttack") >= 0 ? k("incomingAttacksPerMinute") : 0) +
      (sources.indexOf("program") >= 0 ? k("incomingProgramsPerMinute") : 0) +
      (sources.indexOf("daemon") >= 0 ? k("incomingProgramsPerMinute") * 0.5 : 0);
    const waveFires =
      (sources.indexOf("drone") >= 0 ? k("incomingWaveHitsPerMinute") : 0) +
      (sources.indexOf("neutral") >= 0 ? k("incomingWaveHitsPerMinute") * 0.3 : 0);
    const raw = opFires + waveFires;
    const fires = prog.maxCharges > 0 ? softMin(raw, rate) : raw;
    cur.uses = fires;
    cur.g = opFires > 0 ? Math.min(opFires, fires) : fires;
  } else if (trig.block === "trg.on_kill") {
    const on = trig.p.on as string;
    let raw = 0;
    if (on === "kill") raw = k("max.takedown") * k("avail.lastHit.enemyOperative");
    else if (on === "takedown") raw = k("max.takedown") * k("avail.takedown");
    else {
      const aff = trig.p.affects as string[];
      if (aff.indexOf("drone") >= 0) raw += 12.7 * k("avail.lastHit.enemyDrone");
      if (aff.indexOf("neutral") >= 0) raw += k("max.lastHit.neutral") * k("avail.lastHit.neutral");
      if (aff.indexOf("operative") >= 0) raw += k("max.takedown") * k("avail.lastHit.enemyOperative");
    }
    const fires = prog.maxCharges > 0 ? softMin(raw, rate) : raw;
    cur.uses = fires;
    cur.g = on === "last_hit" ? gOf(fires, Math.max(1, prog.maxCharges), F, k("fightShare")) : fires;
  } else if (trig.block === "trg.on_death") {
    const raw = k("deathsPerMinute");
    const fires = prog.maxCharges > 0 ? softMin(raw, rate) : raw;
    cur.uses = fires;
    cur.g = fires;
  } else if (trig.block === "trg.on_cast") {
    const every = trig.p.every as number;
    const baseCasts = k("refCastsPerMinute") + activeProgCount * k("onCastPerProgram");
    const rawUses = Math.max(baseCasts, sumActiveUses) / every;
    const rawG = Math.max(baseCasts, sumActiveG) / every;
    if (prog.maxCharges > 0) {
      cur.uses = softMin(rawUses, rate);
      cur.g = Math.min(rawG, gOf(cur.uses, prog.maxCharges, F, k("fightShare")));
    } else {
      cur.uses = rawUses;
      cur.g = rawG;
    }
  } else if (trig.block === "trg.on_program_hit") {
    const baseHits = k("max.programHit.enemyOperative") + activeProgCount * k("onProgHitPerProgram");
    const raw = Math.max(baseHits, sumDirectHitG) / (trig.p.every as number);
    const fires = prog.maxCharges > 0 ? softMin(raw, rate) : raw;
    cur.uses = fires;
    cur.g = fires;
  } else if (trig.block === "trg.low_health") {
    const raw = k("lowHealthTriggersPerMinute") * ((trig.p.below as number) / 0.3);
    const fires = prog.maxCharges > 0 ? softMin(raw, rate) : raw;
    cur.uses = fires;
    // What fires at the threshold is never spent early or wasted: every trigger counts for more than one use
    // of the same effect cast by hand.
    cur.g = fires * k("lowHealthWorth");
  } else if (trig.block === "trg.chance") {
    const on = trig.p.on as string;
    const pct = trig.p.pct as number;
    let raw = 0;
    if (on === "attack") raw = stats.fireRate * 60 * pct;
    else if (on === "program_hit") {
      const baseHits = k("max.programHit.enemyOperative") + activeProgCount * k("onProgHitPerProgram");
      raw = Math.max(baseHits, sumDirectHitG) * pct;
    } else raw = (k("incomingAttacksPerMinute") + k("incomingProgramsPerMinute")) * pct;
    const fires = prog.maxCharges > 0 ? softMin(raw, rate) : raw;
    cur.uses = fires;
    cur.g = on === "attack" ? fires * k("attackOnOperatives") : fires;
  } else {
    let fires = 60 / (trig.p.seconds as number);
    if (prog.maxCharges > 0) fires = softMin(fires, rate);
    cur.uses = fires;
    cur.g = fires * k("periodicUptime");
  }
}

export interface ActiveSummary {
  needs: boolean;
  count: number;
  uses: number;
  g: number;
  directHitG: number;
}

/** Prototype-backed `Pricer` reused across `passBuild` calls to avoid per-call closure allocation churn. */
class ProgramPricer implements Pricer {
  pc!: PriceContext;
  rules!: PriceContext["rules"];
  stats!: Standing;
  baseStats!: Standing;
  standingOnly!: Standing;
  reaction = 0;
  foes = 1;
  g = 0;
  g1 = 0;
  uses = 0;
  isPeriodic = false;
  sustained = false;
  holding = false;
  stacks = 0;
  mul = 1;
  chargedTrigger = false;
  isPass1 = false;
  collectLines = true;
  cur!: ProgramPass;
  curNodes: CNode[] = [];
  curStandingAdds: { stat: string; amount: number }[] | null = null;
  curTimedAdds: { stat: string; amount: number; uptime: number }[] | null = null;

  readonly k = (name: string): number => coefficient(this.pc, name);

  reset(pc: PriceContext, stats: Standing, baseStats: Standing, standingOnly: Standing, isPass1: boolean, collectLines: boolean): void {
    this.pc = pc;
    this.rules = pc.rules;
    this.stats = stats;
    this.baseStats = baseStats;
    this.standingOnly = standingOnly;
    this.reaction = pc.reaction;
    this.foes = pc.allies + 1;
    this.isPass1 = isPass1;
    this.collectLines = collectLines;
  }

  node(idx: number): CNode {
    return this.curNodes[idx];
  }

  slot(n: CNode, slot: string, env: PriceEnv): number {
    const kids = n.kids[slot];
    if (!kids) return 0;
    const cur = this.cur;
    const nodes = this.curNodes;
    const collectLines = this.collectLines;
    let total = 0;
    for (let i = 0; i < kids.length; i++) {
      const c = nodes[kids[i]];
      const spec = c.spec;
      if (spec.price) {
        const sub = spec.price(this, c, env);
        if (this.sustained && sub !== 0) {
          cur.flat += sub;
          if (collectLines) cur.lines.push({ path: c.path, block: c.block, term: "value (always on)", units: sub, flat: true });
          continue;
        }
        total += sub;
        continue;
      }
      if (!spec.value || spec.category === "hit" || spec.category === "cost" || spec.category === "source") continue;
      const raw = spec.value(this, c, env);
      const flat = this.sustained;
      const effW = env.w > 0 ? env.w : spec.category === "action" ? env.fire : 0;
      const onHitCc =
        !env.self &&
        (spec.hold !== undefined || spec.axis === "cc") &&
        cur.prog.trigger !== null &&
        (cur.prog.trigger.block === "trg.on_attack_hit" || (cur.prog.trigger.block === "trg.chance" && cur.prog.trigger.p.on === "attack"));
      const ccMul = onHitCc ? coefficient(this.pc, "onHitControlPremium") : 1;
      let v = raw * effW * ccMul;
      let term = "value";
      if (spec.hostile && env.self) {
        let share = coefficient(this.pc, "selfDrawback");
        const secs = typeof c.p.seconds === "number" ? (c.p.seconds as number) : 0;
        if (spec.hold && secs > 0) share *= Math.max(0, secs - cur.busy) / secs;
        if (spec.id === "vis.reveal") share *= coefficient(this.pc, "selfRevealShare");
        if (spec.silences) {
          if (!flat) cur.selfSilence.push({ path: c.path, block: c.block, seconds: spec.silences(c) });
          share = 0;
        }
        v = -v * share;
        term = "self-inflicted drawback";
        if (flat) cur.drawbackFlat += v;
        else cur.drawbackPerUse += v;
      } else {
        if (flat) cur.flat += v;
        else total += v;
        if (!flat) {
          if (spec.hostile) {
            const loss = raw * (env.wFull - effW) * ccMul;
            if (loss > 0 && env.gate >= 0) cur.losses.push({ gate: env.gate, units: loss, damage: spec.pve === true || spec.countsAsHit === true });
            if (spec.pve || spec.countsAsHit) {
              cur.damagePerUse += v;
              if (c.block !== "dmg.echo") cur.nonEchoDmgPerUse += v;
            }
          }
          if (spec.lock) cur.controls.push({ gate: env.gate, weight: Math.min(1, env.n > 0 ? env.n : env.fire) * spec.lock(this, c, env) });
          if (spec.hold) cur.holdPerUse += spec.hold(this, c, env) * effW * ccMul;
        } else {
          if (spec.hold) cur.holdFlat += spec.hold(this, c, env) * effW * ccMul;
          if (spec.hostile && (spec.pve || spec.countsAsHit)) {
            cur.damageFlat += v;
            if (c.block !== "dmg.echo") cur.nonEchoDmgFlat += v;
          }
        }
        if (spec.countsAsHit && !flat) cur.hits += env.n;
        let wave = 0;
        if (spec.pve && env.pve > 0) {
          wave = raw * env.pve;
          if (flat) cur.flat += wave;
          else {
            total += wave;
            cur.wavePerUse += wave;
          }
          if (collectLines) cur.lines.push({ path: c.path, block: c.block, term: flat ? "on Drones and camps (always on)" : "on Drones and camps", units: wave, flat });
        }
        if (spec.hostile && (spec.pve || spec.countsAsHit)) {
          const dmgUnits = v + wave;
          if (c.block === "dmg.dot") {
            if (flat) cur.dotDmgFlat += dmgUnits;
            else cur.dotDmgPerUse += dmgUnits;
          } else {
            if (flat) cur.directDmgFlat += dmgUnits;
            else cur.directDmgPerUse += dmgUnits;
          }
        }
        if (spec.pve && spec.countsAsHit && env.siege > 0) {
          const siege = raw * env.siege * (flat ? 1 : this.uses);
          cur.flat += siege;
          if (collectLines) cur.lines.push({ path: c.path, block: c.block, term: flat ? "on structures (always on)" : "on structures", units: siege, flat: true });
        }
      }
      if (collectLines && v !== 0) cur.lines.push({ path: c.path, block: c.block, term: flat ? term + " (always on)" : term, units: v, flat });
    }
    return total;
  }

  amount(a: Amount, n?: CNode): number {
    const baseStats = this.baseStats;
    const pc = this.pc;
    if (a.compute > 0) this.cur.computePotential += a.compute * coefficient(pc, "computeScaleFloor") * this.mul;
    // Structural rule (Feedback & Scaling): body-stat scaling reads strictly purchased base stats (`baseStats`)
    // and obeys the identical relative scaling cap (`capAmountScaled`) used at runtime.
    let scaled =
      a.weaponPower * baseStats.weaponPower +
      a.compute * baseStats.compute +
      a.maxIntegrity * baseStats.integrity +
      a.plating * baseStats.plating +
      a.firewall * baseStats.firewall;
    for (let i = 0; i < BODY_SCALE_STATS.length; i++) {
      const s = BODY_SCALE_STATS[i];
      if (s.classic) continue;
      const coeff = a[s.key];
      if (coeff !== 0) scaled += coeff * pricingStatValue(baseStats, pc.rules, s.key);
    }
    const amtSpec = n?.spec.params.amount;
    const amtMax = amtSpec && amtSpec.kind === "amount" ? amtSpec.max : 5000;
    const v = a.flat + capAmountScaled(a, scaled, amtMax) + a.perStack * this.stacks + a.perMetre * coefficient(pc, "refTravel");
    const extraPot = amountScalePotential(a, amtMax);
    if (extraPot > 0) this.cur.scalePotential += extraPot * Math.max(0.5, this.mul);
    return v * this.mul;
  }

  statValue(stat: string, delta: number, part?: "fight" | "siege"): number {
    return statValueAt(this.pc, this.stats, stat, delta, part);
  }

  timedStatValue(stat: string, amount: number, uptime: number, part?: "fight" | "siege"): number {
    const standingOnly = this.standingOnly;
    const mLow = statValueAt(this.pc, standingOnly, stat, amount, part);
    const otherFight: Standing = { ...this.stats };
    const own = Math.max(0, amount * uptime);
    if (own > 0) {
      const floor = statOf(standingOnly, stat);
      const curVal = statOf(otherFight, stat);
      const target = Math.max(floor, curVal - own);
      if (stat === "weaponPower") otherFight.weaponPower = target;
      else if (stat === "fireRate") otherFight.fireRate = target;
      else if (stat === "plating") otherFight.plating = target;
      else if (stat === "firewall") otherFight.firewall = target;
      else if (stat === "compute") otherFight.compute = target;
      else if (stat === "regen") otherFight.regen = target;
    }
    const mHigh = statValueAt(this.pc, otherFight, stat, amount, part);
    return 0.5 * (mLow + mHigh);
  }

  timedBuff(stat: string, amount: number, uptime: number): void {
    if (!this.isPass1 || amount <= 0 || uptime <= 0) return;
    if (this.curTimedAdds !== null) this.curTimedAdds.push({ stat, amount, uptime });
  }

  standing(stat: string, amount: number): void {
    if (amount > 0) {
      if (this.isPass1 && this.curStandingAdds !== null) this.curStandingAdds.push({ stat, amount });
      return;
    }
    if (!this.isPass1 && amount < 0) {
      let loss = 0;
      if (stat === "moveSpeedPct") {
        loss = Math.max(0, -statValueAt(this.pc, this.baseStats, "moveSpeedPct", Math.max(-0.9, amount)));
      } else {
        const avail = Math.max(0, statOf(this.baseStats, stat));
        const eff = Math.min(-amount, avail);
        if (eff > 0) loss = Math.max(0, -statValueAt(this.pc, this.baseStats, stat, -eff));
      }
      if (loss > 0) {
        const units = -loss * coefficient(this.pc, "selfDrawback");
        this.cur.drawbackFlat += units;
        if (this.collectLines) this.cur.lines.push({ path: "root", block: this.cur.prog.nodes[0].block, term: "self-inflicted drawback (always on)", units, flat: true });
      }
    }
  }

  hits(count: number): void {
    this.cur.hits += count;
  }

  note(n: CNode, term: string, value: number): void {
    if (this.collectLines) this.cur.lines.push({ path: n.path, block: n.block, term, units: value, flat: this.sustained });
  }

  boost(n: CNode, scope: string, secs: number, fill: number, applications: number, needsTarget = false): void {
    this.cur.boosts.push({ path: n.path, scope, secs, fill, applications, flat: this.sustained, needsTarget });
  }

  rechargeBoost(n: CNode, pct: number, seconds: number, sustained: boolean, weight: number): void {
    this.cur.rechargeBoosts.push({ path: n.path, pct, seconds, sustained, held: this.holding, weight });
  }

  lifesteal(n: CNode, pct: number, sources: string[], uptime: number): void {
    this.cur.lifesteals.push({ path: n.path, pct, sources, uptime });
  }

  addControl(_n: CNode, env: PriceEnv, holdSeconds: number, lockWeight: number): void {
    if (env.self) return;
    const effW = env.w > 0 ? env.w : env.fire;
    if (this.sustained) {
      this.cur.holdFlat += holdSeconds * effW;
    } else {
      this.cur.holdPerUse += holdSeconds * effW;
      if (lockWeight > 0) this.cur.controls.push({ gate: env.gate, weight: Math.min(1, env.n > 0 ? env.n : env.fire) * lockWeight });
    }
  }

  addUptime(bucket: "immune" | "stealth" | "revive" | "summon", amount: number, env: PriceEnv): void {
    if (amount <= 0) return;
    const w = Math.min(1, env.w > 0 ? env.w : env.fire);
    if (this.sustained) this.cur.uptimeFlat[bucket] += amount * w;
    else this.cur.uptime[bucket] += amount * w;
  }

  echo(n: CNode, pct: number, window: number, arrives: number, env: PriceEnv): void {
    if (pct <= 0 || window <= 0) return;
    this.cur.echos.push({ path: n.path, pct, window, arrives, w: env.w > 0 ? env.w : env.fire, flat: this.sustained });
  }
}

const SHARED_PRICER = new ProgramPricer();

export function passBuild(
  pc: PriceContext,
  stats: Standing,
  baseStats: Standing,
  standingOnly: Standing,
  programs: CompiledProgram[],
  retainedFrom: number,
  collectStanding: Standing | null,
  collectTimed: Record<string, number> | null,
  heldValueOut: number[] | null,
  cache?: PriceBuildCache,
  collectLines = true,
  activeSummaryIn?: ActiveSummary,
  pass1Out?: CachedPass1,
  activeSummaryOut?: ActiveSummary,
): ProgramPass[] {
  const isPass1 = collectStanding !== null || pass1Out !== undefined;
  const pr = SHARED_PRICER;
  pr.reset(pc, stats, baseStats, standingOnly, isPass1, collectLines);
  const k = pr.k;
  const out: ProgramPass[] = [];
  const F = k("fightsPerMinute");
  let needsActiveSummary = activeSummaryIn !== undefined ? activeSummaryIn.needs : false;
  let activeProgCount = activeSummaryIn !== undefined ? activeSummaryIn.count : 0;
  let sumActiveUses = activeSummaryIn !== undefined ? activeSummaryIn.uses : 0;
  let sumActiveG = activeSummaryIn !== undefined ? activeSummaryIn.g : 0;
  let sumDirectHitG = activeSummaryIn !== undefined ? activeSummaryIn.directHitG : 0;
  if (activeSummaryIn === undefined) {
    for (let i = 0; i < programs.length; i++) {
      if (usesActiveSummary(programs[i])) {
        needsActiveSummary = true;
        break;
      }
    }
    if (needsActiveSummary) {
      const minCycle = k("minCycleSeconds");
      const fightShare = k("fightShare");
      for (let i = 0; i < programs.length; i++) {
        const p = programs[i];
        if (p.kind === "passive") continue;
        activeProgCount++;
        const slot = cache ? cache.activeRate.get(p) : undefined;
        if (slot !== undefined && sameStanding(slot.stats, stats)) {
          sumActiveUses += slot.uses;
          sumActiveG += slot.g;
          if (slot.directHit) sumDirectHitG += slot.g;
          continue;
        }
        const r = p.nodes[0];
        const pBusy = p.castSeconds + (p.kind === "channel" ? (r.p.seconds as number) : 0);
        const pRate = p.maxCharges > 0 ? chargeRate(pr, p) : 0;
        const pUses = Math.min(pRate, 60 / (pBusy + minCycle));
        const pG = gOf(pUses, p.maxCharges, F, fightShare);
        const stages = 1 + (p.recast ? p.recast.kids.stages.length : 0);
        const uses = pUses * stages;
        const g = pG * stages;
        const directHit = p.nodes.some((nd) => nd.spec.countsAsHit === true);
        if (cache && cache.recording) cache.activeRate.set(p, { stats, uses, g, directHit });
        sumActiveUses += uses;
        sumActiveG += g;
        if (directHit) sumDirectHitG += g;
      }
    }
  }
  if (activeSummaryOut !== undefined) {
    activeSummaryOut.needs = needsActiveSummary;
    activeSummaryOut.count = activeProgCount;
    activeSummaryOut.uses = sumActiveUses;
    activeSummaryOut.g = sumActiveG;
    activeSummaryOut.directHitG = sumDirectHitG;
  }
  for (let i = 0; i < programs.length; i++) {
    const prog = programs[i];
    const readsActive = needsActiveSummary && usesActiveSummary(prog);
    if (cache && isPass1) {
      const slot = cache.pass1.get(prog);
      if (
        slot !== undefined &&
        sameStanding(slot.stats, stats) &&
        (!readsActive || (slot.activeCount === activeProgCount && slot.activeUses === sumActiveUses && slot.activeG === sumActiveG && slot.directHitG === sumDirectHitG))
      ) {
        const hit = slot.val;
        for (let a = 0; a < hit.standingAdds.length; a++) {
          const add = hit.standingAdds[a];
          const before = sumTerms(statTerms(pc, collectStanding!));
          addStat(collectStanding!, add.stat, add.amount);
          const after = sumTerms(statTerms(pc, collectStanding!));
          if (heldValueOut !== null) heldValueOut[i] += Math.max(0, after - before);
        }
        if (collectTimed !== null) {
          for (let a = 0; a < hit.timedAdds.length; a++) {
            const add = hit.timedAdds[a];
            const cap = TIMED_STAT_CAP[add.stat] ?? 1000;
            collectTimed[add.stat] = Math.min(cap, (collectTimed[add.stat] ?? 0) + add.amount * add.uptime);
          }
        }
        continue;
      }
    } else if (cache && !isPass1) {
      const slot = cache.pass2.get(prog);
      if (
        slot !== undefined &&
        sameStanding(slot.stats, stats) &&
        sameStanding(slot.baseStats, baseStats) &&
        sameStanding(slot.standingOnly, standingOnly) &&
        (!readsActive || (slot.activeCount === activeProgCount && slot.activeUses === sumActiveUses && slot.activeG === sumActiveG && slot.directHitG === sumDirectHitG))
      ) {
        out.push(slot.val);
        continue;
      }
    }
    pr.curStandingAdds = isPass1 ? [] : null;
    pr.curTimedAdds = isPass1 ? [] : null;
    let initScalePotential = 0;
    if (prog.hasScales) {
      pr.curNodes = new Array<CNode>(prog.nodes.length);
      for (let ni = 0; ni < prog.nodes.length; ni++) {
        const nd = prog.nodes[ni];
        if (!nd.scales) {
          pr.curNodes[ni] = nd;
          continue;
        }
        // Structural rule (Feedback): all numeric parameter scaling reads purchased base stats only.
        pr.curNodes[ni] = resolveScaledNodeForPricing(nd, baseStats, pc.rules);
        initScalePotential += nodeScalePotential(nd);
      }
    } else {
      pr.curNodes = prog.nodes;
    }
    const root = pr.curNodes[0];
    const busy = prog.castSeconds + (prog.kind === "channel" ? (root.p.seconds as number) : 0);
    const cur: ProgramPass = {
      prog,
      retained: i >= retainedFrom,
      uses: 0,
      g: 0,
      g1: 0,
      perUse: 0,
      wavePerUse: 0,
      flat: 0,
      drawbackPerUse: 0,
      drawbackFlat: 0,
      hits: 0,
      lines: [],
      losses: [],
      controls: [],
      boosts: [],
      rechargeBoosts: [],
      lifesteals: [],
      echos: [],
      holdPerUse: 0,
      holdFlat: 0,
      damagePerUse: 0,
      damageFlat: 0,
      nonEchoDmgPerUse: 0,
      nonEchoDmgFlat: 0,
      directDmgPerUse: 0,
      directDmgFlat: 0,
      dotDmgPerUse: 0,
      dotDmgFlat: 0,
      uptime: { immune: 0, stealth: 0, revive: 0, summon: 0 },
      uptimeFlat: { immune: 0, stealth: 0, revive: 0, summon: 0 },
      selfSilence: [],
      busy,
      computePotential: 0,
      scalePotential: initScalePotential,
    };
    pr.cur = cur;
    const rate = prog.maxCharges > 0 ? chargeRate(pr, prog) : 0;
    if (prog.kind === "passive") {
      computeDaemonUses(k, stats, prog, rate, F, activeProgCount, sumActiveUses, sumActiveG, sumDirectHitG, cur);
      pr.g1 = cur.g1 || cur.g;
    } else {
      cur.uses = Math.min(rate, 60 / (busy + k("minCycleSeconds")));
      cur.g = gOf(cur.uses, prog.maxCharges, F, k("fightShare"));
      cur.g1 = gOf(cur.uses, 1, F, k("fightShare"));
      pr.g1 = cur.g1;
    }
    pr.g = cur.g;
    pr.uses = cur.uses;
    pr.isPeriodic = prog.kind === "passive" && prog.trigger !== null && prog.trigger.block === "trg.periodic";
    pr.sustained = false;
    pr.holding = false;
    pr.stacks = 0;
    pr.mul = 1;
    pr.chargedTrigger = prog.kind === "passive" && prog.maxCharges > 0;
    const siege = k("structureValue") * pc.rules.programs.structureDamageFactor * k("siegeUseShare");
    const env: PriceEnv = {
      w: 1,
      wFull: 1,
      rel: 1,
      gate: -1,
      self: false,
      every: 0,
      cast: 0,
      n: 1,
      units: 1,
      pve: k("droneValue"),
      siege,
      fire: 1,
      condScale: 1,
      condKeys: [],
      maxRange: Infinity,
    };
    cur.perUse = root.spec.price ? root.spec.price(pr, root, env) : 0;
    if (isPass1) {
      const sAdds = pr.curStandingAdds!;
      const tAdds = pr.curTimedAdds!;
      if (pass1Out !== undefined) {
        pass1Out.standingAdds = sAdds;
        pass1Out.timedAdds = tAdds;
      }
      if (collectStanding !== null) {
        for (let a = 0; a < sAdds.length; a++) {
          const add = sAdds[a];
          const before = sumTerms(statTerms(pc, collectStanding));
          addStat(collectStanding, add.stat, add.amount);
          const after = sumTerms(statTerms(pc, collectStanding));
          if (heldValueOut !== null) heldValueOut[i] += Math.max(0, after - before);
        }
      }
      if (collectTimed !== null) {
        for (let a = 0; a < tAdds.length; a++) {
          const add = tAdds[a];
          const cap = TIMED_STAT_CAP[add.stat] ?? 1000;
          collectTimed[add.stat] = Math.min(cap, (collectTimed[add.stat] ?? 0) + add.amount * add.uptime);
        }
      }
      if (cache && cache.recording) {
        cache.pass1.set(prog, {
          stats,
          activeCount: activeProgCount,
          activeUses: sumActiveUses,
          activeG: sumActiveG,
          directHitG: sumDirectHitG,
          val: { standingAdds: sAdds, timedAdds: tAdds },
        });
      }
    } else {
      if (cache && cache.recording) {
        cache.pass2.set(prog, {
          stats,
          baseStats,
          standingOnly,
          activeCount: activeProgCount,
          activeUses: sumActiveUses,
          activeG: sumActiveG,
          directHitG: sumDirectHitG,
          val: cur,
        });
      }
      out.push(cur);
    }
  }
  return out;
}
