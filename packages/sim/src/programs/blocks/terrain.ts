// Wave 7 Terrain & World Object blocks: wld.wall, wld.enclosure, wld.pickup, wld.smoke, ter.brush.
// Temporary walls stop what their two blocking properties say (programs/blocking.ts) without mutating the static
// nav grid; smoke and brush integrate directly with server-side fog in systems/vision.ts.
import { cosDeg, sinDeg } from "../../math/trig.ts";
import { ownerOf, ticksOf } from "../api.ts";
import type { Stops } from "../blocking.ts";
import { STOPS_MOVE_PARAM, STOPS_SHOTS_PARAM, checkStopsSomething, stopsFactor } from "../blocking.ts";
import { claimSingleSpawn, enforceZoneCap, spawnZone, zonesOfNode } from "../objects.ts";
import type { BlockSpec } from "../types.ts";
import { childCtx } from "../types.ts";
import { aimPoint, metres, reach, scale, seconds, unitSlot } from "./common.ts";

export const wldWall: BlockSpec = {
  id: "wld.wall",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Raises a temporary wall across the cast aim for `seconds`. What it stops is bought: movement and projectiles, each for nobody, everyone or only the enemy team.",
  note: "Counterplay: leaps, blinks, portals and mob.terrain_pass cross the wall; areas, novas and cones reach over it; when `integrity` > 0 enemies can break segments with basic attacks, and stopped projectiles wear the segment they hit.",
  params: {
    range: metres(2, 16, "Cast range to the centre of the wall.", 9),
    width: metres(2, 8, "Total span of the wall perpendicular to the aim.", 4),
    seconds: seconds(1.5, 8, "Duration of the wall.", 4),
    integrity: { kind: "number", min: 0, max: 1000, def: 0, unit: "Integrity", doc: "0 = indestructible for lifetime; above 0 each pillar can be destroyed." },
    stopsMove: STOPS_MOVE_PARAM,
    stopsShots: STOPS_SHOTS_PARAM,
  },
  slots: {},
  check(n, _nodes, err) {
    checkStopsSomething(n, err);
  },
  multiplicity(n) {
    return Math.max(3, Math.ceil((n.p.width as number) / 1.1));
  },
  resolve(rt, n, c, x) {
    if (!claimSingleSpawn(rt, x, n, c)) return;
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const width = n.p.width as number;
    const ticks = ticksOf(rt, n.p.seconds as number);
    const hp = n.p.integrity as number;
    const perpX = -c.dy;
    const perpY = c.dx;
    const count = Math.max(3, Math.ceil(width / 1.1));
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 0);
    const pillarR = 0.65;
    for (let i = 0; i < count; i++) {
      const t = count === 1 ? 0 : (i / (count - 1) - 0.5) * width;
      const k = childCtx(c);
      k.x = px + perpX * t;
      k.y = py + perpY * t;
      spawnZone(rt, x, n, k, { mode: "wall", radius: pillarR, ticks, first: 0, interval: 0, followId: 0, revealRange: 0, hp, stopsMove: n.p.stopsMove as Stops, stopsShots: n.p.stopsShots as Stops });
    }
  },
  value(pr, n) {
    const width = n.p.width as number;
    const secs = n.p.seconds as number;
    const hp = n.p.integrity as number;
    const durable = hp > 0 ? 0.62 + 0.28 * (hp / (hp + 300)) : 1;
    return pr.k("wallPerSecond") * secs * (width / 4) * reach(pr, n.p.range as number) * durable * stopsFactor(pr, n);
  },
};

export const wldEnclosure: BlockSpec = {
  id: "wld.enclosure",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Raises a circular ring of temporary walls around the target point. What the ring stops is bought: movement and projectiles, each for nobody, everyone or only the enemy team.",
  note: "Counterplay: leaps, blinks, portals and mob.terrain_pass escape the ring; areas, novas and cones reach over it; when `integrity` > 0 enemies can break a pillar to walk out, and stopped projectiles wear the pillar they hit.",
  params: {
    range: metres(0, 14, "Cast range to the centre of the ring.", 8),
    radius: metres(2.5, 6, "Interior radius of the ring.", 3.5),
    seconds: seconds(1.5, 6, "Duration of the enclosure.", 3.5),
    integrity: { kind: "number", min: 0, max: 1000, def: 0, unit: "Integrity", doc: "0 = indestructible; above 0 pillars can be attacked and broken." },
    stopsMove: STOPS_MOVE_PARAM,
    stopsShots: STOPS_SHOTS_PARAM,
  },
  slots: {},
  check(n, _nodes, err) {
    checkStopsSomething(n, err);
  },
  multiplicity() {
    return 10;
  },
  resolve(rt, n, c, x) {
    if (!claimSingleSpawn(rt, x, n, c)) return;
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const radius = n.p.radius as number;
    const ticks = ticksOf(rt, n.p.seconds as number);
    const hp = n.p.integrity as number;
    const count = 10;
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 0);
    const pillarR = Math.max(0.55, (radius * 3.14159265) / count);
    for (let i = 0; i < count; i++) {
      const ang = i * 36;
      const k = childCtx(c);
      k.x = px + cosDeg(ang) * radius;
      k.y = py + sinDeg(ang) * radius;
      spawnZone(rt, x, n, k, { mode: "wall", radius: pillarR, ticks, first: 0, interval: 0, followId: 0, revealRange: 0, hp, stopsMove: n.p.stopsMove as Stops, stopsShots: n.p.stopsShots as Stops });
    }
  },
  value(pr, n) {
    const radius = n.p.radius as number;
    const secs = n.p.seconds as number;
    const hp = n.p.integrity as number;
    const durable = hp > 0 ? 0.62 + 0.28 * (hp / (hp + 300)) : 1;
    return pr.k("enclosurePerSecond") * secs * (0.7 + 0.3 * (radius / 3.5)) * reach(pr, Math.max(4, n.p.range as number)) * durable * stopsFactor(pr, n);
  },
};

