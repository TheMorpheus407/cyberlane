// Per-Program step generation: numeric parameters, universal stat scaling on amounts and valued numeric
// parameters, proc share, block additions/removals, and full Program removal — every candidate validated
// incrementally and priced by P(E).
import type { PriceContext } from "../pricing/price.ts";
import { BLOCKS } from "../programs/registry.ts";
import {
  BODY_SCALE_MAP,
  BODY_SCALE_STATS,
  MAX_BUILD_SCALE_PARTS,
  MAX_PARAM_SCALE_PARTS,
  emptyAmount,
  isScalableNumberParam,
  scaleCoeffMax,
  scaledParamCap,
} from "../programs/scaling.ts";
import type { Amount, CNode, NodeScaleMap, ParamSpec, ProgramDef, ScaleKey } from "../programs/types.ts";
import type { BuildRequest } from "../systems/commands.ts";
import { stepActivationsAndSources } from "./activations.ts";
import type { CompiledShopBase } from "./format.ts";
import {
  amountLabel,
  blockLabel,
  compileShopBase,
  formatParamValue,
  ruleForParam,
  validateLeafAddStep,
  validateProgramStep,
  validateProgramTransform,
  validateRemoveStep,
  validateScalarProgramStep,
} from "./format.ts";
import { stepBlockModes } from "./modes.ts";
import {
  AMOUNT_PART_SPECS,
  amountPartCap,
  canonicalScaleJson,
  compactAmount,
  describeAmount,
  describeValue,
  fmtPct,
  formatAmountPartShort,
  formatScaleShort,
  paramScaleStep,
  programAmounts,
  programValues,
  tidyNumber,
} from "./scaling.ts";
import { stepShapesAndWrappers } from "./shapes.ts";
import type { VisitedNode } from "./tree.ts";
import { cloneJson, inertParamKeys, nodeAtPath, patchDefAtPath, removeNodeAt, unwrapNodeAt, walkTree } from "./tree.ts";
import type { CatalogueData, CatalogueOptions, CatalogueStep, ProgramCatalogue, StepKind } from "./types.ts";

/** True if `step` on a post-use locked Program is refused by `programSellLocked` (removes, downgrades, or swaps blocks). */
export function isStepBlockedBySellLock(step: CatalogueStep): boolean {
  return (
    step.kind === "programRemove"
    || step.kind === "blockRemove"
    || step.kind === "shape"
    || step.kind === "activation"
    || step.kind === "hitRule"
    || step.kind === "mode"
    || step.kind === "conditionWrap"
    || step.direction === "down"
    || step.refund > 0
  );
}

/** Annotates `step` with post-use lock metadata when `lockSeconds > 0` and the step is blocked by the sell lock. */
export function applySellLockToStep(step: CatalogueStep, lockSeconds: number): CatalogueStep {
  if (lockSeconds <= 0 || !isStepBlockedBySellLock(step)) return step;
  const secs = Math.ceil(lockSeconds);
  return { ...step, lockedSeconds: secs, lockedReason: `Locked for ${secs}s after use` };
}

/** Symmetric coarse grid for long recharge times (1..16 s by 1 s, 18..30 s by 2 s, 35..180 s by 5 s). */
const RECHARGE_GRID: number[] = (() => {
  const grid: number[] = [];
  for (let s = 1; s <= 16; s++) grid.push(s);
  for (let s = 18; s <= 30; s += 2) grid.push(s);
  for (let s = 35; s <= 180; s += 5) grid.push(s);
  return grid;
})();

function rechargeTimeStep(current: number, dir: "up" | "down", min: number, max: number): number | null {
  if (dir === "up") {
    for (let i = RECHARGE_GRID.length - 1; i >= 0; i--) {
      if (RECHARGE_GRID[i] < current && RECHARGE_GRID[i] >= min) return RECHARGE_GRID[i];
    }
    return current > min ? min : null;
  }
  for (let i = 0; i < RECHARGE_GRID.length; i++) {
    if (RECHARGE_GRID[i] > current && RECHARGE_GRID[i] <= max) return RECHARGE_GRID[i];
  }
  return current < max ? max : null;
}

