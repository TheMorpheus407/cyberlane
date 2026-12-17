// Delivery blocks (del.*): targeted, self, line skillshot, empowered attack, delay timer, and global.
// Area deliveries (line_area, cone, circle, nova) live in delArea.ts.
import { accepts, hitCtx, liveUnit, ownerOf, run, ticksOf } from "../api.ts";
import { spawnHoming, spawnShot } from "../objects.ts";
import { resolveScaledNodeForEntity } from "../scaling.ts";
import { addStatus } from "../status.ts";
import type { BlockSpec, CNode, PriceEnv, Pricer } from "../types.ts";
import { childCtx } from "../types.ts";
import { AFFECTS, ALLY_ONLY, ENEMY_ONLY, SIDE, deliver, dodgeWeight, homingSpeedMul, metres, placeSlot, reach, scale, seconds, softCap, touchesWaves, unitSlot } from "./common.ts";

export { delCircle, delCone, delLineArea, delNova } from "./delArea.ts";

export const delSelf: BlockSpec = {
  id: "del.self",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  sustainable: true,
  summary: "Affects the owner. Helpful effects need no delivery to land on the owner; this block is for chosen drawbacks.",
  note: "Inside del.self a hostile effect lands on the owner (a self-slow, for example) and lowers the price.",
  params: {},
  slots: { effects: unitSlot("what happens to the owner", true) },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive) return;
    const k = hitCtx(c, o);
    k.self = true;
    run(rt, x, n, "effects", k);
  },
  price(pr, n, env) {
    const baseW = env.w > 0 ? env.w : env.fire;
    const baseWFull = env.wFull > 0 ? env.wFull : env.fire;
    const baseN = env.n > 0 ? env.n : env.fire;
    return pr.slot(n, "effects", { ...env, w: baseW, wFull: baseWFull, n: baseN, self: true, pve: 0, siege: 0 });
  },
};

export const delTargetEnemy: BlockSpec = {
  id: "del.target_enemy",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  aim: "enemy",
  summary: "Unit-targeted on an enemy. Cannot be dodged by walking once the cast resolves.",
  note: "Range is checked when the command is applied, centre to edge. With a wind-up the target only has to be alive at the end. A speed above 0 sends a homing shot that is lost only if its target dies.",
  params: {
    range: metres(1, 30, "Cast range, from the owner's centre to the target's edge."),
    speed: { kind: "number", min: 0, max: 80, def: 0, unit: "m/s", doc: "0 = the effect lands at once; above 0 a homing shot carries it." },
    side: ENEMY_ONLY,
    affects: AFFECTS,
  },
  slots: { effects: unitSlot("what happens to the target", true) },
  check(n, _nodes, err) {
    const speed = n.p.speed as number;
    if (speed > 0 && speed < 5) err('"speed" must be 0 (instant) or at least 5 m/s');
  },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.aimId);
    if (!t || !accepts(x, n, t)) return;
    if ((n.p.speed as number) > 0) spawnHoming(rt, x, n, c, t, n.p.speed as number);
    else run(rt, x, n, "effects", hitCtx(c, t));
  },
  price(pr, n, env) {
    const windup = 1 / (1 + pr.k("targetedWindup") * env.cast);
    const speedMul = homingSpeedMul(pr, n.p.speed as number);
    const e = deliver(pr, n, env, reach(pr, n.p.range as number) * windup * speedMul * pr.k("targetedPremium"), 1, 1, 1, n.p.range as number);
    e.pve /= Math.max(1, pr.k("targetedPremium"));
    return pr.slot(n, "effects", e);
  },
};

export const delTargetAlly: BlockSpec = {
  id: "del.target_ally",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  aim: "ally",
  summary: "Unit-targeted on an ally; the owner counts as an ally unless `includeSelf` is off.",
  note: "A cast without a target lands on the owner if `includeSelf` is on.",
  params: {
    range: metres(1, 30, "Cast range, centre to edge."),
    includeSelf: { kind: "bool", def: true, doc: "The owner may be the target." },
    side: ALLY_ONLY,
    affects: { kind: "set", values: ["operative", "drone"], def: ["operative"], doc: "Allied unit classes that can be targeted." },
  },
  slots: { effects: unitSlot("what happens to the ally", true) },
  resolve(rt, n, c, x) {
    const t = liveUnit(rt, c.aimId);
    if (!t || !accepts(x, n, t)) return;
    if (t.id === x.ownerId && !n.p.includeSelf) return;
    run(rt, x, n, "effects", hitCtx(c, t));
  },
  price(pr, n, env) {
    const f = 1 + pr.k("allyDelivery") * reach(pr, n.p.range as number);
    return pr.slot(n, "effects", deliver(pr, n, env, f, 1, 1, 1, n.p.range as number));
  },
};

