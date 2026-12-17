// Movement blocks (mob.*). They move the owner. Mobility is priced as a defence: every use can take the owner
// out of something that would otherwise have hit (spec v3 section 8).
import { CC_ROOT, DISP_DASH, DISP_LEAP } from "../../types.ts";
import { controllable, liveUnit, ownerOf } from "../api.ts";
import { displace, landingPoint, relocate } from "../move.ts";
import { addStatus, disabled } from "../status.ts";
import type { BlockSpec, CNode, FxCtx, Rt } from "../types.ts";
import { buffUptime, holdTicks, metres, seconds, speedFactor } from "./common.ts";
import type { Entity } from "../../types.ts";

/** The point a movement block heads for: the aim of the cast at cast level, else the place of the parent event. */
function goal(rt: Rt, n: CNode, c: FxCtx, o: Entity): [number, number] {
  const toward = n.p.toward as string | undefined;
  if (toward === "target") {
    const t = liveUnit(rt, c.targetId !== 0 ? c.targetId : c.aimId);
    if (t) return [t.x, t.y];
  }
  if (n.atCast) return [c.ax, c.ay];
  return c.targetId === o.id ? [c.ax, c.ay] : [c.x, c.y];
}

export const mobDash: BlockSpec = {
  id: "mob.dash",
  axis: "mob",
  tier: 1,
  category: "action",
  status: "done",
  aim: "point",
  groundMobility: true,
  summary: "Fast move of the owner over a distance: toward the aim, toward the unit hit or targeted, or away from the aim.",
  note: "Walls stop it. Not possible while rooted or stunned. Toward a unit it ends at contact (mob.dash_to_unit of the survey is `toward: target`).",
  params: {
    distance: metres(1, 15, "Largest distance covered."),
    speed: { kind: "number", min: 10, max: 60, def: 30, unit: "m/s", doc: "Speed of the dash." },
    toward: { kind: "enum", values: ["aim", "target", "away"], def: "aim", doc: "Direction: the aim point, the unit, or straight away from the aim point." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o) || (o.cc & CC_ROOT) !== 0) return;
    const [gx, gy] = goal(rt, n, c, o);
    let dx = gx - o.x;
    let dy = gy - o.y;
    let d = Math.sqrt(dx * dx + dy * dy);
    if (d < 1e-6) {
      dx = c.dx;
      dy = c.dy;
      d = 1;
    }
    let distance = n.p.distance as number;
    let towardId = 0;
    if (n.p.toward === "away") {
      dx = -dx;
      dy = -dy;
    } else if (n.p.toward === "target") {
      const t = liveUnit(rt, c.targetId !== 0 ? c.targetId : c.aimId);
      if (t) {
        distance = Math.min(distance, Math.max(0, d - t.radius - o.radius));
        towardId = t.id;
      }
    }
    displace(rt, o, dx / d, dy / d, distance, n.p.speed as number, DISP_DASH, towardId, true);
  },
  value(pr, n) {
    // A slow dash is easier to follow and to hit; above 30 m/s extra speed keeps smooth diminishing value.
    const quick = speedFactor(n.p.speed as number, pr.k("dashSlowShare"));
    // A dash that can only go to a unit, or only away from the aim, is less of an escape than one that goes anywhere.
    const free = n.p.toward === "target" ? pr.k("dashToTarget") : n.p.toward === "away" ? pr.k("dashAway") : 1;
    return pr.k("mobilityPerMetre") * (n.p.distance as number) * pr.k("dashFactor") * quick * free;
  },
};

export const mobBlink: BlockSpec = {
  id: "mob.blink",
  axis: "mob",
  tier: 1,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Instant reposition of the owner toward the aim, through walls and units.",
  note: "Lands on the furthest point of the line where an Operative may stand. Works while rooted, not while stunned. Homing shots keep following (spec v3 section 7).",
  params: { distance: metres(1, 15, "Largest distance covered.") },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o)) return;
    const [gx, gy] = goal(rt, n, c, o);
    const dx = gx - o.x;
    const dy = gy - o.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    const reach = Math.min(d, n.p.distance as number);
    if (d < 1e-6) return;
    const [lx, ly] = landingPoint(rt, o, o.x + (dx / d) * reach, o.y + (dy / d) * reach);
    relocate(rt, o, lx, ly, true);
  },
  value(pr, n) {
    return pr.k("mobilityPerMetre") * (n.p.distance as number) * pr.k("blinkFactor");
  },
};

