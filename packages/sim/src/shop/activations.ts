// Activation mode switching (active/channel/toggle/passive + recast/stages) and recharge/cost source steps.
import { BLOCKS } from "../programs/registry.ts";
import type { ProgramDef } from "../programs/types.ts";
import type { CompiledShopBase } from "./format.ts";
import { validateProgramStep, validateProgramTransform } from "./format.ts";
import { SHAPE_BY_BLOCK, isHelpfulPayload, payloadOf } from "./shapes.ts";
import type { VisitedNode } from "./tree.ts";
import { addChildNode, cloneJson, isPlainNode } from "./tree.ts";
import type { CatalogueStep, PlainNode } from "./types.ts";

const RECHARGE_SOURCES: { block: string; label: string; value: string; node: PlainNode }[] = [
  { block: "rch.time", label: "Time recharge", value: "12 s", node: { block: "rch.time", seconds: 12 } },
  { block: "rch.hit", label: "Hit recharge", value: "4 hits", node: { block: "rch.hit", count: 4, classes: ["enemyOperative", "enemyDrone", "neutral"] } },
  { block: "rch.last_hit", label: "Last-hit recharge", value: "3 last hits", node: { block: "rch.last_hit", count: 3, classes: ["enemyDrone", "neutral"] } },
  { block: "rch.takedown", label: "Takedown recharge", value: "1 takedown", node: { block: "rch.takedown", count: 1 } },
  { block: "rch.damage_taken", label: "Damage-taken recharge", value: "250 taken", node: { block: "rch.damage_taken", amount: 250, classes: ["enemyOperative", "enemyDrone", "neutral"] } },
  { block: "rch.distance", label: "Distance recharge", value: "50 m", node: { block: "rch.distance", metres: 50 } },
  { block: "rch.still", label: "Stand-still recharge", value: "4 s", node: { block: "rch.still", seconds: 4 } },
  { block: "rch.cover", label: "Cover recharge", value: "4 s", node: { block: "rch.cover", seconds: 4 } },
  { block: "rch.catch", label: "Catch recharge", value: "1 catch", node: { block: "rch.catch", count: 1 } },
];

function rootPayload(root: PlainNode): PlainNode[] {
  for (const slot of ["do", "onComplete", "onStart", "onTick", "while", "standing"]) {
    const v = root[slot];
    if (Array.isArray(v) && v.length > 0) return v.filter(isPlainNode).map(cloneJson);
  }
  if (isPlainNode(root.trigger) && Array.isArray(root.trigger.effects)) {
    return root.trigger.effects.filter(isPlainNode).map(cloneJson);
  }
  return [];
}

function stripDeliveryForTrigger(nodes: PlainNode[]): PlainNode[] {
  const out: PlainNode[] = [];
  for (const n of nodes) {
    const shape = SHAPE_BY_BLOCK[n.block];
    // A trigger or a held part has no aim, so an ally delivery in it would never land. What it carried is the
    // owner's there, unless the delivery excludes its owner: then it has no place there.
    const ally = BLOCKS[n.block]?.aim === "ally";
    if (ally && n.includeSelf === false) continue;
    if (shape && (shape.hostile || ally)) {
      const inner = payloadOf(n);
      if (inner.length > 0) {
        for (const k of inner) out.push(k);
        continue;
      }
    }
    out.push(cloneJson(n));
  }
  return out;
}

function aimlessPayload(nodes: PlainNode[]): PlainNode[] {
  return nodes.map((n) => {
    const spec = BLOCKS[n.block];
    if (!spec?.aim || spec.aim === "none") return cloneJson(n);
    const inner = payloadOf(n);
    if (inner.length > 0) return { block: "del.nova", radius: 3.5, ...(n.side === "ally" ? { side: "ally" } : {}), effects: inner };
    return { block: "def.shield", amount: 25, seconds: 2 };
  });
}

