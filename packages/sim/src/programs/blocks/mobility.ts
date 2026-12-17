// Wave 6 Mobility blocks: mob.grapple, mob.return, mob.swap, mob.terrain_pass, mob.carry_ally, mob.portal.
// All six belong to the mobility axis (blocked by cc.ground) and state explicit counterplay.
import { CC_GROUND, CC_ROOT, DISP_LEAP, PROT_CC_IMMUNE, PROT_STASIS, PROT_UNTARGETABLE } from "../../types.ts";
import { controllable, isMarchingWrecker, isObjectiveBoss, liveUnit, ownerOf, ticksOf } from "../api.ts";
import { displace, landingPoint, relocate } from "../move.ts";
import { enforceZoneCap, spawnShot, spawnZone } from "../objects.ts";
import { addStatus, consumeSpellShield, disabled, findStatus, removeStatuses } from "../status.ts";
import type { BlockSpec } from "../types.ts";
import { childCtx } from "../types.ts";
import { appliedSeconds, deliver, holdTicks, metres, reach, seconds, speedFactor, unitSlot } from "./common.ts";
import { lineSafeDistance } from "./del.ts";

export const mobGrapple: BlockSpec = {
  id: "mob.grapple",
  axis: "mob",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  groundMobility: true,
  summary: "Fires a grappling hook; hitting an enemy unit or a wall (when `terrain` is on) pulls the caster rapidly to the impact point.",
  note: "Counterplay: dodge the hook, block with a projectile barrier, body-block with a Drone, or root/ground/stun the caster before the hook lands.",
  params: {
    range: metres(3, 20, "Maximum hook flight distance.", 10),
    width: metres(0.3, 1.5, "Width of the hook.", 0.6),
    speed: { kind: "number", min: 18, max: 60, def: 32, unit: "m/s", doc: "Outbound speed of the hook." },
    pullSpeed: { kind: "number", min: 16, max: 50, def: 30, unit: "m/s", doc: "Speed at which the caster zips to the latch point." },
    terrain: { kind: "bool", def: true, doc: "If true, hitting a wall latches and pulls the caster to the wall." },
    side: { kind: "enum", values: ["enemy"], def: "enemy", doc: "Units the hook latches onto." },
    affects: { kind: "set", values: ["operative", "drone", "neutral"], def: ["operative", "drone", "neutral"], doc: "Unit classes the hook can latch onto." },
  },
  slots: {
    onHit: unitSlot("optional effect on the unit latched onto"),
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o) || (o.cc & (CC_ROOT | CC_GROUND)) !== 0) return;
    spawnShot(rt, x, n, c, {
      speed: n.p.speed as number,
      range: n.p.range as number,
      width: n.p.width as number,
      maxHits: 1,
      falloff: 1,
      returns: false,
      backHits: 0,
      backMul: 1,
      grapple: true,
      grappleTerrain: n.p.terrain === true,
      grapplePullSpeed: n.p.pullSpeed as number,
    });
  },
  price(pr, n, env) {
    const range = n.p.range as number;
    const speed = n.p.speed as number;
    const width = n.p.width as number;
    const pullSpeed = n.p.pullSpeed as number;
    const safe = lineSafeDistance(pr, speed, width, env.cast, range) / range;
    const terrainMul = n.p.terrain ? 1.25 : 0.85;
    const quick = speedFactor(pullSpeed, 0.7);
    const shotMul = (1 + pr.k("lineWidthBonus") * width) * (1 + pr.k("lineSpeedBonus") * (speed / (speed + 20) - 0.35));
    const mob = pr.k("mobilityPerMetre") * range * pr.k("grappleFactor") * terrainMul * quick * shotMul * (0.4 + 0.6 * safe) * env.w;
    const hitEnv = deliver(pr, n, env, reach(pr, range) * shotMul, safe, 1);
    return mob + pr.slot(n, "onHit", hitEnv);
  },
};

