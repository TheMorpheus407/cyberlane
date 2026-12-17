// Wave 5 Stealth & Vision blocks: vis.stealth, vis.camouflage, vis.true_sight, wld.decoy, vis.disguise, vis.remote_view.
// All six enforce strict server-side fog filtering: hidden units produce zero information in enemy PlayerViews.
import { resolveWalls, steerTo } from "../../systems/movement.ts";
import { addEntity, setupIllusion } from "../../world/entity.ts";
import { isOpen, nearestNavCell } from "../../world/grid.ts";
import { controllable, liveUnit, ownerOf, ticksOf } from "../api.ts";
import { capUntil } from "../exec.ts";
import { claimSingleSpawn, enforceSummonCap } from "../objects.ts";
import { BODY_SCALE_MAP } from "../scaling.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec, BodyScaleKey, CNode, FxCtx, SummonObject, WardObject } from "../types.ts";
import { childCtx } from "../types.ts";
import { appliedSeconds, holdTicks, metres, placeSlot, reach, scale, seconds } from "./common.ts";
import { checkNoSummonInDeath } from "./summons.ts";

function clampAimPoint(n: CNode, c: FxCtx, range: number): [number, number] {
  if (!n.atCast) return [c.x, c.y];
  const dx = c.ax - c.x;
  const dy = c.ay - c.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  if (d <= range || d < 1e-6) return [c.ax, c.ay];
  return [c.x + (dx / d) * range, c.y + (dy / d) * range];
}