/** Numeric parameters whose edits affect `CompiledProgram` metadata (`castSeconds`, `maxCharges`, `cost`, `expansion`, or `aims`). */
const STRUCTURAL_NUMBER_PARAMS = new Set([
  "act.active.castTime",
  "act.charges.max",
  "act.channel.seconds",
  "act.channel.interval",
  "del.delay.repeat",
  "wld.zone.seconds",
  "wld.zone.interval",
  "hit.pierce.max",
  "hit.bounce.bounces",
  "del.split.count",
  "wld.summon.seconds",
  "wld.summon.interval",
  "wld.turret.seconds",
  "wld.turret.interval",
  "res.cost.integrity",
  "res.cost.bandwidth",
  "res.cost.energy",
  "res.cost.credits",
  "trg.on_attack_hit.chain",
  "trg.on_damage_taken.chain",
  "trg.on_program_hit.chain",
  "trg.chance.chain",
]);

function stepNumberParam(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  v: VisitedNode,
  nodeIdx: number,
  compiledNode: CNode | undefined,
  key: string,
  ps: Extract<ParamSpec, { kind: "number" }>,
  data: CatalogueData,
  out: CatalogueStep[],
): void {
  const rule = ruleForParam(v.node.block, key, ps, v.node, data);
  const raw = v.node[key];
  const current = typeof raw === "number" ? raw : ps.def;
  const hasKeyScale = compiledNode?.scales?.[key] !== undefined;
  const beforeBreakdown = hasKeyScale && compiledNode ? describeValue(v.node.block, key, ps, compiledNode.p, compiledNode.scales, base.standing) : null;
  const canFastPath = nodeIdx >= 0 && compiledNode !== undefined && !STRUCTURAL_NUMBER_PARAMS.has(`${v.node.block}.${key}`);
  const fmt = (val: number | undefined): string => {
    if (val === undefined) return "—";
    if ((rule.zeroIsMax || rule.zeroIsMin) && val === 0 && rule.zeroLabel) return rule.zeroLabel;
    return formatParamValue(val, ps.unit);
  };
  for (const dir of ["up", "down"] as const) {
    const stepId = `prog:${def.id}:${v.path}:${key}:${dir}`;
    if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
    let next: number | undefined;
    if (v.node.block === "rch.time" && key === "seconds" && current !== undefined) {
      const snapped = rechargeTimeStep(current, dir, ps.min, ps.max);
      if (snapped === null || snapped === current) continue;
      next = snapped;
    } else if (rule.zeroIsMax && current !== undefined) {
      const minFinite = Math.min(ps.max, ps.min > 0 ? ps.min : rule.step);
      if (dir === "up") {
        if (current === 0) continue;
        if (current >= ps.max) next = 0;
        else next = tidyNumber(Math.min(ps.max, ps.integer ? Math.round(current + rule.step) : current + rule.step));
      } else {
        if (current === 0) next = ps.max;
        else {
          const moved = tidyNumber(ps.integer ? Math.round(current - rule.step) : current - rule.step);
          if (moved < minFinite || moved === current) continue;
          next = moved;
        }
      }
    } else if (rule.zeroIsMin && current !== undefined) {
      const minFinite = Math.min(ps.max, ps.min > 0 ? ps.min : rule.step);
      if (dir === "up") {
        if (current === 0) next = ps.max;
        else {
          const moved = tidyNumber(ps.integer ? Math.round(current - rule.step) : current - rule.step);
          if (moved < minFinite || moved === current) continue;
          next = moved;
        }
      } else {
        if (current === 0) continue;
        if (current >= ps.max) next = 0;
        else next = tidyNumber(Math.min(ps.max, ps.integer ? Math.round(current + rule.step) : current + rule.step));
      }
    } else {
      const sign = rule.invert ? (dir === "up" ? -1 : 1) : dir === "up" ? 1 : -1;
      if (current === undefined) {
        if (dir !== "up") continue;
        next = Math.min(ps.max, Math.max(ps.min, ps.integer ? Math.round(rule.step) : tidyNumber(rule.step)));
      } else {
        const moved = tidyNumber(current + sign * rule.step);
        if (ps.optional && moved < ps.min && sign < 0) {
          next = undefined;
        } else {
          let clamped = Math.min(ps.max, Math.max(ps.min, moved));
          if (ps.integer) clamped = Math.round(clamped);
          clamped = tidyNumber(clamped);
          if (clamped === current) continue;
          next = clamped;
        }
      }
    }
    const dropsScale = (next === 0 && (rule.zeroIsMax || rule.zeroIsMin)) || (v.node.block === "hit.pierce" && key === "max" && next === 1);
    const afterBreakdown =
      beforeBreakdown && compiledNode && next !== undefined && !(next === 0 && (rule.zeroIsMax || rule.zeroIsMin))
        ? describeValue(v.node.block, key, ps, { ...compiledNode.p, [key]: next }, compiledNode.scales, base.standing)
        : null;
    const stepMeta = {
      id: stepId,
      kind: "param" as const,
      direction: dir,
      label: rule.label,
      targetId: def.id,
      path: v.path,
      field: key,
      block: v.node.block,
      before: fmt(current),
      after: fmt(next),
      ...(beforeBreakdown && afterBreakdown ? { resolvedBefore: beforeBreakdown.text, resolvedAfter: afterBreakdown.text } : {}),
    };
    if (canFastPath && !dropsScale && next !== undefined) {
      const step = validateScalarProgramStep(
        base,
        progIndex,
        nodeIdx,
        { ...compiledNode!.p, [key]: next },
        compiledNode!.scales,
        () => patchDefAtPath(def, v.path, (node) => ({ ...node, [key]: next })),
        stepMeta,
      );
      if (step) out.push(step);
      continue;
    }
    const edited = cloneJson(def);
    const target = nodeAtPath(edited, v.path);
    if (!target) continue;
    if (next === undefined) delete target[key];
    else target[key] = next;
    // Drop scaling on parameters that just transitioned to a non-scalable special state (e.g. 0 = Indestructible or pierce max = 1).
    if (target.scale && typeof target.scale === "object" && !Array.isArray(target.scale) && dropsScale) {
      const sc = target.scale as Record<string, unknown>;
      delete sc[v.node.block === "hit.pierce" ? "falloff" : key];
      if (Object.keys(sc).length === 0) delete target.scale;
    }
    const step = validateProgramStep(base, progIndex, edited, stepMeta);
    if (step) out.push(step);
  }
}

