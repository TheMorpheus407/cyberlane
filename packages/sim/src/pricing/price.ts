// The price function P(E): one pure price for a whole build (Augments, Programs, and retained Programs),
// orchestrating standing stats (stats.ts), per-Program passes (pass.ts), and cross-build synergies (synergy.ts).
import type { CompiledProgram, Standing } from "../programs/types.ts";
import type { ActiveSummary, CachedPass1, PriceBaseSnapshot, PriceBuildCache, ProgramPass } from "./pass.ts";
import { computeActiveRate, passBuild, usesActiveSummary } from "./pass.ts";
import type { PriceBreakdown, PriceContext, PriceLine, ProgramPrice } from "./stats.ts";
import { STAT_TERMS, addStat, boundedDiscount, coefficient, standingStats, statTerms } from "./stats.ts";
import { applySynergies } from "./synergy.ts";

export type { PriceBuildCache } from "./pass.ts";
export { createPriceCache } from "./pass.ts";
export type { PriceBreakdown, PriceContext, PriceLine, ProgramPrice } from "./stats.ts";
export { createPriceContext, provisionalCoefficients, standingStats } from "./stats.ts";

function programRuntimeCost(pc: PriceContext, p: ProgramPass): number {
  const k = (name: string): number => coefficient(pc, name);
  const root = p.prog.nodes[0];
  const costKids = root.kids.cost;
  const costNode = costKids && costKids.length > 0 ? p.prog.nodes[costKids[0]] : null;
  const upkeepKids = p.prog.kind === "toggle" ? root.kids.upkeep : undefined;
  const upkeepNode = upkeepKids && upkeepKids.length > 0 ? p.prog.nodes[upkeepKids[0]] : null;
  if (!costNode && !upkeepNode) return 0;

  const toggleSecPerMin = 60 * k("toggleUptime");
  const toggleUpK = toggleSecPerMin * k("fightShare");
  const cInt = costNode ? (costNode.p.integrity as number) : 0;
  const cBw = costNode ? (costNode.p.bandwidth as number) : 0;
  const cEn = costNode ? (costNode.p.energy as number) : 0;
  const uInt = upkeepNode ? (upkeepNode.p.integrity as number) : 0;
  const uBw = upkeepNode ? (upkeepNode.p.bandwidth as number) : 0;
  const uEn = upkeepNode ? (upkeepNode.p.energy as number) : 0;

  // Runtime costs constrain play only in proportion to how much of the regulation Operative's free per-minute
  // regeneration plus starting pool reserve this Program demands (closes low-cadence free-cost arbitrage across
  // Bandwidth, Energy, and Integrity; run-05 h12-3, run-08 h15-13).
  const regBw = Math.max(1, pc.rules.bandwidth.regen * pc.rules.tickRate * 60);
  const regEn = Math.max(1, pc.rules.energy.regen * pc.rules.tickRate * 60);
  const regInt = Math.max(1, pc.rules.operative.regen * pc.rules.tickRate * 60);
  const bwSupply = regBw + pc.rules.bandwidth.max * 0.75;
  const enSupply = regEn + pc.rules.energy.max * 0.75;
  const intSupply = regInt + pc.rules.operative.maxHp * 0.25;
  const bwDemand = p.uses * cBw + uBw * toggleSecPerMin;
  const enDemand = p.uses * cEn + uEn * toggleSecPerMin;
  const intDemand = p.uses * cInt + uInt * toggleSecPerMin;
  const scale = k("resourceDemandScale");
  const floor = 0.19;
  const bwFactor = bwDemand > 0 ? floor + Math.max(0, scale - floor) * (bwDemand / (bwDemand + bwSupply)) : 0;
  const enFactor = enDemand > 0 ? floor + Math.max(0, scale - floor) * (enDemand / (enDemand + enSupply)) : 0;
  const intFactor = intDemand > 0 ? floor + Math.max(0, scale - floor) * (intDemand / (intDemand + intSupply)) : 0;

  const intUnits = (p.g * cInt + uInt * toggleUpK) * k("integrityCostValue") * intFactor;
  const bwUnits = (p.g * cBw + uBw * toggleUpK) * k("bandwidthValue") * bwFactor;
  const enUnits = (p.g * cEn + uEn * toggleUpK) * k("energyValue") * enFactor;
  return intUnits + bwUnits + enUnits;
}

