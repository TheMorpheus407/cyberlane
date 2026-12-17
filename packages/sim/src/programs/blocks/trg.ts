// Triggers (trg.*), stacks (stk.*), recharge changes (cd.*) and conditions (cnd.*).
// Triggers are fired by the runtime (programs/runtime.ts); they define when and what, and how often for the price.
import { liveUnit, ownerOf, run } from "../api.ts";
import { addFill, programHasCooldownAccel } from "../charges.ts";
import { addStatus, findStatus, removeStatuses } from "../status.ts";
import type { BlockSpec, CNode, FxCtx } from "../types.ts";
import { childCtx } from "../types.ts";
import { branchEnv, deliver, holdTicks, reach, scale, seconds, unitSlot } from "./common.ts";
import { checkAimless } from "./triggers.ts";

export const trgOnAttackHit: BlockSpec = {
  id: "trg.on_attack_hit",
  axis: "trg",
  tier: 1,
  category: "trigger",
  status: "done",
  listens: "hit",
  summary: "Fires when a basic attack of the owner lands, and on Program hits in proportion to their proc coefficient.",
  note: "`every` makes it fire on every n-th hit only (trg.every_nth of the survey). No randomness: a proc coefficient of 0.5 means every second Program hit. `chain` is the finite number of times the Daemon may re-enter one causal chain; a Daemon that can trigger itself must state it.",
  params: {
    every: { kind: "number", min: 1, max: 20, integer: true, def: 1, unit: "hits", doc: "Fires on every n-th hit." },
    chain: { kind: "number", min: 0, max: 20, integer: true, optional: true, unit: "re-entries", doc: "How often it may fire again inside a chain it is already part of." },
    side: { kind: "enum", values: ["enemy"], def: "enemy", doc: "Hits on enemies." },
    affects: { kind: "set", values: ["operative", "drone", "neutral", "structure"], def: ["operative", "drone", "neutral"], doc: "Unit classes whose hits count." },
  },
  slots: { effects: unitSlot("what happens to the unit that was hit; helpful effects (a shield, a heal) are the owner's", true) },
  price(pr, n, env) {
    // A basic attack is a targeted delivery at attack range. Attacks on Drones are part of how often the
    // trigger fires (the attack uptime), so they are not counted a second time.
    // Priced where it works: for the classes the trigger names, with the share of attacks that land on each
    // (measured). The Daemon's `g` counts the attacks on Operatives; Drones and structures are set against it.
    const e = deliver(pr, n, env, reach(pr, pr.stats.attackRange) * pr.k("onHitFactor"), 1, 1);
    const a = n.p.affects as string[];
    const hasDrone = a.indexOf("drone") >= 0;
    const hasNeutral = a.indexOf("neutral") >= 0;
    // On-hit Daemons deal full lane-wave clear on Drones (matching weapon Augments' attackDroneValue against
    // unarmoured Drones) plus a modest camp-clear term for neutrals, keeping per-charge Operative value above
    // Drone value so adding charges stays strictly monotonic.
    const onHitDrone = pr.k("attackDroneValue") * pr.k("onHitDroneFactor");
    const waveWeight = (hasDrone ? onHitDrone : 0) + (hasNeutral ? onHitDrone * 0.15 : 0);
    if (pr.chargedTrigger && pr.g > 0) {
      const rawDrones = (pr.stats.fireRate * 60 * pr.k("attackOnDrones")) / (n.p.every as number);
      const waveUses = Math.min(rawDrones, pr.uses);
      e.pve = waveWeight > 0 ? (waveWeight * waveUses) / pr.g : 0;
    } else {
      e.pve = waveWeight > 0 ? (waveWeight * pr.k("attackOnDrones")) / pr.k("attackOnOperatives") : 0;
    }
    e.siege = a.indexOf("structure") >= 0 ? pr.k("structureValue") * pr.rules.programs.structureDamageFactor * pr.k("attackOnStructures") : 0;
    return pr.slot(n, "effects", e);
  },
};

export const trgPeriodic: BlockSpec = {
  id: "trg.periodic",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Fires on a fixed interval while the owner is alive.",
  note: "Its children run at the owner's place without an aim: areas around the owner, effects on the owner, conditions.",
  params: { seconds: seconds(0.25, 120, "Interval.") },
  slots: {
    effects: { accepts: ["delivery", "action", "effect", "condition"], many: true, required: true, target: "none", doc: "what runs on every interval" },
  },
  check(n, nodes, err) {
    checkAimless(n, nodes, err);
  },
  price(pr, n, env) {
    return pr.slot(n, "effects", env);
  },
};

