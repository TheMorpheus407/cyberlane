// Wave 4 Trigger blocks: trg.on_kill, trg.on_death, trg.on_cast, trg.on_program_hit, trg.low_health, trg.chance.
// Triggers are fired by programs/runtime.ts; every trigger is strictly deterministic (no randomness).
import type { BlockSpec } from "../types.ts";
import { armourFactor, deliver, reach, unitSlot } from "./common.ts";

const AIMLESS_SLOT = {
  accepts: ["delivery", "action", "effect", "condition"] as ("delivery" | "action" | "effect" | "condition")[],
  many: true,
  required: true,
  target: "none" as const,
  doc: "what runs when the trigger fires (aimless deliveries, effects, actions or conditions)",
};

export function checkAimless(
  n: { kids: Record<string, number[]> },
  nodes: { block: string; kids: Record<string, number[]>; spec: { aim?: string } }[],
  err: (m: string) => void,
): void {
  const visit = (idx: number): void => {
    const node = nodes[idx];
    const a = node.spec.aim ?? "none";
    if (a !== "none") {
      err(`${node.block} needs an aim, which this trigger does not have`);
      return;
    }
    for (const slot of Object.keys(node.kids)) {
      for (const k of node.kids[slot]) visit(k);
    }
  };
  for (const k of n.kids.effects) visit(k);
}

export const trgOnKill: BlockSpec = {
  id: "trg.on_kill",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Fires when the owner scores a kill, a takedown (kill or assist), or a last hit on a matching enemy unit.",
  note: "Counterplay: deny takedowns or disengage before lethal; `at: victim` runs area effects where the slain unit died (corpse burst), while `at: self` runs at the owner.",
  params: {
    on: { kind: "enum", values: ["kill", "takedown", "last_hit"], def: "takedown", doc: "Event that fires the Daemon." },
    at: { kind: "enum", values: ["self", "victim"], def: "self", doc: "Origin of area effects (owner or slain unit)." },
    affects: { kind: "set", values: ["operative", "drone", "neutral"], def: ["operative", "drone", "neutral"], doc: "Unit classes counted for `on: last_hit`." },
  },
  slots: { effects: AIMLESS_SLOT },
  check(n, nodes, err) {
    checkAimless(n, nodes, err);
  },
  price(pr, n, env) {
    return pr.slot(n, "effects", env);
  },
};

export const trgOnDeath: BlockSpec = {
  id: "trg.on_death",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Fires at the owner's death location when the owner is slain.",
  note: "Counterplay: step clear of the dying Operative or use shields/stasis; does not fire when death is prevented by a revive effect.",
  params: {},
  slots: { effects: AIMLESS_SLOT },
  check(n, nodes, err) {
    checkAimless(n, nodes, err);
  },
  price(pr, n, env) {
    return pr.slot(n, "effects", env);
  },
};

export const trgOnCast: BlockSpec = {
  id: "trg.on_cast",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Fires on every n-th active, channel or toggle cast completed by the owner.",
  note: "Counterplay: silence or hard CC prevents casts; passive Daemons never trigger trg.on_cast. Pairs naturally with del.attack (empowered follow-up) or self shields/haste.",
  params: {
    every: { kind: "number", min: 1, max: 6, integer: true, def: 1, unit: "casts", doc: "Fires on every n-th cast." },
  },
  slots: { effects: AIMLESS_SLOT },
  check(n, nodes, err) {
    checkAimless(n, nodes, err);
  },
  price(pr, n, env) {
    return pr.slot(n, "effects", env);
  },
};

