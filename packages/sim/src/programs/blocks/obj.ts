// Resource/recharge boost (st.boost) and orbiting vision Sensors (wld.sensor). Used both by neutral camp buffs
// (M5) and as purchasable Program blocks in BLOCKS, with price terms and counterplay.
import { cosDeg, sinDeg } from "../../math/trig.ts";
import type { Entity } from "../../types.ts";
import { addEntity, getEntity } from "../../world/entity.ts";
import { lineClear } from "../../world/grid.ts";
import { controllable, liveUnit, ownerOf } from "../api.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec, Rt, SensorObject } from "../types.ts";
import { holdTicks, metres, seconds } from "./common.ts";

/** Stats of `st.boost`. They are shares: 0.5 is half as much again. */
const BOOST_STATS = ["resourceRegen", "recharge"];

export const stBoost: BlockSpec = {
  id: "st.boost",
  axis: "st",
  tier: 2,
  category: "effect",
  status: "done",
  helpful: true,
  sustainable: true,
  summary: "Raises Bandwidth and Energy regeneration, or the speed of every recharge source, by a share.",
  note: "Boosts from different blocks add up. `resourceRegen` multiplies Bandwidth and Energy regeneration outside the base bonus; `recharge` multiplies what every recharge source of the unit's Programs adds. Counterplay: timed boosts end on expiry and can be out-waited; `recharge` cannot exceed charge caps or bypass cast/resource limits.",
  params: {
    stat: { kind: "enum", values: BOOST_STATS, doc: "What is boosted." },
    amount: { kind: "number", min: 0.01, max: 5, unit: "share", doc: "Share added (1 = twice as fast)." },
    seconds: seconds(0.5, 600, "Duration outside an always-on part.", 5),
  },
  slots: {},
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.targetId);
    if (!t || !controllable(t)) return;
    addStatus(rt, x, n, t, "buff", { value: n.p.amount as number, stat: n.p.stat as string, ticks: holdTicks(rt, c, n.p.seconds as number) });
  },
  value(pr, n, env) {
    const amount = n.p.amount as number;
    const secs = n.p.seconds as number;
    if (n.p.stat === "resourceRegen") {
      const perSecond = pr.stats.bandwidthRegen * pr.k("bandwidthValue") + pr.stats.energyRegen * pr.k("energyValue");
      if (pr.sustained) return amount * perSecond * 60 * pr.k("resourceRegenShare");
      return amount * perSecond * secs * pr.k("buffShare");
    }
    pr.rechargeBoost(n, amount, secs, pr.sustained, env.w);
    const floor = amount * pr.k("rechargeBoostBase");
    return pr.sustained ? floor : (floor * secs * pr.k("buffShare")) / (60 * pr.k("fightShare"));
  },
};

/** Body radius of a Sensor in metres. */
const SENSOR_RADIUS = 0.4;
/** A Sensor further from its place than this is put there at once (its owner was teleported or respawned). */
const SENSOR_SNAP = 25;