export const mobReturn: BlockSpec = {
  id: "mob.return",
  axis: "mob",
  tier: 2,
  category: "action",
  status: "done",
  summary: "Drops a return anchor at the caster's position; casting again (or when `seconds` expires if `auto` is on) teleports the caster back to it.",
  note: "Counterplay: visible status on the owner; enemies can camp the anchor point, ground/stun the owner, or finish them before return.",
  params: {
    seconds: seconds(1.5, 10, "Time window before the return anchor expires (or auto-returns).", 4),
    auto: { kind: "bool", def: true, doc: "If true, automatically snaps the caster back when the window ends." },
  },
  slots: {},
  resolve(rt, n, _c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || disabled(o) || (o.cc & CC_GROUND) !== 0) return;
    const key = `${x.seat}:ret:${x.prog.id}`;
    const existing = findStatus(rt, o.id, key);
    if (existing && existing.ax !== undefined && existing.ay !== undefined) {
      const [lx, ly] = landingPoint(rt, o, existing.ax, existing.ay);
      removeStatuses(rt, (s) => s === existing);
      relocate(rt, o, lx, ly, true);
      return;
    }
    const d = ticksOf(rt, n.p.seconds as number);
    addStatus(rt, x, n, o, "return_anchor", {
      value: 1,
      ticks: d,
      interval: n.p.auto === true ? d : 0,
      key,
      ax: o.x,
      ay: o.y,
    });
  },
  pulse(rt, _n, s, t) {
    if (!t.alive || disabled(t) || (t.cc & CC_GROUND) !== 0 || (t.prot & PROT_STASIS) !== 0) return;
    if (s.ax === undefined || s.ay === undefined) return;
    const [lx, ly] = landingPoint(rt, t, s.ax, s.ay);
    relocate(rt, t, lx, ly);
  },
  value(pr, n) {
    const secs = n.p.seconds as number;
    return pr.k("returnBase") + pr.k("returnPerSecond") * secs;
  },
};

export const mobSwap: BlockSpec = {
  id: "mob.swap",
  axis: "mob",
  tier: 2,
  category: "effect",
  status: "done",
  summary: "Instantly swaps the positions of the caster and the targeted unit (enemy, ally, or camp monster within its leash).",
  note: "Works on camp monsters when the caster's position is inside the camp leash, and on the marching Wrecker mech; pit Wrecker and Relay are excluded. Counterplay: spell shield, CC immunity, stasis, untargetability, or grounding the caster blocks hostile swaps.",
  params: {},
  slots: {},
  check(n, _nodes, err) {
    if (!n.hasUnit) err("mob.swap needs a target unit; put it inside del.target_enemy or del.target_ally");
  },
  resolve(rt, _n, c, x) {
    const o = ownerOf(rt, x);
    const t = liveUnit(rt, c.targetId);
    if (!o.alive || !t || !controllable(t) || t.id === o.id) return;
    // Pit boss Wrecker (campId < 0), marching Wrecker mech, and Relay (inert) are excluded; camp monsters stay inside camp leash.
    if (isObjectiveBoss(t) || isMarchingWrecker(t)) return;
    if (t.kind === "neutral") {
      const leash = rt.ctx.rules.camps.leash;
      const ldx = o.x - t.homeX;
      const ldy = o.y - t.homeY;
      if (ldx * ldx + ldy * ldy > leash * leash) return;
    }
    if (disabled(o) || (o.cc & CC_GROUND) !== 0 || (o.prot & PROT_STASIS) !== 0) return;
    if (t.team !== x.team) {
      if ((t.prot & (PROT_STASIS | PROT_CC_IMMUNE | PROT_UNTARGETABLE)) !== 0) return;
      if (consumeSpellShield(rt, t, x)) return;
    }
    const ox = o.x;
    const oy = o.y;
    const tx = t.x;
    const ty = t.y;
    const [olx, oly] = landingPoint(rt, o, tx, ty);
    const [tlx, tly] = landingPoint(rt, t, ox, oy);
    relocate(rt, o, olx, oly, true);
    relocate(rt, t, tlx, tly);
  },
  value(pr) {
    return pr.k("swapBase");
  },
};

