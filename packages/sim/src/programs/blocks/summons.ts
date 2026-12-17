// Wave 7 Summon blocks: wld.turret, wld.pet, wld.clone.
// All summons use kind "drone" with isSummon = true (subtypes "turret", "pet", "clone") for full view/protocol compatibility.
import { cooldownTicks } from "../../content/rules.ts";
import { resolveWalls } from "../../systems/movement.ts";
import { addEntity, setupIllusion } from "../../world/entity.ts";
import { isOpen, nearestNavCell } from "../../world/grid.ts";
import { evalAmount, ownerOf, ticksOf } from "../api.ts";
import { capUntil } from "../exec.ts";
import { claimSingleSpawn, enforceSummonCap } from "../objects.ts";
import type { Amount, BlockSpec, CNode, FxCtx, Rt, SummonObject } from "../types.ts";
import { childCtx } from "../types.ts";
import { aimPoint, metres, placeSlot, reach, scale, seconds } from "./common.ts";

function clampPoint(rt: Rt, n: CNode, c: FxCtx, range: number): [number, number] {
  let [px, py] = aimPoint(n, c, range);
  const g = rt.ctx.grid;
  if (!isOpen(g, px, py)) {
    const cell = nearestNavCell(g, px, py, c.x, c.y, 12, g.open);
    if (cell !== -1) {
      const cx = cell % g.cols;
      px = (cx + 0.5) * g.cell;
      py = ((cell - cx) / g.cols + 0.5) * g.cell;
    }
  }
  return [px, py];
}

const SUMMON_SPAWNERS = new Set(["wld.decoy", "wld.clone", "wld.pet", "wld.turret", "vis.remote_view"]);

export function checkNoSummonInDeath(n: CNode, nodes: CNode[], err: (m: string) => void): void {
  const visit = (idx: number): void => {
    const node = nodes[idx];
    if (SUMMON_SPAWNERS.has(node.block)) {
      err(`${node.block} cannot stand inside onDeath`);
      return;
    }
    for (const slot of Object.keys(node.kids)) {
      for (const k of node.kids[slot]) visit(k);
    }
  };
  for (const k of n.kids.onDeath ?? []) visit(k);
}