function sameStandingAdds(a: { stat: string; amount: number }[], b: { stat: string; amount: number }[]): boolean {
  if (a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i].stat !== b[i].stat || a[i].amount !== b[i].amount) return false;
  return true;
}

function sameTimedAdds(a: { stat: string; amount: number; uptime: number }[], b: { stat: string; amount: number; uptime: number }[]): boolean {
  if (a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i].stat !== b[i].stat || a[i].amount !== b[i].amount || a[i].uptime !== b[i].uptime) return false;
  return true;
}

function computeOneProgramCredits(
  pc: PriceContext,
  p: ProgramPass,
  heldVal: number,
  extraDrawbackFlat: number,
): number {
  const k = (name: string): number => coefficient(pc, name);
  const C = k("creditsPerValue");
  const baseFee = k("programFloor");
  const drawbackCapK = k("drawbackCap");
  const creditCostFactor = (k("creditCostMinutes") * k("creditCostShare")) / C;
  const creditCostCapK = k("creditCostCap");
  const costDiscountCapK = k("costDiscountCap");
  const storedChargeFeeK = k("storedChargeFee");
  const extraSourceFeeK = k("extraSourceFee");
  const positive = p.g * p.perUse + p.flat;
  const capBase = Math.max(0, positive + heldVal);
  const rawDrawback = -(p.g * p.drawbackPerUse + p.drawbackFlat + extraDrawbackFlat);
  const drawback = -boundedDiscount(rawDrawback, drawbackCapK * capBase);
  let cost = programRuntimeCost(pc, p);
  const rawCreditCost = p.prog.cost.credits * p.g * creditCostFactor;
  const creditCost = boundedDiscount(rawCreditCost, creditCostCapK * capBase);
  const asked = cost + creditCost;
  cost = boundedDiscount(asked, costDiscountCapK * capBase);
  const rawUnits = positive + drawback - cost;
  const bankCredits = p.prog.maxCharges > 1 ? storedChargeFeeK * (p.prog.maxCharges - 1) : 0;
  const extraSources = p.prog.sources.length > 1 ? extraSourceFeeK * (p.prog.sources.length - 1) : 0;
  const computeFee = p.computePotential > 0 ? C * p.computePotential * Math.max(0.5, p.g) : 0;
  const scaleFee = p.scalePotential > 0 ? C * p.scalePotential * k("scalePotentialFee") : 0;
  const variableCredits = C * (rawUnits + extraSources) + bankCredits + computeFee + scaleFee;
  const minVariable = heldVal > 0 ? -0.85 * C * heldVal : 0;
  return baseFee + Math.max(minVariable, variableCredits);
}

const SINGLE_PROG: CompiledProgram[] = [];
const SINGLE_P1: CachedPass1 = { standingAdds: [], timedAdds: [] };

/**
 * Exact O(1)-Pass fast path for `buildCatalogue` steps that replace a single Program without changing
 * standing/timed stat bonuses or build-wide active cast summaries. Returns null to fall back to full `priceBuild`.
 */
