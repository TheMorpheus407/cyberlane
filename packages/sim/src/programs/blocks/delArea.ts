// Area delivery blocks (del.line_area, del.cone, del.circle, del.nova).
import { cosDeg, sinDeg } from "../../math/trig.ts";
import { ownerOf, run, runOnUnits, ticksOf, unitsInCircle } from "../api.ts";
import { spawnZone } from "../objects.ts";
import type { BlockSpec, FxCtx } from "../types.ts";
import { childCtx } from "../types.ts";
import { AFFECTS, SIDE, aimPoint, areaDrones, areaEase, areaSafe, areaTargets, deliver, metres, placeSlot, reach, seconds, unitSlot } from "./common.ts";

/** Units an area is assumed to touch at most. Used only for the bound on effect resolutions per activation. */
const AREA_UNITS = 8;

function rectUnits(c: FxCtx, range: number, width: number, units: ReturnType<typeof unitsInCircle>): typeof units {
  const out: typeof units = [];
  for (const u of units) {
    const rx = u.x - c.x;
    const ry = u.y - c.y;
    const along = rx * c.dx + ry * c.dy;
    const across = Math.abs(rx * c.dy - ry * c.dx);
    if (along >= -u.radius && along <= range + u.radius && across <= width / 2 + u.radius) out.push(u);
  }
  return out;
}

