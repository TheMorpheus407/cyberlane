// Recharge sources (spec v3 section 7): what restores charges. The survey has no ids for them; they form the
// axis `rch`. Each source turns events of the match into fill (a share of one charge) and tells the price
// function how many charges per minute it can deliver at most in play, discounted by what it demands and by how
// easily the opponent can deny it. Time demands nothing and cannot be denied, so it is the most expensive.
import type { BlockSpec, CNode, ParamSpec, Pricer } from "../types.ts";
import { RECHARGE_CLASSES, seconds } from "./common.ts";

function classes(def: string[]): ParamSpec {
  return { kind: "set", values: RECHARGE_CLASSES, def, doc: "Target classes that count." };
}

function count(doc: string): ParamSpec {
  return { kind: "number", min: 1, max: 100, integer: true, def: 1, unit: "", doc };
}

/** Availability of a set of classes: the chance that at least one of them is on offer. */
function availability(pr: Pricer, prefix: string, list: string[]): number {
  let miss = 1;
  for (const c of list) miss *= 1 - pr.k(`${prefix}.${c}`);
  return 1 - miss;
}

/** Drones of one lane that die per minute on each side: wave size over wave interval, siege Drones included. */
function dronesPerMinute(pr: Pricer): number {
  const d = pr.rules.drones;
  let perWave = 0;
  for (const part of d.wave) perWave += part.count;
  if (d.siegeEvery > 0) perWave += 1 / d.siegeEvery;
  return (perWave * 60 * pr.rules.tickRate) / d.waveInterval;
}

export const rchTime: BlockSpec = {
  id: "rch.time",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge every so many seconds. Runs always, also while dead.",
  params: { seconds: seconds(0.5, 600, "Seconds per charge.") },
  slots: {},
  gain(rt, n, ev) {
    return ev.type === "tick" ? 1 / ((n.p.seconds as number) * rt.ctx.rules.tickRate) : 0;
  },
  rate(pr, n) {
    return (60 / (n.p.seconds as number)) * pr.k("avail.time");
  },
};

export const rchHit: BlockSpec = {
  id: "rch.hit",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so many direct hits on the named classes, by basic attacks, by Programs, or both.",
  note: "Ticks of damage over time, passive Daemons and reflected damage are not hits. A hit that is fully absorbed by a shield still counts. Program hits never recharge the Program that dealt them or any other Program that recharges from Program hits, and one Program activation counts at most once per source.",
  params: {
    count: count("Hits per charge."),
    classes: classes(["enemyOperative"]),
    with: { kind: "enum", values: ["attack", "program", "any"], def: "any", doc: "Which hits count." },
  },
  slots: {},
  check(n, _nodes, err) {
    const classList = n.p.classes as string[];
    if (n.p.with === "program" && classList.every((c) => c === "ownDrone")) {
      err("Programs cannot hit own Drones; add another target class or allow basic attacks");
    }
  },
  gain(_rt, n, ev, ps) {
    if (ev.type !== "hit" || (n.p.classes as string[]).indexOf(ev.cls) < 0) return 0;
    const w = n.p.with as string;
    if ((w === "attack" && !ev.viaAttack) || (w === "program" && ev.viaAttack)) return 0;
    if (!ev.viaAttack) {
      // Structural rule (Feedback): a Program's own hits never recharge itself via rch.hit, and hits from
      // another Program that itself recharges from Program hits never feed rch.hit (breaking self and ping-pong loops).
      if (ev.programId === ps.prog.id || ev.fromHitRecharge) return 0;
      if (ev.act !== null) {
        const key = `rch_hit:${ps.prog.id}:${n.idx}`;
        if (ev.act.used[key]) return 0;
        ev.act.used[key] = 1;
      }
    }
    return 1 / (n.p.count as number);
  },
  rate(pr, n) {
    // Basic attacks land on a class for a measured share of the attacks possible; Program hits are counted as
    // the most a build reaches per minute on that class. Both come from league telemetry (cli/rates.ts).
    const classList = n.p.classes as string[];
    const w = n.p.with as string;
    let hits = 0;
    if (w !== "program") hits += pr.stats.fireRate * 60 * availability(pr, "avail.hit", classList);
    if (w !== "attack") for (const c of classList) hits += pr.k(`max.programHit.${c}`);
    return hits / (n.p.count as number);
  },
};

export const rchLastHit: BlockSpec = {
  id: "rch.last_hit",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so many killing blows on the named classes (own Drones count as denies).",
  params: { count: count("Killing blows per charge."), classes: classes(["enemyDrone"]) },
  slots: {},
  gain(_rt, n, ev) {
    return ev.type === "lastHit" && (n.p.classes as string[]).indexOf(ev.cls) >= 0 ? 1 / (n.p.count as number) : 0;
  },
  rate(pr, n) {
    let perMinute = 0;
    for (const c of n.p.classes as string[]) {
      const most = c === "enemyDrone" || c === "ownDrone" ? dronesPerMinute(pr) : c === "enemyOperative" ? pr.k("max.takedown") : pr.k(`max.lastHit.${c}`);
      perMinute += most * pr.k(`avail.lastHit.${c}`);
    }
    return perMinute / (n.p.count as number);
  },
};

