// Per-Program step generation: numeric parameters, universal stat scaling on amounts and valued numeric
// parameters, proc share, block additions/removals, and full Program removal — every candidate validated
// incrementally and priced by P(E).
#include "sim/shop/programSteps.h"
#include "sim/programs/registry.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/shop/activations.h"
#include "sim/shop/modes.h"
#include "sim/shop/scaling.h"
#include "sim/shop/shapes.h"
#include "sim/shop/tree.h"

namespace cl::sim {

static base::Array<double> RECHARGE_GRID();
static base::Null<double> rechargeTimeStep(double current, StepDirection dir, double min, double max);
static base::Set<std::string> STRUCTURAL_NUMBER_PARAMS();
static void stepNumberParam(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, double nodeIdx,
                            base::Opt<base::Ref<CNode>> compiledNode, std::string key, base::Ref<ParamSpecNumber> ps, base::Ref<CatalogueData> data,
                            base::Array<base::Ref<CatalogueStep>> out);
static void stepParamScaling(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, double nodeIdx,
                             base::Ref<CNode> compiledNode, std::string key, base::Ref<ParamSpecNumber> ps, bool inHeld,
                             base::Ref<CatalogueData> data, base::Array<base::Ref<CatalogueStep>> out);
static void stepAmountParam(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, double nodeIdx,
                            base::Opt<base::Ref<CNode>> compiledNode, std::string key, base::Ref<ParamSpecAmount> ps, base::Set<std::string> inert,
                            base::Ref<CatalogueData> data, base::Array<base::Ref<CatalogueStep>> out);
static bool isFriendlyHolder(base::Ref<VisitedNode> v);
static void stepAdditionsAndRemovals(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def,
                                     base::Array<base::Ref<VisitedNode>> visited, base::Map<std::string, double> nodeIdxByPath,
                                     base::Ref<CatalogueData> data, base::Array<base::Ref<CatalogueStep>> out);

/** True if `step` on a post-use locked Program is refused by `programSellLocked` (removes, downgrades, or swaps blocks). */
bool isStepBlockedBySellLock(base::Ref<CatalogueStep> step) {
  return step->kind == StepKind::programRemove || step->kind == StepKind::blockRemove || step->kind == StepKind::shape ||
         step->kind == StepKind::activation || step->kind == StepKind::hitRule || step->kind == StepKind::mode ||
         step->kind == StepKind::conditionWrap || step->direction == StepDirection::down || step->refund > 0;
}

/** Annotates `step` with post-use lock metadata when `lockSeconds > 0` and the step is blocked by the sell lock. */
base::Ref<CatalogueStep> applySellLockToStep(base::Ref<CatalogueStep> step, double lockSeconds) {
  if (lockSeconds <= 0 || !isStepBlockedBySellLock(step)) return step;
  const double secs = base::ceil(lockSeconds);
  const auto copy = base::make<CatalogueStep>(*step);
  copy->lockedSeconds = secs;
  copy->lockedReason = base::cat("Locked for ", secs, "s after use");
  return copy;
}

/** Symmetric coarse grid for long recharge times (1..16 s by 1 s, 18..30 s by 2 s, 35..180 s by 5 s). */
static base::Array<double> RECHARGE_GRID() {
  static thread_local const base::Array<double> value = [] {
    const base::Array<double> grid;
    for (double s = 1; s <= 16; s++) grid.push(s);
    for (double s = 18; s <= 30; s += 2) grid.push(s);
    for (double s = 35; s <= 180; s += 5) grid.push(s);
    return grid;
  }();
  return value;
}

static base::Null<double> rechargeTimeStep(double current, StepDirection dir, double min, double max) {
  if (dir == StepDirection::up) {
    for (double i = RECHARGE_GRID().length() - 1; i >= 0; i--) {
      if (RECHARGE_GRID()[i] < current && RECHARGE_GRID()[i] >= min) return RECHARGE_GRID()[i];
    }
    return current > min ? base::Null<double>(min) : base::none;
  }
  for (double i = 0; i < RECHARGE_GRID().length(); i++) {
    if (RECHARGE_GRID()[i] > current && RECHARGE_GRID()[i] <= max) return RECHARGE_GRID()[i];
  }
  return current < max ? base::Null<double>(max) : base::none;
}

/** Numeric parameters whose edits affect `CompiledProgram` metadata (`castSeconds`, `maxCharges`, `cost`, `expansion`, or `aims`). */
static base::Set<std::string> STRUCTURAL_NUMBER_PARAMS() {
  static thread_local const auto value = base::Set<std::string>::from(base::Array<std::string>{
      "act.active.castTime",      "act.charges.max",     "act.channel.seconds", "act.channel.interval",    "del.delay.repeat",
      "wld.zone.seconds",         "wld.zone.interval",   "hit.pierce.max",      "hit.bounce.bounces",      "del.split.count",
      "wld.summon.seconds",       "wld.summon.interval", "wld.turret.seconds",  "wld.turret.interval",     "res.cost.integrity",
      "res.cost.bandwidth",       "res.cost.energy",     "res.cost.credits",    "trg.on_attack_hit.chain", "trg.on_damage_taken.chain",
      "trg.on_program_hit.chain", "trg.chance.chain",
  });
  return value;
}

static void stepNumberParam(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, double nodeIdx,
                            base::Opt<base::Ref<CNode>> compiledNode, std::string key, base::Ref<ParamSpecNumber> ps, base::Ref<CatalogueData> data,
                            base::Array<base::Ref<CatalogueStep>> out) {
  const auto rule = ruleForParam(v->node->block, key, ps, *v->node, data);
  const auto raw = v->node->get(key).orElse(base::Json());
  const auto current = raw.isNumber() ? base::Opt<double>(raw.asNumber()) : ps->def;
  const bool hasKeyScale = compiledNode && compiledNode->scales && compiledNode->scales->has(key);
  const base::Null<base::Ref<ValueBreakdown>> beforeBreakdown =
      hasKeyScale && compiledNode
          ? base::Null<base::Ref<ValueBreakdown>>(describeValue(v->node->block, key, ps, compiledNode->p, compiledNode->scales, base_->standing))
          : base::none;
  const bool canFastPath = nodeIdx >= 0 && compiledNode && !STRUCTURAL_NUMBER_PARAMS().has(base::cat(v->node->block, ".", key));
  const auto fmt = [&](base::Opt<double> val) -> std::string {
    if (!val.has()) return "—";
    if ((rule->zeroIsMax.orElse(false) || rule->zeroIsMin.orElse(false)) && val == 0 && rule->zeroLabel.has() && !rule->zeroLabel->empty())
      return *rule->zeroLabel;
    return formatParamValue(*val, ps->unit);
  };
  for (const auto& dir : base::Array<StepDirection>{StepDirection::up, StepDirection::down}) {
    const auto stepId = base::cat("prog:", def->id, ":", v->path, ":", key, ":", base::str(dir));
    if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
    base::Opt<double> next;
    if (v->node->block == "rch.time" && key == "seconds" && current.has()) {
      const auto snapped = rechargeTimeStep(*current, dir, ps->min, ps->max);
      if (snapped == base::none || *snapped == *current) continue;
      next = snapped;
    } else if (rule->zeroIsMax.orElse(false) && current.has()) {
      const double minFinite = base::min(ps->max, ps->min > 0 ? ps->min : rule->step);
      if (dir == StepDirection::up) {
        if (current == 0) continue;
        if (*current >= ps->max)
          next = 0;
        else
          next = tidyNumber(base::min(ps->max, ps->integer.orElse(false) ? base::round(*current + rule->step) : *current + rule->step));
      } else {
        if (current == 0)
          next = ps->max;
        else {
          const double moved = tidyNumber(ps->integer.orElse(false) ? base::round(*current - rule->step) : *current - rule->step);
          if (moved < minFinite || moved == current) continue;
          next = moved;
        }
      }
    } else if (rule->zeroIsMin.orElse(false) && current.has()) {
      const double minFinite = base::min(ps->max, ps->min > 0 ? ps->min : rule->step);
      if (dir == StepDirection::up) {
        if (current == 0)
          next = ps->max;
        else {
          const double moved = tidyNumber(ps->integer.orElse(false) ? base::round(*current - rule->step) : *current - rule->step);
          if (moved < minFinite || moved == current) continue;
          next = moved;
        }
      } else {
        if (current == 0) continue;
        if (*current >= ps->max)
          next = 0;
        else
          next = tidyNumber(base::min(ps->max, ps->integer.orElse(false) ? base::round(*current + rule->step) : *current + rule->step));
      }
    } else {
      const double sign = rule->invert.orElse(false) ? (dir == StepDirection::up ? -1 : 1) : dir == StepDirection::up ? 1 : -1;
      if (!current.has()) {
        if (dir != StepDirection::up) continue;
        next = base::min(ps->max, base::max(ps->min, ps->integer.orElse(false) ? base::round(rule->step) : tidyNumber(rule->step)));
      } else {
        const double moved = tidyNumber(*current + sign * rule->step);
        if (ps->optional.orElse(false) && moved < ps->min && sign < 0) {
          next = base::none;
        } else {
          double clamped = base::min(ps->max, base::max(ps->min, moved));
          if (ps->integer.orElse(false)) clamped = base::round(clamped);
          clamped = tidyNumber(clamped);
          if (clamped == current) continue;
          next = clamped;
        }
      }
    }
    const bool dropsScale = (next == 0 && (rule->zeroIsMax.orElse(false) || rule->zeroIsMin.orElse(false))) ||
                            (v->node->block == "hit.pierce" && key == "max" && next == 1);
    base::Null<base::Ref<ValueBreakdown>> afterBreakdown;
    if (beforeBreakdown && compiledNode && next.has() && !(next == 0 && (rule->zeroIsMax.orElse(false) || rule->zeroIsMin.orElse(false)))) {
      const auto p = compiledNode->p.clone();
      p.set(key, *next);
      afterBreakdown = describeValue(v->node->block, key, ps, p, compiledNode->scales, base_->standing);
    }
    const auto stepMeta = base::make<CandidateMeta>({.id = stepId,
                                                     .kind = StepKind::param,
                                                     .direction = dir,
                                                     .label = rule->label,
                                                     .targetId = def->id,
                                                     .path = v->path,
                                                     .field = key,
                                                     .block = v->node->block,
                                                     .before = fmt(current),
                                                     .after = fmt(next)});
    if (beforeBreakdown && afterBreakdown) {
      stepMeta->resolvedBefore = beforeBreakdown->text;
      stepMeta->resolvedAfter = afterBreakdown->text;
    }
    if (canFastPath && !dropsScale && next.has()) {
      const auto p = compiledNode->p.clone();
      p.set(key, *next);
      const auto step = validateScalarProgramStep(
          base_, progIndex, nodeIdx, p, compiledNode->scales,
          [&] {
            return patchDefAtPath(def, v->path, [&](base::Ref<PlainNode> node) {
              const auto copy = base::make<PlainNode>({node->clone(), node->block});
              copy->set(key, *next);
              return copy;
            });
          },
          stepMeta);
      if (step) out.push(*step);
      continue;
    }
    const auto edited = cloneJson(def);
    const auto target = nodeAtPath(edited, v->path);
    if (!target) continue;
    if (!next.has())
      target->del(key);
    else
      target->set(key, *next);
    // Drop scaling on parameters that just transitioned to a non-scalable special state (e.g. 0 = Indestructible or pierce max = 1).
    if (target->get("scale").orElse(base::Json()).isObject() && dropsScale) {
      const auto sc = (**target)["scale"].asObject();
      sc.del(v->node->block == "hit.pierce" ? "falloff" : key);
      if (sc.keys().length() == 0) target->del("scale");
    }
    const auto step = validateProgramStep(base_, progIndex, edited, stepMeta);
    if (step) out.push(*step);
  }
}

static void stepParamScaling(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, double nodeIdx,
                             base::Ref<CNode> compiledNode, std::string key, base::Ref<ParamSpecNumber> ps, bool inHeld,
                             base::Ref<CatalogueData> data, base::Array<base::Ref<CatalogueStep>> out) {
  const auto rule = ruleForParam(v->node->block, key, ps, *v->node, data);
  const auto raw = compiledNode->p.get(key).orElse(base::Json());
  const double baseVal = raw.isNumber() ? raw.asNumber() : ps->def.orElse(ps->min);
  const double cap = scaledParamCap(v->node->block, key, ps, compiledNode->p, baseVal);
  const auto curScales = compiledNode->scales;
  const auto curEntry = curScales ? curScales->get(key) : base::none;
  const double curScaleCount = curEntry ? curEntry->keys().length() : 0;
  const bool atCap = baseVal >= cap;
  base::Null<base::Ref<ValueBreakdown>> beforeBreakdown;
  const auto getBefore = [&] {
    if (!beforeBreakdown) beforeBreakdown = describeValue(v->node->block, key, ps, compiledNode->p, curScales, base_->standing);
    return *beforeBreakdown;
  };

  for (double i = 0; i < BODY_SCALE_STATS().length(); i++) {
    const auto s = BODY_SCALE_STATS()[i];
    if (inHeld && ((v->node->block == "st.buff" && compiledNode->p.get("stat").orElse(base::Json()) == base::str(s->key)) ||
                   (v->node->block == "frm.stance" && compiledNode->p.get("gainStat").orElse(base::Json()) == base::str(s->key))))
      continue;
    const double cur = curEntry ? curEntry->get(s->key).orElse(0) : 0;
    const double stepSize = paramScaleStep(v->node->block, key, ps, compiledNode->p, s->key, rule->step);
    const double maxCoeff = scaleCoeffMax(v->node->block, key, ps, s->key, compiledNode->p);
    for (const auto& dir : base::Array<StepDirection>{StepDirection::up, StepDirection::down}) {
      const auto stepId = base::cat("prog:", def->id, ":", v->path, ":", key, ".", base::str(s->key), ":", base::str(dir));
      if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
      if (dir == StepDirection::up && atCap) continue;
      if (dir == StepDirection::up && cur <= 0 && (curScaleCount >= MAX_PARAM_SCALE_PARTS || base_->totalScaleParts >= MAX_BUILD_SCALE_PARTS))
        continue;
      if (dir == StepDirection::down && cur <= 0) continue;
      const auto before = getBefore();
      if (dir == StepDirection::up && (before->capped || before->total >= cap)) continue;
      const double next = dir == StepDirection::up ? tidyNumber(base::min(maxCoeff, cur + stepSize)) : tidyNumber(base::max(0, cur - stepSize));
      if (next == cur) continue;

      base::Opt<NodeScaleMap> nextScales;
      const auto nextEntry = curEntry ? curEntry->clone() : base::Record<double, BodyScaleKey>();
      if (next > 0)
        nextEntry.set(s->key, next);
      else
        nextEntry.del(s->key);
      const auto nextMap = curScales ? curScales->clone() : NodeScaleMap();
      if (nextEntry.keys().length() > 0)
        nextMap.set(key, nextEntry);
      else
        nextMap.del(key);
      nextScales = nextMap.keys().length() > 0 ? base::Opt<NodeScaleMap>(nextMap) : base::none;

      const auto after = describeValue(v->node->block, key, ps, compiledNode->p, nextScales, base_->standing);
      const auto step = validateScalarProgramStep(
          base_, progIndex, nodeIdx, compiledNode->p, nextScales,
          [&] {
            return patchDefAtPath(def, v->path, [&](base::Ref<PlainNode> node) {
              const auto scJson = canonicalScaleJson(nextScales);
              if (scJson) {
                const auto result = base::make<PlainNode>({node->clone(), node->block});
                result->set("scale", base::toJson(*scJson));
                return result;
              }
              const auto copy = base::make<PlainNode>({node->clone(), node->block});
              copy->del("scale");
              return copy;
            });
          },
          base::make<CandidateMeta>({.id = stepId,
                                     .kind = StepKind::scaling,
                                     .direction = dir,
                                     .label = base::cat(rule->label, " · ", s->label),
                                     .targetId = def->id,
                                     .path = v->path,
                                     .field = base::cat(key, ".", base::str(s->key)),
                                     .block = v->node->block,
                                     .before = formatScaleShort(cur, ps->unit, s),
                                     .after = formatScaleShort(next, ps->unit, s),
                                     .resolvedBefore = before->text,
                                     .resolvedAfter = after->text,
                                     .scalesParam = key,
                                     .scaleStat = base::enumFrom<ScaleKey>(base::str(s->key))}));
      if (step) out.push(*step);
    }
  }
}

static void stepAmountParam(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, double nodeIdx,
                            base::Opt<base::Ref<CNode>> compiledNode, std::string key, base::Ref<ParamSpecAmount> ps, base::Set<std::string> inert,
                            base::Ref<CatalogueData> data, base::Array<base::Ref<CatalogueStep>> out) {
  const auto standing = base_->standing;
  const auto beforeBreakdown = describeAmount(v->node->get(key).orElse(base::Json()), standing, ps->max);
  const auto parts = emptyAmount();
  parts->flat = beforeBreakdown->flat;
  double curBodyScaleParts = 0;
  for (const auto& t : beforeBreakdown->terms) {
    base::setField(parts, base::str(t->key), t->coefficient);
    if (t->key != ScaleKey::perStack && t->key != ScaleKey::perMetre && t->coefficient > 0) curBodyScaleParts++;
  }
  for (const auto& spec : AMOUNT_PART_SPECS()) {
    if (inert.has(base::cat(key, ".", spec->key))) continue;
    const auto meta = data->amountSteps.get(spec->key);
    const auto bodySpec = spec->bodyStat ? BODY_SCALE_MAP().get(*base::enumFrom<BodyScaleKey>(spec->key)) : base::none;
    const double stepSize = v->node->block == "dmg.dot" ? (meta && meta->dotStep.has() ? *meta->dotStep
                                                           : bodySpec                  ? bodySpec->dotStep
                                                           : meta                      ? meta->step
                                                                                       : 5)
                                                        : (meta       ? meta->step
                                                           : bodySpec ? bodySpec->amtStep
                                                                      : 10);
    const double cap = amountPartCap(spec->key);
    const double cur = base::field<double>(parts, spec->key);
    const auto label = amountLabel(v->node->block, spec->key, data);
    const StepKind kind = spec->key == "flat" ? StepKind::param : StepKind::scaling;
    const auto scalesParam = spec->key == "flat" ? base::Opt<std::string>() : base::Opt<std::string>(key);
    const auto scaleStat = spec->key == "flat" ? base::none : base::enumFrom<ScaleKey>(spec->key);
    for (const auto& dir : base::Array<StepDirection>{StepDirection::up, StepDirection::down}) {
      const auto stepId = base::cat("prog:", def->id, ":", v->path, ":", key, ".", spec->key, ":", base::str(dir));
      if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
      if (dir == StepDirection::up && spec->bodyStat && cur <= 0 &&
          (curBodyScaleParts >= MAX_PARAM_SCALE_PARTS || base_->totalScaleParts >= MAX_BUILD_SCALE_PARTS))
        continue;
      const double delta = dir == StepDirection::up ? stepSize : -stepSize;
      const double next = tidyNumber(base::min(cap, base::max(0, cur + delta)));
      if (next == cur) continue;
      const auto tryVal = [&](double val) -> base::Null<base::Ref<CatalogueStep>> {
        const auto nextParts = base::make<Amount>(*parts);
        base::setField(nextParts, spec->key, val);
        const auto compact = compactAmount(nextParts);
        const auto afterBreakdown = describeAmount(base::toJson(compact), standing, ps->max);
        const auto stepMeta = base::make<CandidateMeta>({.id = stepId,
                                                         .kind = kind,
                                                         .direction = dir,
                                                         .label = label,
                                                         .targetId = def->id,
                                                         .path = v->path,
                                                         .field = base::cat(key, ".", spec->key),
                                                         .block = v->node->block,
                                                         .before = formatAmountPartShort(spec, cur),
                                                         .after = formatAmountPartShort(spec, val),
                                                         .resolvedBefore = beforeBreakdown->text,
                                                         .resolvedAfter = afterBreakdown->text,
                                                         .scalesParam = scalesParam,
                                                         .scaleStat = scaleStat});
        if (nodeIdx >= 0 && compiledNode) {
          const auto p = compiledNode->p.clone();
          p.set(key, base::toJson(nextParts));
          return validateScalarProgramStep(
              base_, progIndex, nodeIdx, p, compiledNode->scales,
              [&] {
                return patchDefAtPath(def, v->path, [&](base::Ref<PlainNode> node) {
                  const auto copy = base::make<PlainNode>({node->clone(), node->block});
                  copy->set(key, base::toJson(compact));
                  return copy;
                });
              },
              stepMeta);
        }
        const auto edited = cloneJson(def);
        const auto target = nodeAtPath(edited, v->path);
        if (!target) return base::none;
        target->set(key, base::toJson(compact));
        return validateProgramStep(base_, progIndex, edited, stepMeta);
      };
      auto step = tryVal(next);
      // If reducing flat to 0 makes an unscaled damage block illegal, allow stepping down to 1.
      if (!step && dir == StepDirection::down && spec->key == "flat" && next == 0 && cur > 1) step = tryVal(1);
      if (step) out.push(*step);
    }
  }
}

static bool isFriendlyHolder(base::Ref<VisitedNode> v) {
  return v->node->block == "del.self" || v->node->block == "del.target_ally" || v->node->get("side").orElse(base::Json()) == "ally" ||
         v->node->get("side").orElse(base::Json()) == "any" || (v->node->block == "stk.stack" && v->node->get("on").orElse(base::Json()) == "self");
}

/**
 * True when a helpful effect added to `slot` of `v` lands where it helps: on the owner or an ally. It does not where
 * a delivery chose an enemy for the slot. A trigger's unit is an enemy too, but what a trigger runs itself is the
 * owner's (runtime.ts, resolveNode). Conditions and delays hand on the unit of the place they stand in.
 */
static bool helpfulLands(base::Ref<VisitedNode> v, std::string slot, base::Map<std::string, base::Ref<VisitedNode>> byPath) {
  auto holder = v;
  auto target = BLOCKS()[v->node->block]->slots[slot]->target;
  while (target == SlotSpecTarget::inherit) {
    const auto parent = byPath.get(holder->parentPath);
    if (!holder->hasUnit || !parent) return true;
    target = BLOCKS()[parent->node->block]->slots[holder->slot]->target;
    holder = *parent;
  }
  return target != SlotSpecTarget::unit || isFriendlyHolder(holder) || BLOCKS()[holder->node->block]->category == Category::trigger;
}

static void stepAdditionsAndRemovals(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def,
                                     base::Array<base::Ref<VisitedNode>> visited, base::Map<std::string, double> nodeIdxByPath,
                                     base::Ref<CatalogueData> data, base::Array<base::Ref<CatalogueStep>> out) {
  const base::Map<std::string, base::Ref<VisitedNode>> byPath;
  for (const auto& v : visited) byPath.set(v->path, v);
  for (const auto& v : visited) {
    const auto spec = BLOCKS().get(v->node->block);
    if (!spec) continue;
    const bool friendly = isFriendlyHolder(v);
    const double parentNodeIdx = nodeIdxByPath.get(v->path).orElse(-1);
    for (const auto& add : data->additions) {
      const auto addSpec = BLOCKS().get(add->node->block);
      if (!addSpec) continue;
      const bool isLeaf = addSpec->slots.keys().length() == 0 && (!addSpec->aim.has() || addSpec->aim == AimKind::none) &&
                          add->node->get("scale").orElse(base::Json()).isUndefined();
      for (const auto& slot : add->slots) {
        const auto stepId = base::cat("prog:", def->id, ":", v->path, ":", slot, ":add:", add->id);
        if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
        const auto ss = spec->slots.get(slot);
        if (!ss || ss->accepts.indexOf(addSpec->category) < 0) continue;
        const bool held = slot == "standing" || slot == "while";
        if (held && addSpec->sustainable != true) continue;
        if (add->hostile.orElse(false) && (ss->target != SlotSpecTarget::unit || friendly)) continue;
        if (add->helpful.orElse(false) && !helpfulLands(v, slot, byPath)) continue;
        const auto existing = v->node->get(slot).orElse(base::Json());
        if (existing.isArray() && existing.asArray().some([&](base::Json x) { return x.isObject() && x["block"] == add->node->block; })) continue;
        if (!ss->many && !existing.isUndefined() && !(existing.isObject() && existing["block"] == "hit.first")) continue;
        const auto meta = base::make<ValidateProgramTransformMeta>({.id = stepId,
                                                                    .kind = StepKind::blockAdd,
                                                                    .label = base::cat("Add ", add->label),
                                                                    .targetId = def->id,
                                                                    .path = v->path,
                                                                    .field = add->node->block,
                                                                    .block = add->node->block,
                                                                    .before = slot == "hit" ? "1" : "—",
                                                                    .after = add->value});
        if (isLeaf && ss->many && parentNodeIdx >= 0 && !v->atCast && v->path != "root") {
          const auto step = validateLeafAddStep(
              base_, progIndex, parentNodeIdx, slot, *add->node, *addSpec, held,
              [&] {
                const auto child = cloneJson(base::toJson(add->node)).asObject();
                if (held) child.del("seconds");
                return patchDefAtPath(def, v->path, [&](base::Ref<PlainNode> node) {
                  const auto cur = node->get(slot).orElse(base::Json());
                  const auto nextList = cur.isArray() ? cur.asArray().concat(base::Array<base::Json>{child}) : base::Array<base::Json>{child};
                  const auto copy = base::make<PlainNode>({node->clone(), node->block});
                  copy->set(slot, nextList);
                  return copy;
                });
              },
              base::make<ValidateLeafAddStepMeta>({.id = meta->id,
                                                   .kind = meta->kind,
                                                   .label = meta->label,
                                                   .targetId = meta->targetId,
                                                   .path = meta->path,
                                                   .field = meta->field,
                                                   .block = meta->block,
                                                   .before = meta->before,
                                                   .after = meta->after}));
          if (step) out.push(*step);
          continue;
        }
        const auto child = cloneJson(base::toJson(add->node)).asObject();
        if (held) child.del("seconds");
        const auto edited = patchDefAtPath(def, v->path, [&](base::Ref<PlainNode> node) {
          if (ss->many) {
            const auto cur = node->get(slot).orElse(base::Json());
            const auto nextList = cur.isArray() ? cur.asArray().concat(base::Array<base::Json>{child}) : base::Array<base::Json>{child};
            const auto copy = base::make<PlainNode>({node->clone(), node->block});
            copy->set(slot, nextList);
            return copy;
          }
          const auto copy = base::make<PlainNode>({node->clone(), node->block});
          copy->set(slot, child);
          return copy;
        });
        if (!edited) continue;
        const auto step = validateProgramTransform(base_, progIndex, *edited, meta);
        if (step) out.push(*step);
      }
    }
    if (v->path != "root" && !(v->slot == "hit" && v->node->block == "hit.first")) {
      const auto stepId = base::cat("prog:", def->id, ":", v->path, ":remove");
      if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
      const auto edited = cloneJson(def);
      const bool isWrapper = BLOCKS()[v->node->block]->category == Category::condition || v->node->block == "del.delay";
      const bool removed = isWrapper && unwrapNodeAt(edited, v->path, "then") ? true : removeNodeAt(edited, v->path);
      if (!removed) continue;
      const auto step =
          validateProgramTransform(base_, progIndex, edited,
                                   base::make<ValidateProgramTransformMeta>({.id = stepId,
                                                                             .kind = StepKind::blockRemove,
                                                                             .label = base::cat("Remove ", blockLabel(v->node->block, data)),
                                                                             .targetId = def->id,
                                                                             .path = v->path,
                                                                             .field = v->node->block,
                                                                             .block = v->node->block,
                                                                             .before = blockLabel(v->node->block, data),
                                                                             .after = "—"}));
      if (step) out.push(*step);
    }
  }
}

base::Null<base::Ref<CatalogueStep>> removeProgramStep(base::Ref<CompiledShopBase> base_, double progIndex) {
  const auto compiled = base_->purchased.get(progIndex);
  if (!compiled) return base::none;
  return validateRemoveStep(base_, progIndex,
                            base::make<CandidateMeta>({.id = base::cat("remove:", compiled->def->id),
                                                       .kind = StepKind::programRemove,
                                                       .direction = StepDirection::down,
                                                       .label = base::cat("Remove ", compiled->name),
                                                       .targetId = compiled->def->id,
                                                       .path = "",
                                                       .field = compiled->def->id,
                                                       .block = "",
                                                       .before = compiled->name,
                                                       .after = "—"}));
}

/** Computes all valid steps for one Program using an already-compiled build context. */
base::Null<base::Ref<ProgramCatalogue>> programCatalogueFromBase(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<CatalogueData> data,
                                                                 base::Opt<base::Ref<CatalogueOptions>> options) {
  const auto compiled = base_->purchased.get(progIndex);
  if (!compiled) return base::none;
  const auto priceLine = base_->breakdown->programs.find([&](base::Ref<ProgramPrice> p) { return p->id == compiled->id; });
  const double progPrice = priceLine ? priceLine->credits : 0;
  const auto def = compiled->def;
  const auto visited = walkTree(def, BLOCKS());
  const base::Map<std::string, double> nodeIdxByPath;
  for (double i = 0; i < compiled->nodes.length(); i++) nodeIdxByPath.set(compiled->nodes[i]->path, i);
  const base::Array<base::Ref<CatalogueStep>> steps;

  for (const auto& v : visited) {
    const auto spec = BLOCKS().get(v->node->block);
    if (!spec) continue;
    const auto inert = inertParamKeys(def, v, BLOCKS());
    const double nodeIdx = nodeIdxByPath.get(v->path).orElse(-1);
    const auto compiledNode = nodeIdx >= 0 ? compiled->nodes.get(nodeIdx) : base::none;
    const bool inHeld = (base::startsWith(v->path, "root.standing[") || base::startsWith(v->path, "root.while[")) && v->chain.indexOf("wld.zone") < 0;
    for (const auto& key : spec->params.keys()) {
      if (inert.has(key)) continue;
      const auto ps = spec->params[key];
      if (const auto psNumber = ps.tryAs<ParamSpecNumber>()) {
        stepNumberParam(base_, progIndex, def, v, nodeIdx, compiledNode, key, *psNumber, data, steps);
        if (compiledNode && isScalableNumberParam(v->node->block, base::str(spec->category), key, ps, compiledNode->p, v->atCast, inHeld)) {
          stepParamScaling(base_, progIndex, def, v, nodeIdx, *compiledNode, key, *psNumber, inHeld, data, steps);
        }
      } else if (const auto psAmount = ps.tryAs<ParamSpecAmount>()) {
        stepAmountParam(base_, progIndex, def, v, nodeIdx, compiledNode, key, *psAmount, inert, data, steps);
      }
    }
  }

  const bool hasDirectHit = compiled->nodes.some([&](base::Ref<CNode> n) { return n->spec->countsAsHit == true; });
  if (hasDirectHit) {
    const double curProc = compiled->proc;
    for (const auto& dir : base::Array<StepDirection>{StepDirection::up, StepDirection::down}) {
      const auto stepId = base::cat("prog:", def->id, ":proc:", base::str(dir));
      if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
      const double next = tidyNumber(base::min(1, base::max(0, curProc + (dir == StepDirection::up ? data->procStep : -data->procStep))));
      if (next == curProc) continue;
      const auto edited = base::make<ProgramDef>(*cloneJson(def));
      edited->proc = next;
      const auto step = validateProgramStep(base_, progIndex, edited,
                                            base::make<CandidateMeta>({.id = stepId,
                                                                       .kind = StepKind::proc,
                                                                       .direction = dir,
                                                                       .label = "On-hit proc share",
                                                                       .targetId = def->id,
                                                                       .path = "",
                                                                       .field = "proc",
                                                                       .block = "",
                                                                       .before = fmtPct(curProc),
                                                                       .after = fmtPct(next)}));
      if (step) steps.push(*step);
    }
  }

  stepBlockModes(base_, progIndex, def, visited, steps);
  stepAdditionsAndRemovals(base_, progIndex, def, visited, nodeIdxByPath, data, steps);
  stepShapesAndWrappers(base_, progIndex, def, visited, steps);
  stepActivationsAndSources(base_, progIndex, def, visited, steps);

  const auto rawRemove = removeProgramStep(base_, progIndex);
  const double rawLock = options && options->sellLockSeconds ? options->sellLockSeconds->get(compiled->id).orElse(0) : 0;
  const double lockSeconds = rawLock > 0 ? base::ceil(rawLock) : 0;
  const base::Null<base::Ref<CatalogueStep>> remove =
      rawRemove ? base::Null<base::Ref<CatalogueStep>>(applySellLockToStep(*rawRemove, lockSeconds)) : base::none;
  if (remove) steps.push(*remove);
  const auto finalSteps = lockSeconds > 0 ? steps.map([&](base::Ref<CatalogueStep> st) { return applySellLockToStep(st, lockSeconds); }) : steps;

  return base::make<ProgramCatalogue>({.id = compiled->id,
                                       .name = compiled->name,
                                       .kind = compiled->kind,
                                       .price = base::round(progPrice),
                                       .amounts = programAmounts(*compiled, base_->standing),
                                       .values = programValues(*compiled, base_->standing, data),
                                       .steps = finalSteps,
                                       .remove = remove,
                                       .sellLockSeconds = lockSeconds > 0 ? base::Opt<double>(lockSeconds) : base::none});
}

/** Computes all valid steps (params, scaling, proc, block adds/removes, and full removal) for one Program. */
base::Null<base::Ref<ProgramCatalogue>> programCatalogue(base::Ref<PriceContext> pc, base::Ref<BuildRequest> build, std::string programId,
                                                         base::Ref<CatalogueData> data, base::Opt<base::Ref<CatalogueOptions>> options) {
  const auto base_ = compileShopBase(pc, build);
  if (!base_) return base::none;
  const double progIndex = base_->purchased.findIndex([&](base::Ref<CompiledProgram> p) { return p->id == programId; });
  if (progIndex < 0) return base::none;
  return programCatalogueFromBase(*base_, progIndex, data, options);
}

}  // namespace cl::sim