/**
 * Share of a travelling shot's range inside which a target cannot leave its path:
 * d_safe = shotSpeed * ((halfWidth + radius) / targetSpeed + reaction - windUp), clamped to the range.
 */
export function lineSafeDistance(pr: Pricer, speed: number, width: number, windUp: number, range: number): number {
  const stepOut = (width / 2 + pr.k("refTargetRadius")) / pr.k("refTargetSpeed");
  const d = speed * (stepOut + pr.reaction - windUp);
  return Math.max(0, Math.min(range, d));
}

function hitUnits(_pr: Pricer, _line: CNode): number {
  // Invariant (Target classes): adding or changing target classes in `affects` never lowers an effect's price.
  return 1;
}

/** A fractional hit capacity weights the last hit by its share of the wave. */
function falloffHits(count: number, falloff: number): number {
  const whole = Math.floor(count);
  let total = 0;
  let hit = 1;
  for (let i = 0; i < whole; i++) {
    total += hit;
    hit *= falloff;
  }
  return total + (count - whole) * hit;
}

export const delLine: BlockSpec = {
  id: "del.line",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  aim: "point",
  summary: "Line skillshot: a travelling shot with width, speed and range. The base delivery; everything else costs extra.",
  note: "Walls stop it. Without a hit rule it stops at the first unit it affects. A range up to 300 m covers map-wide shots; in the fog a shot is seen only once it enters the other team's vision.",
  params: {
    range: metres(1, 300, "Distance the shot travels."),
    width: metres(0.2, 6, "Width of the shot."),
    speed: { kind: "number", min: 5, max: 80, unit: "m/s", doc: "Speed of the shot." },
    side: SIDE,
    affects: AFFECTS,
  },
  slots: {
    hit: { accepts: ["hit"], many: false, target: "none", doc: "hit.first (default), hit.pierce, hit.return, hit.bounce or hit.stick" },
    onHit: unitSlot("what happens to each unit hit"),
    onEnd: placeSlot("what happens where the shot ends (at its range, at a wall, or at the unit that stopped it)"),
  },
  check(n, nodes, err) {
    if (n.kids.onHit.length + n.kids.onEnd.length === 0) err("a shot needs something in onHit or onEnd");
    if (n.kids.hit.length > 0 && nodes[n.kids.hit[0]].block === "hit.stick" && n.kids.onEnd.length === 0) {
      err("hit.stick needs an onEnd payload on its del.line");
    }
  },
  multiplicity(n, slot, nodes) {
    if (slot !== "onHit") return 1;
    const hit = n.kids.hit.length > 0 ? nodes[n.kids.hit[0]] : null;
    if (hit === null || hit.block === "hit.first" || hit.block === "hit.stick") return 1;
    if (hit.block === "hit.bounce") return 1 + (hit.p.bounces as number);
    return (hit.p.max as number) * (hit.block === "hit.return" ? 2 : 1);
  },
  resolve(rt, n, c, x) {
    const rawHit = n.kids.hit.length > 0 ? x.prog.nodes[n.kids.hit[0]] : null;
    const hit = rawHit !== null && rawHit.scales ? resolveScaledNodeForEntity(rawHit, ownerOf(rt, x), rt.ctx.rules.tickRate) : rawHit;
    const rule = hit === null ? "hit.first" : hit.block;
    const p = hit === null ? {} : hit.p;
    spawnShot(rt, x, n, c, {
      speed: n.p.speed as number,
      range: n.p.range as number,
      width: n.p.width as number,
      maxHits: rule === "hit.first" || rule === "hit.stick" ? 1 : rule === "hit.bounce" ? 1 + (p.bounces as number) : (p.max as number),
      falloff: rule === "hit.pierce" || rule === "hit.bounce" ? (p.falloff as number) : 1,
      returns: rule === "hit.return",
      backHits: rule === "hit.return" ? (p.max as number) : 0,
      backMul: rule === "hit.return" ? (p.factor as number) : 1,
      ...(rule === "hit.bounce" ? { bounces: p.bounces as number, bounceRange: p.bounceRange as number } : {}),
      ...(rule === "hit.stick" && hit !== null ? { stickDelay: p.delay as number, stickNode: hit.idx } : {}),
    });
  },
  price(pr, n, env) {
    const range = n.p.range as number;
    const safeRange = lineSafeDistance(pr, n.p.speed as number, n.p.width as number, env.cast, range);
    const safe = safeRange / range;
    let units = hitUnits(pr, n);
    let drones = 1;
    let through = false;
    let bounceWave = false;
    let stickFactor = 1;
    if (n.kids.hit.length > 0) {
      const hit = pr.node(n.kids.hit[0]);
      if (hit.spec.value) units = hit.spec.value(pr, hit, env);
      if (hit.block === "hit.pierce" || hit.block === "hit.return") {
        // Wider piercing shots sweep more of a marching wave, with geometric falloff on each hit.
        const widthCap = Math.min(pr.k("maxDrones"), pr.k("lineDrones") * Math.max(0.5, 0.34 + 0.42 * (n.p.width as number)));
        const count = Math.min(hit.p.max as number, widthCap);
        const f = hit.block === "hit.pierce" ? (hit.p.falloff as number) : 1;
        drones = falloffHits(count, f);
        if (hit.block === "hit.return") drones *= 1 + (hit.p.factor as number);
        through = true;
      } else if (hit.block === "hit.bounce") {
        const count = Math.min(1 + (hit.p.bounces as number), pr.k("maxDrones"));
        const f = hit.p.falloff as number;
        drones = falloffHits(count, f);
        bounceWave = true;
      } else if (hit.block === "hit.stick") {
        stickFactor = pr.k("stickAttachBonus") / (1 + (hit.p.delay as number) * pr.k("stickFuseDiscount"));
      }
    }
    const widthMul = 1 + pr.k("lineWidthBonus") * (n.p.width as number);
    const spd = n.p.speed as number;
    const speedMul = 1 + pr.k("lineSpeedBonus") * (spd / (spd + 20) - 0.35);
    // Wide/fast zero-windup line shots with large undodgeable distance (`safeRange` >= refRange) behave like
    // targeted deliveries against even a perfect dodge script while staying strictly monotonic in range.
    const safeFrac = Math.min(1, safeRange / Math.max(1, pr.k("refRange") * 1.15));
    const instantPrem = n.p.side === "ally" ? 1 : 1 + (pr.k("targetedPremium") - 1) * safeFrac * safeFrac * 0.65;
    const rBase = reach(pr, Math.min(range, pr.k("maxPricedRange"))) * widthMul * speedMul;
    const r = rBase * instantPrem;
    const hitEnv = deliver(pr, n, env, r, safe, units, drones, range);
    // Keep wave pve tied to geometric reach (`rBase`) rather than Operative `instantPrem`, and weight multi-Drone
    // shots that bypass `areaDroneHits = 1` by full lane wave cadence (run-10 h10-13 / h4-17).
    if (hitEnv.pve > 0 && instantPrem > 1) hitEnv.pve /= Math.min(r, 1.5) / Math.min(rBase, 1.5);
    const waveSpam = !pr.sustained && !pr.chargedTrigger ? 1 + Math.max(0, pr.uses - 7) * 0.08 : 1;
    const laneCadence = !pr.sustained && !pr.chargedTrigger && pr.g1 > 0 ? Math.max(1, (pr.uses * 0.56) / pr.g1) * waveSpam : 1;
    if (through && pr.k("droneValue") > 0) hitEnv.pve *= (pr.k("pierceDroneValue") / pr.k("droneValue")) * laneCadence;
    else if (bounceWave) hitEnv.pve *= 2.0 * laneCadence;
    const end = ((1 + dodgeWeight(pr, safe)) / 2) * stickFactor;
    const baseWFull = env.wFull > 0 ? env.wFull : env.fire;
    const endBase = env.w > 0 ? env : { ...env, w: env.fire, wFull: baseWFull, n: env.fire };
    const endEnv: PriceEnv = {
      ...scale(endBase, r * end),
      wFull: baseWFull * r,
      rel: env.rel * safe,
      gate: safe < 1 && env.gate < 0 ? n.idx : env.gate,
      pve: env.pve * Math.min(r, 1.5),
      siege: env.siege,
      maxRange: Math.min(env.maxRange, range),
    };
    return pr.slot(n, "onHit", hitEnv) + pr.slot(n, "onEnd", endEnv);
  },
};