function trySingleProgramDelta(
  pc: PriceContext,
  programs: CompiledProgram[],
  purchased: Standing,
  cache: PriceBuildCache,
): PriceBreakdown | null {
  const snap = cache.baseSnapshot;
  if (!snap || programs.length !== snap.programs.length || snap.hasSelfSilence) return null;
  let changedIdx = -1;
  for (let i = 0; i < programs.length; i++) {
    if (programs[i] !== snap.programs[i]) {
      if (changedIdx >= 0) return null;
      changedIdx = i;
    }
  }
  if (changedIdx < 0) {
    return { total: snap.total, augments: snap.augmentCredits, programs: [], lines: [], standing: snap.stats };
  }
  const oldProg = snap.programs[changedIdx];
  const newProg = programs[changedIdx];
  if (!snap.needsActiveSummary && usesActiveSummary(newProg)) return null;
  const activeSummary: ActiveSummary = {
    needs: snap.needsActiveSummary,
    count: snap.activeCount,
    uses: snap.activeUses,
    g: snap.activeG,
    directHitG: snap.directHitG,
  };
  if (snap.needsActiveSummary && (oldProg.kind !== "passive" || newProg.kind !== "passive")) {
    if ((oldProg.kind === "passive") !== (newProg.kind === "passive")) return null;
    const rOld1 = computeActiveRate(pc, purchased, purchased, oldProg);
    const rNew1 = computeActiveRate(pc, purchased, purchased, newProg);
    if (rOld1.uses !== rNew1.uses || rOld1.g !== rNew1.g || rOld1.directHit !== rNew1.directHit) return null;
    const rOld2 = computeActiveRate(pc, snap.fightStats, purchased, oldProg);
    const rNew2 = computeActiveRate(pc, snap.fightStats, purchased, newProg);
    if (rOld2.uses !== rNew2.uses || rOld2.g !== rNew2.g || rOld2.directHit !== rNew2.directHit) return null;
  }
  SINGLE_PROG.length = 1;
  SINGLE_PROG[0] = newProg;
  if (oldProg.hasPass1Stats !== false || newProg.hasPass1Stats !== false) {
    const oldP1 = cache.pass1.get(oldProg)?.val;
    if (!oldP1) return null;
    SINGLE_P1.standingAdds = [];
    SINGLE_P1.timedAdds = [];
    passBuild(pc, purchased, purchased, purchased, SINGLE_PROG, 1, null, null, null, undefined, false, activeSummary, SINGLE_P1);
    if (!sameStandingAdds(SINGLE_P1.standingAdds, oldP1.standingAdds) || !sameTimedAdds(SINGLE_P1.timedAdds, oldP1.timedAdds)) {
      return null;
    }
  }
  const newPasses = passBuild(pc, snap.fightStats, purchased, snap.stats, SINGLE_PROG, 1, null, null, null, undefined, false, activeSummary);
  const newPass = newPasses[0];
  if (newPass.selfSilence.length > 0) return null;
  const newProgCredits = computeOneProgramCredits(pc, newPass, snap.heldValueOfProg[changedIdx] ?? 0, 0);
  const workPasses = snap.workPasses;
  workPasses[changedIdx] = newPass;
  const syn = applySynergies(pc, snap.fightStats, workPasses, [], [], false);
  workPasses[changedIdx] = snap.passes[changedIdx];
  const total = snap.augmentCredits + snap.programTotal - snap.programCredits[changedIdx] + newProgCredits + syn;
  return { total: Math.max(0, Math.round(total)), augments: snap.augmentCredits, programs: [], lines: [], standing: snap.stats };
}

/**
 * P(E) with its breakdown. `equipped` are the equipped Programs; `kept` are Programs no longer equipped that
 * still fund live sustained effects. Both are part of E and priced the same way. Innate Programs are excluded.
 */