function stepParamScaling(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  v: VisitedNode,
  nodeIdx: number,
  compiledNode: CNode,
  key: string,
  ps: Extract<ParamSpec, { kind: "number" }>,
  inHeld: boolean,
  data: CatalogueData,
  out: CatalogueStep[],
): void {
  const rule = ruleForParam(v.node.block, key, ps, v.node, data);
  const baseVal = typeof compiledNode.p[key] === "number" ? (compiledNode.p[key] as number) : (ps.def ?? ps.min);
  const cap = scaledParamCap(v.node.block, key, ps, compiledNode.p, baseVal);
  const curScales = compiledNode.scales;
  const curEntry = curScales?.[key];
  const curScaleCount = curEntry ? Object.keys(curEntry).length : 0;
  const atCap = baseVal >= cap;
  let beforeBreakdown: ReturnType<typeof describeValue> | null = null;
  const getBefore = () => (beforeBreakdown ??= describeValue(v.node.block, key, ps, compiledNode.p, curScales, base.standing));

  for (let i = 0; i < BODY_SCALE_STATS.length; i++) {
    const s = BODY_SCALE_STATS[i];
    if (inHeld && ((v.node.block === "st.buff" && compiledNode.p.stat === s.key) || (v.node.block === "frm.stance" && compiledNode.p.gainStat === s.key))) {
      continue;
    }
    const cur = curEntry?.[s.key] ?? 0;
    const stepSize = paramScaleStep(v.node.block, key, ps, compiledNode.p, s.key, rule.step);
    const maxCoeff = scaleCoeffMax(v.node.block, key, ps, s.key, compiledNode.p);
    for (const dir of ["up", "down"] as const) {
      const stepId = `prog:${def.id}:${v.path}:${key}.${s.key}:${dir}`;
      if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
      if (dir === "up" && atCap) continue;
      if (dir === "up" && cur <= 0 && (curScaleCount >= MAX_PARAM_SCALE_PARTS || base.totalScaleParts >= MAX_BUILD_SCALE_PARTS)) continue;
      if (dir === "down" && cur <= 0) continue;
      const before = getBefore();
      if (dir === "up" && (before.capped || before.total >= cap)) continue;
      const next = dir === "up" ? tidyNumber(Math.min(maxCoeff, cur + stepSize)) : tidyNumber(Math.max(0, cur - stepSize));
      if (next === cur) continue;

      let nextScales: NodeScaleMap | undefined;
      const nextEntry: Partial<Record<typeof s.key, number>> = curEntry ? { ...curEntry } : {};
      if (next > 0) nextEntry[s.key] = next;
      else delete nextEntry[s.key];
      const nextMap: NodeScaleMap = curScales ? { ...curScales } : {};
      if (Object.keys(nextEntry).length > 0) nextMap[key] = nextEntry;
      else delete nextMap[key];
      nextScales = Object.keys(nextMap).length > 0 ? nextMap : undefined;

      const after = describeValue(v.node.block, key, ps, compiledNode.p, nextScales, base.standing);
      const step = validateScalarProgramStep(
        base,
        progIndex,
        nodeIdx,
        compiledNode.p,
        nextScales,
        () =>
          patchDefAtPath(def, v.path, (node) => {
            const scJson = canonicalScaleJson(nextScales);
            if (scJson) return { ...node, scale: scJson };
            const copy = { ...node };
            delete copy.scale;
            return copy;
          }),
        {
          id: stepId,
          kind: "scaling",
          direction: dir,
          label: `${rule.label} · ${s.label}`,
          targetId: def.id,
          path: v.path,
          field: `${key}.${s.key}`,
          block: v.node.block,
          before: formatScaleShort(cur, ps.unit, s),
          after: formatScaleShort(next, ps.unit, s),
          resolvedBefore: before.text,
          resolvedAfter: after.text,
          scalesParam: key,
          scaleStat: s.key,
        },
      );
      if (step) out.push(step);
    }
  }
}

