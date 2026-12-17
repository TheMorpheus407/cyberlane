// Unified post-use Program sell lock (invariant: The lock).
// Tracks dependent Augments per locked Program, validates strict AST-preserving monotonic upgrades,
// and computes per-Program and per-Augment lock expiry ticks.
import type { MatchContext } from "../context.ts";
import { priceBuild } from "../pricing/price.ts";
import { AMOUNT_KEYS, BODY_SCALE_KEYS, BODY_SCALE_MAP } from "../programs/scaling.ts";
import type { Amount, CNode, CompiledProgram, Exec } from "../programs/types.ts";
import { FOREVER } from "../programs/types.ts";
import type { World } from "../types.ts";

/** Numeric parameters where a SMALLER value makes the Program strictly stronger (lower cost, faster cast/cooldown/interval). */
const INVERSE_NUMERIC_PARAMS = new Set([
  "act.active.castTime",
  "act.channel.castTime",
  "act.stage.castTime",
  "rch.time.seconds",
  "res.cost.bandwidth",
  "res.cost.energy",
  "res.cost.integrity",
  "res.cost.credits",
  "del.delay.seconds",
  "del.delay.interval",
  "del.circle.delay",
  "del.chain.delay",
  "hit.stick.delay",
  "dmg.dot.interval",
  "wld.zone.interval",
  "wld.trap.arm",
  "def.revive.delay",
  "trg.periodic.seconds",
  "trg.on_attack_hit.every",
  "trg.on_cast.every",
  "trg.on_program_hit.every",
  "vis.camouflage.detectRadius",
  "cc.pull.gap",
  "wld.clone.damageTakenMul",
  "frm.stance.tradeAmount",
  "stk.stack.threshold",
]);

const EHP_COUPLED_BLOCKS = new Set([
  "def.heal",
  "def.shield",
  "def.damage_reduction",
  "def.lifesteal",
  "def.revive",
  "def.rewind",
  "def.invulnerable",
  "def.stasis",
  "def.untargetable",
  "def.health_floor",
  "def.evasion",
]);

const ATTACK_COUPLED_BLOCKS = new Set(["trg.on_attack_hit", "del.attack", "def.empower"]);

/**
 * Set of Augment IDs whose purchased level affects `prog`'s power or synergy price.
 * Locking a used Program also locks these Augments from dropping below their snapshotted level,
 * while unrelated unlocked Augments remain freely sellable in the same atomic commit.
 */
export function dependentAugments(prog: CompiledProgram): Set<string> {
  const deps = new Set<string>();
  if (prog.maxCharges > 0) deps.add("rechargeHaste");
  for (let i = 0; i < prog.nodes.length; i++) {
    const n = prog.nodes[i];
    const amt = n.p.amount;
    if (amt && typeof amt === "object") {
      const rec = amt as Record<string, number>;
      for (let k = 0; k < BODY_SCALE_KEYS.length; k++) {
        const sk = BODY_SCALE_KEYS[k];
        if ((rec[sk] ?? 0) > 0) deps.add(BODY_SCALE_MAP[sk].augmentId);
      }
    }
    if (n.scales) {
      for (const pName of Object.keys(n.scales)) {
        const entry = n.scales[pName];
        if (!entry) continue;
        for (const sk of Object.keys(entry) as (keyof typeof BODY_SCALE_MAP)[]) {
          if ((entry[sk] ?? 0) > 0) deps.add(BODY_SCALE_MAP[sk].augmentId);
        }
      }
    }
    if (EHP_COUPLED_BLOCKS.has(n.block)) {
      deps.add("integrity");
      deps.add("plating");
      deps.add("firewall");
      deps.add("chassis");
      if (n.block === "def.heal" || n.block === "def.shield") deps.add("healPower");
    }
    if (n.block === "st.buff" && (n.p.stat === "plating" || n.p.stat === "firewall")) {
      deps.add("integrity");
      deps.add("chassis");
    }
    if (
      ATTACK_COUPLED_BLOCKS.has(n.block) ||
      (n.block === "trg.chance" && n.p.on === "attack") ||
      (n.block === "st.buff" && (n.p.stat === "weaponPower" || n.p.stat === "fireRate")) ||
      n.spec.hold !== undefined
    ) {
      deps.add("weapon");
      deps.add("fireRate");
      deps.add("critChance");
      deps.add("kineticPen");
      deps.add("attackRange");
    }
  }
  return deps;
}

