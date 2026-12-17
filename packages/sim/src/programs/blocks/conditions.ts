// Wave 4 Condition blocks: cnd.target_status, cnd.facing, cnd.isolation, cnd.line_of_sight, cnd.distance, cnd.terrain.
// All six evaluate synchronously at resolution time and branch into `then` or `else`.
import type { Entity } from "../../types.ts";
import { CC_ROOT, CC_STUN } from "../../types.ts";
import { lineClear } from "../../world/grid.ts";
import { liveUnit, ownerOf, run, unitsInCircle } from "../api.ts";
import type { BlockSpec, Rt, SlotSpec } from "../types.ts";
import { CC_VULNERABLE } from "../types.ts";
import { branchEnv, metres } from "./common.ts";

const BRANCH_SLOTS: Record<string, SlotSpec> = {
  then: { accepts: ["delivery", "action", "effect", "condition"], many: true, target: "inherit", doc: "runs if the condition holds" },
  else: { accepts: ["delivery", "action", "effect", "condition"], many: true, target: "inherit", doc: "runs if the condition does not hold" },
};

const HOSTILE_STATUS = new Set(["slow", "debuff", "dot", "tether", "echo", "stick", "reveal", "heal_reduction", "vulnerable"]);
const CC_LIVE_KINDS = new Set([
  "slow",
  "stun",
  "root",
  "airborne",
  "silence",
  "taunt",
  "fear",
  "charm",
  "blind",
  "disarm",
  "sleep",
  "suppress",
  "ground",
  "tether",
  "polymorph",
  "break",
  "time_stop",
]);

function hasStatusKind(rt: Rt, t: Entity, kind: string): boolean {
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === t.id && s.kind === kind && rt.world.tick < s.until) return true;
  }
  return false;
}

function hasLiveCc(rt: Rt, t: Entity): boolean {
  if ((t.cc & ~CC_VULNERABLE) !== 0) return true;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === t.id && rt.world.tick < s.until && CC_LIVE_KINDS.has(s.kind)) return true;
  }
  return false;
}

function hasAnyDebuff(rt: Rt, t: Entity): boolean {
  if (t.cc !== 0 || t.healCut > 0) return true;
  const list = rt.world.statuses;
  for (let i = 0; i < list.length; i++) {
    const s = list[i];
    if (s.targetId === t.id && rt.world.tick < s.until && (HOSTILE_STATUS.has(s.kind) || CC_LIVE_KINDS.has(s.kind))) return true;
  }
  return false;
}

const STATUS_WEIGHT: Record<string, number> = {
  any_debuff: 1.2,
  cc: 1.0,
  slow: 0.9,
  dot: 0.85,
  root: 0.75,
  vulnerable: 0.75,
  heal_reduction: 0.75,
  stun: 0.7,
  shield: 0.65,
};

export const cndTargetStatus: BlockSpec = {
  id: "cnd.target_status",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` if the target currently carries the named status category, else `else`.",
  note: "Counterplay: cleanse or wait out the status before engaging. Checks live flags and statuses at resolution time.",
  params: {
    status: {
      kind: "enum",
      values: ["cc", "slow", "stun", "root", "dot", "shield", "vulnerable", "heal_reduction", "any_debuff"],
      def: "cc",
      doc: "Status category to test on the target.",
    },
  },
  slots: BRANCH_SLOTS,
  check(n, _nodes, err) {
    if (!n.hasUnit) err("cnd.target_status needs a target unit; put it inside a delivery or trigger");
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    const st = n.p.status as string;
    let holds = false;
    if (st === "cc") holds = hasLiveCc(rt, t);
    else if (st === "slow") holds = hasStatusKind(rt, t, "slow") || t.speed < t.baseSpeed - 1e-6;
    else if (st === "stun") holds = (t.cc & CC_STUN) !== 0 || hasStatusKind(rt, t, "stun") || hasStatusKind(rt, t, "time_stop");
    else if (st === "root") holds = (t.cc & CC_ROOT) !== 0 || hasStatusKind(rt, t, "root");
    else if (st === "dot") holds = hasStatusKind(rt, t, "dot");
    else if (st === "shield") holds = t.shield > 0 || hasStatusKind(rt, t, "shield");
    else if (st === "vulnerable") holds = (t.cc & CC_VULNERABLE) !== 0 || hasStatusKind(rt, t, "vulnerable");
    else if (st === "heal_reduction") holds = t.healCut > 0 || hasStatusKind(rt, t, "heal_reduction");
    else holds = hasAnyDebuff(rt, t);
    run(rt, x, n, holds ? "then" : "else", c);
  },
  price(pr, n, env) {
    const st = n.p.status as string;
    const w = STATUS_WEIGHT[st] ?? 1;
    const p = Math.min(0.9, pr.k("cndStatusShare") * w);
    return (
      pr.slot(n, "then", branchEnv(pr, env, p, `cnd.target_status:${st}:then`)) +
      pr.slot(n, "else", branchEnv(pr, env, 1 - p, `cnd.target_status:${st}:else`))
    );
  },
};

const FACING_WEIGHT: Record<string, number> = { behind: 0.45, front: 0.55, facing_caster: 0.4 };

export const cndFacing: BlockSpec = {
  id: "cnd.facing",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` when the target's facing matches `relation` relative to the caster/origin (`behind`, `front`, `facing_caster`), else `else`.",
  note: "Counterplay: turn toward a backstab attacker or turn away from a gaze effect. Units update facing on movement, attacks and casts.",
  params: {
    relation: { kind: "enum", values: ["behind", "front", "facing_caster"], def: "behind", doc: "Required orientation of the target." },
  },
  slots: BRANCH_SLOTS,
  check(n, _nodes, err) {
    if (!n.hasUnit) err("cnd.facing needs a target unit; put it inside a delivery or trigger");
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    const o = ownerOf(rt, x);
    let vx = t.x - c.sx;
    let vy = t.y - c.sy;
    if (vx * vx + vy * vy < 1e-8) {
      vx = t.x - o.x;
      vy = t.y - o.y;
    }
    const d = Math.sqrt(vx * vx + vy * vy);
    let holds = false;
    if (d > 1e-6) {
      const dot = (vx / d) * t.facingX + (vy / d) * t.facingY;
      const rel = n.p.relation as string;
      // Vector caster->target aligns with target facing when attacking from behind (dot > 0).
      if (rel === "behind") holds = dot > 0.35;
      else if (rel === "front") holds = dot < -0.35;
      else holds = dot < -0.5;
    }
    run(rt, x, n, holds ? "then" : "else", c);
  },
  price(pr, n, env) {
    const rel = n.p.relation as string;
    const p = Math.min(0.85, pr.k("cndFacingShare") * (FACING_WEIGHT[rel] ?? 0.5));
    return (
      pr.slot(n, "then", branchEnv(pr, env, p, `cnd.facing:${rel}:then`)) +
      pr.slot(n, "else", branchEnv(pr, env, 1 - p, `cnd.facing:${rel}:else`))
    );
  },
};

