// Activation blocks: how a Program is set off (act.*) and what a use costs at run time (res.cost).
// The runtime (programs/runtime.ts) drives roots itself, so these blocks have no resolver of their own; they
// define parameters, structure and price.
import type { BlockSpec, CNode, SlotSpec } from "../types.ts";
import { scale, seconds } from "./common.ts";

const CHARGES_SLOT: SlotSpec = {
  accepts: ["charges"],
  many: false,
  required: true,
  target: "none",
  doc: "act.charges: how many uses the Program holds and what restores them",
};
const COST_SLOT: SlotSpec = { accepts: ["cost"], many: false, target: "none", doc: "res.cost: what one use costs at run time" };
const CAST_KIDS: SlotSpec["accepts"] = ["delivery", "action", "effect", "condition"];

export const actActive: BlockSpec = {
  id: "act.active",
  axis: "act",
  tier: 1,
  category: "root",
  status: "done",
  rootKind: "active",
  summary: "Manual cast. Spends one charge and the runtime cost; after the wind-up its children run.",
  note: "During the wind-up the Operative neither moves nor attacks. A stun, a knock-up or a push interrupts it; charge and cost stay spent.",
  params: {
    castTime: seconds(0, 3, "Wind-up between the command and the effect. The aim is fixed when the wind-up starts.", 0),
  },
  slots: {
    charges: CHARGES_SLOT,
    cost: COST_SLOT,
    recast: { accepts: ["recast"], many: false, target: "none", doc: "act.recast: further casts inside a window" },
    do: { accepts: CAST_KIDS, many: true, required: true, target: "none", doc: "what the cast does" },
  },
  price(pr, n, env) {
    const cast = n.p.castTime as number;
    const windup = 1 / (1 + pr.k("castWindupShare") * cast);
    const e = { ...scale(env, windup), siege: env.siege, cast };
    return pr.slot(n, "do", e) + pr.slot(n, "recast", e);
  },
};

/** Blocks below the always-on part must be able to last without an end. */
function checkSustained(nodes: CNode[], n: CNode, slot: string, err: (m: string) => void): void {
  const visit = (k: number): void => {
    const c = nodes[k];
    if (!c.spec.sustainable) {
      err(`${c.block} cannot be always on: "${slot}" takes del.self with st.buff, st.debuff, def.lifesteal, cc.slow or mob.haste, and wld.zone`);
      return;
    }
    // A zone is the end of the always-on part: what it does to the units inside is ordinary and finite.
    if (c.block === "wld.zone") return;
    for (const name of Object.keys(c.kids)) for (const g of c.kids[name]) visit(g);
  };
  for (const k of n.kids[slot] ?? []) visit(k);
}

export const actPassive: BlockSpec = {
  id: "act.passive",
  axis: "act",
  tier: 1,
  category: "root",
  status: "done",
  rootKind: "passive",
  summary: "Daemon: no input. Either always on (`standing`), or fired by a trigger, or both.",
  note: "A triggered Daemon may carry charges and costs; it then fires only while it has a charge (an internal cooldown).",
  params: {},
  slots: {
    trigger: { accepts: ["trigger"], many: false, target: "none", doc: "trg.*: the event that fires it" },
    standing: { accepts: ["delivery", "effect", "action"], many: true, target: "none", doc: "what is always on while the owner lives" },
    charges: { accepts: ["charges"], many: false, target: "none", doc: "act.charges: optional limit on how often the trigger fires" },
    cost: COST_SLOT,
  },
  check(n, nodes, err) {
    if (n.kids.trigger.length === 0 && n.kids.standing.length === 0) err('a passive needs a "trigger" or something "standing"');
    if (n.kids.trigger.length > 0 && nodes[n.kids.trigger[0]].block === "trg.low_health" && n.kids.charges.length === 0) {
      err("trg.low_health requires act.charges (an internal cooldown)");
    }
    checkSustained(nodes, n, "standing", err);
  },
  price(pr, n, env) {
    pr.sustained = true;
    pr.holding = true;
    pr.slot(n, "standing", env);
    pr.sustained = false;
    pr.holding = false;
    return pr.slot(n, "trigger", env);
  },
};