export const rchTakedown: BlockSpec = {
  id: "rch.takedown",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so many kills or assists on enemy Operatives.",
  params: { count: count("Takedowns per charge.") },
  slots: {},
  gain(_rt, n, ev) {
    return ev.type === "takedown" ? 1 / (n.p.count as number) : 0;
  },
  rate(pr, n) {
    return (pr.k("max.takedown") * pr.k("avail.takedown")) / (n.p.count as number);
  },
};

export const rchDamageTaken: BlockSpec = {
  id: "rch.damage_taken",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so much actual Integrity lost to the named classes.",
  note: "Counts actual Integrity lost after Plating, Firewall, shields and health floors (shield absorption never counts). Post-haste credited damage per Operative is capped at 0.35 maximum Integrity pools per rolling 15 s and 0.90 pools per rolling 60 s so defensive sustains cannot loop. Damage from structures counts for no class.",
  params: {
    amount: { kind: "number", min: 10, max: 5000, unit: "Integrity", doc: "Damage taken per charge." },
    classes: classes(["enemyOperative"]),
  },
  slots: {},
  check(n, _nodes, err) {
    if ((n.p.classes as string[]).every((c) => c === "ownDrone")) {
      err("own Drones do not deal damage to their Operative; choose an enemy or neutral class");
    }
  },
  gain(_rt, n, ev) {
    return ev.type === "damageTaken" && (n.p.classes as string[]).indexOf(ev.cls) >= 0 ? ev.amount / (n.p.amount as number) : 0;
  },
  rate(pr, n) {
    // Nobody can lose more per minute than the Integrity of the lives they can spend in it.
    const most = pr.stats.integrity * pr.k("damageTakenLives");
    return (most * availability(pr, "avail.damageTaken", n.p.classes as string[])) / (n.p.amount as number);
  },
};

export const rchDistance: BlockSpec = {
  id: "rch.distance",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so many metres walked on the Operative's own feet.",
  note: "Dashes, leaps, blinks, pushes and pulls do not count.",
  params: { metres: { kind: "number", min: 5, max: 2000, unit: "m", doc: "Metres per charge." } },
  slots: {},
  gain(_rt, n, ev) {
    return ev.type === "tick" && ev.owner.alive ? ev.owner.walked / (n.p.metres as number) : 0;
  },
  rate(pr, n) {
    return (pr.stats.moveSpeed * 60 * pr.k("avail.distance")) / (n.p.metres as number);
  },
};

export const rchStill: BlockSpec = {
  id: "rch.still",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so many seconds of standing still (alive, not moved since the last tick).",
  params: { seconds: seconds(0.5, 120, "Seconds of standing still per charge.") },
  slots: {},
  gain(rt, n, ev) {
    if (ev.type !== "tick" || !ev.owner.alive || ev.owner.stillSince > rt.world.tick) return 0;
    return 1 / ((n.p.seconds as number) * rt.ctx.rules.tickRate);
  },
  rate(pr, n) {
    return (60 * pr.k("avail.still")) / (n.p.seconds as number);
  },
};

export const rchCover: BlockSpec = {
  id: "rch.cover",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  summary: "A charge per so many seconds spent inside a cover patch.",
  params: { seconds: seconds(0.5, 120, "Seconds in cover per charge.") },
  slots: {},
  gain(rt, n, ev) {
    if (ev.type !== "tick" || !ev.owner.alive || ev.owner.coverId === -1) return 0;
    return 1 / ((n.p.seconds as number) * rt.ctx.rules.tickRate);
  },
  rate(pr, n) {
    return (60 * pr.k("avail.cover")) / (n.p.seconds as number);
  },
};

/** Seconds a returning shot of the Program needs out and back, or 0 if the Program has none. */
function roundTrip(nodes: CNode[]): number {
  let best = 0;
  for (const n of nodes) {
    if (n.block !== "hit.return") continue;
    const line = nodes[n.parent];
    const t = (2 * (line.p.range as number)) / (line.p.speed as number);
    if (best === 0 || t < best) best = t;
  }
  return best;
}

export const rchCatch: BlockSpec = {
  id: "rch.catch",
  axis: "rch",
  tier: 1,
  category: "source",
  status: "done",
  feedback: true,
  summary: "A charge per so many catches of the Program's own returning shot (hit.return).",
  params: { count: { kind: "number", min: 1, max: 10, integer: true, def: 1, unit: "", doc: "Catches per charge." } },
  slots: {},
  checkProgram(_n, nodes, err) {
    if (roundTrip(nodes) <= 0) err("this Program has no returning shot to catch; give a del.line the hit rule hit.return");
  },
  gain(_rt, n, ev, ps) {
    return ev.type === "catch" && ev.programId === ps.prog.id ? 1 / (n.p.count as number) : 0;
  },
  rate(pr, n, prog, others) {
    const trip = roundTrip(prog.nodes);
    if (trip <= 0 || others <= 0) return 0;
    // Every use can come back as a share q of a charge: the other sources' rate U grows to U / (1 - q),
    // but never beyond one use per round trip of the shot.
    const q = pr.k("avail.catch") / (n.p.count as number);
    const cap = 60 / (trip + prog.castSeconds + 0.1);
    const total = q >= 1 ? cap : Math.min(cap, others / (1 - q));
    return Math.max(0, total - others);
  },
};