export const visStealth: BlockSpec = {
  id: "vis.stealth",
  axis: "vis",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Makes the unit invisible to normal enemy vision for a duration.",
  note: "Counterplay: breaks immediately on launching a basic attack or casting a Program; revealed by vis.true_sight, vis.reveal, wld.sensor, and enemy structures; still hit by untargeted skillshots and areas.",
  params: {
    seconds: seconds(0.5, 6, "Duration of full invisibility.", 2),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "stealth", { value: 1, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const secs = appliedSeconds(pr, n.p.seconds as number, env);
    pr.addUptime("stealth", secs, env);
    return pr.k("stealthBase") + pr.k("stealthPerSecond") * secs;
  },
};

export const visCamouflage: BlockSpec = {
  id: "vis.camouflage",
  axis: "vis",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Hides the unit from enemy vision beyond `detectRadius` of enemy Operatives or structures.",
  note: "Counterplay: breaks on attacking or casting; automatically spotted when within `detectRadius` of an enemy Operative or by enemy structures, vis.true_sight, wld.sensor, or vis.reveal.",
  params: {
    seconds: seconds(2, 30, "Duration of camouflage.", 8),
    detectRadius: metres(3, 10, "Distance within which enemy Operatives detect the camouflaged unit.", 6),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "camouflage", { value: n.p.detectRadius as number, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const det = n.p.detectRadius as number;
    const hideFactor = 6 / det;
    if (pr.sustained) return pr.k("camouflageSustained") * hideFactor;
    return (pr.k("camouflageBase") + pr.k("camouflagePerSecond") * appliedSeconds(pr, n.p.seconds as number, env)) * hideFactor;
  },
};

export const visTrueSight: BlockSpec = {
  id: "vis.true_sight",
  axis: "vis",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Grants true sight within `radius` for a duration, revealing stealthed, camouflaged, cover-hidden units and hidden traps.",
  note: "Finite-duration activations only (spec v3 section 6 excludes permanent cover-piercing body sight). Counterplay: disengage outside `radius` or wait out the buff.",
  params: {
    radius: metres(4, 20, "True-sight detection radius around the unit.", 10),
    seconds: seconds(1, 20, "Duration of true sight.", 5),
  },
  slots: {},
  checkProgram(n, nodes, err) {
    let maxSecs = n.p.seconds as number;
    const secScale = n.scales?.seconds;
    if (secScale) {
      for (const sk of Object.keys(secScale) as BodyScaleKey[]) {
        const c = secScale[sk];
        if (c !== undefined && c > 0) maxSecs += c * BODY_SCALE_MAP[sk].maxBuild;
      }
      maxSecs = Math.min(20, maxSecs * 1, (n.p.seconds as number) * 1.75);
    }
    let cur = n.parent;
    let slot = n.slot;
    let repeatMul = 1;
    let minDelayInterval = Infinity;
    while (cur >= 0) {
      const parent = nodes[cur];
      if ((parent.block === "act.passive" && slot.startsWith("standing")) || (parent.block === "act.toggle" && slot.startsWith("while"))) {
        err("vis.true_sight cannot stand inside a standing passive or toggle (permanent cover-piercing body sight is excluded)");
        return;
      }
      if (parent.block === "del.delay") {
        const rep = (parent.p.repeat as number | undefined) ?? 1;
        const iv = (parent.p.seconds as number | undefined) ?? 1;
        if (rep > 1) {
          repeatMul *= rep;
          if (iv < minDelayInterval) minDelayInterval = iv;
        }
      }
      if (parent.block === "trg.periodic") {
        const period = parent.p.seconds as number;
        const totalWindow = repeatMul > 1 ? Math.max(maxSecs, (repeatMul - 1) * minDelayInterval + maxSecs) : maxSecs;
        if (totalWindow >= period * 0.5) {
          err("vis.true_sight cannot sustain overlapping or near-permanent cover-piercing sight via trg.periodic (capped at < 50% of period)");
          return;
        }
      }
      slot = parent.slot;
      cur = parent.parent;
    }
    // Also reject single-Program rch.time actives whose duration meets or exceeds their recharge window.
    const root = nodes[0];
    if (root.block === "act.active" || root.block === "act.channel") {
      const chIdx = (root.kids.charges ?? [])[0];
      if (chIdx !== undefined) {
        const srcIdxs = nodes[chIdx].kids.sources ?? [];
        for (const si of srcIdxs) {
          if (nodes[si].block === "rch.time") {
            const cd = nodes[si].p.seconds as number;
            const span = repeatMul > 1 ? Math.max(maxSecs, (repeatMul - 1) * minDelayInterval + maxSecs) : maxSecs;
            if (span >= cd) {
              err("vis.true_sight duration cannot reach or exceed its own rch.time recharge (permanent cover-piercing body sight is excluded)");
              return;
            }
          }
        }
      }
    }
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "true_sight", { value: n.p.radius as number, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const scaleR = (n.p.radius as number) / 10;
    return pr.k("trueSightPerSecond") * scaleR * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const wldDecoy: BlockSpec = {
  id: "wld.decoy",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Spawns a walking holographic decoy of the owner that advances along the aim and optionally triggers `onDeath` when shattered or expired.",
  note: "Counterplay: deals no basic-attack damage, takes full damage, expires after `seconds`, and can be cleared with basic attacks or AoE.",
  params: {
    distance: metres(2, 16, "Distance the decoy walks in the aimed direction.", 8),
    seconds: seconds(1, 10, "Lifetime of the decoy.", 4),
    integrity: { kind: "number", min: 50, max: 1500, def: 200, unit: "Integrity", doc: "Integrity of the decoy before it shatters." },
  },
  slots: {
    onDeath: placeSlot("optional effect when the decoy is destroyed or expires"),
  },
  check(n, nodes, err) {
    checkNoSummonInDeath(n, nodes, err);
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || !claimSingleSpawn(rt, x, n, c)) return;
    enforceSummonCap(rt, x.seat, x.prog.id, n.idx, 2);
    const d = addEntity(rt.world, "drone", "decoy", x.team, o.x, o.y);
    d.radius = o.radius;
    d.maxHp = n.p.integrity as number;
    d.hp = d.maxHp;
    d.speed = o.speed;
    d.baseSpeed = o.baseSpeed;
    d.lane = -1;
    d.isSummon = true;
    d.reward = 0;
    d.vision = 4;
    d.srcId = o.id;
    d.atkDamage = 0;
    d.facingX = c.dx;
    d.facingY = c.dy;
    const obj: SummonObject = {
      type: "summon",
      role: "decoy",
      exec: x,
      node: n.idx,
      c: childCtx(c),
      until: capUntil(rt, x, ticksOf(rt, n.p.seconds as number)),
    };
    d.obj = obj;
    if (obj.until <= rt.world.tick) {
      d.alive = false;
      d.removed = true;
      return;
    }
    setupIllusion(rt.world, o, d, obj);
    const g = rt.ctx.grid;
    const dist = n.p.distance as number;
    const tx = Math.max(0.5, Math.min(g.width - 0.5, o.x + c.dx * dist));
    const ty = Math.max(0.5, Math.min(g.height - 0.5, o.y + c.dy * dist));
    steerTo(d, tx, ty);
    resolveWalls(g, d);
  },
  price(pr, n, env) {
    const secs = n.p.seconds as number;
    const hp = n.p.integrity as number;
    const hpFactor = 0.5 + 1.5 * (hp / (hp + 200));
    const distFactor = 0.8 + 0.2 * ((n.p.distance as number) / 8);
    const body = (pr.k("decoyBase") + pr.k("decoyPerSecond") * secs) * hpFactor * distFactor * env.w;
    const death = pr.slot(n, "onDeath", scale(env, pr.k("decoyDeathShare")));
    return body + death;
  },
};

export const visDisguise: BlockSpec = {
  id: "vis.disguise",
  axis: "vis",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Disguises the Operative to enemies as an allied Drone of the chosen type until it attacks, casts, or takes damage.",
  note: "Counterplay: breaks immediately on taking any Integrity damage, attacking, or casting; `vis.reveal` pierces the disguise; allies always see the true Operative.",
  params: {
    as: { kind: "enum", values: ["melee", "ranged", "siege"], def: "melee", doc: "Drone appearance shown to enemies." },
    seconds: seconds(2, 30, "Duration of the disguise.", 10),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || t.kind !== "operative") return;
    addStatus(rt, x, n, t, "disguise", { value: 1, stat: n.p.as as string, ticks: ticksOf(rt, n.p.seconds as number) });
  },
  value(pr, n, env) {
    return pr.k("disguiseBase") + pr.k("disguisePerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const visRemoteView: BlockSpec = {
  id: "vis.remote_view",
  axis: "vis",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Deploys a stationary destructible vision eye at the target point for a duration.",
  note: "Counterplay: visible to enemies in their vision (never hidden by cover), destructible by basic attacks (`integrity`), finite lifetime, and capped at `maxActive`. Grants normal vision (not true sight).",
  params: {
    range: metres(2, 35, "Placement range from the caster.", 12),
    vision: metres(4, 18, "Vision radius of the remote eye.", 10),
    seconds: seconds(4, 60, "Lifetime of the remote eye.", 20),
    integrity: { kind: "number", min: 50, max: 500, def: 120, unit: "Integrity", doc: "Integrity of the remote eye before enemies destroy it." },
    maxActive: { kind: "number", min: 1, max: 4, integer: true, def: 2, unit: "eyes", doc: "Maximum active eyes from this Program at once." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    let [px, py] = clampAimPoint(n, c, n.p.range as number);
    const g = rt.ctx.grid;
    if (!isOpen(g, px, py)) {
      const cell = nearestNavCell(g, px, py, c.x, c.y, 12, g.open);
      if (cell !== -1) {
        const cx = cell % g.cols;
        px = (cx + 0.5) * g.cell;
        py = ((cell - cx) / g.cols + 0.5) * g.cell;
      }
    }
    const maxActive = n.p.maxActive as number;
    const live: ReturnType<typeof addEntity>[] = [];
    const seatWards: ReturnType<typeof addEntity>[] = [];
    for (const e of rt.world.entities) {
      if (e.kind === "sensor" && !e.removed && e.alive && e.obj !== null && e.obj.type === "ward" && e.obj.exec.seat === x.seat) {
        seatWards.push(e);
        if (e.obj.exec.prog.id === x.prog.id && e.obj.node === n.idx) live.push(e);
      }
    }
    while (live.length >= maxActive) {
      const old = live.shift()!;
      old.removed = true;
      old.alive = false;
      const idx = seatWards.indexOf(old);
      if (idx >= 0) seatWards.splice(idx, 1);
    }
    while (seatWards.length >= 8) {
      const old = seatWards.shift()!;
      old.removed = true;
      old.alive = false;
    }
    const e = addEntity(rt.world, "sensor", "ward", x.team, px, py);
    e.radius = 0.35;
    e.maxHp = n.p.integrity as number;
    e.hp = e.maxHp;
    e.vision = n.p.vision as number;
    e.detects = false;
    e.srcId = o.id;
    const until = capUntil(rt, x, ticksOf(rt, n.p.seconds as number));
    const ward: WardObject = { type: "ward", exec: x, node: n.idx, until };
    e.obj = ward;
    if (until <= rt.world.tick) {
      e.alive = false;
      e.removed = true;
    }
  },
  value(pr, n) {
    const vision = n.p.vision as number;
    const secs = n.p.seconds as number;
    const maxActive = n.p.maxActive as number;
    const integrity = n.p.integrity as number;
    const range = Math.min(n.p.range as number, 24);
    const countScale = 1 + (maxActive - 1) * pr.k("sensorExtraShare");
    const survive = 0.6 + 0.4 * Math.min(2, integrity / pr.k("sensorIntegrityRef"));
    return pr.k("remoteViewPerMetre") * vision * (secs / (secs + 12)) * countScale * reach(pr, range) * survive;
  },
};