export const trgOnProgramHit: BlockSpec = {
  id: "trg.on_program_hit",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Fires on the target whenever an active Program of the owner lands a direct hit.",
  note: "Counterplay: dodge or spell-shield the active Program. Only direct active-Program hits count (not DoTs or Daemons), so it cannot loop.",
  params: {
    every: { kind: "number", min: 1, max: 10, integer: true, def: 1, unit: "hits", doc: "Fires on every n-th direct Program hit." },
    side: { kind: "enum", values: ["enemy"], def: "enemy", doc: "Hits on enemies." },
    affects: { kind: "set", values: ["operative", "drone", "neutral", "structure"], def: ["operative", "drone", "neutral"], doc: "Unit classes whose hits count." },
  },
  slots: { effects: unitSlot("what happens to the unit hit by the Program; helpful effects (a shield, a heal) are the owner's", true) },
  price(pr, n, env) {
    const e = deliver(pr, n, env, reach(pr, pr.k("refRange")), 1, 1);
    const a = n.p.affects as string[];
    e.pve = a.indexOf("drone") >= 0 || a.indexOf("neutral") >= 0 ? pr.k("droneValue") : 0;
    e.siege = a.indexOf("structure") >= 0 ? pr.k("structureValue") * pr.rules.programs.structureDamageFactor : 0;
    return pr.slot(n, "effects", e);
  },
};

export const trgLowHealth: BlockSpec = {
  id: "trg.low_health",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Low-Integrity trigger: fires on the owner when damage drops Integrity to or below `below` share of maximum.",
  note: "Counterplay: burst through or execute past the threshold, wait out the long internal cooldown, or apply `cc.break`. Requires `act.charges` on its `act.passive` root.",
  params: {
    below: { kind: "number", min: 0.1, max: 0.6, def: 0.3, unit: "share", doc: "Integrity fraction at or below which the emergency trigger fires." },
  },
  slots: { effects: AIMLESS_SLOT },
  check(n, nodes, err) {
    checkAimless(n, nodes, err);
  },
  price(pr, n, env) {
    return pr.slot(n, "effects", env);
  },
};

export const trgChance: BlockSpec = {
  id: "trg.chance",
  axis: "trg",
  tier: 2,
  category: "trigger",
  status: "done",
  summary: "Deterministic rate trigger: adds `pct` on each matching event (`attack`, `program_hit`, or `damage_taken`) and fires whenever the carry accumulator reaches 1.",
  note: "Zero randomness (spec v3): at `pct: 0.25` it fires on every 4th event; at `pct: 0.35` it fires on a steady 35% rhythm. Counterplay matches the underlying event plus `cc.break`.",
  params: {
    on: { kind: "enum", values: ["attack", "program_hit", "damage_taken"], def: "attack", doc: "Event that advances the accumulator." },
    pct: { kind: "number", min: 0.05, max: 0.95, def: 0.25, unit: "share", doc: "Fraction added per event; fires each time the accumulator reaches 1." },
    side: { kind: "enum", values: ["enemy"], def: "enemy", doc: "Enemy targets or attackers." },
    affects: { kind: "set", values: ["operative", "drone", "neutral"], def: ["operative", "drone", "neutral"], doc: "Unit classes that count." },
  },
  slots: { effects: unitSlot("what happens to the target or attacker when the accumulator triggers; helpful effects (a shield, a heal) are the owner's", true) },
  price(pr, n, env) {
    const on = n.p.on as string;
    const deliveryReach =
      on === "attack"
        ? reach(pr, pr.stats.attackRange) * pr.k("onHitFactor")
        : on === "damage_taken"
          ? reach(pr, pr.k("refRange")) * pr.k("targetedPremium") * Math.max(1, armourFactor(pr))
          : reach(pr, pr.k("refRange"));
    const e = deliver(pr, n, env, deliveryReach, 1, 1);
    const a = n.p.affects as string[];
    const hasDrone = a.indexOf("drone") >= 0;
    const hasNeutral = a.indexOf("neutral") >= 0;
    if (on === "attack") {
      const onHitDrone = pr.k("attackDroneValue") * pr.k("onHitDroneFactor");
      const waveWeight = (hasDrone ? onHitDrone : 0) + (hasNeutral ? onHitDrone * 0.15 : 0);
      e.pve = waveWeight > 0 ? (waveWeight * pr.k("attackOnDrones")) / pr.k("attackOnOperatives") : 0;
    } else {
      e.pve = hasDrone || hasNeutral ? pr.k("droneValue") : 0;
    }
    e.siege = 0;
    return pr.slot(n, "effects", e);
  },
};