export function priceBuild(
  pc: PriceContext,
  augments: Record<string, number>,
  equipped: CompiledProgram[],
  kept: CompiledProgram[] = [],
  cache?: PriceBuildCache,
  totalOnly = false,
): PriceBreakdown {
  const k = (name: string): number => coefficient(pc, name);
  const C = k("creditsPerValue");
  const programs = equipped.some((p) => p.innate === true) ? equipped.filter((p) => p.innate !== true) : equipped;
  const retained = kept.some((p) => p.innate === true) ? kept.filter((p) => p.innate !== true) : kept;
  const all = retained.length > 0 ? programs.concat(retained) : programs;
  const purchased =
    cache && cache.baseAugments === augments && cache.basePurchased !== undefined
      ? cache.basePurchased
      : standingStats(pc.rules, augments);
  if (cache && cache.recording && cache.baseAugments === undefined) {
    cache.baseAugments = augments;
    cache.basePurchased = purchased;
  }
  if (totalOnly && cache && !cache.recording && retained.length === 0 && cache.baseAugments === augments) {
    const fast = trySingleProgramDelta(pc, all, purchased, cache);
    if (fast !== null) return fast;
  }
  const collectLines = !totalOnly || (cache !== undefined && cache.recording);
  // Pass 1 collects positive always-on stat bonuses (into `stats`) and uptime-weighted timed stat buffs (`fightStats`).
  const stats: Standing = { ...purchased };
  const timedDelta: Record<string, number> = {};
  const heldValueOfProg = new Array<number>(all.length).fill(0);
  passBuild(pc, purchased, purchased, purchased, all, programs.length, stats, timedDelta, heldValueOfProg, cache, false);
  const fightStats: Standing = { ...stats };
  for (const stat of Object.keys(timedDelta)) addStat(fightStats, stat, timedDelta[stat]);
  const summaryOut: ActiveSummary | undefined = cache && cache.recording && retained.length === 0 ? { needs: false, count: 0, uses: 0, g: 0, directHitG: 0 } : undefined;
  const passes = passBuild(pc, fightStats, purchased, stats, all, programs.length, null, null, null, cache, collectLines, undefined, undefined, summaryOut);

  const detailed = !totalOnly;
  const lines: PriceLine[] = [];
  const base = pc.baseTerms ?? statTerms(pc, standingStats(pc.rules, {}));
  const have = statTerms(pc, stats);
  let augmentCredits = 0;
  for (const name of STAT_TERMS) {
    const credits = C * (have[name] - base[name]);
    augmentCredits += credits;
    if (detailed && credits !== 0) lines.push({ program: "", path: "stats", block: "", term: name, credits });
  }

  // Self-silence drawback: priced against the other active Programs it keeps from being cast.
  const fightSecondsPerMinute = 60 * k("fightShare");
  const extraDrawbackFlat = new Array<number>(passes.length).fill(0);
  let hasSelfSilence = false;
  let silencerCount = 0;
  for (let i = 0; i < passes.length; i++) if (passes[i].selfSilence.length > 0 && passes[i].g > 0) silencerCount++;
  const extraSelfLines: (ProgramPass["lines"] | null)[] | null = detailed ? new Array<ProgramPass["lines"] | null>(passes.length).fill(null) : null;
  for (let i = 0; i < passes.length; i++) {
    const p = passes[i];
    if (p.selfSilence.length === 0 || p.g <= 0) continue;
    hasSelfSilence = true;
    for (const s of p.selfSilence) {
      const sil = Math.max(0, s.seconds - p.busy);
      if (sil <= 0) continue;
      // Self-silencing Programs never mutually subsidise each other (staggering identical self-silencing buffs
      // loses no casts — run-09 h8-3 / h10-7); other active Programs are weighted by cadence overlap and shared
      // across all self-silencers so one spell cannot subsidise multiple self-silencing Programs.
      let others = 0;
      for (let j = 0; j < passes.length; j++) {
        const q = passes[j];
        if (j === i || q.prog.kind === "passive" || q.perUse <= 0 || q.selfSilence.length > 0) continue;
        const cycle = q.uses > 0 ? 60 / q.uses : 60;
        const overlap = sil / (sil + cycle);
        others += q.g * q.perUse * overlap;
      }
      others /= Math.max(1, silencerCount);
      const covered = Math.min(1, (p.g * sil) / fightSecondsPerMinute);
      const units = -others * covered * k("selfDrawback");
      if (units === 0) continue;
      extraDrawbackFlat[i] += units;
      if (extraSelfLines !== null) {
        (extraSelfLines[i] ??= []).push({ path: s.path, block: s.block, term: "self-inflicted drawback", units, flat: true });
      }
    }
  }

  const progPrices: ProgramPrice[] = [];
  const recordSnap = summaryOut !== undefined;
  const programCredits: number[] | null = recordSnap ? new Array<number>(passes.length) : null;
  let programTotal = 0;
  let total = augmentCredits;
  const baseFee = k("programFloor");
  const drawbackCapK = k("drawbackCap");
  const creditCostFactor = (k("creditCostMinutes") * k("creditCostShare")) / C;
  const creditCostCapK = k("creditCostCap");
  const costDiscountCapK = k("costDiscountCap");
  const storedChargeFeeK = k("storedChargeFee");
  const extraSourceFeeK = k("extraSourceFee");
  for (let i = 0; i < passes.length; i++) {
    const p = passes[i];
    const positive = p.g * p.perUse + p.flat;
    const heldVal = heldValueOfProg[i] ?? 0;
    const capBase = Math.max(0, positive + heldVal);
    const rawDrawback = -(p.g * p.drawbackPerUse + p.drawbackFlat + extraDrawbackFlat[i]);
    const drawback = -boundedDiscount(rawDrawback, drawbackCapK * capBase);
    let cost = programRuntimeCost(pc, p);
    const rawCreditCost = p.prog.cost.credits * p.g * creditCostFactor;
    const creditCost = boundedDiscount(rawCreditCost, creditCostCapK * capBase);
    const asked = cost + creditCost;
    cost = boundedDiscount(asked, costDiscountCapK * capBase);
    const creditPart = asked > 0 ? (cost * creditCost) / asked : 0;
    const rawUnits = positive + drawback - cost;
    const bankCredits = p.prog.maxCharges > 1 ? storedChargeFeeK * (p.prog.maxCharges - 1) : 0;
    const extraSources = p.prog.sources.length > 1 ? extraSourceFeeK * (p.prog.sources.length - 1) : 0;
    const computeFee = p.computePotential > 0 ? C * p.computePotential * Math.max(0.5, p.g) : 0;
    const scaleFee = p.scalePotential > 0 ? C * p.scalePotential * k("scalePotentialFee") : 0;
    const variableCredits = C * (rawUnits + extraSources) + bankCredits + computeFee + scaleFee;
    const minVariable = heldVal > 0 ? -0.85 * C * heldVal : 0;
    const credits = baseFee + Math.max(minVariable, variableCredits);
    total += credits;
    if (programCredits !== null) {
      programCredits[i] = credits;
      programTotal += credits;
    }
    if (detailed) {
      const out: PriceLine[] = [];
      const scaleNeg = rawDrawback > 0 ? -drawback / rawDrawback : 0;
      for (const l of p.lines) {
        const scale = l.units < 0 ? scaleNeg : 1;
        out.push({ program: p.prog.id, path: l.path, block: l.block, term: l.term, credits: C * l.units * (l.flat ? 1 : p.g) * scale });
      }
      const selfExtra = extraSelfLines![i];
      if (selfExtra) {
        for (const l of selfExtra) {
          out.push({ program: p.prog.id, path: l.path, block: l.block, term: l.term, credits: C * l.units * scaleNeg });
        }
      }
      if (cost - creditPart > 0) out.push({ program: p.prog.id, path: "root.cost", block: "res.cost", term: "runtime cost", credits: -C * (cost - creditPart) });
      if (creditPart > 0) out.push({ program: p.prog.id, path: "root.cost", block: "res.cost", term: "Credits per use", credits: -C * creditPart });
      if (bankCredits > 0) out.push({ program: p.prog.id, path: "root.charges", block: "act.charges", term: "stored charges banking", credits: bankCredits });
      if (extraSources > 0) out.push({ program: p.prog.id, path: "root.charges", block: "act.charges", term: "extra recharge source flexibility", credits: C * extraSources });
      if (computeFee > 0) out.push({ program: p.prog.id, path: "root", block: p.prog.nodes[0].block, term: "Compute scaling potential", credits: computeFee });
      if (scaleFee > 0) out.push({ program: p.prog.id, path: "root", block: p.prog.nodes[0].block, term: "Stat scaling potential", credits: scaleFee });
      if (baseFee > 0) out.push({ program: p.prog.id, path: "root", block: p.prog.nodes[0].block, term: "base Program fee", credits: baseFee });
      progPrices.push({ id: p.prog.id, name: p.prog.name, retained: i >= programs.length, credits, usesPerMinute: p.uses, g: p.g, lines: out });
    }
  }

  total += applySynergies(pc, fightStats, passes, progPrices, lines, detailed);

  if (detailed) {
    for (let i = 0; i < progPrices.length; i++) {
      let sum = 0;
      for (const l of progPrices[i].lines) sum += l.credits;
      progPrices[i].credits = Math.max(baseFee, sum);
    }
  }
  const roundedTotal = Math.max(0, Math.round(total));
  if (cache && recordSnap && programCredits !== null && cache.baseSnapshot === undefined) {
    const snap: PriceBaseSnapshot = {
      programs: all,
      stats,
      fightStats,
      heldValueOfProg,
      passes,
      workPasses: passes.slice(),
      augmentCredits,
      programCredits,
      programTotal,
      total: roundedTotal,
      hasSelfSilence,
      needsActiveSummary: summaryOut!.needs,
      activeCount: summaryOut!.count,
      activeUses: summaryOut!.uses,
      activeG: summaryOut!.g,
      directHitG: summaryOut!.directHitG,
    };
    cache.baseSnapshot = snap;
  }
  return { total: roundedTotal, augments: augmentCredits, programs: progPrices, lines, standing: stats };
}