function sustainablePayload(nodes: PlainNode[]): PlainNode[] {
  const direct = nodes.filter((n) => BLOCKS[n.block]?.sustainable === true);
  if (direct.length > 0) {
    return direct.map((n) => {
      const copy = cloneJson(n);
      if (copy.block !== "wld.zone") delete copy.seconds;
      return copy;
    });
  }
  const effects = stripDeliveryForTrigger(nodes);
  const auraEffects = effects.filter((n) => BLOCKS[n.block]?.category === "effect");
  if (auraEffects.length > 0) {
    // What helps goes to an aura on the owner's side, what harms to one on the enemies'.
    const zone = (fx: PlainNode[], ally: boolean): PlainNode => ({ block: "wld.zone", radius: 3, interval: 1, follow: true, ...(ally ? { side: "ally" } : {}), effects: fx });
    if (isHelpfulPayload(auraEffects)) return [zone(auraEffects, true)];
    const own = auraEffects.filter(ownersPart);
    const foes = auraEffects.filter((n) => !ownersPart(n));
    return own.length > 0 ? [zone(foes, false), zone(own, true)] : [zone(foes, false)];
  }
  return [];
}

/** A part of a payload that is the owner's wherever it stands: a helpful effect, or what the owner put on itself (del.self). */
function ownersPart(n: PlainNode): boolean {
  return BLOCKS[n.block]?.helpful === true || n.block === "del.self";
}

/**
 * The effects of a trigger that names a unit, as a cast: what hit that unit goes to an enemy the cast targets, what
 * was the owner's stays the owner's (a shield or a heal in a targeted delivery would land on the enemy).
 */
function castPayloadOfUnitTrigger(payload: PlainNode[]): PlainNode[] {
  const own = payload.filter(ownersPart);
  const foes = payload.filter((n) => !ownersPart(n));
  return foes.length > 0 ? [{ block: "del.target_enemy", range: 6, effects: foes }, ...own] : own;
}

function defaultCharges(): PlainNode {
  return { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 12 }] };
}

const UNIT_TRIGGERS = new Set(["trg.on_attack_hit", "trg.on_damage_taken", "trg.on_program_hit", "trg.chance"]);
const TRIGGER_LABELS: Record<string, string> = {
  "trg.on_attack_hit": "On-hit passive",
  "trg.on_damage_taken": "On-damage passive",
  "trg.periodic": "Periodic passive",
  "trg.on_kill": "On-kill passive",
  "trg.on_death": "On-death passive",
  "trg.on_cast": "On-cast passive",
  "trg.on_program_hit": "On-program-hit passive",
  "trg.low_health": "Low-health passive",
  "trg.chance": "Rate-proc passive",
};

function rootLabel(root: PlainNode): string {
  if (root.block === "act.active") return "Active";
  if (root.block === "act.channel") return "Channel";
  if (root.block === "act.toggle") return "Toggle";
  if (root.block === "act.passive") {
    if (isPlainNode(root.trigger)) return TRIGGER_LABELS[root.trigger.block] ?? root.trigger.block;
    return "Always-on passive";
  }
  return root.block;
}