export const cndIsolation: BlockSpec = {
  id: "cnd.isolation",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` when the target has no living allied Operative or Drone within `radius`, else `else`.",
  note: "Counterplay: fight near allied Drones or teammates to break isolation.",
  params: {
    radius: metres(2, 12, "Distance within which no ally of the target may stand.", 5),
  },
  slots: BRANCH_SLOTS,
  check(n, _nodes, err) {
    if (!n.hasUnit) err("cnd.isolation needs a target unit; put it inside a delivery or trigger");
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    const near = unitsInCircle(rt, t.x, t.y, n.p.radius as number);
    let isolated = true;
    for (let i = 0; i < near.length; i++) {
      const u = near[i];
      if (u.id === t.id || u.team !== t.team) continue;
      if (u.kind === "operative" || u.kind === "drone") {
        isolated = false;
        break;
      }
    }
    run(rt, x, n, isolated ? "then" : "else", c);
  },
  price(pr, n, env) {
    const r = n.p.radius as number;
    const ref = pr.k("cndIsolationRef");
    // Smaller radius is easier to satisfy (cheaper counterplay), larger radius is harder.
    const p = Math.min(0.9, ref / (r + ref));
    return (
      pr.slot(n, "then", branchEnv(pr, env, p, "cnd.isolation:then")) +
      pr.slot(n, "else", branchEnv(pr, env, 1 - p, "cnd.isolation:else"))
    );
  },
};

export const cndLineOfSight: BlockSpec = {
  id: "cnd.line_of_sight",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` if a straight line from the caster or origin to the target is clear of walls, else `else`.",
  note: "Counterplay: break line of sight behind a wall. Units do not block line of sight (spec v3 section 7).",
  params: {
    from: { kind: "enum", values: ["caster", "origin"], def: "caster", doc: "Point from which line of sight is checked." },
  },
  slots: BRANCH_SLOTS,
  check(n, _nodes, err) {
    if (!n.hasUnit) err("cnd.line_of_sight needs a target unit; put it inside a delivery or trigger");
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    const o = ownerOf(rt, x);
    const ax = n.p.from === "origin" ? c.sx : o.x;
    const ay = n.p.from === "origin" ? c.sy : o.y;
    const clear = lineClear(rt.ctx.grid, rt.ctx.grid.open, ax, ay, t.x, t.y);
    run(rt, x, n, clear ? "then" : "else", c);
  },
  price(pr, n, env) {
    const p = Math.min(0.95, pr.k("cndLosShare"));
    return (
      pr.slot(n, "then", branchEnv(pr, env, p, "cnd.line_of_sight:then")) +
      pr.slot(n, "else", branchEnv(pr, env, 1 - p, "cnd.line_of_sight:else"))
    );
  },
};

