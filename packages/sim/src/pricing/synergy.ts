// Cross-build pricing synergies: recharge boosts, control chains, burst, convex uptime surcharges, echo, on-hit, and lifesteal.
import { programHasCooldownAccel } from "../programs/charges.ts";
import type { Standing } from "../programs/types.ts";
import type { ProgramPass } from "./pass.ts";
import type { PriceContext, PriceLine, ProgramPrice } from "./stats.ts";
import { coefficient, gOf, timeSeconds } from "./stats.ts";

let scratchCap = 0;
let scratchEffUses = new Float64Array(0);
let scratchEffG = new Float64Array(0);
let scratchRawAdded = new Float64Array(0);
let scratchDeltaG = new Float64Array(0);
let scratchLandedBack = new Float64Array(0);

function ensureScratch(n: number): void {
  if (n <= scratchCap) return;
  scratchCap = Math.max(32, n * 2);
  scratchEffUses = new Float64Array(scratchCap);
  scratchEffG = new Float64Array(scratchCap);
  scratchRawAdded = new Float64Array(scratchCap);
  scratchDeltaG = new Float64Array(scratchCap);
  scratchLandedBack = new Float64Array(scratchCap);
}

export function applySynergies(
  pc: PriceContext,
  fightStats: Standing,
  passes: ProgramPass[],
  progPrices: ProgramPrice[],
  lines: PriceLine[],
  detailed: boolean,
): number {
  const k = (name: string): number => coefficient(pc, name);
  const C = k("creditsPerValue");
  const F = k("fightsPerMinute");
  const fightSecondsPerMinute = 60 * k("fightShare");
  const nPass = passes.length;
  let total = 0;

  ensureScratch(nPass);
  const effUses = scratchEffUses;
  const effG = scratchEffG;
  let hasBoosts = fightStats.rechargeHaste > 0;
  let hasLosses = false;
  let hasControls = false;
  let hasEchos = false;
  let hasOnHitDaemon = false;
  let hasLifesteal = fightStats.lifesteal > 0;
  for (let i = 0; i < nPass; i++) {
    const p = passes[i];
    effUses[i] = p.uses;
    effG[i] = p.g;
    if (p.boosts.length > 0 || p.rechargeBoosts.length > 0) hasBoosts = true;
    if (p.losses.length > 0) hasLosses = true;
    if (p.controls.length > 0) hasControls = true;
    if (p.echos.length > 0) hasEchos = true;
    if (p.prog.trigger !== null && p.prog.trigger.block === "trg.on_attack_hit" && p.perUse > 0) hasOnHitDaemon = true;
    if (p.lifesteals.length > 0) hasLifesteal = true;
  }

  // Recharge boosts FIRST: compute full added uses & g delta so boosted Programs also pay full downstream surcharges.
  if (hasBoosts) {
    const rawAdded = scratchRawAdded;
    for (let i = 0; i < nPass; i++) rawAdded[i] = 0;
    const contribs: { booster: number; target: number; path: string; block: string; term: string; share: number; addedUses: number }[] = [];
    const minCycleK = k("minCycleSeconds");
    const cdResetShareK = k("cdResetShare");
    const boostShareK = k("boostShare");
    const fightShareK = k("fightShare");
    const periodicUptimeK = k("periodicUptime");
    for (let i = 0; i < nPass; i++) {
      const p = passes[i];
      if (p.boosts.length === 0 && p.rechargeBoosts.length === 0) continue;
      const isPeriodic = p.prog.kind === "passive" && p.prog.trigger !== null && p.prog.trigger.block === "trg.periodic";
      for (let bi = 0; bi < p.boosts.length; bi++) {
        const b = p.boosts[bi];
        const rateBase = b.flat ? 1 : !b.needsTarget && (isPeriodic || p.prog.kind !== "passive") ? p.uses : p.g;
        const perMinute = b.applications * rateBase;
        for (let j = 0; j < nPass; j++) {
          const q = passes[j];
          if (q.prog.maxCharges === 0 || q.perUse <= 0) continue;
          if (!(b.scope === "all" || (b.scope === "self" ? i === j : i !== j))) continue;
          if (b.scope === "reset" && q.prog.nodes.some((nd) => nd.block === "cd.reset")) continue;
          if (b.scope !== "reset" && i !== j && programHasCooldownAccel(q.prog)) continue;
          const t = timeSeconds(q.prog);
          const fill = b.fill + (b.secs > 0 && t > 0 ? b.secs / t : 0);
          if (fill <= 0) continue;
          const maxCycle = 60 / (q.busy + minCycleK);
          let added = 0;
          if (i === j) {
            const frac = Math.min(0.95, fill * b.applications);
            added = Math.min(Math.max(0, maxCycle - q.uses), (q.uses * frac) / Math.max(0.05, 1 - frac));
          } else {
            added = Math.min(Math.max(0, maxCycle - q.uses), perMinute * fill);
          }
          if (added <= 0) continue;
          rawAdded[j] += added;
          contribs.push({
            booster: i,
            target: j,
            path: b.path,
            block: b.scope === "reset" ? "cd.reset" : "cd.reduce",
            term: "recharge boost: extra uses of the Programs it reaches",
            share: b.scope === "reset" ? cdResetShareK : boostShareK,
            addedUses: added,
          });
        }
      }
      for (let ri = 0; ri < p.rechargeBoosts.length; ri++) {
        const rb = p.rechargeBoosts[ri];
        // Active and periodic self recharge-boosts fire on cooldown (uses/min), not only during fight windows.
        const rateBase = isPeriodic || p.prog.kind !== "passive" ? p.uses : p.g;
        const uptime = rb.sustained ? rb.weight : Math.min(1, (rb.seconds * rateBase * rb.weight) / 60);
        for (let j = 0; j < nPass; j++) {
          const q = passes[j];
          // As in play (programs/charges.ts): a boost held without end reaches accelerators too, others do not.
          if (q.prog.maxCharges === 0 || q.perUse <= 0 || (!rb.held && programHasCooldownAccel(q.prog))) continue;
          const maxCycle = 60 / (q.busy + minCycleK);
          const added = Math.min(Math.max(0, maxCycle - q.uses), q.uses * rb.pct * uptime);
          if (added <= 0) continue;
          rawAdded[j] += added;
          contribs.push({
            booster: i,
            target: j,
            path: rb.path,
            block: "st.boost",
            term: "recharge speed boost: faster recharge of build Programs",
            share: boostShareK,
            addedUses: added,
          });
        }
      }
    }
    // Body-stat recharge haste: speeds every charged Program's recharge sources by fightStats.rechargeHaste %.
    const bodyHaste = Math.max(0, fightStats.rechargeHaste / 100);
    if (bodyHaste > 0) {
      const rhShare = k("rechargeHasteSynergy");
      for (let j = 0; j < nPass; j++) {
        const q = passes[j];
        if (q.prog.maxCharges === 0 || q.perUse <= 0) continue;
        const maxCycle = 60 / (q.busy + minCycleK);
        const added = Math.min(Math.max(0, maxCycle - q.uses), q.uses * bodyHaste);
        if (added <= 0) continue;
        rawAdded[j] += added;
        contribs.push({
          booster: -1,
          target: j,
          path: "",
          block: "",
          term: "recharge haste synergy: faster recharge of build Programs",
          share: rhShare,
          addedUses: added,
        });
      }
    }
    const deltaG = scratchDeltaG;
    for (let j = 0; j < nPass; j++) deltaG[j] = 0;
    const healShareK = k("healUseShare");
    const shieldShareK = k("shieldUseShare");
    for (let j = 0; j < nPass; j++) {
      if (rawAdded[j] <= 0) continue;
      const q = passes[j];
      const maxCycle = 60 / (q.busy + minCycleK);
      const nextUses = Math.min(maxCycle, q.uses + rawAdded[j]);
      const qPeriodic = q.prog.kind === "passive" && q.prog.trigger !== null && q.prog.trigger.block === "trg.periodic";
      const nextG = qPeriodic ? nextUses * periodicUptimeK : gOf(nextUses, q.prog.maxCharges, F, fightShareK);
      effUses[j] = Math.max(q.uses, nextUses);
      effG[j] = Math.max(q.g, nextG);
      let dG = Math.max(0, effG[j] - q.g);
      // Heals and shields scale with total lane uses (healUseShare / shieldUseShare) beyond fight-only g(U).
      const useGain = Math.max(0, effUses[j] - q.uses);
      if (useGain > 0 && q.uses > 0) {
        let laneShare = 0;
        for (let ni = 0; ni < q.prog.nodes.length; ni++) {
          const blk = q.prog.nodes[ni].block;
          if (blk === "def.heal" && healShareK > laneShare) laneShare = healShareK;
          else if (blk === "def.shield" && shieldShareK > laneShare) laneShare = shieldShareK;
        }
        if (laneShare > 0) {
          const curLane = Math.max(q.g, q.uses * laneShare);
          const nextLane = Math.max(effG[j], effUses[j] * laneShare);
          const laneDelta = (nextLane - curLane) * (q.g / Math.max(1e-9, curLane));
          if (laneDelta > dG) dG = laneDelta;
        }
      }
      deltaG[j] = dG;
    }
    for (let ci = 0; ci < contribs.length; ci++) {
      const c = contribs[ci];
      const denom = rawAdded[c.target];
      if (denom <= 0 || deltaG[c.target] <= 0) continue;
      const extraG = (deltaG[c.target] * c.addedUses) / denom;
      const credits = C * extraG * passes[c.target].perUse * c.share;
      if (credits > 0) {
        total += credits;
        if (detailed) {
          const line = {
            program: c.booster >= 0 ? passes[c.booster].prog.id : "",
            path: c.path,
            block: c.block,
            term: c.term,
            credits,
          };
          if (c.booster >= 0) progPrices[c.booster].lines.push(line);
          lines.push(line);
        }
      }
    }
  }

  // Dodgeable deliveries made to land by the build's own control.
  const landedBack = scratchLandedBack;
  for (let i = 0; i < nPass; i++) landedBack[i] = 0;
  if (hasLosses && hasControls) {
    const controlSynergyK = k("controlSynergy");
    let totalLockUses = 0;
    for (let j = 0; j < nPass; j++) {
      const ctrls = passes[j].controls;
      if (ctrls.length === 0) continue;
      let wSum = 0;
      for (let ci = 0; ci < ctrls.length; ci++) wSum += ctrls[ci].weight;
      totalLockUses += effG[j] * wSum;
    }
    for (let i = 0; i < nPass; i++) {
      const p = passes[i];
      if (effG[i] <= 0 || p.losses.length === 0) continue;
      // Fast single-gate path (common case: all losses share one delivery gate).
      const losses = p.losses;
      const firstGate = losses[0].gate;
      let singleGate = true;
      for (let li = 1; li < losses.length; li++) {
        if (losses[li].gate !== firstGate) {
          singleGate = false;
          break;
        }
      }
      const applyGate = (gate: number, gateUnits: number, gateDmgUnits: number): void => {
        let lockUses = totalLockUses;
        if (p.controls.length > 0 && p.prog.nodes[gate].block !== "wld.zone") {
          for (let ci = 0; ci < p.controls.length; ci++) {
            if (p.controls[ci].gate === gate) lockUses -= effG[i] * p.controls[ci].weight;
          }
        }
        if (lockUses <= 0) return;
        const coverage = Math.min(1, lockUses / effG[i]);
        landedBack[i] += gateDmgUnits * effG[i] * coverage * controlSynergyK;
        const credits = C * gateUnits * effG[i] * coverage * controlSynergyK;
        if (credits > 0) {
          total += credits;
          if (detailed) {
            const node = p.prog.nodes[gate];
            const line = { program: p.prog.id, path: node.path, block: node.block, term: "control synergy: dodgeable delivery made to land", credits };
            progPrices[i].lines.push(line);
            lines.push(line);
          }
        }
      };
      if (singleGate) {
        let u = 0;
        let d = 0;
        for (let li = 0; li < losses.length; li++) {
          u += losses[li].units;
          if (losses[li].damage) d += losses[li].units;
        }
        applyGate(firstGate, u, d);
      } else {
        const byGate: Record<number, number> = {};
        const damageByGate: Record<number, number> = {};
        for (let li = 0; li < losses.length; li++) {
          const l = losses[li];
          byGate[l.gate] = (byGate[l.gate] ?? 0) + l.units;
          if (l.damage) damageByGate[l.gate] = (damageByGate[l.gate] ?? 0) + l.units;
        }
        for (const gateKey of Object.keys(byGate)) {
          const gate = Number(gateKey);
          applyGate(gate, byGate[gate], damageByGate[gate] ?? 0);
        }
      }
    }
  }

  // Control guarantees and control chains.
  {
    let damagePerMinute = 0;
    let heldPerMinute = 0;
    for (let i = 0; i < nPass; i++) {
      const p = passes[i];
      damagePerMinute += effG[i] * p.damagePerUse + p.damageFlat + landedBack[i];
      heldPerMinute += effG[i] * p.holdPerUse + p.holdFlat;
    }
    if (heldPerMinute > 0) {
      const kPen = Math.min(0.6, Math.max(0, fightStats.kineticPen / 100));
      const critMul = 1 + (Math.min(100, Math.max(0, fightStats.critChance)) / 100) * Math.max(0, pc.rules.critMultiplier - 1);
      const arrive = pc.rules.mitigationBase / (pc.rules.mitigationBase + k("refTargetPlating") * (1 - kPen));
      const R = fightStats.weaponPower * fightStats.fireRate * critMul * arrive + damagePerMinute / fightSecondsPerMinute + pc.allies * k("allyFollowUp");
      const H = heldPerMinute / F;
      const guarantees = C * heldPerMinute * R * k("controlEnables");
      const chained = Math.max(0, H - k("chainFreeSeconds"));
      const chains = (C * F * k("stunPerSecond") * chained * chained) / k("chainSeconds");
      if (!detailed) {
        total += guarantees + chains;
      } else {
        for (let i = 0; i < nPass; i++) {
          const share = (effG[i] * passes[i].holdPerUse + passes[i].holdFlat) / heldPerMinute;
          if (share <= 0) continue;
          const root = passes[i].prog.nodes[0];
          for (const [term, credits] of [
            ["control guarantees: damage that lands while the target is held", guarantees * share],
            ["control chains: held seconds per fight, squared", chains * share],
          ] as [string, number][]) {
            const line = { program: passes[i].prog.id, path: root.path, block: root.block, term, credits };
            progPrices[i].lines.push(line);
            lines.push(line);
            total += credits;
          }
        }
      }
    }
  }

  // Burst surcharge.
  {
    let perFight = 0;
    for (let i = 0; i < nPass; i++) {
      const p = passes[i];
      perFight += (effG[i] * Math.max(0, p.damagePerUse) + Math.max(0, p.damageFlat) + landedBack[i]) / F;
    }
    const excess = Math.max(0, perFight - k("burstFree"));
    if (excess > 0) {
      const burst = (C * F * excess * excess) / k("burstIntegrity");
      if (!detailed) {
        total += burst;
      } else {
        for (let i = 0; i < nPass; i++) {
          const p = passes[i];
          const pm = effG[i] * Math.max(0, p.damagePerUse) + Math.max(0, p.damageFlat) + landedBack[i];
          const share = pm / F / perFight;
          if (share <= 0) continue;
          const root = p.prog.nodes[0];
          const line = { program: p.prog.id, path: root.path, block: root.block, term: "burst: Program damage per fight, squared", credits: burst * share };
          progPrices[i].lines.push(line);
          lines.push(line);
          total += burst * share;
        }
      }
    }
  }

  // Build-wide convex uptime surcharges (immune, stealth, revive, summon swarm).
  {
    let immuneTotal = 0;
    let stealthTotal = 0;
    let reviveTotal = 0;
    let summonTotal = 0;
    for (let i = 0; i < nPass; i++) {
      const p = passes[i];
      immuneTotal += (effG[i] * p.uptime.immune + p.uptimeFlat.immune) / F;
      stealthTotal += (effG[i] * p.uptime.stealth + p.uptimeFlat.stealth) / F;
      reviveTotal += (effG[i] * p.uptime.revive + p.uptimeFlat.revive) / F;
      summonTotal += (effG[i] * p.uptime.summon + p.uptimeFlat.summon) / F;
    }
    if (immuneTotal > 0 || stealthTotal > 0 || reviveTotal > 0 || summonTotal > 0) {
      const fightSecs = k("fightSeconds");
      const baseMit = pc.rules.mitigationBase;
      const ks = k("kineticShare");
      const armour =
        (baseMit + ks * Math.max(0, fightStats.plating) + (1 - ks) * Math.max(0, fightStats.firewall)) /
        (baseMit + ks * pc.rules.operative.plating + (1 - ks) * pc.rules.operative.firewall);
      const ehpScale = Math.max(1, (fightStats.integrity * armour) / 600);

      const addSurcharge = (bucket: "immune" | "stealth" | "revive" | "summon", sum: number, surcharge: number, term: string): void => {
        if (surcharge <= 0 || sum <= 0) return;
        if (!detailed) {
          total += surcharge;
          return;
        }
        for (let i = 0; i < nPass; i++) {
          const p = passes[i];
          const share = (effG[i] * p.uptime[bucket] + p.uptimeFlat[bucket]) / F / sum;
          if (share <= 0) continue;
          const root = p.prog.nodes[0];
          const line = { program: p.prog.id, path: root.path, block: root.block, term, credits: surcharge * share };
          progPrices[i].lines.push(line);
          lines.push(line);
          total += surcharge * share;
        }
      };

      const immuneExcess = Math.max(0, immuneTotal / fightSecs - 0.25);
      if (immuneExcess > 0) {
        const e2 = immuneExcess * immuneExcess;
        addSurcharge("immune", immuneTotal, C * k("immuneUptimeScale") * e2 * (1 + 4 * e2) * ehpScale, "immunity uptime surcharge");
      }
      const stealthExcess = Math.max(0, stealthTotal / fightSecs - 0.25);
      if (stealthExcess > 0) {
        const e2 = stealthExcess * stealthExcess;
        addSurcharge("stealth", stealthTotal, C * k("stealthUptimeScale") * e2 * (1 + 4 * e2), "stealth uptime surcharge");
      }
      const reviveExcess = Math.max(0, reviveTotal - 1);
      if (reviveExcess > 0) {
        const e2 = reviveExcess * reviveExcess;
        addSurcharge("revive", reviveTotal, C * k("reviveFreqScale") * e2 * (1 + 2 * reviveExcess) * ehpScale, "revive frequency surcharge");
      }
      const summonExcess = Math.max(0, summonTotal / fightSecs - 1.15);
      if (summonExcess > 0) {
        const e2 = summonExcess * summonExcess;
        addSurcharge("summon", summonTotal, C * k("summonSwarmScale") * e2 * (1 + 0.5 * summonExcess), "summon swarm surcharge");
      }
    }
  }

  // Cross-Program dmg.echo synergy.
  if (hasEchos) {
    let nonEchoPerMin = 0;
    for (let i = 0; i < nPass; i++) {
      nonEchoPerMin += effG[i] * Math.max(0, passes[i].nonEchoDmgPerUse) + Math.max(0, passes[i].nonEchoDmgFlat) + landedBack[i];
    }
    const progBurstDps = nonEchoPerMin / fightSecondsPerMinute;
    if (progBurstDps > 0) {
      const echoMul = C * progBurstDps * k("echoDelayFactor") * k("echoProgramShare");
      for (let i = 0; i < nPass; i++) {
        const p = passes[i];
        if (p.echos.length === 0) continue;
        for (let ei = 0; ei < p.echos.length; ei++) {
          const ec = p.echos[ei];
          const uses = ec.flat ? 1 : effG[i];
          const credits = echoMul * ec.window * ec.pct * ec.arrives * uses * ec.w;
          if (credits > 0) {
            total += credits;
            if (detailed) {
              const line = { program: p.prog.id, path: ec.path, block: "dmg.echo", term: "echo synergy: Program burst recorded during mark", credits };
              progPrices[i].lines.push(line);
              lines.push(line);
            }
          }
        }
      }
    }
  }

  // On-hit proc baseline.
  const procBaseK = k("procBaseValue");
  for (let i = 0; i < nPass; i++) {
    const p = passes[i];
    if (p.prog.proc <= 0 || p.hits <= 0) continue;
    const credits = C * p.prog.proc * Math.max(1, p.hits) * Math.max(1, effG[i]) * procBaseK;
    total += credits;
    if (detailed) {
      const line = { program: p.prog.id, path: "root", block: p.prog.nodes[0].block, term: "on-hit proc potential", credits };
      progPrices[i].lines.push(line);
      lines.push(line);
    }
  }

  // On-hit Daemon synergy.
  if (hasOnHitDaemon) {
    const onHitSynK = k("onHitSynergy");
    let totalProcHits = 0;
    for (let j = 0; j < nPass; j++) {
      const p = passes[j];
      if (p.prog.proc > 0 && p.hits > 0) totalProcHits += p.prog.proc * p.hits * effG[j];
    }
    for (let d = 0; d < nPass; d++) {
      const daemon = passes[d];
      const trigger = daemon.prog.trigger;
      if (trigger === null || trigger.block !== "trg.on_attack_hit" || daemon.perUse <= 0) continue;
      let procHits = totalProcHits;
      if (daemon.prog.proc > 0 && daemon.hits > 0) {
        const selfHits = daemon.prog.proc * daemon.hits * effG[d];
        const share = Math.min(1, (trigger.p.chain as number | undefined) ?? 0);
        procHits -= selfHits * (1 - share);
      }
      let fires = procHits / (trigger.p.every as number);
      let perHit = daemon.perUse;
      if (daemon.prog.maxCharges > 0) {
        fires = Math.min(fires, Math.max(0, effUses[d] - daemon.g1));
        perHit = Math.max(0, daemon.perUse - daemon.wavePerUse);
      }
      const credits = C * perHit * fires * onHitSynK;
      if (credits > 0) {
        total += credits;
        if (detailed) {
          const line = { program: daemon.prog.id, path: trigger.path, block: trigger.block, term: "on-hit synergy: triggered by Program hits", credits };
          progPrices[d].lines.push(line);
          lines.push(line);
        }
      }
    }
  }

  // Program/Daemon/DoT lifesteal synergy.
  if (hasLifesteal) {
    const baseMit = pc.rules.mitigationBase;
    const ks = k("kineticShare");
    const armour =
      (baseMit + ks * Math.max(0, fightStats.plating) + (1 - ks) * Math.max(0, fightStats.firewall)) /
      (baseMit + ks * pc.rules.operative.plating + (1 - ks) * pc.rules.operative.firewall);
    const lsFactor = C * k("lifestealProgramShare") * k("healValue") * k("lifestealCombatFactor") * armour;
    let sumDaemonDirect = 0;
    let sumProgramDirect = 0;
    let sumDot = 0;
    for (let j = 0; j < nPass; j++) {
      const q = passes[j];
      const direct = effG[j] * q.directDmgPerUse + q.directDmgFlat;
      if (q.prog.kind === "passive") sumDaemonDirect += direct;
      else sumProgramDirect += direct;
      sumDot += effG[j] * q.dotDmgPerUse + q.dotDmgFlat;
    }
    const bodyLs = Math.min(0.8, Math.max(0, fightStats.lifesteal / 100));
    if (bodyLs > 0) {
      const lr = pc.rules.lifesteal;
      const matched = lr.daemon * sumDaemonDirect + lr.program * sumProgramDirect + lr.dot * sumDot;
      const credits = lsFactor * bodyLs * matched;
      if (credits > 0) {
        total += credits;
        if (detailed) {
          lines.push({ program: "", path: "", block: "", term: "lifesteal synergy: healing from Program damage", credits });
        }
      }
    }
    for (let i = 0; i < nPass; i++) {
      const p = passes[i];
      if (p.lifesteals.length === 0) continue;
      for (let li = 0; li < p.lifesteals.length; li++) {
        const ls = p.lifesteals[li];
        let matched = 0;
        if (ls.sources.indexOf("daemon") >= 0) matched += sumDaemonDirect;
        if (ls.sources.indexOf("program") >= 0) matched += sumProgramDirect;
        if (ls.sources.indexOf("dot") >= 0) matched += sumDot;
        const credits = lsFactor * ls.pct * matched * ls.uptime;
        if (credits > 0) {
          total += credits;
          if (detailed) {
            const line = { program: p.prog.id, path: ls.path, block: "def.lifesteal", term: "lifesteal synergy: healing from Program damage", credits };
            progPrices[i].lines.push(line);
            lines.push(line);
          }
        }
      }
    }
  }

  return total;
}