/** Emits activation mode switches, recast/stage additions, cost/charge additions, and recharge source additions. */
export function stepActivationsAndSources(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  visited: VisitedNode[],
  out: CatalogueStep[],
): void {
  const root = def.root as PlainNode;
  const curLabel = rootLabel(root);
  const payload = rootPayload(root);
  const charges = isPlainNode(root.charges) ? cloneJson(root.charges) : defaultCharges();
  const cost = isPlainNode(root.cost) ? cloneJson(root.cost) : undefined;
  const curTrigger = root.block === "act.passive" && isPlainNode(root.trigger) ? root.trigger.block : "";
  const activePayload = UNIT_TRIGGERS.has(curTrigger) ? castPayloadOfUnitTrigger(payload) : payload;
  const triggerFx = () => stripDeliveryForTrigger(payload);
  const aimlessFx = () => aimlessPayload(payload);

  if (payload.length > 0) {
    const modes: { id: string; label: string; block: string; make(): PlainNode | null }[] = [
      { id: "act.active", label: "Active cast", block: "act.active", make: () => (root.block === "act.active" ? null : { block: "act.active", castTime: 0.15, charges, ...(cost ? { cost } : {}), do: activePayload }) },
      { id: "act.channel", label: "Channel", block: "act.channel", make: () => (root.block === "act.channel" ? null : { block: "act.channel", seconds: 1.5, interval: 0.5, charges, ...(cost ? { cost } : {}), onComplete: activePayload }) },
      { id: "act.toggle", label: "Toggle", block: "act.toggle", make: () => { if (root.block === "act.toggle") return null; const held = sustainablePayload(payload); return held.length > 0 ? { block: "act.toggle", charges, upkeep: { block: "res.cost", energy: 10 }, while: held } : null; } },
      { id: "trg.on_attack_hit", label: "On-hit passive", block: "trg.on_attack_hit", make: () => (curTrigger === "trg.on_attack_hit" ? null : { block: "act.passive", trigger: { block: "trg.on_attack_hit", ...((def.proc ?? 0) > 0 ? { chain: 0 } : {}), affects: ["operative", "drone", "neutral"], effects: triggerFx() } }) },
      { id: "trg.on_damage_taken", label: "On-damage passive", block: "trg.on_damage_taken", make: () => (curTrigger === "trg.on_damage_taken" ? null : { block: "act.passive", trigger: { block: "trg.on_damage_taken", sources: ["basicAttack", "drone"], affects: ["operative", "drone", "neutral"], effects: triggerFx() } }) },
      { id: "trg.periodic", label: "Periodic passive", block: "trg.periodic", make: () => (curTrigger === "trg.periodic" ? null : { block: "act.passive", trigger: { block: "trg.periodic", seconds: 4, effects: aimlessFx() } }) },
      { id: "trg.on_kill", label: "On-kill passive", block: "trg.on_kill", make: () => (curTrigger === "trg.on_kill" ? null : { block: "act.passive", trigger: { block: "trg.on_kill", on: "takedown", at: "self", effects: aimlessFx() } }) },
      { id: "trg.on_death", label: "On-death passive", block: "trg.on_death", make: () => (curTrigger === "trg.on_death" ? null : { block: "act.passive", trigger: { block: "trg.on_death", effects: aimlessFx() } }) },
      { id: "trg.on_cast", label: "On-cast passive", block: "trg.on_cast", make: () => (curTrigger === "trg.on_cast" ? null : { block: "act.passive", trigger: { block: "trg.on_cast", every: 1, effects: aimlessFx() } }) },
      { id: "trg.on_program_hit", label: "On-program-hit passive", block: "trg.on_program_hit", make: () => (curTrigger === "trg.on_program_hit" ? null : { block: "act.passive", trigger: { block: "trg.on_program_hit", every: 1, affects: ["operative", "drone", "neutral"], effects: triggerFx() } }) },
      { id: "trg.low_health", label: "Low-health passive", block: "trg.low_health", make: () => (curTrigger === "trg.low_health" ? null : { block: "act.passive", charges: { block: "act.charges", max: 1, sources: [{ block: "rch.time", seconds: 45 }] }, trigger: { block: "trg.low_health", below: 0.3, effects: aimlessFx() } }) },
      { id: "trg.chance", label: "Rate-proc passive", block: "trg.chance", make: () => (curTrigger === "trg.chance" ? null : { block: "act.passive", trigger: { block: "trg.chance", on: "attack", pct: 0.25, affects: ["operative", "drone", "neutral"], effects: triggerFx() } }) },
      { id: "act.passive.standing", label: "Always-on passive", block: "act.passive", make: () => { if (root.block === "act.passive" && !root.trigger) return null; const held = sustainablePayload(payload); return held.length > 0 ? { block: "act.passive", standing: held } : null; } },
    ];
    for (const m of modes) {
      const stepId = `prog:${def.id}:root:act:${m.id}`;
      if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
      const nextRoot = m.make();
      if (!nextRoot) continue;
      const edited = cloneJson(def);
      edited.root = nextRoot;
      const step = validateProgramTransform(base, progIndex, edited, {
        id: stepId,
        kind: "activation",
        label: `Mode: ${m.label}`,
        targetId: def.id,
        path: "root",
        field: m.id,
        block: m.block,
        before: curLabel,
        after: m.label,
      });
      if (step) out.push(step);
    }
    if (root.block === "act.active") {
      if (!root.recast) {
        const stepId = `prog:${def.id}:root:recast:add:act.recast`;
        if (base.onlyId === undefined || stepId === base.onlyId) {
          const edited = cloneJson(def);
          (edited.root as PlainNode).recast = { block: "act.recast", window: 4, stages: [{ block: "act.stage", do: cloneJson(payload) }] };
          const step = validateProgramStep(base, progIndex, edited, {
            id: stepId,
            kind: "blockAdd",
            direction: "up",
            label: "Add Recast",
            targetId: def.id,
            path: "root",
            field: "act.recast",
            block: "act.recast",
            before: "1 cast",
            after: "2-stage recast",
          });
          if (step) out.push(step);
        }
      } else if (isPlainNode(root.recast) && Array.isArray(root.recast.stages) && root.recast.stages.length < 4) {
        const stepId = `prog:${def.id}:root.recast:stages:add:act.stage`;
        if (base.onlyId === undefined || stepId === base.onlyId) {
          const edited = cloneJson(def);
          const stages = ((edited.root as PlainNode).recast as PlainNode).stages as PlainNode[];
          stages.push(cloneJson(stages[stages.length - 1]));
          const step = validateProgramStep(base, progIndex, edited, {
            id: stepId,
            kind: "blockAdd",
            direction: "up",
            label: "Add Recast stage",
            targetId: def.id,
            path: "root.recast",
            field: "act.stage",
            block: "act.stage",
            before: `${stages.length} casts`,
            after: `${stages.length + 1} casts`,
          });
          if (step) out.push(step);
        }
      }
    }
  }

  if (root.block === "act.passive" && root.trigger && !root.charges) {
    const stepId = `prog:${def.id}:root:charges:add:act.charges`;
    if (base.onlyId === undefined || stepId === base.onlyId) {
      const edited = cloneJson(def);
      (edited.root as PlainNode).charges = defaultCharges();
      const step = validateProgramTransform(base, progIndex, edited, {
        id: stepId,
        kind: "blockAdd",
        label: "Add Charge cap",
        targetId: def.id,
        path: "root",
        field: "act.charges",
        block: "act.charges",
        before: "Unbounded",
        after: "1 charge · 12 s",
      });
      if (step) out.push(step);
    }
  }
  if (!root.cost && BLOCKS[root.block]?.slots.cost && !(root.block === "act.passive" && !root.trigger)) {
    const stepId = `prog:${def.id}:root:cost:add:res.cost`;
    if (base.onlyId === undefined || stepId === base.onlyId) {
      const edited = cloneJson(def);
      (edited.root as PlainNode).cost = { block: "res.cost", bandwidth: 15 };
      const step = validateProgramTransform(base, progIndex, edited, {
        id: stepId,
        kind: "blockAdd",
        label: "Add Resource cost",
        targetId: def.id,
        path: "root",
        field: "res.cost",
        block: "res.cost",
        before: "Free cast",
        after: "15 Bandwidth",
      });
      if (step) out.push(step);
    }
  }

  for (const v of visited) {
    if (v.node.block !== "act.charges") continue;
    const existing = Array.isArray(v.node.sources) ? v.node.sources.filter(isPlainNode).map((n) => n.block) : [];
    for (const src of RECHARGE_SOURCES) {
      if (existing.indexOf(src.block) >= 0) continue;
      const stepId = `prog:${def.id}:${v.path}:sources:add:${src.block}`;
      if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
      const edited = cloneJson(def);
      if (!addChildNode(edited, v.path, "sources", cloneJson(src.node), BLOCKS)) continue;
      const step = validateProgramStep(base, progIndex, edited, {
        id: stepId,
        kind: "sourceAdd",
        direction: "up",
        label: `Add ${src.label}`,
        targetId: def.id,
        path: v.path,
        field: src.block,
        block: src.block,
        before: "—",
        after: src.value,
      });
      if (step) out.push(step);
    }
  }
}