function reservesStatus(kind: string): boolean {
  return kind !== "fatigue" && kind !== "portal_cd" && kind !== "stack";
}

/**
 * Latest tick until which each equipped Program id of `seat` is locked from being sold, downgraded, or swapped:
 * covers `player.usedLocks` plus any live cast, channel, borrowed copy, delayed effect, projectile, finite status,
 * summon, ward, or finite zone of that Program.
 */
export function programSellLockUntil(world: World, seat: number): Map<string, number> {
  const locks = new Map<string, number>();
  const bump = (id: string, until: number): void => {
    if (until > world.tick) locks.set(id, Math.max(locks.get(id) ?? 0, until));
  };
  const fromExec = (x: Exec, until: number): void => {
    if (x.seat !== seat) return;
    const prog = x.copySource ?? (x.granted ? undefined : x.prog);
    if (!prog || prog.innate === true) return;
    bump(prog.id, until);
  };
  const player = world.players[seat];
  if (!player) return locks;
  for (let i = 0; i < player.usedLocks.length; i++) {
    const lock = player.usedLocks[i];
    if (lock.until > world.tick) bump(lock.prog.id, lock.until);
  }
  if (player.copy && player.copy.until > world.tick && player.copy.source.innate !== true) {
    bump(player.copy.source.id, player.copy.until);
  }
  if (player.casting) {
    const prog = player.casting.copySource ?? player.casting.ps.prog;
    if (prog.innate !== true) bump(prog.id, Math.max(world.tick + 1, player.casting.endTick));
  }
  if (player.channel) {
    const prog = player.channel.exec.copySource ?? player.channel.ps.prog;
    if (prog.innate !== true) bump(prog.id, Math.max(world.tick + 1, player.channel.endTick));
  }
  for (let i = 0; i < world.fxQueue.length; i++) {
    if (!world.fxQueue[i].exec.standing) fromExec(world.fxQueue[i].exec, world.tick + 1);
  }
  for (let i = 0; i < world.fxDelayed.length; i++) {
    fromExec(world.fxDelayed[i].exec, Math.max(world.tick + 1, world.fxDelayed[i].due));
  }
  for (let i = 0; i < world.statuses.length; i++) {
    const s = world.statuses[i];
    if (s.until < FOREVER && s.until > world.tick && reservesStatus(s.kind)) fromExec(s.exec, s.until);
  }
  for (let i = 0; i < world.entities.length; i++) {
    const e = world.entities[i];
    if (e.removed || !e.alive || e.obj === null) continue;
    const o = e.obj;
    if (o.type === "shot") fromExec(o.exec, world.tick + 1);
    else if (o.type === "homing" || o.type === "summon" || o.type === "ward") fromExec(o.exec, Math.max(world.tick + 1, o.until));
    else if (o.type === "zone" && o.until < FOREVER) fromExec(o.exec, Math.max(world.tick + 1, o.until));
  }
  return locks;
}

/**
 * Per-Augment lock state derived from active `usedLocks`: maps each locked Augment ID to the minimum level
 * it must retain and the tick until which that lock lasts (plus the owning Program's name).
 */
export function lockedAugmentFloors(world: World, seat: number): Map<string, { minLevel: number; until: number; programName: string }> {
  const out = new Map<string, { minLevel: number; until: number; programName: string }>();
  const player = world.players[seat];
  if (!player) return out;
  for (let i = 0; i < player.usedLocks.length; i++) {
    const lock = player.usedLocks[i];
    if (lock.until <= world.tick || lock.prog.innate === true) continue;
    for (const augId of Object.keys(lock.augments)) {
      const lv = lock.augments[augId] ?? 0;
      if (lv <= 0) continue;
      const prev = out.get(augId);
      if (!prev) {
        out.set(augId, { minLevel: lv, until: lock.until, programName: lock.prog.name });
      } else {
        if (lv > prev.minLevel) prev.minLevel = lv;
        if (lock.until > prev.until) {
          prev.until = lock.until;
          prev.programName = lock.prog.name;
        }
      }
    }
  }
  return out;
}

function sameSetSuperset(curVal: unknown, nextVal: unknown): boolean {
  if (!Array.isArray(curVal) || !Array.isArray(nextVal)) return false;
  for (let i = 0; i < curVal.length; i++) {
    if (nextVal.indexOf(curVal[i]) < 0) return false;
  }
  return true;
}