function stepAmountParam(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  v: VisitedNode,
  nodeIdx: number,
  compiledNode: CNode | undefined,
  key: string,
  ps: Extract<ParamSpec, { kind: "amount" }>,
  inert: Set<string>,
  data: CatalogueData,
  out: CatalogueStep[],
): void {
  const standing = base.standing;
  const beforeBreakdown = describeAmount(v.node[key], standing, ps.max);
  const parts = emptyAmount();
  parts.flat = beforeBreakdown.flat;
  let curBodyScaleParts = 0;
  for (const t of beforeBreakdown.terms) {
    parts[t.key] = t.coefficient;
    if (t.key !== "perStack" && t.key !== "perMetre" && t.coefficient > 0) curBodyScaleParts++;
  }
  for (const spec of AMOUNT_PART_SPECS) {
    if (inert.has(`${key}.${spec.key}`)) continue;
    const meta = data.amountSteps[spec.key];
    const bodySpec = spec.bodyStat ? BODY_SCALE_MAP[spec.key as keyof typeof BODY_SCALE_MAP] : undefined;
    const stepSize =
      v.node.block === "dmg.dot"
        ? (meta?.dotStep ?? bodySpec?.dotStep ?? meta?.step ?? 5)
        : (meta?.step ?? bodySpec?.amtStep ?? 10);
    const cap = amountPartCap(spec.key);
    const cur = parts[spec.key];
    const label = amountLabel(v.node.block, spec.key, data);
    const kind: StepKind = spec.key === "flat" ? "param" : "scaling";
    const scaleMeta = spec.key === "flat" ? {} : { scalesParam: key, scaleStat: spec.key as ScaleKey };
    for (const dir of ["up", "down"] as const) {
      const stepId = `prog:${def.id}:${v.path}:${key}.${spec.key}:${dir}`;
      if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
      if (dir === "up" && spec.bodyStat && cur <= 0 && (curBodyScaleParts >= MAX_PARAM_SCALE_PARTS || base.totalScaleParts >= MAX_BUILD_SCALE_PARTS)) continue;
      const delta = dir === "up" ? stepSize : -stepSize;
      const next = tidyNumber(Math.min(cap, Math.max(0, cur + delta)));
      if (next === cur) continue;
      const tryVal = (val: number): CatalogueStep | null => {
        const nextParts: Amount = { ...parts, [spec.key]: val };
        const compact = compactAmount(nextParts);
        const afterBreakdown = describeAmount(compact, standing, ps.max);
        const stepMeta = {
          id: stepId,
          kind,
          direction: dir,
          label,
          targetId: def.id,
          path: v.path,
          field: `${key}.${spec.key}`,
          block: v.node.block,
          before: formatAmountPartShort(spec, cur),
          after: formatAmountPartShort(spec, val),
          resolvedBefore: beforeBreakdown.text,
          resolvedAfter: afterBreakdown.text,
          ...scaleMeta,
        };
        if (nodeIdx >= 0 && compiledNode) {
          return validateScalarProgramStep(
            base,
            progIndex,
            nodeIdx,
            { ...compiledNode.p, [key]: nextParts },
            compiledNode.scales,
            () => patchDefAtPath(def, v.path, (node) => ({ ...node, [key]: compact })),
            stepMeta,
          );
        }
        const edited = cloneJson(def);
        const target = nodeAtPath(edited, v.path);
        if (!target) return null;
        target[key] = compact;
        return validateProgramStep(base, progIndex, edited, stepMeta);
      };
      let step = tryVal(next);
      // If reducing flat to 0 makes an unscaled damage block illegal, allow stepping down to 1.
      if (step === null && dir === "down" && spec.key === "flat" && next === 0 && cur > 1) step = tryVal(1);
      if (step) out.push(step);
    }
  }
}