export const wldPickup: BlockSpec = {
  id: "wld.pickup",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Drops a ground pickup orb; the first matching Operative to step onto it consumes it and triggers `onPickup`.",
  note: "Counterplay: visible to enemies who can zone the pickup point or contest `who: any` pickups.",
  params: {
    range: metres(0, 14, "Placement range from the caster.", 6),
    radius: metres(0.8, 2.5, "Collection radius.", 1.2),
    seconds: seconds(3, 30, "Lifetime before the pickup vanishes.", 10),
    who: { kind: "enum", values: ["self", "ally", "any"], def: "ally", doc: "Which Operatives may collect the pickup." },
  },
  slots: {
    onPickup: unitSlot("what happens to the Operative that collects the pickup", true),
  },
  resolve(rt, n, c, x) {
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 2);
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const k = childCtx(c);
    k.x = px;
    k.y = py;
    spawnZone(rt, x, n, k, {
      mode: "pickup",
      radius: n.p.radius as number,
      ticks: ticksOf(rt, n.p.seconds as number),
      first: 3,
      interval: 1,
      followId: 0,
      revealRange: 0,
      pickupWho: n.p.who as "self" | "ally" | "any",
    });
  },
  price(pr, n, env) {
    const who = n.p.who as string;
    // A pickup can be dropped at the owner's own feet and collected after 3 ticks (0.1 s), so it never heavily
    // discounts self-heals or self-buffs; longer range, larger radius, and longer lifetime add value monotonically.
    const factor = who === "any" ? 0.85 : who === "ally" ? 1.0 : 0.94;
    const rangeScale = 1 + 0.18 * ((n.p.range as number) / 14);
    const radScale = 0.96 + 0.06 * ((n.p.radius as number) / 1.2);
    const durScale = 0.95 + 0.08 * ((n.p.seconds as number) / ((n.p.seconds as number) + 6));
    return pr.slot(n, "onPickup", scale(env, factor * rangeScale * radScale * durScale));
  },
};

export const wldSmoke: BlockSpec = {
  id: "wld.smoke",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Deploys a vision-blocking smoke cloud that cuts sight lines passing through or into it.",
  note: "Counterplay: units standing inside the same cloud see each other; vis.true_sight, wld.sensor and vis.reveal pierce smoke; untargeted skillshots and areas still hit inside.",
  params: {
    range: metres(0, 16, "Placement range from the caster.", 8),
    radius: metres(2, 6, "Radius of the smoke cloud.", 3.5),
    seconds: seconds(2, 10, "Duration of the smoke cloud.", 4),
  },
  slots: {},
  resolve(rt, n, c, x) {
    if (!claimSingleSpawn(rt, x, n, c)) return;
    enforceZoneCap(rt, x.seat, x.prog.id, n.idx, 1);
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const k = childCtx(c);
    k.x = px;
    k.y = py;
    spawnZone(rt, x, n, k, {
      mode: "smoke",
      radius: n.p.radius as number,
      ticks: ticksOf(rt, n.p.seconds as number),
      first: 0,
      interval: 0,
      followId: 0,
      revealRange: 0,
    });
  },
  value(pr, n) {
    return pr.k("smokePerSecond") * (n.p.seconds as number) * ((n.p.radius as number) / 3.5) * reach(pr, Math.max(4, n.p.range as number));
  },
};

export const terBrush: BlockSpec = {
  id: "ter.brush",
  axis: "ter",
  tier: 2,
  category: "action",
  status: "done",
  aim: "point",
  summary: "Grows a temporary patch of cover brush that hides any unit standing inside it from outside vision.",
  note: "Counterplay: stepping into the brush reveals everyone inside; vis.true_sight, wld.sensor and vis.reveal see inside; capped at `maxActive` patches.",
  params: {
    range: metres(1, 14, "Placement range from the caster.", 8),
    radius: metres(1.5, 4, "Radius of the cover brush patch.", 2.5),
    seconds: seconds(10, 60, "Lifetime of the brush patch.", 25),
    maxActive: { kind: "number", min: 1, max: 3, integer: true, def: 2, unit: "patches", doc: "Maximum active brush patches from this Program." },
  },
  slots: {},
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || !claimSingleSpawn(rt, x, n, c)) return;
    const live = zonesOfNode(rt, x.seat, x.prog.id, n.idx);
    for (let i = 0; i + (n.p.maxActive as number) <= live.length; i++) live[i].removed = true;
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const k = childCtx(c);
    k.x = px;
    k.y = py;
    spawnZone(rt, x, n, k, {
      mode: "brush",
      radius: n.p.radius as number,
      ticks: ticksOf(rt, n.p.seconds as number),
      first: 0,
      interval: 0,
      followId: 0,
      revealRange: 0,
    });
  },
  value(pr, n) {
    const secs = n.p.seconds as number;
    const radius = n.p.radius as number;
    const maxActive = n.p.maxActive as number;
    return pr.k("brushBase") * (secs / (secs + 15)) * (radius / 2.5) * (1 + (maxActive - 1) * 0.45) * reach(pr, n.p.range as number);
  },
};