function amountNonDecreasing(curVal: Amount, nextVal: Amount): boolean {
  for (let i = 0; i < AMOUNT_KEYS.length; i++) {
    const k = AMOUNT_KEYS[i];
    if ((nextVal[k] ?? 0) + 1e-9 < (curVal[k] ?? 0)) return false;
  }
  return true;
}

function scalesNonDecreasing(cur: CNode, next: CNode): boolean {
  if (!cur.scales) return true;
  for (const pName of Object.keys(cur.scales)) {
    const curEntry = cur.scales[pName];
    if (!curEntry) continue;
    const nextEntry = next.scales?.[pName];
    for (const sk of Object.keys(curEntry) as (keyof typeof BODY_SCALE_MAP)[]) {
      const cv = curEntry[sk] ?? 0;
      if (cv <= 0) continue;
      const nv = nextEntry?.[sk] ?? 0;
      if (nv + 1e-9 < cv) return false;
    }
  }
  return true;
}

/**
 * Recursive AST check: `nextNode` preserves every block, slot, enum/bool/key mode, set target, scaling part,
 * and capability parameter of `curNode` without shrinking, swapping, or repurposing existing effects.
 */
function matchUpgradeNode(curNodes: readonly CNode[], ci: number, nextNodes: readonly CNode[], ni: number, inSelf: boolean): boolean {
  const c = curNodes[ci];
  const n = nextNodes[ni];
  if (c.block !== n.block) return false;
  const selfHere = inSelf || c.block === "del.self";
  for (const pName of Object.keys(c.spec.params)) {
    const ps = c.spec.params[pName];
    const cv = c.p[pName];
    const nv = n.p[pName];
    if (cv === undefined) continue;
    if (nv === undefined) return false;
    if (ps.kind === "enum" || ps.kind === "bool" || ps.kind === "key") {
      if (cv !== nv) return false;
    } else if (ps.kind === "set") {
      if (!sameSetSuperset(cv, nv)) return false;
    } else if (ps.kind === "amount") {
      if (!amountNonDecreasing(cv as Amount, nv as Amount)) return false;
    } else if (ps.kind === "number") {
      const cNum = cv as number;
      const nNum = nv as number;
      if (selfHere && c.spec.hostile) {
        // Keep chosen self-drawback magnitudes fixed while locked.
        if (Math.abs(nNum - cNum) > 1e-9) return false;
      } else if (INVERSE_NUMERIC_PARAMS.has(`${c.block}.${pName}`)) {
        if (nNum > cNum + 1e-9) return false;
      } else {
        if (nNum + 1e-9 < cNum) return false;
      }
    }
  }
  if (!scalesNonDecreasing(c, n)) return false;
  for (const slotName of Object.keys(c.spec.slots)) {
    const cKids = c.kids[slotName] ?? [];
    if (cKids.length === 0) continue;
    const nKids = n.kids[slotName] ?? [];
    if (nKids.length < cKids.length) return false;
    const ss = c.spec.slots[slotName];
    if (!ss.many) {
      if (!matchUpgradeNode(curNodes, cKids[0], nextNodes, nKids[0], selfHere)) return false;
    } else {
      // Order-preserving subsequence match: every existing child stays in place; new additive children may be appended.
      let nj = 0;
      for (let cj = 0; cj < cKids.length; cj++) {
        let matched = false;
        while (nj < nKids.length) {
          if (matchUpgradeNode(curNodes, cKids[cj], nextNodes, nKids[nj], selfHere)) {
            nj++;
            matched = true;
            break;
          }
          nj++;
        }
        if (!matched) return false;
      }
    }
  }
  return true;
}

/**
 * True iff `nextProg` is a strict in-place upgrade of locked `cur`: leaves every block, enum, mode, and numeric
 * capability unchanged or stronger AND leaves standalone value non-decreasing at `augments`.
 */
export function isLockedProgramUpgrade(ctx: MatchContext, augments: Record<string, number>, cur: CompiledProgram, nextProg: CompiledProgram): boolean {
  if (cur.key === nextProg.key) return true;
  if (cur.kind !== nextProg.kind || cur.proc > nextProg.proc + 1e-9) return false;
  if (!matchUpgradeNode(cur.nodes, 0, nextProg.nodes, 0, false)) return false;
  const curStandalone = priceBuild(ctx.pricing, augments, [cur], [], undefined, true).total;
  const nextStandalone = priceBuild(ctx.pricing, augments, [nextProg], [], undefined, true).total;
  return nextStandalone >= curStandalone;
}