function isFriendlyHolder(v: VisitedNode): boolean {
  return (
    v.node.block === "del.self" ||
    v.node.block === "del.target_ally" ||
    v.node.side === "ally" ||
    v.node.side === "any" ||
    (v.node.block === "stk.stack" && v.node.on === "self")
  );
}

/**
 * True when a helpful effect added to `slot` of `v` lands where it helps: on the owner or an ally. It does not where
 * a delivery chose an enemy for the slot. A trigger's unit is an enemy too, but what a trigger runs itself is the
 * owner's (runtime.ts, resolveNode). Conditions and delays hand on the unit of the place they stand in.
 */
function helpfulLands(v: VisitedNode, slot: string, byPath: Map<string, VisitedNode>): boolean {
  let holder = v;
  let target = BLOCKS[v.node.block].slots[slot].target;
  while (target === "inherit") {
    const parent = byPath.get(holder.parentPath);
    if (!holder.hasUnit || !parent) return true;
    target = BLOCKS[parent.node.block].slots[holder.slot].target;
    holder = parent;
  }
  return target !== "unit" || isFriendlyHolder(holder) || BLOCKS[holder.node.block].category === "trigger";
}

function stepAdditionsAndRemovals(
  base: CompiledShopBase,
  progIndex: number,
  def: ProgramDef,
  visited: VisitedNode[],
  nodeIdxByPath: Map<string, number>,
  data: CatalogueData,
  out: CatalogueStep[],
): void {
  const byPath = new Map<string, VisitedNode>();
  for (const v of visited) byPath.set(v.path, v);
  for (const v of visited) {
    const spec = BLOCKS[v.node.block];
    if (!spec) continue;
    const friendly = isFriendlyHolder(v);
    const parentNodeIdx = nodeIdxByPath.get(v.path) ?? -1;
    for (const add of data.additions) {
      const addSpec = BLOCKS[add.node.block];
      if (!addSpec) continue;
      const isLeaf = Object.keys(addSpec.slots).length === 0 && (addSpec.aim === undefined || addSpec.aim === "none") && add.node.scale === undefined;
      for (const slot of add.slots) {
        const stepId = `prog:${def.id}:${v.path}:${slot}:add:${add.id}`;
        if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
        const ss = spec.slots[slot];
        if (!ss || ss.accepts.indexOf(addSpec.category) < 0) continue;
        const held = slot === "standing" || slot === "while";
        if (held && addSpec.sustainable !== true) continue;
        if (add.hostile && (ss.target !== "unit" || friendly)) continue;
        if (add.helpful && !helpfulLands(v, slot, byPath)) continue;
        const existing = v.node[slot];
        if (Array.isArray(existing) && existing.some((x) => typeof x === "object" && x !== null && (x as { block?: string }).block === add.node.block)) {
          continue;
        }
        if (!ss.many && existing !== undefined && !(typeof existing === "object" && existing !== null && (existing as { block?: string }).block === "hit.first")) {
          continue;
        }
        const meta = {
          id: stepId,
          kind: "blockAdd" as const,
          label: `Add ${add.label}`,
          targetId: def.id,
          path: v.path,
          field: add.node.block,
          block: add.node.block,
          before: slot === "hit" ? "1" : "—",
          after: add.value,
        };
        if (isLeaf && ss.many && parentNodeIdx >= 0 && !v.atCast && v.path !== "root") {
          const step = validateLeafAddStep(
            base,
            progIndex,
            parentNodeIdx,
            slot,
            add.node,
            addSpec,
            held,
            () => {
              const child = cloneJson(add.node);
              if (held) delete child.seconds;
              return patchDefAtPath(def, v.path, (node) => {
                const cur = node[slot];
                const nextList = Array.isArray(cur) ? cur.concat(child) : [child];
                return { ...node, [slot]: nextList };
              });
            },
            meta,
          );
          if (step) out.push(step);
          continue;
        }
        const child = cloneJson(add.node);
        if (held) delete child.seconds;
        const edited = patchDefAtPath(def, v.path, (node) => {
          if (ss.many) {
            const cur = node[slot];
            const nextList = Array.isArray(cur) ? cur.concat(child) : [child];
            return { ...node, [slot]: nextList };
          }
          return { ...node, [slot]: child };
        });
        if (!edited) continue;
        const step = validateProgramTransform(base, progIndex, edited, meta);
        if (step) out.push(step);
      }
    }
    if (v.path !== "root" && !(v.slot === "hit" && v.node.block === "hit.first")) {
      const stepId = `prog:${def.id}:${v.path}:remove`;
      if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
      const edited = cloneJson(def);
      const isWrapper = BLOCKS[v.node.block]?.category === "condition" || v.node.block === "del.delay";
      const removed = isWrapper && unwrapNodeAt(edited, v.path, "then") ? true : removeNodeAt(edited, v.path);
      if (!removed) continue;
      const step = validateProgramTransform(base, progIndex, edited, {
        id: stepId,
        kind: "blockRemove",
        label: `Remove ${blockLabel(v.node.block, data)}`,
        targetId: def.id,
        path: v.path,
        field: v.node.block,
        block: v.node.block,
        before: blockLabel(v.node.block, data),
        after: "—",
      });
      if (step) out.push(step);
    }
  }
}

