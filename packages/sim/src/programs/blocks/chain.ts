// Chaining delivery (del.chain): hits the primary target and jumps up to `jumps` times to the nearest unhit unit
// within `jumpRange`, multiplying child amounts by `falloff` on each jump.
import { emitAttackArc } from "../../systems/events.ts";
import type { Entity } from "../../types.ts";
import { seenByTeam } from "../../world/entity.ts";
import { accepts, hitCtx, liveUnit, ownerOf, run, ticksOf, unitsInCircle } from "../api.ts";
import { consumeSpellShield } from "../status.ts";
import type { BlockSpec, PriceEnv } from "../types.ts";
import { AFFECTS, SIDE, affectsFactor, metres, seconds, touchesStructures, touchesWaves, unitSlot } from "./common.ts";

/** Geometric sum of falloff^1 + ... + falloff^jumps, discounting jumps beyond `cap` to a quarter. */
function jumpSum(jumps: number, falloff: number, cap: number): number {
  let sum = 0;
  let factor = 1;
  for (let i = 1; i <= jumps; i++) {
    factor *= falloff;
    sum += factor * (i <= cap ? 1 : 0.25);
  }
  return sum;
}

export const delChain: BlockSpec = {
  id: "del.chain",
  axis: "del",
  tier: 2,
  category: "delivery",
  status: "done",
  summary: "Hits the primary target and jumps up to jumps times to nearby unhit units within jumpRange, multiplying child amounts by falloff each jump.",
  note: "Needs a starting unit (inside a trigger or another delivery). Each jump picks the nearest unhit accepted unit within jumpRange of the previous unit (ties by id), so one activation hits each unit at most once.",
  params: {
    jumps: { kind: "number", min: 1, max: 10, integer: true, def: 3, unit: "jumps", doc: "Maximum jumps after the primary target (total units hit is up to 1 + jumps)." },
    jumpRange: metres(1, 14, "Maximum distance from the previous unit to the next jump target.", 5),
    falloff: { kind: "number", min: 0.1, max: 1, def: 1, unit: "", doc: "Multiplier applied to child amounts on each jump (1 = no falloff)." },
    delay: seconds(0, 0.5, "Delay between consecutive jumps.", 0),
    side: SIDE,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to each unit hit by the chain", true) },
  check(n, _nodes, err) {
    if (!n.hasUnit) err("del.chain needs a starting unit; put it inside a delivery or a trigger");
  },
  multiplicity(n) {
    return 1 + (n.p.jumps as number);
  },
  resolve(rt, n, c, x) {
    const jumps = n.p.jumps as number;
    const jumpRange = n.p.jumpRange as number;
    const falloff = n.p.falloff as number;
    const stepDelay = ticksOf(rt, n.p.delay as number);
    const visited = new Set<number>();
    const chain: Entity[] = [];
    const first = liveUnit(rt, c.targetId);
    let cx = c.x;
    let cy = c.y;
    if (first && accepts(x, n, first)) {
      if (first.team !== x.team && consumeSpellShield(rt, first, x)) return;
      visited.add(first.id);
      chain.push(first);
      cx = first.x;
      cy = first.y;
      run(rt, x, n, "effects", hitCtx(c, first));
    } else if (c.targetId !== 0) {
      visited.add(c.targetId);
    }
    let mulFactor = 1;
    for (let j = 1; j <= jumps; j++) {
      const near = unitsInCircle(rt, cx, cy, jumpRange);
      let best: (typeof near)[number] | undefined;
      let bestD2 = Infinity;
      for (let i = 0; i < near.length; i++) {
        const u = near[i];
        if (visited.has(u.id) || !accepts(x, n, u)) continue;
        if (u.team !== x.team && !seenByTeam(u, x.team)) continue;
        const dx = u.x - cx;
        const dy = u.y - cy;
        const d2 = dx * dx + dy * dy;
        if (d2 < bestD2 || (d2 === bestD2 && best !== undefined && u.id < best.id)) {
          best = u;
          bestD2 = d2;
        }
      }
      if (!best) break;
      if (best.team !== x.team && consumeSpellShield(rt, best, x)) break;
      visited.add(best.id);
      chain.push(best);
      mulFactor *= falloff;
      const k = hitCtx(c, best);
      k.sx = cx;
      k.sy = cy;
      k.mul *= mulFactor;
      cx = best.x;
      cy = best.y;
      run(rt, x, n, "effects", k, stepDelay * j);
    }
    if (chain.length > 0) emitAttackArc(rt.world, ownerOf(rt, x), chain, x.prog.id);
  },
  price(pr, n, env) {
    const jumps = n.p.jumps as number;
    const jumpRange = n.p.jumpRange as number;
    const falloff = n.p.falloff as number;
    const delayMul = 1 / (1 + pr.k("delayDiscount") * (n.p.delay as number) * Math.min(jumps, 3));
    const ally = n.p.side === "ally";
    const found = (jumpRange / (jumpRange + pr.k("chainRangeRef"))) * delayMul;
    // Primary target plus extra Operative jumps: team fights jump across enemy Operatives; duels can bounce from a
    // Drone wave onto the lane opponent.
    const opExtraRaw = ally
      ? Math.min(jumps, Math.max(0, pr.foes - 1))
      : pr.foes > 1
        ? Math.min(jumps, pr.foes - 1)
        : Math.min(1, pr.k("chainAdjacentOp") * jumps);
    const opExtraHits = opExtraRaw * found;
    const opCap = Math.max(0, pr.foes - 1);
    const opExtraWeighted =
      (ally || pr.foes > 1 ? jumpSum(Math.min(jumps, opCap), falloff, opCap) : Math.min(1, pr.k("chainAdjacentOp") * jumpSum(jumps, falloff, 3))) *
      found;
    const opAffect = ally ? 1 : affectsFactor(pr, n);
    const opHits = opAffect * (1 + opExtraHits);
    const effMul = opHits > 0 ? (1 + opExtraWeighted) / (1 + opExtraHits) : 1;
    // On waves, the chain hits the primary Drone plus up to `jumps` nearby Drones at falloff without areaDroneHits sharing.
    const waveSpam = !pr.sustained && !pr.chargedTrigger ? 1 + Math.max(0, pr.uses - 7) * 0.08 : 1;
    const laneCadence = !pr.sustained && !pr.chargedTrigger && pr.g1 > 0 ? Math.max(1, (pr.uses * 0.56) / pr.g1) * waveSpam : 1;
    const waveWeighted = touchesWaves(n) ? (1 + jumpSum(jumps, falloff, pr.k("maxDrones") - 1) * found) * 2.0 * laneCadence : 0;
    const baseW = env.w > 0 ? env.w : env.fire;
    const baseWFull = env.wFull > 0 ? env.wFull : env.fire;
    const baseN = env.n > 0 ? env.n : env.fire;
    const next: PriceEnv = {
      w: baseW * opHits,
      wFull: baseWFull * opHits,
      rel: env.rel,
      gate: env.gate,
      self: false,
      every: env.every,
      cast: env.cast,
      n: baseN * opHits,
      units: env.units * Math.max(1, opHits),
      pve: effMul > 0 ? (env.pve * waveWeighted) / effMul : 0,
      siege: touchesStructures(n) ? env.siege / Math.max(1e-6, effMul) : 0,
      fire: env.fire,
      condScale: env.condScale,
      condKeys: env.condKeys,
      maxRange: env.maxRange,
    };
    const prevMul = pr.mul;
    pr.mul = prevMul * effMul;
    const total = pr.slot(n, "effects", next);
    pr.mul = prevMul;
    return total;
  },
};
