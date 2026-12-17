// Split fire delivery (del.split): sends extra homing bolts from the owner to nearby enemy units around the hit
// target, scaling child amounts by `share`. Designed for on-hit passives; Program `proc` controls how strongly the
// extra bolts trigger other on-hit Daemons so that on-hit effects do not multiply for free.
import type { DamageInstance, Entity } from "../../types.ts";
import { CC_BREAK, PROT_STASIS, PROT_UNTARGETABLE } from "../../types.ts";
import { seenByTeam } from "../../world/entity.ts";
import { isUnit, hitCtx, liveUnit, ownerOf, run, unitsInCircle } from "../api.ts";
import { spawnHoming } from "../objects.ts";
import { resolveScaledNodeForEntity } from "../scaling.ts";
import type { BlockSpec, CNode, CompiledProgram, PriceEnv, ProgramState, Rt, RuntimeCost } from "../types.ts";
import { childCtx } from "../types.ts";
import { AFFECTS, ENEMY_ONLY, affectsFactor, homingSpeedMul, metres, touchesStructures, touchesWaves, unitSlot } from "./common.ts";

function acceptsSplit(team: number, n: CNode, u: Entity): boolean {
  if (!u.alive || u.removed || u.inert || !isUnit(u)) return false;
  if ((u.prot & (PROT_UNTARGETABLE | PROT_STASIS)) !== 0) return false;
  const enemy = u.team !== team;
  if (!enemy || !seenByTeam(u, team)) return false;
  const affects = n.p.affects as string[];
  if (affects.indexOf(u.kind) < 0) return false;
  if (u.kind === "structure" && !u.vulnerable) return false;
  return true;
}

/** Nearest accepted secondary targets within `spread` of `(ox, oy)`, excluding `primaryId`, ordered by distance then id. */
function pickSplitTargets(rt: Rt, team: number, n: CNode, ox: number, oy: number, primaryId: number): Entity[] {
  const spread = n.p.spread as number;
  const count = n.p.count as number;
  const near = unitsInCircle(rt, ox, oy, spread);
  const cand: { u: Entity; d2: number }[] = [];
  for (let i = 0; i < near.length; i++) {
    const u = near[i];
    if (u.id === primaryId || !acceptsSplit(team, n, u)) continue;
    const dx = u.x - ox;
    const dy = u.y - oy;
    cand.push({ u, d2: dx * dx + dy * dy });
  }
  cand.sort((a, b) => a.d2 - b.d2 || a.u.id - b.u.id);
  const take = Math.min(count, cand.length);
  const out: Entity[] = [];
  for (let i = 0; i < take; i++) out.push(cand[i].u);
  return out;
}

function canPaySplit(e: Entity, cost: RuntimeCost, credits: number): boolean {
  if (cost.credits > 0 && credits < cost.credits) return false;
  if (e.bw < cost.bandwidth || e.en < cost.energy) return false;
  if (cost.integrity > 0 && e.hp <= cost.integrity) return false;
  return true;
}

function collectSplitNodes(prog: CompiledProgram, ids: number[] | undefined, out: CNode[]): void {
  if (!ids) return;
  for (let i = 0; i < ids.length; i++) {
    const node = prog.nodes[ids[i]];
    if (node.block === "del.split") out.push(node);
  }
}

function addSplitFromList(attacker: Entity, target: Entity, credits: number, list: ProgramState[], out: CNode[]): void {
  for (let i = 0; i < list.length; i++) {
    const ps = list[i];
    const trig = ps.prog.trigger;
    if (trig === null) continue;
    if (trig.block === "trg.on_attack_hit") {
      if ((trig.p.affects as string[]).indexOf(target.kind) < 0) continue;
      if (ps.procAcc + 1 < 1 - 1e-9 || ps.nth + 1 < (trig.p.every as number)) continue;
    } else if (trig.block === "trg.chance" && trig.p.on === "attack") {
      if ((trig.p.affects as string[]).indexOf(target.kind) < 0) continue;
      if (ps.procAcc + (trig.p.pct as number) < 1 - 1e-9) continue;
    } else {
      continue;
    }
    if (ps.prog.maxCharges > 0 && ps.charges < 1) continue;
    if (!canPaySplit(attacker, ps.prog.cost, credits)) continue;
    collectSplitNodes(ps.prog, trig.kids.effects, out);
  }
}

/**
 * Secondary targets around `target` that will be struck by `del.split` on this basic attack launch (from ready
 * `trg.on_attack_hit` / `trg.chance` Daemons or `del.attack` empower riders). Returns undefined when no split fires.
 */
export function splitVolleyTargets(rt: Rt, attacker: Entity, target: Entity, riders: DamageInstance["riders"]): Entity[] | undefined {
  if (attacker.kind !== "operative" || attacker.seat < 0 || target.team === attacker.team) return undefined;
  const player = rt.world.players[attacker.seat];
  if (!player) return undefined;
  const nodes: CNode[] = [];
  if (riders) {
    for (let i = 0; i < riders.length; i++) {
      const r = riders[i];
      const node = r.exec.prog.nodes[r.node];
      if ((node.p.affects as string[]).indexOf(target.kind) < 0) continue;
      collectSplitNodes(r.exec.prog, node.kids.onHit, nodes);
    }
  }
  if ((attacker.cc & CC_BREAK) === 0) {
    if (player.programs.length > 0) addSplitFromList(attacker, target, player.credits, player.programs, nodes);
    if (player.granted.length > 0) addSplitFromList(attacker, target, player.credits, player.granted, nodes);
  }
  if (nodes.length === 0) return undefined;
  const seen = new Set<number>();
  const out: Entity[] = [];
  for (let i = 0; i < nodes.length; i++) {
    const nd = nodes[i].scales ? resolveScaledNodeForEntity(nodes[i], attacker, rt.ctx.rules.tickRate) : nodes[i];
    const picked = pickSplitTargets(rt, attacker.team, nd, target.x, target.y, target.id);
    for (let j = 0; j < picked.length; j++) {
      const u = picked[j];
      if (seen.has(u.id)) continue;
      seen.add(u.id);
      out.push(u);
    }
  }
  return out.length > 0 ? out : undefined;
}