export function removeProgramStep(base: CompiledShopBase, progIndex: number): CatalogueStep | null {
  const compiled = base.purchased[progIndex];
  if (!compiled) return null;
  return validateRemoveStep(base, progIndex, {
    id: `remove:${compiled.def.id}`,
    kind: "programRemove",
    direction: "down",
    label: `Remove ${compiled.name}`,
    targetId: compiled.def.id,
    path: "",
    field: compiled.def.id,
    block: "",
    before: compiled.name,
    after: "—",
  });
}

/** Computes all valid steps for one Program using an already-compiled build context. */
export function programCatalogueFromBase(base: CompiledShopBase, progIndex: number, data: CatalogueData, options?: CatalogueOptions): ProgramCatalogue | null {
  const compiled = base.purchased[progIndex];
  if (!compiled) return null;
  const progPrice = base.breakdown.programs.find((p) => p.id === compiled.id)?.credits ?? 0;
  const def = compiled.def;
  const visited = walkTree(def, BLOCKS);
  const nodeIdxByPath = new Map<string, number>();
  for (let i = 0; i < compiled.nodes.length; i++) nodeIdxByPath.set(compiled.nodes[i].path, i);
  const steps: CatalogueStep[] = [];

  for (const v of visited) {
    const spec = BLOCKS[v.node.block];
    if (!spec) continue;
    const inert = inertParamKeys(def, v, BLOCKS);
    const nodeIdx = nodeIdxByPath.get(v.path) ?? -1;
    const compiledNode = nodeIdx >= 0 ? compiled.nodes[nodeIdx] : undefined;
    const inHeld = (v.path.startsWith("root.standing[") || v.path.startsWith("root.while[")) && v.chain.indexOf("wld.zone") < 0;
    for (const key of Object.keys(spec.params)) {
      if (inert.has(key)) continue;
      const ps = spec.params[key];
      if (ps.kind === "number") {
        stepNumberParam(base, progIndex, def, v, nodeIdx, compiledNode, key, ps, data, steps);
        if (compiledNode && isScalableNumberParam(v.node.block, spec.category, key, ps, compiledNode.p, v.atCast, inHeld)) {
          stepParamScaling(base, progIndex, def, v, nodeIdx, compiledNode, key, ps, inHeld, data, steps);
        }
      } else if (ps.kind === "amount") {
        stepAmountParam(base, progIndex, def, v, nodeIdx, compiledNode, key, ps, inert, data, steps);
      }
    }
  }

  const hasDirectHit = compiled.nodes.some((n) => n.spec.countsAsHit === true);
  if (hasDirectHit) {
    const curProc = compiled.proc;
    for (const dir of ["up", "down"] as const) {
      const stepId = `prog:${def.id}:proc:${dir}`;
      if (base.onlyId !== undefined && stepId !== base.onlyId) continue;
      const next = tidyNumber(Math.min(1, Math.max(0, curProc + (dir === "up" ? data.procStep : -data.procStep))));
      if (next === curProc) continue;
      const edited: ProgramDef = { ...cloneJson(def), proc: next };
      const step = validateProgramStep(base, progIndex, edited, {
        id: stepId,
        kind: "proc",
        direction: dir,
        label: "On-hit proc share",
        targetId: def.id,
        path: "",
        field: "proc",
        block: "",
        before: fmtPct(curProc),
        after: fmtPct(next),
      });
      if (step) steps.push(step);
    }
  }

  stepBlockModes(base, progIndex, def, visited, steps);
  stepAdditionsAndRemovals(base, progIndex, def, visited, nodeIdxByPath, data, steps);
  stepShapesAndWrappers(base, progIndex, def, visited, steps);
  stepActivationsAndSources(base, progIndex, def, visited, steps);

  const rawRemove = removeProgramStep(base, progIndex);
  const rawLock = options?.sellLockSeconds?.[compiled.id] ?? 0;
  const lockSeconds = rawLock > 0 ? Math.ceil(rawLock) : 0;
  const remove = rawRemove ? applySellLockToStep(rawRemove, lockSeconds) : null;
  if (remove) steps.push(remove);
  const finalSteps = lockSeconds > 0 ? steps.map((st) => applySellLockToStep(st, lockSeconds)) : steps;

  return {
    id: compiled.id,
    name: compiled.name,
    kind: compiled.kind,
    price: Math.round(progPrice),
    amounts: programAmounts(compiled, base.standing),
    values: programValues(compiled, base.standing, data),
    steps: finalSteps,
    remove,
    ...(lockSeconds > 0 ? { sellLockSeconds: lockSeconds } : {}),
  };
}

/** Computes all valid steps (params, scaling, proc, block adds/removes, and full removal) for one Program. */
export function programCatalogue(
  pc: PriceContext,
  build: BuildRequest,
  programId: string,
  data: CatalogueData,
  options?: CatalogueOptions,
): ProgramCatalogue | null {
  const base = compileShopBase(pc, build);
  if (!base) return null;
  const progIndex = base.purchased.findIndex((p) => p.id === programId);
  if (progIndex < 0) return null;
  return programCatalogueFromBase(base, progIndex, data, options);
}
