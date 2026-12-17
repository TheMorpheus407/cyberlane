// Delivery-shape switching, hit-rule switching, and condition/delay wrapping for the shop catalogue.
import { BLOCKS } from "../programs/registry.ts";
import type { ProgramDef } from "../programs/types.ts";
import type { CompiledShopBase } from "./format.ts";
import { validateProgramTransform } from "./format.ts";
import type { VisitedNode } from "./tree.ts";
import { cloneJson, isPlainNode, nodeAtPath, replaceNodeAt } from "./tree.ts";
import type { CatalogueStep, PlainNode } from "./types.ts";

export interface ShapeTemplate {
  block: string;
  label: string;
  slot: string;
  friendly: boolean;
  hostile: boolean;
  make(payload: PlainNode[], range: number, radius: number, ally: boolean): PlainNode;
}

const clamp = (v: number, lo: number, hi: number): number => Math.min(hi, Math.max(lo, v));

const SHAPES: ShapeTemplate[] = [
  {
    block: "del.line", label: "Skillshot line", slot: "onHit", friendly: false, hostile: true,
    make: (p, r) => ({ block: "del.line", range: clamp(r, 3, 20), width: 0.8, speed: 24, onHit: p }),
  },
  {
    block: "del.line_area", label: "Line sweep", slot: "effects", friendly: false, hostile: true,
    make: (p, r) => ({ block: "del.line_area", range: clamp(r, 3, 18), width: 1.5, effects: p }),
  },
  {
    block: "del.cone", label: "Cone", slot: "effects", friendly: false, hostile: true,
    make: (p, r) => ({ block: "del.cone", range: clamp(r, 3, 12), angle: 60, effects: p }),
  },
  {
    block: "del.circle", label: "Ground circle", slot: "effects", friendly: true, hostile: true,
    make: (p, r, rad, ally) => ({ block: "del.circle", range: clamp(r, 3, 18), radius: clamp(rad, 1, 6), ...(ally ? { side: "ally" } : {}), effects: p }),
  },
  {
    block: "del.nova", label: "Nova around self", slot: "effects", friendly: true, hostile: true,
    make: (p, _r, rad, ally) => ({ block: "del.nova", radius: clamp(rad, 1.5, 8), ...(ally ? { side: "ally" } : {}), effects: p }),
  },
  {
    block: "del.target_enemy", label: "Targeted enemy", slot: "effects", friendly: false, hostile: true,
    make: (p, r) => ({ block: "del.target_enemy", range: clamp(r, 3, 14), effects: p }),
  },
  {
    block: "del.target_ally", label: "Targeted ally", slot: "effects", friendly: true, hostile: false,
    make: (p, r) => ({ block: "del.target_ally", range: clamp(r, 3, 14), effects: p }),
  },
  {
    block: "del.self", label: "Self only", slot: "effects", friendly: true, hostile: false,
    make: (p) => ({ block: "del.self", effects: p }),
  },
  {
    block: "del.global", label: "Global", slot: "effects", friendly: true, hostile: true,
    make: (p, _r, _rad, ally) => ({ block: "del.global", side: ally ? "ally" : "enemy", effects: p }),
  },
  {
    block: "del.attack", label: "Empower next attack", slot: "onHit", friendly: false, hostile: true,
    make: (p) => ({ block: "del.attack", count: 1, window: 5, onHit: p }),
  },
  {
    block: "wld.zone", label: "Persistent zone", slot: "effects", friendly: true, hostile: true,
    make: (p, _r, rad, ally) => ({ block: "wld.zone", radius: clamp(rad, 1.5, 6), seconds: 3, interval: 0.5, ...(ally ? { side: "ally" } : {}), effects: p }),
  },
  {
    block: "wld.trap", label: "Ground trap", slot: "onTrigger", friendly: false, hostile: true,
    make: (p, r, rad) => ({ block: "wld.trap", range: clamp(r, 3, 14), radius: clamp(rad, 1, 3), arm: 1, seconds: 60, onTrigger: p }),
  },
];

export const SHAPE_BY_BLOCK: Record<string, ShapeTemplate> = Object.fromEntries(SHAPES.map((s) => [s.block, s]));

const HIT_RULES: { block: string; label: string; node: PlainNode }[] = [
  { block: "hit.first", label: "Stop on first hit", node: { block: "hit.first" } },
  { block: "hit.pierce", label: "Pierce targets", node: { block: "hit.pierce", max: 2, falloff: 0.85 } },
  { block: "hit.return", label: "Return to sender", node: { block: "hit.return", max: 2, factor: 0.5 } },
  { block: "hit.bounce", label: "Bounce between targets", node: { block: "hit.bounce", bounces: 2, bounceRange: 5, falloff: 0.85 } },
  { block: "hit.stick", label: "Stick and detonate", node: { block: "hit.stick", delay: 2 } },
];