function stackKey(seat: number, key: string): string {
  return `${seat}:stk:${key}`;
}

export const stkStack: BlockSpec = {
  id: "stk.stack",
  axis: "stk",
  tier: 1,
  category: "effect",
  status: "done",
  summary: "Stacks and marks on the unit hit or on the owner: add, decay, threshold with consumption, or consume all.",
  note: "Stacks belong to their owner and their `key`: two Programs of one player that use the same key share the stacks. Every add refreshes the duration. At the threshold the stacks are consumed and `onThreshold` runs on the unit that was hit; `op: consume` takes all stacks and runs `onConsume` with their number (for `perStack` amounts).",
  params: {
    key: { kind: "key", doc: "Name of the stack; shared by the owner's Programs." },
    on: { kind: "enum", values: ["target", "self"], def: "target", doc: "Who carries the stacks." },
    op: { kind: "enum", values: ["add", "consume"], def: "add", doc: "Add stacks, or consume all of them." },
    add: { kind: "number", min: 1, max: 10, integer: true, def: 1, unit: "stacks", doc: "Stacks added per application." },
    max: { kind: "number", min: 1, max: 99, integer: true, def: 99, unit: "stacks", doc: "Largest number of stacks; for `op: consume` the most it cashes in." },
    seconds: seconds(0.5, 120, "Time after the last add until the stacks are gone.", 5),
    threshold: { kind: "number", min: 1, max: 99, integer: true, optional: true, unit: "stacks", doc: "Count at which the stacks are consumed and onThreshold runs." },
  },
  slots: {
    onAdd: unitSlot("what happens on each stack added, with the new stack count in stacks (on the holder)"),
    onThreshold: unitSlot("what happens when the threshold is reached"),
    onConsume: unitSlot("what happens when stacks are consumed by `op: consume`"),
  },
  check(n, _nodes, err) {
    if (n.p.on === "target" && !n.hasUnit) err('stacks "on: target" need a unit; put the block inside a delivery or a trigger, or use "on: self"');
    if (n.p.op === "add" && n.kids.onThreshold.length > 0 && n.p.threshold === undefined) err("onThreshold needs a threshold");
    if (n.p.op === "add" && n.kids.onConsume.length > 0) err('onConsume belongs to "op: consume"');
    if (n.p.op === "consume" && n.kids.onAdd.length > 0) err('onAdd belongs to "op: add"');
    if (n.p.op === "consume" && n.kids.onConsume.length === 0) err('"op: consume" needs something in onConsume');
    if (n.p.threshold !== undefined && (n.p.threshold as number) > (n.p.max as number)) err("the threshold is above the cap");
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    const holder = n.p.on === "self" ? (o.alive ? o : undefined) : liveUnit(rt, c.targetId);
    if (!holder) return;
    const key = stackKey(x.seat, n.p.key as string);
    const s = findStatus(rt, holder.id, key);
    const have = s ? s.value : 0;
    const k: FxCtx = childCtx(c);
    if (n.p.op === "consume") {
      if (have < 1) return;
      removeStatuses(rt, (q) => q === s);
      // The consumer's own cap bounds what it can cash in, whatever the Programs that add stacks allow.
      k.stacks = Math.min(have, n.p.max as number);
      run(rt, x, n, "onConsume", k);
      return;
    }
    const count = Math.min(n.p.max as number, have + (n.p.add as number));
    const threshold = n.p.threshold as number | undefined;
    if (threshold !== undefined && count >= threshold) {
      if (s) removeStatuses(rt, (q) => q === s);
      k.stacks = threshold;
      run(rt, x, n, "onThreshold", k);
      return;
    }
    addStatus(rt, x, n, holder, "stack", { value: count, ticks: holdTicks(rt, c, n.p.seconds as number), key });
    if (n.kids.onAdd.length > 0) {
      k.targetId = holder.id;
      k.x = holder.x;
      k.y = holder.y;
      k.stacks = count;
      run(rt, x, n, "onAdd", k);
    }
  },
  price(pr, n, env) {
    const before = pr.stacks;
    let v = 0;
    if (n.p.op === "consume") {
      // Priced at the reference number of stacks a well-used consumer finds, plus a share of what its cap
      // allows beyond that: a higher cap costs more.
      const max = n.p.max as number;
      const ref = Math.min(max, pr.k("refStacks"));
      pr.stacks = ref + pr.k("stacksBeyondRef") * (Math.min(max, pr.k("stacksCap")) - ref);
      // However many units the delivery reaches, only those that carry stacks are affected: about as many as
      // one player can keep marked at a time.
      v = pr.slot(n, "onConsume", scale(env, Math.min(1, pr.k("stackCarriers") / env.units)));
    } else {
      const secs = n.p.seconds as number;
      const keepMul = 0.7 + 0.6 * (secs / (secs + 6));
      if (n.kids.onAdd.length > 0) {
        const max = n.p.max as number;
        const add = n.p.add as number;
        const ref = Math.min(max, pr.k("refStacks"));
        const reached = ref + pr.k("stacksBeyondRef") * (Math.min(max, pr.k("stacksCap")) - ref);
        pr.stacks = 0.5 * (Math.min(max, add) + reached);
        v += pr.slot(n, "onAdd", scale(env, keepMul));
      }
      if (n.p.threshold !== undefined) {
        const hits = Math.ceil((n.p.threshold as number) / (n.p.add as number));
        const f = (pr.k("stackKeep") / hits) * keepMul;
        pr.stacks = n.p.threshold as number;
        v += pr.slot(n, "onThreshold", scale(env, f));
      }
    }
    pr.stacks = before;
    return v;
  },
};