export const delSplit: BlockSpec = {
  id: "del.split",
  axis: "del",
  tier: 2,
  category: "delivery",
  status: "done",
  summary: "Sends extra homing bolts from the owner to up to count other enemies within spread of the hit target, scaling child amounts by share.",
  note: "Needs a primary target unit (inside trg.on_attack_hit or another delivery). Picks the nearest other accepted units within spread of the primary target (ties by id). Set Program proc so extra bolts trigger other on-hit Daemons only in proportion.",
  params: {
    count: { kind: "number", min: 1, max: 6, integer: true, def: 2, unit: "targets", doc: "Maximum extra units reached around the primary target." },
    spread: metres(1, 12, "Maximum distance from the primary target to each extra unit.", 4),
    share: { kind: "number", min: 0.1, max: 1, def: 0.4, unit: "share", doc: "Multiplier applied to child amounts on each extra bolt." },
    speed: { kind: "number", min: 0, max: 80, def: 25, unit: "m/s", doc: "Bolt speed in metres per second; 0 lands at once." },
    side: ENEMY_ONLY,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to each extra unit hit by a bolt", true) },
  check(n, _nodes, err) {
    if (!n.hasUnit) err("del.split needs a primary target unit; put it inside a delivery or a trigger");
    const speed = n.p.speed as number;
    if (speed > 0 && speed < 5) err('"speed" must be 0 (instant) or at least 5 m/s');
  },
  multiplicity(n) {
    return n.p.count as number;
  },
  resolve(rt, n, c, x) {
    const primary = liveUnit(rt, c.targetId);
    const ox = primary ? primary.x : c.x;
    const oy = primary ? primary.y : c.y;
    const share = n.p.share as number;
    const speed = n.p.speed as number;
    const picked = pickSplitTargets(rt, x.team, n, ox, oy, c.targetId);
    const o = ownerOf(rt, x);
    const sx = o.alive ? o.x : c.sx;
    const sy = o.alive ? o.y : c.sy;
    for (let i = 0; i < picked.length; i++) {
      const u = picked[i];
      const k = childCtx(c);
      k.mul *= share;
      k.x = sx;
      k.y = sy;
      k.sx = sx;
      k.sy = sy;
      if (speed > 0) spawnHoming(rt, x, n, k, u, speed);
      else run(rt, x, n, "effects", hitCtx(k, u));
    }
  },
  price(pr, n, env) {
    const count = n.p.count as number;
    const spread = n.p.spread as number;
    const share = n.p.share as number;
    const speedMul = homingSpeedMul(pr, n.p.speed as number);
    // Longer spread finds secondary targets more reliably, with smooth diminishing returns.
    const found = spread / (spread + pr.k("splitSpreadRef"));
    // In teams, bolts hit further enemy Operatives directly; in a duel, shooting a Drone beside the enemy
    // Operative still lands split bolts on that Operative at a lane-adjacency rate.
    const opRaw = pr.foes > 1 ? Math.min(count, pr.foes - 1) : Math.min(1, pr.k("splitAdjacentOp") * count);
    const opTargets = opRaw * found * affectsFactor(pr, n) * speedMul;
    const waveSpam = !pr.sustained && !pr.chargedTrigger ? 1 + Math.max(0, pr.uses - 7) * 0.08 : 1;
    const laneCadence = !pr.sustained && !pr.chargedTrigger && pr.g1 > 0 ? Math.max(1, (pr.uses * 0.56) / pr.g1) * waveSpam : 1;
    const waveTargets = touchesWaves(n) ? count * found * speedMul * 2.0 * laneCadence : 0;
    const siegeTargets = touchesStructures(n) ? Math.min(1, count * found * 0.25) * speedMul : 0;
    const baseW = env.w > 0 ? env.w : env.fire;
    const baseWFull = env.wFull > 0 ? env.wFull : env.fire;
    const baseN = env.n > 0 ? env.n : env.fire;
    const next: PriceEnv = {
      w: baseW * opTargets,
      wFull: baseWFull * opTargets,
      rel: env.rel,
      gate: env.gate,
      self: false,
      every: env.every,
      cast: env.cast,
      n: baseN * (opTargets > 0 ? opTargets : 0),
      units: env.units * Math.max(1, opTargets),
      pve: env.pve * waveTargets,
      siege: env.siege * siegeTargets,
      fire: env.fire,
      condScale: env.condScale,
      condKeys: env.condKeys,
      maxRange: env.maxRange,
    };
    // `share` scales Amount and % Integrity children via pr.mul without discounting non-scaling CC durations.
    const prevMul = pr.mul;
    pr.mul = prevMul * share;
    const total = pr.slot(n, "effects", next);
    pr.mul = prevMul;
    return total;
  },
};