export const delAttack: BlockSpec = {
  id: "del.attack",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  summary: "Empowers the next basic attacks: their effects ride on the attack and land with it.",
  note: "The attack stays a basic attack: it homes, it triggers on-hit Daemons at full strength, and it needs a target in attack range. Attacks by the owner on its own Drones carry nothing.",
  params: {
    count: { kind: "number", min: 1, max: 5, integer: true, def: 1, unit: "", doc: "Attacks that are empowered." },
    window: seconds(1, 15, "Time within which the attacks must be launched.", 5),
    side: ENEMY_ONLY,
    affects: { kind: "set", values: ["operative", "drone", "neutral", "structure"], def: ["operative", "drone", "neutral", "structure"], doc: "Unit classes on which the empowered attack has its effect." },
  },
  slots: { onHit: unitSlot("what happens to the unit the attack lands on", true) },
  multiplicity(n) {
    return n.p.count as number;
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive) return;
    addStatus(rt, x, n, o, "empower", { value: n.p.count as number, ticks: ticksOf(rt, n.p.window as number), c });
  },
  price(pr, n, env) {
    const count = n.p.count as number;
    const landing = pr.k("attackOnOperatives") * pr.stats.fireRate * 60;
    const wanted = Math.max(1e-9, (pr.sustained ? 1 : pr.g) * count);
    const share = softCap(wanted, landing) / wanted;
    const win = n.p.window as number;
    const winMul = 0.62 + 0.38 * (win / (win + 4));
    const r = reach(pr, pr.stats.attackRange) * pr.k("empowerFactor") * count * share * winMul;
    const e: PriceEnv = deliver(pr, n, env, r, 1, 1);
    e.n = env.n * count * share;
    e.pve = touchesWaves(n) ? env.pve * count * (1 - share) : 0;
    e.siege *= count;
    return pr.slot(n, "onHit", e);
  },
};