function affected(n: CNode, own: string, other: string): boolean {
  const scope = n.p.scope as string;
  return scope === "all" || (scope === "self" ? own === other : own !== other);
}

export const cdReduce: BlockSpec = {
  id: "cd.reduce",
  axis: "cd",
  tier: 2,
  category: "action",
  status: "done",
  summary: "Adds recharge progress to the owner's Programs: a share of a charge, or seconds of their time recharge.",
  note: "`seconds` only helps Programs that have a time source (it adds seconds divided by that source's seconds). Nothing is banked beyond the maximum number of charges.",
  params: {
    scope: { kind: "enum", values: ["self", "others", "all"], def: "self", doc: "This Program, the owner's other Programs, or all of them." },
    seconds: seconds(0, 120, "Seconds of time recharge added.", 0),
    fill: { kind: "number", min: 0, max: 1, def: 0, unit: "share of a charge", doc: "Share of a charge added." },
  },
  slots: {},
  check(n, _nodes, err) {
    if (n.p.seconds === 0 && n.p.fill === 0) err('give it "seconds" or "fill"');
  },
  resolve(rt, n, _c, x) {
    const player = rt.world.players[x.seat];
    for (const ps of player.programs) {
      if (!affected(n, x.prog.id, ps.prog.id) || ps.prog.maxCharges === 0) continue;
      // Structural rule (Feedback): cd.reduce never accelerates another cooldown-accelerating Program.
      if (ps.prog.id !== x.prog.id && programHasCooldownAccel(ps.prog)) continue;
      let gain = n.p.fill as number;
      if ((n.p.seconds as number) > 0) {
        for (const src of ps.prog.sources) if (src.block === "rch.time") gain += (n.p.seconds as number) / (src.p.seconds as number);
      }
      addFill(ps, gain);
    }
  },
  price(pr, n, env) {
    // Worth what the extra uses of the affected Programs are worth (price.ts), plus a small baseline for innate/future charges.
    const secs = n.p.seconds as number;
    const fill = n.p.fill as number;
    const w = env.w > 0 ? env.w : env.fire;
    pr.boost(n, n.p.scope as string, secs, fill, env.n > 0 ? env.n : env.fire, n.hasUnit);
    return pr.k("cdReduceBase") * (secs / 10 + fill) * w;
  },
};