export const mobLeap: BlockSpec = {
  id: "mob.leap",
  axis: "mob",
  tier: 1,
  category: "action",
  status: "done",
  aim: "point",
  groundMobility: true,
  summary: "Jump of the owner toward the aim, over walls and units, with a travel time.",
  note: "Lands on the furthest legal point of the line. In the air the owner cannot be pushed or pulled. Not possible while rooted or stunned.",
  params: {
    distance: metres(1, 15, "Largest distance covered."),
    speed: { kind: "number", min: 10, max: 60, def: 25, unit: "m/s", doc: "Speed of the jump." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o) || (o.cc & CC_ROOT) !== 0) return;
    const [gx, gy] = goal(rt, n, c, o);
    const dx = gx - o.x;
    const dy = gy - o.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    if (d < 1e-6) return;
    const reach = Math.min(d, n.p.distance as number);
    const [lx, ly] = landingPoint(rt, o, o.x + (dx / d) * reach, o.y + (dy / d) * reach);
    const jx = lx - o.x;
    const jy = ly - o.y;
    const jd = Math.sqrt(jx * jx + jy * jy);
    if (jd < 1e-6) return;
    displace(rt, o, jx / jd, jy / jd, jd, n.p.speed as number, DISP_LEAP, 0, true);
  },
  value(pr, n) {
    const quick = speedFactor(n.p.speed as number, pr.k("dashSlowShare"));
    return pr.k("mobilityPerMetre") * (n.p.distance as number) * pr.k("leapFactor") * quick;
  },
};

export const mobHaste: BlockSpec = {
  id: "mob.haste",
  axis: "mob",
  tier: 1,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Temporary movement speed for the unit it lands on (the owner without a delivery).",
  note: "Several hastes do not add up: the strongest one applies. A slow multiplies with it.",
  params: {
    pct: { kind: "number", min: 0.05, max: 1, unit: "share", doc: "Share of movement speed added." },
    seconds: seconds(0.5, 30, "Duration.", 3),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "haste", { value: n.p.pct as number, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const pct = n.p.pct as number;
    if (pr.holding) {
      pr.standing("moveSpeedPct", pct);
      return 0;
    }
    const secs = n.p.seconds as number;
    const flat = pr.k("hastePerSecond") * pct * secs;
    // High-uptime timed haste approaches the standing mobility Augment price (scaled with EHP), preventing
    // low-cooldown hastes from undercutting mobility Augments by an order of magnitude (run-07 h7-15).
    const up = buffUptime(pr, secs, env);
    const perUse = pr.sustained ? 1 : Math.max(1e-9, pr.g);
    const effW = Math.max(1e-9, env.w > 0 ? env.w : env.fire);
    const statVal = pr.statValue("moveSpeedPct", pct);
    const timedMob = (statVal * up * pr.k("hasteUptimeShare") * Math.max(1, effW) * env.units) / (perUse * effW);
    return Math.max(flat, timedMob);
  },
};

export const mobTeleport: BlockSpec = {
  id: "mob.teleport",
  axis: "mob",
  tier: 2,
  category: "action",
  status: "partial",
  summary: "Relocates the owner to a fixed destination. Behind a channel this is the Uplink (v2 section 14).",
  note: "Only the destination `base` (the owner's spawn point) exists. Missing: allied structures, Operatives and objects as destinations.",
  params: {
    to: { kind: "enum", values: ["base"], def: "base", doc: "Destination." },
  },
  slots: {},
  resolve(rt, _n, _c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o)) return;
    const player = rt.world.players[x.seat];
    const spawn = rt.ctx.bases[player.team].spawns[player.slot];
    relocate(rt, o, spawn.x, spawn.y);
    // Arriving in the base ends a walk order as well.
    o.order = 0;
    o.targetId = 0;
  },
  value(pr) {
    return pr.k("teleportBase");
  },
};