export const actChannel: BlockSpec = {
  id: "act.channel",
  axis: "act",
  tier: 2,
  category: "root",
  status: "done",
  rootKind: "channel",
  summary: "Sustained cast: the Operative stands still for the duration. Children run at the start, on an interval and at the end.",
  note: "Interrupted by stun, knock-up, push or pull, by the owner's own move, attack, stop or cancel command, and by damage if `breaksOnDamage`. An interrupted channel does not run `onComplete`.",
  params: {
    seconds: seconds(0.5, 10, "Length of the channel."),
    interval: seconds(0.25, 5, "Time between two runs of `onTick`.", 1),
    breaksOnDamage: { kind: "bool", def: false, doc: "Any damage to the owner ends the channel." },
  },
  slots: {
    charges: CHARGES_SLOT,
    cost: COST_SLOT,
    onStart: { accepts: CAST_KIDS, many: true, target: "none", doc: "runs when the channel starts" },
    onTick: { accepts: CAST_KIDS, many: true, target: "none", doc: "runs every interval while the channel lasts" },
    onComplete: { accepts: CAST_KIDS, many: true, target: "none", doc: "runs if the channel reaches its end" },
  },
  check(n, _nodes, err) {
    if (n.kids.onStart.length + n.kids.onTick.length + n.kids.onComplete.length === 0) err("a channel needs something in onStart, onTick or onComplete");
  },
  multiplicity(n, slot) {
    return slot === "onTick" ? Math.ceil((n.p.seconds as number) / (n.p.interval as number)) : 1;
  },
  price(pr, n, env) {
    const secs = n.p.seconds as number;
    // Standing still and being interruptible is the drawback of a channel; it lowers everything the channel does.
    let f = 1 - Math.min(pr.k("channelCap"), pr.k("channelPerSecond") * secs);
    if (n.p.breaksOnDamage) f -= pr.k("channelBreaks");
    const scaled = scale(env, f);
    const ticks = Math.floor(secs / (n.p.interval as number));
    // onStart executes immediately before any channel commitment or cancellation, so it receives no channel discount.
    const start = pr.slot(n, "onStart", { ...env, cast: 0 });
    const tick = pr.slot(n, "onTick", { ...scale(scaled, ticks), cast: 0 });
    // The end of a channel is announced by the whole channel.
    const done = pr.slot(n, "onComplete", { ...scaled, cast: secs });
    return start + tick + done;
  },
};

export const actToggle: BlockSpec = {
  id: "act.toggle",
  axis: "act",
  tier: 2,
  category: "root",
  status: "done",
  rootKind: "toggle",
  summary: "On/off state. Switching on spends a charge and the cost; while on, `while` is in effect and the upkeep is paid every second.",
  note: "Switches off by a second cast, when the upkeep cannot be paid, and on death. Programs with the same `group` are exclusive: switching one on switches the others off.",
  params: {
    group: { kind: "key", def: "none", doc: 'Exclusive group; "none" for no group.' },
  },
  slots: {
    charges: CHARGES_SLOT,
    cost: COST_SLOT,
    upkeep: { accepts: ["cost"], many: false, target: "none", doc: "res.cost per second while on" },
    while: { accepts: ["delivery", "effect", "action"], many: true, required: true, target: "none", doc: "what is in effect while on" },
  },
  check(n, nodes, err) {
    checkSustained(nodes, n, "while", err);
  },
  price(pr, n, env) {
    // A toggle is on for part of the time. Stat bonuses it holds are priced like always-on ones: a script
    // switches it on exactly when the stat matters.
    const up = pr.k("toggleUptime");
    pr.sustained = true;
    pr.holding = true;
    pr.slot(n, "while", scale(env, up));
    pr.sustained = false;
    pr.holding = false;
    return pr.k("toggleRearmBase") * (pr.g / (pr.g + 2));
  },
};