export const cndHp: BlockSpec = {
  id: "cnd.hp",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "done",
  summary: "Runs `then` if the Integrity share of the target or of the owner is below or above a threshold, else `else`.",
  note: "Checked when the node resolves (v2 section 53).",
  params: {
    who: { kind: "enum", values: ["target", "self"], def: "target", doc: "Whose Integrity is read." },
    below: { kind: "number", min: 0.01, max: 1, optional: true, unit: "share", doc: "True if the share is at or below this." },
    above: { kind: "number", min: 0, max: 0.99, optional: true, unit: "share", doc: "True if the share is at or above this." },
  },
  slots: {
    then: { accepts: ["delivery", "action", "effect", "condition"], many: true, target: "inherit", doc: "runs if the condition holds" },
    else: { accepts: ["delivery", "action", "effect", "condition"], many: true, target: "inherit", doc: "runs if it does not" },
  },
  check(n, _nodes, err) {
    if ((n.p.below === undefined) === (n.p.above === undefined)) err('give exactly one of "below" and "above"');
    if (n.p.who === "target" && !n.hasUnit) err('"who: target" needs a unit; put the condition inside a delivery or a trigger');
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const u = n.p.who === "self" ? ownerOf(rt, x) : liveUnit(rt, c.targetId);
    if (!u || !u.alive) return;
    const share = u.maxHp > 0 ? u.hp / u.maxHp : 0;
    const holds = n.p.below !== undefined ? share <= (n.p.below as number) : share >= (n.p.above as number);
    run(rt, x, n, holds ? "then" : "else", c);
  },
  price(pr, n, env) {
    // Both branches are floored and high-HP branches reflect that fights begin at full Integrity.
    const floor = pr.k("conditionFloor");
    const who = n.p.who as string;
    const highFloor = who === "self" ? 0.35 : 0.25;
    // A hit kept for a target that is already low lands when a kill is decided: its share of the full price
    // is the threshold plus `executeShare` of the rest (0 = the threshold alone, 1 = as if unconditional).
    const execute = who === "target" ? pr.k("executeShare") : 0;
    const lowBase = (t: number): number => (t >= 0.2 ? t : floor + ((0.2 - floor) / 0.2) * t);
    const lowProb = (t: number): number => lowBase(t) + execute * (1 - lowBase(t));
    const highProb = (t: number): number => highFloor + (1 - highFloor) * (1 - t);
    let pThen: number;
    let pElse: number;
    let key: string;
    if (n.p.below !== undefined) {
      const b = n.p.below as number;
      pThen = lowProb(b);
      pElse = highProb(b);
      key = `cnd.hp:${who}:below`;
    } else {
      const a = n.p.above as number;
      pThen = highProb(a);
      pElse = lowProb(a);
      key = `cnd.hp:${who}:above`;
    }
    return (
      pr.slot(n, "then", branchEnv(pr, env, pThen, `${key}:then`)) +
      pr.slot(n, "else", branchEnv(pr, env, pElse, `${key}:else`))
    );
  },
};

export const cndTimeInState: BlockSpec = {
  id: "cnd.time_in_state",
  axis: "cnd",
  tier: 2,
  category: "condition",
  status: "partial",
  summary: "Runs `then` if the owner has been in a state for a time, else `else`: undamaged, standing still, or in cover.",
  note: "Only states of the owner exist. Missing: states of the target (time inside a zone, time tethered).",
  params: {
    state: { kind: "enum", values: ["undamaged", "still", "inCover"], doc: "The state." },
    seconds: seconds(0.5, 60, "How long the state must have lasted."),
  },
  slots: {
    then: { accepts: ["delivery", "action", "effect", "condition"], many: true, target: "inherit", doc: "runs if the condition holds" },
    else: { accepts: ["delivery", "action", "effect", "condition"], many: true, target: "inherit", doc: "runs if it does not" },
  },
  check(n, _nodes, err) {
    if (n.kids.then.length + n.kids.else.length === 0) err("a condition needs something in then or else");
  },
  resolve(rt, n, c, x) {
    const o = ownerOf(rt, x);
    if (!o.alive) return;
    const need = (n.p.seconds as number) * rt.ctx.rules.tickRate;
    const tick = rt.world.tick;
    let since = tick;
    if (n.p.state === "undamaged") since = Math.max(o.hurtTick, o.aliveSince);
    else if (n.p.state === "still") since = o.stillSince;
    else since = o.coverId === -1 ? tick : o.coverSince;
    run(rt, x, n, tick - since >= need ? "then" : "else", c);
  },
  price(pr, n, env) {
    const state = n.p.state as string;
    const p = pr.k(`cnd.state.${state}`);
    return (
      pr.slot(n, "then", branchEnv(pr, env, p, `cnd.time_in_state:${state}:then`)) +
      pr.slot(n, "else", branchEnv(pr, env, 1 - p, `cnd.time_in_state:${state}:else`))
    );
  },
};