export const mobTerrainPass: BlockSpec = {
  id: "mob.terrain_pass",
  axis: "mob",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Allows the unit to walk directly through walls and other unit bodies for a duration.",
  note: "Counterplay: unit remains visible, targetable, slowable and killable; if the effect ends while inside a wall, the unit snaps cleanly to the nearest open ground.",
  params: {
    seconds: seconds(1, 10, "Duration of terrain phasing.", 3),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "terrain_pass", { value: 1, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    if (pr.sustained) return pr.k("terrainPassSustained");
    return pr.k("terrainPassBase") + pr.k("terrainPassPerSecond") * appliedSeconds(pr, n.p.seconds as number, env);
  },
};

export const mobCarryAlly: BlockSpec = {
  id: "mob.carry_ally",
  axis: "mob",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  summary: "Pulls a targeted allied Operative straight over walls and units to the caster's position.",
  note: "Counterplay: silence, stun or ground the rescuer before cast, or punish both units at the rescuer's position.",
  params: {
    speed: { kind: "number", min: 15, max: 60, def: 32, unit: "m/s", doc: "Travel speed of the pulled ally." },
  },
  slots: {},
  check(n, nodes, err) {
    if (!n.hasUnit) {
      err("mob.carry_ally needs a target ally; put it inside del.target_ally");
      return;
    }
    // Where del.self holds it or a trigger runs it, its unit is the owner (a helpful effect a trigger runs is the
    // owner's): pulling the owner to itself does nothing. Conditions and delays hand on the unit of their place.
    let cur = n;
    while (cur.parent >= 0) {
      const holder = nodes[cur.parent];
      if (holder.block === "del.self" || holder.spec.category === "trigger") {
        err("mob.carry_ally pulls an ally to its owner, and here its unit is the owner; put it inside del.target_ally");
        return;
      }
      const open = cur.slot.indexOf("[");
      const ss = holder.spec.slots[open < 0 ? cur.slot : cur.slot.slice(0, open)];
      if (ss === undefined || ss.target !== "inherit") return;
      cur = holder;
    }
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const t = liveUnit(rt, c.targetId);
    if (!o.alive || !t || t.id === o.id || t.team !== x.team || !controllable(t)) return;
    if ((o.cc & CC_GROUND) !== 0 || (t.cc & CC_GROUND) !== 0 || (t.prot & PROT_STASIS) !== 0) return;
    const [lx, ly] = landingPoint(rt, t, o.x, o.y);
    const dx = lx - t.x;
    const dy = ly - t.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    if (d < 0.2) return;
    displace(rt, t, dx / d, dy / d, d, n.p.speed as number, DISP_LEAP);
  },
  value(pr, n) {
    return pr.k("carryAllyBase") * speedFactor(n.p.speed as number, 0.7);
  },
};

/** Seconds between a portal pair opening and its pads carrying whoever stands on them. */
export const PORTAL_ARM_SECONDS = 0.5;

export const mobPortal: BlockSpec = {
  id: "mob.portal",
  axis: "mob",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Opens a linked pair of ground portals from the caster to a point within `range`; the pads arm after 0.5 s and then carry Operatives standing on or stepping onto them to the other end. The pads stop nothing: bodies and projectiles pass over them.",
  note: "Counterplay: visible ground rings (enemies can camp the exit), the 0.5 s before the pads arm, finite lifetime, 2 s per-unit cooldown, and grounded units cannot enter.",
  params: {
    range: metres(4, 22, "Distance to the far portal.", 12),
    radius: metres(1, 2.5, "Activation radius of each portal pad.", 1.2),
    seconds: seconds(4, 20, "Lifetime of the portal pair.", 8),
    twoWay: { kind: "bool", def: true, doc: "If true, both pads teleport to each other; if false, only entry -> exit." },
    bothTeams: { kind: "bool", def: false, doc: "If true, enemy Operatives can also step through the portal." },
  },
  slots: {},
  multiplicity() {
    return 2;
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive) return;
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 0);
    const range = n.p.range as number;
    const dx = c.ax - o.x;
    const dy = c.ay - o.y;
    const d = Math.sqrt(dx * dx + dy * dy);
    const tx = d <= range || d < 1e-6 ? c.ax : o.x + (dx / d) * range;
    const ty = d <= range || d < 1e-6 ? c.ay : o.y + (dy / d) * range;
    const [ex, ey] = landingPoint(rt, o, tx, ty);
    const ticks = ticksOf(rt, n.p.seconds as number);
    const radius = n.p.radius as number;
    const bothTeams = n.p.bothTeams === true;
    // A pad arms only after a moment: a portal is a door one stands in or steps into, and both teams see it
    // before it carries anyone, the caster included.
    const armTicks = ticksOf(rt, PORTAL_ARM_SECONDS);
    const entryCtx = childCtx(c);
    entryCtx.x = o.x;
    entryCtx.y = o.y;
    spawnZone(rt, x, n, entryCtx, {
      mode: "portal",
      radius,
      ticks,
      first: armTicks,
      interval: 1,
      followId: 0,
      revealRange: 0,
      destX: ex,
      destY: ey,
      bothTeams,
    });
    const exitCtx = childCtx(c);
    exitCtx.x = ex;
    exitCtx.y = ey;
    spawnZone(rt, x, n, exitCtx, {
      mode: "portal",
      radius,
      ticks,
      first: armTicks,
      interval: 1,
      followId: 0,
      revealRange: 0,
      ...(n.p.twoWay === true ? { destX: o.x, destY: o.y, bothTeams } : {}),
    });
  },
  value(pr, n) {
    const range = n.p.range as number;
    const secs = n.p.seconds as number;
    const radius = n.p.radius as number;
    const twoWay = n.p.twoWay === true ? 1.2 : 1;
    const teamFactor = n.p.bothTeams === true ? 0.8 : 1;
    return (
      (pr.k("portalBase") + pr.k("mobilityPerMetre") * range * pr.k("portalRangeFactor")) *
      (secs / (secs + 6)) *
      (0.85 + 0.15 * (radius / 1.2)) *
      twoWay *
      teamFactor
    );
  },
};