export function payloadOf(node: PlainNode): PlainNode[] {
  for (const slot of ["onHit", "effects", "onTrigger", "then", "atPoint"]) {
    const v = node[slot];
    if (Array.isArray(v) && v.length > 0) return v.filter(isPlainNode).map(cloneJson);
  }
  return [];
}

export function isHelpfulPayload(nodes: PlainNode[]): boolean {
  if (nodes.length === 0) return false;
  return nodes.every((n) => BLOCKS[n.block]?.helpful === true);
}

/** Emits shape-switch, hit-rule-switch, and condition/delay wrapper steps for `def`. */
export function stepShapesAndWrappers(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  visited: VisitedNode[],
  out: CatalogueStep[],
): void {
  const byPath = new Map<string, VisitedNode>();
  for (const item of visited) byPath.set(item.path, item);
  const enclosingReach = (v: VisitedNode): number => {
    let reach = Infinity;
    let cur: VisitedNode | undefined = byPath.get(v.parentPath);
    while (cur) {
      const b = cur.node.block;
      const r = typeof cur.node.range === "number" ? (cur.node.range as number) : undefined;
      const rad = typeof cur.node.radius === "number" ? (cur.node.radius as number) : undefined;
      if (b === "del.circle" && r !== undefined && rad !== undefined) reach = Math.min(reach, r + rad);
      else if (b === "del.nova" && rad !== undefined) reach = Math.min(reach, rad);
      else if ((b === "del.line" || b === "del.line_area" || b === "del.cone" || b === "del.target_enemy" || b === "del.target_ally") && r !== undefined) {
        reach = Math.min(reach, r);
      }
      cur = cur.parentPath ? byPath.get(cur.parentPath) : undefined;
    }
    return reach;
  };
  for (const v of visited) {
    const currentShape = SHAPE_BY_BLOCK[v.node.block];
    if (currentShape) {
      const payload = payloadOf(v.node);
      if (payload.length > 0) {
        const ally = v.node.side === "ally" || v.node.block === "del.target_ally" || v.node.block === "del.self" || isHelpfulPayload(payload);
        const range = typeof v.node.range === "number" ? (v.node.range as number) : 7;
        const radius = typeof v.node.radius === "number" ? (v.node.radius as number) : 2.5;
        // A trigger has no aim: a delivery that needs a unit to be aimed at would never land below it.
        const inTrigger = v.chain.some((b) => BLOCKS[b]?.category === "trigger");
        for (const target of SHAPES) {
          if (target.block === v.node.block) continue;
          if (ally && !target.friendly) continue;
          if (!ally && !target.hostile) continue;
          const aim = BLOCKS[target.block]?.aim;
          if (inTrigger && (aim === "enemy" || aim === "ally")) continue;
          const stepId = `prog:${def.id}:${v.path}:shape:${target.block}`;
          if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
          const edited = cloneJson(def);
          if (!replaceNodeAt(edited, v.path, target.make(cloneJson(payload), range, radius, ally))) continue;
          const step = validateProgramTransform(base, progIndex, edited, {
            id: stepId,
            kind: "shape",
            label: `Shape: ${target.label}`,
            targetId: def.id,
            path: v.path,
            field: target.block,
            block: target.block,
            before: currentShape.label,
            after: target.label,
          });
          if (step) out.push(step);
        }
      }
    } else if (v.parentBlock === "act.active" && v.slot === "do" && BLOCKS[v.node.block]?.helpful === true) {
      for (const target of SHAPES) {
        if (!target.friendly || target.block === "del.self") continue;
        const stepId = `prog:${def.id}:${v.path}:shape:${target.block}`;
        if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
        const edited = cloneJson(def);
        if (!replaceNodeAt(edited, v.path, target.make([cloneJson(v.node)], 6, 2.5, true))) continue;
        const step = validateProgramTransform(base, progIndex, edited, {
          id: stepId,
          kind: "shape",
          label: `Shape: ${target.label}`,
          targetId: def.id,
          path: v.path,
          field: target.block,
          block: target.block,
          before: "Self cast",
          after: target.label,
        });
        if (step) out.push(step);
      }
    }
    if (v.node.block === "del.line") {
      const curHit = isPlainNode(v.node.hit) ? v.node.hit.block : "hit.first";
      const curHitLabel = HIT_RULES.find((h) => h.block === curHit)?.label ?? "Stop on first hit";
      for (const hr of HIT_RULES) {
        if (hr.block === curHit) continue;
        const stepId = `prog:${def.id}:${v.path}:hit:${hr.block}`;
        if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
        const edited = cloneJson(def);
        const line = nodeAtPath(edited, v.path);
        if (!line) continue;
        line.hit = cloneJson(hr.node);
        if (hr.block === "hit.stick" && (!Array.isArray(line.onEnd) || line.onEnd.length === 0)) {
          line.onEnd = [{ block: "del.nova", radius: 2.5, effects: [{ block: "dmg.direct", amount: 30, type: "tech" }] }];
        }
        const step = validateProgramTransform(base, progIndex, edited, {
          id: stepId,
          kind: "hitRule",
          label: `Hit rule: ${hr.label}`,
          targetId: def.id,
          path: v.path,
          field: hr.block,
          block: hr.block,
          before: curHitLabel,
          after: hr.label,
        });
        if (step) out.push(step);
      }
    }
    if (v.path !== "root" && v.index !== null && v.chain.length <= 3 && v.slot !== "standing" && v.slot !== "while") {
      const parentSpec = BLOCKS[v.parentBlock];
      const slotSpec = parentSpec?.slots[v.slot];
      if (!slotSpec) continue;
      const isCondition = BLOCKS[v.node.block]?.category === "condition";
      if (!isCondition && slotSpec.accepts.indexOf("condition") >= 0) {
        const who = v.hasUnit ? "target" : "self";
        const reach = enclosingReach(v);
        const belowDist = reach <= 5 ? Math.max(1, Math.floor(reach * 0.6 * 2) / 2) : 5;
        const aboveDist = reach <= 6 ? Math.max(1, Math.floor(reach * 0.5 * 2) / 2) : 6;
        const wrappers: { id: string; block: string; label: string; after: string; make(): PlainNode }[] = [
          { id: "cnd.hp.below", block: "cnd.hp", label: "Condition: low Integrity", after: "Below 50%", make: () => ({ block: "cnd.hp", who, below: 0.5, then: [cloneJson(v.node)] }) },
          { id: "cnd.time_in_state", block: "cnd.time_in_state", label: "Condition: undamaged", after: "Undamaged 3 s", make: () => ({ block: "cnd.time_in_state", state: "undamaged", seconds: 3, then: [cloneJson(v.node)] }) },
          { id: "cnd.terrain.wall", block: "cnd.terrain", label: "Condition: near wall", after: "Near wall 1.5 m", make: () => ({ block: "cnd.terrain", who, near: "wall", radius: 1.5, then: [cloneJson(v.node)] }) },
          ...(v.hasUnit
            ? [
                { id: "cnd.target_status", block: "cnd.target_status", label: "Condition: target CC'd", after: "Target under CC", make: () => ({ block: "cnd.target_status", status: "cc", then: [cloneJson(v.node)] }) },
                { id: "cnd.facing.behind", block: "cnd.facing", label: "Condition: from behind", after: "Behind target", make: () => ({ block: "cnd.facing", relation: "behind", then: [cloneJson(v.node)] }) },
                { id: "cnd.isolation", block: "cnd.isolation", label: "Condition: isolated target", after: "Isolated 5 m", make: () => ({ block: "cnd.isolation", radius: 5, then: [cloneJson(v.node)] }) },
                { id: "cnd.line_of_sight", block: "cnd.line_of_sight", label: "Condition: line of sight", after: "Clear LoS", make: () => ({ block: "cnd.line_of_sight", from: "caster", then: [cloneJson(v.node)] }) },
                ...(reach > 1
                  ? [
                      { id: "cnd.distance.below", block: "cnd.distance", label: "Condition: close range", after: `Within ${belowDist} m`, make: () => ({ block: "cnd.distance", from: "caster", below: belowDist, then: [cloneJson(v.node)] }) },
                      { id: "cnd.distance.above", block: "cnd.distance", label: "Condition: long range", after: `Beyond ${aboveDist} m`, make: () => ({ block: "cnd.distance", from: "caster", above: aboveDist, then: [cloneJson(v.node)] }) },
                    ]
                  : []),
              ]
            : []),
        ];
        for (const w of wrappers) {
          const stepId = `prog:${def.id}:${v.path}:wrap:${w.id}`;
          if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
          const edited = cloneJson(def);
          if (!replaceNodeAt(edited, v.path, w.make())) continue;
          const step = validateProgramTransform(base, progIndex, edited, {
            id: stepId,
            kind: "conditionWrap",
            label: w.label,
            targetId: def.id,
            path: v.path,
            field: w.block,
            block: w.block,
            before: "Always",
            after: w.after,
          });
          if (step) out.push(step);
        }
      }
      if (v.node.block !== "del.delay" && !isCondition && slotSpec.accepts.indexOf("delivery") >= 0) {
        const stepId = `prog:${def.id}:${v.path}:wrap:del.delay`;
        if (base.onlyId === undefined || stepId === base.onlyId) {
          const edited = cloneJson(def);
          const delayed: PlainNode = { block: "del.delay", seconds: 0.5, then: [cloneJson(v.node)] };
          if (replaceNodeAt(edited, v.path, delayed)) {
            const step = validateProgramTransform(base, progIndex, edited, {
              id: stepId,
              kind: "conditionWrap",
              label: "Add Delay",
              targetId: def.id,
              path: v.path,
              field: "del.delay",
              block: "del.delay",
              before: "Immediate",
              after: "0.5 s delay",
            });
            if (step) out.push(step);
          }
        }
      }
    }
  }
}