export const delLineArea: BlockSpec = {
  id: "del.line_area",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  aim: "point",
  summary: "Instant rectangle from the owner along the aim. Hits everything inside at once.",
  note: "Its only warning is the wind-up of the cast. Walls do not stop it.",
  params: {
    range: metres(1, 30, "Length of the rectangle."),
    width: metres(0.5, 8, "Width of the rectangle."),
    side: SIDE,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to each unit inside", true) },
  multiplicity() {
    return AREA_UNITS;
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const extra = n.atCast && o.kind === "operative" ? Math.max(0, o.radius - rt.ctx.rules.operative.radius) : 0;
    const range = (n.p.range as number) + extra;
    const width = n.p.width as number;
    const near = unitsInCircle(rt, c.x + (c.dx * range) / 2, c.y + (c.dy * range) / 2, range / 2 + width);
    runOnUnits(rt, x, n, "effects", c, rectUnits(c, range, width, near));
  },
  price(pr, n, env) {
    const extra = n.atCast ? Math.max(0, pr.stats.radius - pr.rules.operative.radius) : 0;
    const range = (n.p.range as number) + extra;
    const width = n.p.width as number;
    const safe = areaSafe(pr, width / 2, env.cast);
    const area = range * width;
    return pr.slot(n, "effects", deliver(pr, n, env, reach(pr, range) * areaEase(pr, area), safe, areaTargets(pr, area), areaDrones(pr, area), range));
  },
};

export const delCone: BlockSpec = {
  id: "del.cone",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  aim: "point",
  summary: "Instant sector in front of the owner, given by range and opening angle.",
  note: "A unit is inside if its centre is within range plus its radius and within the angle. Angles are whole degrees.",
  params: {
    range: metres(1, 20, "Radius of the sector."),
    angle: { kind: "number", min: 10, max: 180, integer: true, unit: "degrees", doc: "Full opening angle." },
    side: SIDE,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to each unit inside", true) },
  multiplicity() {
    return AREA_UNITS;
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const extra = n.atCast && o.kind === "operative" ? Math.max(0, o.radius - rt.ctx.rules.operative.radius) : 0;
    const range = (n.p.range as number) + extra;
    const cos = cosDeg((n.p.angle as number) / 2);
    const inside = [];
    for (const u of unitsInCircle(rt, c.x, c.y, range)) {
      const rx = u.x - c.x;
      const ry = u.y - c.y;
      const d = Math.sqrt(rx * rx + ry * ry);
      if (d < 1e-6 || (rx * c.dx + ry * c.dy) / d >= cos) inside.push(u);
    }
    runOnUnits(rt, x, n, "effects", c, inside);
  },
  price(pr, n, env) {
    const extra = n.atCast ? Math.max(0, pr.stats.radius - pr.rules.operative.radius) : 0;
    const range = (n.p.range as number) + extra;
    const half = (n.p.angle as number) / 2;
    const at = (2 * range) / 3;
    const sideways = half >= 90 ? range : (at * sinDeg(half)) / Math.max(0.05, cosDeg(half));
    const exit = Math.min(sideways, range - at);
    const area = (range * range * 3.14159265 * (n.p.angle as number)) / 360;
    return pr.slot(n, "effects", deliver(pr, n, env, reach(pr, range) * areaEase(pr, area), areaSafe(pr, exit, env.cast), areaTargets(pr, area), areaDrones(pr, area), range));
  },
};

export const delCircle: BlockSpec = {
  id: "del.circle",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  aim: "point",
  summary: "Circle at a target point, instant or after a visible delay.",
  note: "With a delay the area is shown as a telegraph that both teams can see where they have vision. Below another delivery the circle lies where that delivery hit.",
  params: {
    range: metres(0, 40, "Cast range of the centre; a point further away is pulled in to the range."),
    radius: metres(0.5, 8, "Radius of the circle."),
    delay: seconds(0, 5, "Time between the cast and the hit.", 0),
    side: SIDE,
    affects: AFFECTS,
  },
  slots: {
    effects: unitSlot("what happens to each unit inside"),
    atPoint: placeSlot("what happens at the centre, once (a zone, for example)"),
  },
  check(n, _nodes, err) {
    if (n.kids.effects.length + n.kids.atPoint.length === 0) err("a circle needs something in effects or atPoint");
  },
  multiplicity(_n, slot) {
    return slot === "effects" ? AREA_UNITS : 1;
  },
  resolve(rt, n, c, x) {
    const [px, py] = aimPoint(n, c, n.p.range as number);
    const k = childCtx(c);
    k.sx = c.x;
    k.sy = c.y;
    k.x = px;
    k.y = py;
    k.targetId = 0;
    const delay = ticksOf(rt, n.p.delay as number);
    if (delay > 0) {
      spawnZone(rt, x, n, k, { mode: "telegraph", radius: n.p.radius as number, ticks: delay + 1, first: delay, interval: 0, followId: 0, revealRange: 0 });
      return;
    }
    runOnUnits(rt, x, n, "effects", k, unitsInCircle(rt, px, py, n.p.radius as number));
    run(rt, x, n, "atPoint", k);
  },
  price(pr, n, env) {
    const radius = n.p.radius as number;
    const delay = n.p.delay as number;
    const safe = areaSafe(pr, radius, env.cast + delay);
    const delayMul = 1 / (1 + pr.k("delayDiscount") * delay);
    const effRange = (n.p.range as number) + radius * 0.45;
    const instantPrem = n.p.side === "ally" ? 1 : 1 + (pr.k("targetedPremium") - 1) * safe * safe * 0.85;
    const rHit = (n.atCast ? reach(pr, effRange) : 1) * delayMul * instantPrem;
    const area = 3.14159265 * radius * radius;
    const circleMax = n.atCast ? (n.p.range as number) + radius : undefined;
    const hitEnv = deliver(pr, n, env, rHit * areaEase(pr, area), safe, areaTargets(pr, area), areaDrones(pr, area), circleMax);
    // An instant (delay 0) persistent object spawned in `atPoint` (e.g. wld.zone with first: 0) hits immediately
    // over its own radius; match rHit's effRange, instantPrem, and areaEase using max(radius, child zone radius)
    // so moving a large zone from `effects` to `atPoint` (or shrinking del.circle.radius) never discounts it (run-11).
    let childRadius = 0;
    for (const k of n.kids.atPoint ?? []) {
      const child = pr.node(k);
      if (typeof child.p.radius === "number") childRadius = Math.max(childRadius, child.p.radius);
    }
    // Keep strictly monotonic in del.circle.radius even when radius <= childRadius while preventing radius-shrinking discounts.
    const pointRadius = childRadius > 0 ? Math.max(radius, childRadius) + 0.05 * radius : radius;
    const pointSafe = areaSafe(pr, pointRadius, env.cast + delay);
    // Smoothly focus the instant-drop premium and extra radius reach onto near-instant zones (delay -> 0)
    // so telegraphed zones (delay >= 0.4 s) keep honest telegraph pricing while instant 4.5 m drops pay full price.
    const inst = 1 / (1 + 5 * delay);
    const pointInstantPrem = n.p.side === "ally" ? 1 : 1 + (pr.k("targetedPremium") - 1) * pointSafe * pointSafe * 0.85 * inst;
    const pointEffRange = (n.p.range as number) + pointRadius * 0.45 * inst;
    const rPoint = (n.atCast ? reach(pr, pointEffRange) : 1) * delayMul * pointInstantPrem;
    const pointArea = 3.14159265 * pointRadius * pointRadius;
    const pointEnv = deliver(pr, n, env, rPoint * areaEase(pr, pointArea), Math.max(pointSafe, 0.72), 1, 1, circleMax);
    return pr.slot(n, "effects", hitEnv) + pr.slot(n, "atPoint", pointEnv);
  },
};

export const delNova: BlockSpec = {
  id: "del.nova",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  summary: "Area around the owner, or around the place of the parent event (an explosion where a shot hit).",
  params: {
    radius: metres(0.5, 12, "Radius of the area."),
    side: SIDE,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to each unit inside", true) },
  multiplicity() {
    return AREA_UNITS;
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const extra = n.atCast && o.kind === "operative" ? Math.max(0, o.radius - rt.ctx.rules.operative.radius) : 0;
    const k = childCtx(c);
    k.targetId = 0;
    runOnUnits(rt, x, n, "effects", k, unitsInCircle(rt, c.x, c.y, (n.p.radius as number) + extra));
  },
  price(pr, n, env) {
    const extra = n.atCast ? Math.max(0, pr.stats.radius - pr.rules.operative.radius) : 0;
    const radius = (n.p.radius as number) + extra;
    const safe = n.atCast ? areaSafe(pr, radius / 2, env.cast) : 1;
    const r = (n.atCast ? reach(pr, radius * pr.k("novaReach")) : 1) * areaEase(pr, 3.14159265 * radius * radius);
    const area = 3.14159265 * radius * radius;
    return pr.slot(n, "effects", deliver(pr, n, env, r, safe, areaTargets(pr, area), areaDrones(pr, area), n.atCast ? radius : undefined));
  },
};