export const actCharges: BlockSpec = {
  id: "act.charges",
  axis: "act",
  tier: 1,
  category: "charges",
  status: "done",
  summary: "Stored uses. Up to `max` charges; every source adds to one shared progress toward the next charge.",
  note: "A newly bought Program starts empty. Charge state survives a rebuild only under the same id with an unchanged charges block.",
  params: {
    max: { kind: "number", min: 1, max: 10, integer: true, def: 1, unit: "", doc: "Largest number of charges held." },
  },
  slots: {
    sources: { accepts: ["source"], many: true, required: true, target: "none", doc: "rch.*: what restores charges" },
  },
  check(n, nodes, err) {
    const kids = n.kids.sources;
    if (kids.length > 0 && kids.every((k) => nodes[k].spec.feedback === true)) {
      err("a Program that recharges only by catching its own shot never gets its first charge; add another source");
    }
  },
};

export const actRecast: BlockSpec = {
  id: "act.recast",
  axis: "act",
  tier: 1,
  category: "recast",
  status: "done",
  summary: "Multi-cast: after the first cast, each stage can be cast once inside the window without a charge or cost.",
  params: {
    window: seconds(0.5, 15, "Time after a cast within which the next stage may be cast."),
  },
  slots: {
    stages: { accepts: ["stage"], many: true, required: true, target: "none", doc: "act.stage: one per further cast, in order" },
  },
  check(n, _nodes, err) {
    if (n.kids.stages.length > 4) err("at most 4 further casts");
  },
  price(pr, n, env) {
    const w = n.p.window as number;
    const flex = 1 + (0.08 * (w - 2)) / (w + 4);
    return pr.slot(n, "stages", scale(env, flex));
  },
};

export const actStage: BlockSpec = {
  id: "act.stage",
  axis: "act",
  tier: 1,
  category: "stage",
  status: "done",
  summary: "One further cast of act.recast. Part of that block; not in the survey as an id of its own.",
  params: {},
  slots: {
    do: { accepts: CAST_KIDS, many: true, required: true, target: "none", doc: "what this cast does" },
  },
  price(pr, n, env) {
    return pr.slot(n, "do", env);
  },
};

export const resCost: BlockSpec = {
  id: "res.cost",
  axis: "res",
  tier: 1,
  category: "cost",
  status: "done",
  summary: "Runtime cost of one use in Integrity, Bandwidth, Energy and Credits (res.health_cost is the Integrity part).",
  note: "Integrity paid as a cost is not damage: shields do not take it and it cannot kill (the cast is refused if it would). Credits per use are taken from the owner's Credits; a use is refused without them (reason noCredits), and the owner is told privately. Credits are only spent this way, never created. Credits cannot be an upkeep.",
  params: {
    integrity: { kind: "number", min: 0, max: 2000, def: 0, unit: "Integrity", doc: "Integrity paid per use." },
    bandwidth: { kind: "number", min: 0, max: 1000, def: 0, unit: "Bandwidth", doc: "Bandwidth paid per use." },
    energy: { kind: "number", min: 0, max: 500, def: 0, unit: "Energy", doc: "Energy paid per use." },
    credits: { kind: "number", min: 0, max: 2000, def: 0, integer: true, unit: "Credits", doc: "Credits paid per use." },
  },
  slots: {},
  check(n, _nodes, err) {
    if (n.slot === "upkeep" && (n.p.credits as number) > 0) err("Credits cannot be an upkeep: they are paid per use");
  },
  // The discount one use earns, in value units. The price function caps the total (price.ts).
  value(pr, n) {
    return (
      (n.p.integrity as number) * pr.k("integrityCostValue") +
      (n.p.bandwidth as number) * pr.k("bandwidthValue") +
      (n.p.energy as number) * pr.k("energyValue")
    );
  },
};