export const delDelay: BlockSpec = {
  id: "del.delay",
  axis: "del",
  tier: 1,
  category: "delivery",
  status: "done",
  keepsAim: true,
  summary: "Timer: runs its children after a delay, and again on an interval for a finite number of repetitions.",
  note: "The repetition count is fixed when the node runs: all repetitions are scheduled at once with the captured definition. `repeat` 0 runs nothing. The place and the aim are those of the moment the timer was set.",
  params: {
    seconds: seconds(0.1, 10, "Delay before the first run."),
    repeat: { kind: "number", min: 0, max: 20, integer: true, def: 1, unit: "", doc: "How many times the children run." },
    interval: seconds(0.1, 10, "Time between two runs.", 1),
  },
  slots: {
    then: { accepts: ["delivery", "action", "effect", "condition"], many: true, required: true, target: "inherit", doc: "what runs when the timer fires" },
  },
  multiplicity(n) {
    return n.p.repeat as number;
  },
  resolve(rt, n, c, x) {
    const repeat = n.p.repeat as number;
    for (let i = 0; i < repeat; i++) {
      run(rt, x, n, "then", c, ticksOf(rt, (n.p.seconds as number) + i * (n.p.interval as number)));
    }
  },
  price(pr, n, env) {
    const repeat = n.p.repeat as number;
    const secs = n.p.seconds as number;
    const delayMul = 1 / (1 + pr.k("delayDiscount") * secs);
    return pr.slot(n, "then", { ...scale(env, repeat * delayMul), cast: env.cast + secs });
  },
};

export const delGlobal: BlockSpec = {
  id: "del.global",
  axis: "del",
  tier: 2,
  category: "delivery",
  status: "done",
  summary: "Reaches every unit of the named classes on the map, wherever it is.",
  note: "With `requiresVision` only units the owner's team sees at that moment are reached.",
  params: {
    requiresVision: { kind: "bool", def: false, doc: "Only units the owner's team currently sees." },
    side: SIDE,
    affects: { kind: "set", values: ["operative", "drone", "neutral", "structure"], def: ["operative"], doc: "Unit classes reached." },
  },
  slots: { effects: unitSlot("what happens to each unit reached", true) },
  multiplicity() {
    return 16;
  },
  resolve(rt, n, c, x) {
    const needVision = n.p.requiresVision as boolean;
    const k = childCtx(c);
    k.targetId = 0;
    for (const e of rt.world.entities) {
      if (!accepts(x, n, e)) continue;
      if (needVision && e.team !== x.team && (e.seenBy & (1 << x.team)) === 0) continue;
      run(rt, x, n, "effects", hitCtx(k, e));
    }
  },
  price(pr, n, env) {
    const windup = 1 / (1 + pr.k("targetedWindup") * env.cast);
    const vision = n.p.requiresVision ? pr.k("globalNeedsVision") : 1;
    const e = deliver(pr, n, env, pr.k("globalReach") * windup * vision * pr.k("targetedPremium"), 1, Math.min(pr.k("globalTargets"), pr.foes), pr.k("maxDrones") * 2);
    e.pve /= Math.max(1, pr.k("targetedPremium"));
    return pr.slot(n, "effects", e);
  },
};