export const cndDistance: BlockSpec = {
  id: "cnd.distance",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` if the target's distance from the caster or origin is below or above a threshold, else `else`.",
  note: "Counterplay: close the gap against sweet-spot long-range bonuses or kite out of point-blank bonuses.",
  params: {
    from: { kind: "enum", values: ["caster", "origin"], def: "caster", doc: "Reference point for the distance check." },
    below: { kind: "number", min: 1, max: 30, optional: true, unit: "m", doc: "True if distance is at or below this." },
    above: { kind: "number", min: 1, max: 30, optional: true, unit: "m", doc: "True if distance is at or above this." },
  },
  slots: BRANCH_SLOTS,
  check(n, _nodes, err) {
    if ((n.p.below === undefined) === (n.p.above === undefined)) err('give exactly one of "below" and "above"');
    if (!n.hasUnit) err("cnd.distance needs a target unit; put it inside a delivery or trigger");
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t) return;
    const o = ownerOf(rt, x);
    const ax = n.p.from === "origin" ? c.sx : o.x;
    const ay = n.p.from === "origin" ? c.sy : o.y;
    const d = Math.sqrt((t.x - ax) * (t.x - ax) + (t.y - ay) * (t.y - ay));
    const holds = n.p.below !== undefined ? d <= (n.p.below as number) : d >= (n.p.above as number);
    run(rt, x, n, holds ? "then" : "else", c);
  },
  price(pr, n, env) {
    const ref = pr.k("cndDistanceRef");
    const floor = pr.k("conditionFloor");
    let pThen: number;
    let pElse: number;
    let key: string;
    if (n.p.below !== undefined) {
      const below = n.p.below as number;
      // Anti-tautology: inside a delivery whose max range is <= below, distance <= below always holds.
      pThen = below >= env.maxRange ? 1 : floor + (1 - floor) * (below / (below + ref * 0.5));
      pElse = Math.max(floor, 1 - pThen);
      key = `cnd.distance:${n.p.from}:below`;
    } else {
      const above = n.p.above as number;
      pThen = floor + (1 - floor) * (ref / (above + ref));
      // Anti-tautology: inside a delivery whose max range is < above, the else branch always holds.
      pElse = above > env.maxRange ? 1 : Math.max(floor, 1 - pThen);
      key = `cnd.distance:${n.p.from}:above`;
    }
    return (
      pr.slot(n, "then", branchEnv(pr, env, pThen, `${key}:then`)) +
      pr.slot(n, "else", branchEnv(pr, env, pElse, `${key}:else`))
    );
  },
};

export const cndTerrain: BlockSpec = {
  id: "cnd.terrain",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` if the target or owner stands inside cover or within `radius` of a wall, else `else`.",
  note: "Counterplay: fight in open lanes away from walls or step out of cover.",
  params: {
    who: { kind: "enum", values: ["target", "self"], def: "target", doc: "Whose position is tested." },
    near: { kind: "enum", values: ["wall", "cover"], def: "wall", doc: "Terrain feature to test for." },
    radius: metres(0.5, 4, "Search radius around the unit when testing near a wall.", 1.5),
  },
  slots: BRANCH_SLOTS,
  check(n, _nodes, err) {
    if (n.p.who === "target" && !n.hasUnit) err('"who: target" needs a unit; put cnd.terrain inside a delivery or trigger, or use "who: self"');
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const u = n.p.who === "self" ? ownerOf(rt, x) : liveUnit(rt, c.targetId);
    if (!u || !u.alive) return;
    let holds = false;
    if (n.p.near === "cover") {
      holds = u.coverId >= 0;
    } else {
      const g = rt.ctx.grid;
      const r = (n.p.radius as number) + u.radius;
      const r2 = r * r;
      const cx0 = Math.max(0, Math.floor((u.x - r) / g.cell));
      const cx1 = Math.min(g.cols - 1, Math.floor((u.x + r) / g.cell));
      const cy0 = Math.max(0, Math.floor((u.y - r) / g.cell));
      const cy1 = Math.min(g.rows - 1, Math.floor((u.y + r) / g.cell));
      outer: for (let cy = cy0; cy <= cy1; cy++) {
        for (let cx = cx0; cx <= cx1; cx++) {
          if (g.open[cy * g.cols + cx] === 1) continue;
          const nx = Math.max(cx * g.cell, Math.min((cx + 1) * g.cell, u.x));
          const ny = Math.max(cy * g.cell, Math.min((cy + 1) * g.cell, u.y));
          const dx = u.x - nx;
          const dy = u.y - ny;
          if (dx * dx + dy * dy <= r2) {
            holds = true;
            break outer;
          }
        }
      }
    }
    run(rt, x, n, holds ? "then" : "else", c);
  },
  price(pr, n, env) {
    const near = n.p.near as string;
    const p =
      near === "cover"
        ? pr.k("cnd.state.inCover")
        : Math.min(0.85, pr.k("cndWallBase") * ((n.p.radius as number) / ((n.p.radius as number) + 1.5)));
    const key = `cnd.terrain:${n.p.who}:${near}`;
    return (
      pr.slot(n, "then", branchEnv(pr, env, p, `${key}:then`)) +
      pr.slot(n, "else", branchEnv(pr, env, 1 - p, `${key}:else`))
    );
  },
};