export const wldTurret: BlockSpec = {
  id: "wld.turret",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Deploys a stationary destructible gun turret that automatically fires at enemies in range.",
  note: "Counterplay: walk outside `attackRange` or destroy the turret (`integrity`); capped at `maxActive` and expires after `seconds`.",
  params: {
    range: metres(1, 12, "Placement range from the caster.", 6),
    attackRange: metres(3, 12, "Attack range of the turret.", 7),
    integrity: { kind: "number", min: 80, max: 2000, def: 260, unit: "Integrity", doc: "Integrity of the turret." },
    amount: { kind: "amount", max: 500, def: 25, doc: "Damage dealt per turret shot (flat and scaling parts)." },
    aps: { kind: "number", min: 0.4, max: 2.5, def: 1, unit: "/s", doc: "Turret attacks per second." },
    seconds: seconds(5, 60, "Lifetime of the turret.", 20),
    maxActive: { kind: "number", min: 1, max: 3, integer: true, def: 2, unit: "turrets", doc: "Maximum active turrets from this Program." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const until = capUntil(rt, x, ticksOf(rt, n.p.seconds as number));
    if (!o.alive || until <= rt.world.tick) return;
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceSummonCap(rt, x.seat, x.prog.id, n.idx, n.p.maxActive as number);
    const [px, py] = clampPoint(rt, n, c, n.p.range as number);
    const hz = rt.ctx.rules.tickRate;
    const t = addEntity(rt.world, "drone", "turret", x.team, px, py);
    t.radius = 0.55;
    t.maxHp = n.p.integrity as number;
    t.hp = t.maxHp;
    t.speed = 0;
    t.baseSpeed = 0;
    t.lane = -1;
    t.isSummon = true;
    t.reward = 0;
    t.vision = Math.max(6, (n.p.attackRange as number) + 1);
    t.srcId = o.id;
    t.atkDamage = Math.max(1, evalAmount(rt, x, c, n.p.amount as Amount, 500));
    t.baseAtkDamage = t.atkDamage;
    t.atkType = "tech";
    t.atkRange = n.p.attackRange as number;
    t.baseAps = n.p.aps as number;
    t.atkCooldown = cooldownTicks(hz, n.p.aps as number);
    t.projSpeed = 24 / hz;
    const obj: SummonObject = { type: "summon", role: "turret", exec: x, node: n.idx, c: childCtx(c), until };
    t.obj = obj;
  },
  value(pr, n, env) {
    const dmg = pr.amount(n.p.amount as Amount, n);
    const aps = n.p.aps as number;
    const secs = n.p.seconds as number;
    const hp = n.p.integrity as number;
    const maxActive = n.p.maxActive as number;
    const atkRange = n.p.attackRange as number;
    const placeRange = n.atCast ? 0.9 + 0.1 * reach(pr, n.p.range as number) : 1;
    const durCap = pr.k("fightSeconds") * 1.4;
    const dur = secs <= durCap ? secs : durCap + (5 * (secs - durCap)) / (secs + durCap);
    const survive = 0.45 + 1.15 * (hp / (hp + pr.k("summonIntegrityRef")));
    const countScale = 1 + (maxActive - 1) * 0.6;
    pr.addUptime("summon", Math.min(secs, durCap) * countScale, env);
    const combatDps = dmg * aps * dur * pr.k("turretFactor") * reach(pr, atkRange) * placeRange * survive;
    const bodyVal = hp * pr.k("summonBodyFactor") * 0.85;
    const laneVal = dmg * aps * secs * pr.k("summonLaneFactor");
    return (combatDps + bodyVal + laneVal) * countScale;
  },
};

export const wldPet: BlockSpec = {
  id: "wld.pet",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  summary: "Summons a mobile autonomous combat unit that follows the owner and attacks nearby enemies.",
  note: "Counterplay: focus-fire or AoE the pet (`integrity`), kite outside its move speed, or outlast `seconds`; capped at `maxActive`.",
  params: {
    integrity: { kind: "number", min: 100, max: 2500, def: 350, unit: "Integrity", doc: "Integrity of the pet." },
    moveSpeed: { kind: "number", min: 3, max: 8, def: 5, unit: "m/s", doc: "Movement speed of the pet." },
    attackRange: metres(1.2, 7, "Attack range of the pet.", 2),
    amount: { kind: "amount", max: 500, def: 28, doc: "Damage per pet attack (flat and scaling parts)." },
    aps: { kind: "number", min: 0.4, max: 2.5, def: 1, unit: "/s", doc: "Pet attacks per second." },
    seconds: seconds(5, 60, "Lifetime of the pet.", 20),
    maxActive: { kind: "number", min: 1, max: 2, integer: true, def: 1, unit: "pets", doc: "Maximum active pets from this Program." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const until = capUntil(rt, x, ticksOf(rt, n.p.seconds as number));
    if (!o.alive || until <= rt.world.tick) return;
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceSummonCap(rt, x.seat, x.prog.id, n.idx, n.p.maxActive as number);
    const hz = rt.ctx.rules.tickRate;
    const p = addEntity(rt.world, "drone", "pet", x.team, o.x + c.dx * 1.1, o.y + c.dy * 1.1);
    p.radius = 0.45;
    p.maxHp = n.p.integrity as number;
    p.hp = p.maxHp;
    p.speed = (n.p.moveSpeed as number) / hz;
    p.baseSpeed = p.speed;
    p.lane = -1;
    p.isSummon = true;
    p.reward = 0;
    p.vision = 7;
    p.srcId = o.id;
    p.atkDamage = Math.max(1, evalAmount(rt, x, c, n.p.amount as Amount, 500));
    p.baseAtkDamage = p.atkDamage;
    p.atkType = "kinetic";
    p.atkRange = n.p.attackRange as number;
    p.baseAps = n.p.aps as number;
    p.atkCooldown = cooldownTicks(hz, n.p.aps as number);
    p.projSpeed = p.atkRange > 2.5 ? 20 / hz : 0;
    const obj: SummonObject = { type: "summon", role: "pet", exec: x, node: n.idx, c: childCtx(c), until };
    p.obj = obj;
    resolveWalls(rt.ctx.grid, p);
  },
  value(pr, n, env) {
    const dmg = pr.amount(n.p.amount as Amount, n);
    const aps = n.p.aps as number;
    const secs = n.p.seconds as number;
    const hp = n.p.integrity as number;
    const spd = n.p.moveSpeed as number;
    const maxActive = n.p.maxActive as number;
    const durCap = pr.k("fightSeconds") * 1.5;
    const dur = secs <= durCap ? secs : durCap + (5 * (secs - durCap)) / (secs + durCap);
    const survive = 0.5 + 1.25 * (hp / (hp + pr.k("summonIntegrityRef")));
    const mobility = 0.75 + 0.25 * (spd / 5);
    const reachVal = 0.92 + 0.22 * reach(pr, n.p.attackRange as number);
    const countScale = 1 + (maxActive - 1) * 0.65;
    pr.addUptime("summon", Math.min(secs, durCap) * countScale, env);
    const combatDps = dmg * aps * dur * pr.k("petFactor") * reachVal * survive * mobility;
    const bodyVal = hp * pr.k("summonBodyFactor");
    const laneVal = dmg * aps * secs * pr.k("summonLaneFactor");
    return (combatDps + bodyVal + laneVal) * countScale;
  },
};

export const wldClone: BlockSpec = {
  id: "wld.clone",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  summary: "Creates a fighting illusion of the owner dealing `damageShare` of owner attack damage and taking `damageTakenMul` amplified damage.",
  note: "Counterplay: takes amplified damage (`damageTakenMul`), deals reduced attack damage, expires after `seconds`, and can be identified by incoming damage taken.",
  params: {
    damageShare: { kind: "number", min: 0.1, max: 0.6, def: 0.35, unit: "share", doc: "Share of the owner's basic-attack damage dealt by the clone." },
    damageTakenMul: { kind: "number", min: 1.5, max: 3, def: 2, unit: "x", doc: "Damage multiplier taken by the clone (higher = more fragile)." },
    integrity: { kind: "number", min: 150, max: 2000, def: 400, unit: "Integrity", doc: "Maximum Integrity of the clone." },
    seconds: seconds(3, 20, "Lifetime of the clone.", 10),
  },
  slots: {
    onDeath: placeSlot("optional effect when the clone is destroyed or expires"),
  },
  check(n, nodes, err) {
    checkNoSummonInDeath(n, nodes, err);
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive) return;
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceSummonCap(rt, x.seat, x.prog.id, n.idx, 1);
    const cl = addEntity(rt.world, "drone", "clone", x.team, o.x + c.dx * 1.1, o.y + c.dy * 1.1);
    cl.radius = o.radius;
    cl.maxHp = n.p.integrity as number;
    cl.hp = cl.maxHp;
    cl.speed = o.speed;
    cl.baseSpeed = o.baseSpeed;
    cl.lane = -1;
    cl.isSummon = true;
    cl.reward = 0;
    cl.vision = 7;
    cl.srcId = o.id;
    cl.atkDamage = Math.max(1, o.atkDamage * (n.p.damageShare as number));
    cl.baseAtkDamage = cl.atkDamage;
    cl.atkType = o.atkType;
    cl.atkRange = o.atkRange;
    cl.baseAps = o.baseAps;
    cl.atkCooldown = o.atkCooldown;
    cl.projSpeed = o.projSpeed;
    const obj: SummonObject = {
      type: "summon",
      role: "clone",
      exec: x,
      node: n.idx,
      c: childCtx(c),
      until: capUntil(rt, x, ticksOf(rt, n.p.seconds as number)),
      damageTakenMul: n.p.damageTakenMul as number,
    };
    cl.obj = obj;
    if (obj.until <= rt.world.tick) {
      cl.alive = false;
      cl.removed = true;
      return;
    }
    setupIllusion(rt.world, o, cl, obj);
    resolveWalls(rt.ctx.grid, cl);
  },
  price(pr, n, env) {
    const share = n.p.damageShare as number;
    const mul = n.p.damageTakenMul as number;
    const secs = n.p.seconds as number;
    const hp = n.p.integrity as number;
    const effHp = hp / mul;
    const durCap = pr.k("fightSeconds") * 1.3;
    const dur = secs <= durCap ? secs : durCap + (4 * (secs - durCap)) / (secs + durCap);
    const survive = 0.45 + 1.2 * (effHp / (effHp + pr.k("summonIntegrityRef")));
    const dps = pr.stats.weaponPower * pr.stats.fireRate * share;
    pr.addUptime("summon", Math.min(secs, durCap), env);
    const body = (pr.k("cloneBase") + effHp * pr.k("summonBodyFactor") * 0.8 + dps * dur * pr.k("petFactor") * survive + dps * secs * pr.k("summonLaneFactor") * 0.6) * env.w;
    return body + pr.slot(n, "onDeath", scale(env, pr.k("decoyDeathShare")));
  },
};