export const wldSensor: BlockSpec = {
  id: "wld.sensor",
  axis: "wld",
  tier: 2,
  category: "action",
  status: "done",
  sustainable: true,
  summary: "Small flying units circle the owner as vision sources of its team; they see into cover and reveal hidden traps.",
  note: "Only in the always-on part of a passive or a toggle: the Sensors live until it ends or they are shot down. Counterplay: a Sensor is always visible when in enemy vision (never hidden by cover), can be shot down by enemy Operatives' basic attacks, and is not replaced until re-toggled or re-equipped.",
  params: {
    count: { kind: "number", min: 1, max: 4, integer: true, def: 2, unit: "sensors", doc: "Number of Sensors, spread evenly on the circle." },
    vision: metres(2, 30, "Vision radius of each Sensor."),
    distance: metres(0.5, 10, "Radius of the circle around the owner.", 4),
    integrity: { kind: "number", min: 1, max: 5000, def: 150, unit: "Integrity", doc: "Integrity of each Sensor." },
    speed: { kind: "number", min: 1, max: 40, def: 10, unit: "m/s", doc: "How fast a Sensor catches up with its place on the circle." },
    orbitSeconds: seconds(1, 120, "Time of one turn around the owner.", 6),
  },
  slots: {},
  check(n, nodes, err) {
    const parent = nodes[n.parent];
    if (!parent || (n.slot.indexOf("standing") !== 0 && n.slot.indexOf("while") !== 0)) err("wld.sensor belongs in the always-on part of a passive or a toggle");
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive || !c.hold) return;
    const count = n.p.count as number;
    const seatSensors: Entity[] = [];
    for (const existing of rt.world.entities) {
      if (existing.kind === "sensor" && !existing.removed && existing.alive && existing.obj !== null && existing.obj.type === "sensor" && existing.obj.exec.seat === x.seat) {
        seatSensors.push(existing);
      }
    }
    while (seatSensors.length + count > 8 && seatSensors.length > 0) {
      const old = seatSensors.shift()!;
      old.removed = true;
      old.alive = false;
    }
    const hz = rt.ctx.rules.tickRate;
    for (let k = 0; k < count; k++) {
      const e = addEntity(rt.world, "sensor", "sensor", x.team, o.x, o.y);
      e.radius = SENSOR_RADIUS;
      e.maxHp = n.p.integrity as number;
      e.hp = e.maxHp;
      e.vision = n.p.vision as number;
      e.detects = true;
      e.srcId = o.id;
      const sensor: SensorObject = {
        type: "sensor",
        exec: x,
        node: n.idx,
        // Whole half degrees, so that the table of math/trig.ts is read exactly.
        phase: Math.round((720 * k) / count) / 2,
        distance: n.p.distance as number,
        turn: 360 / ((n.p.orbitSeconds as number) * hz),
        speed: (n.p.speed as number) / hz,
      };
      e.obj = sensor;
      placeSensor(rt, e, sensor, o, true);
    }
  },
  value(pr, n) {
    const count = n.p.count as number;
    const vision = n.p.vision as number;
    const distance = n.p.distance as number;
    const integrity = n.p.integrity as number;
    const speed = n.p.speed as number;
    const orbit = n.p.orbitSeconds as number;
    const effCount = 1 + (count - 1) * pr.k("sensorExtraShare");
    const reach = (vision + 0.5 * distance) / 10;
    const survive = 0.5 + 1.0 * (integrity / (integrity + pr.k("sensorIntegrityRef")));
    const agility = (0.9 + 0.1 * (speed / (speed + 10))) * (0.9 + 0.1 * (6 / (6 + orbit)));
    return (effCount * reach * pr.k("sensorVisionPerMetre") + pr.k("sensorDetectBonus")) * survive * agility;
  },
};

function placeSensor(rt: Rt, e: Entity, s: SensorObject, owner: Entity, snap: boolean): void {
  const angle = s.phase + s.turn * rt.world.tick;
  const ux = cosDeg(angle);
  const uy = sinDeg(angle);
  // A Sensor stays over open ground in its owner's sight: where a wall is in the way its place moves in toward
  // the owner in quarter steps (a Sensor above a wall would see nothing, sight is traced over the wall grid).
  let reach = s.distance;
  for (let k = 0; k < 4 && !lineClear(rt.ctx.grid, rt.ctx.grid.open, owner.x, owner.y, owner.x + ux * reach, owner.y + uy * reach); k++) reach -= s.distance / 4;
  const tx = owner.x + ux * reach;
  const ty = owner.y + uy * reach;
  const dx = tx - e.x;
  const dy = ty - e.y;
  const d = Math.sqrt(dx * dx + dy * dy);
  if (snap || d <= s.speed || d > SENSOR_SNAP) {
    e.x = tx;
    e.y = ty;
  } else {
    e.x += (dx / d) * s.speed;
    e.y += (dy / d) * s.speed;
  }
  const g = rt.ctx.grid;
  e.x = Math.max(0, Math.min(g.width, e.x));
  e.y = Math.max(0, Math.min(g.height, e.y));
}

/** Sensors fly to their place around their owner; remote wards expire when their timers end. */
export function moveSensors(rt: Rt): void {
  const list = rt.world.entities;
  for (let i = 0; i < list.length; i++) {
    const e = list[i];
    if (e.removed || e.obj === null) continue;
    if (e.kind === "sensor" && e.obj.type === "sensor") {
      const owner = getEntity(rt.world, e.srcId);
      if (!owner || !owner.alive || owner.removed) {
        e.removed = true;
        e.alive = false;
        continue;
      }
      placeSensor(rt, e, e.obj, owner, false);
    } else if (e.kind === "sensor" && e.obj.type === "ward") {
      if (rt.world.tick >= e.obj.until) {
        e.removed = true;
        e.alive = false;
      }
    }
  }
}
