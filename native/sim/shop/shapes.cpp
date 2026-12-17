// Delivery-shape switching, hit-rule switching, and condition/delay wrapping for the shop catalogue.
#include "sim/shop/shapes.h"
#include "sim/programs/registry.h"

namespace cl::sim {

namespace {
struct HitRule;
}
static double clamp(double v, double lo, double hi);
static base::Array<base::Ref<ShapeTemplate>> SHAPES();
static base::Array<base::Ref<HitRule>> HIT_RULES();

static double clamp(double v, double lo, double hi) {
  return base::min(hi, base::max(lo, v));
}

static base::Array<base::Ref<ShapeTemplate>> SHAPES() {
  static thread_local const base::Array<base::Ref<ShapeTemplate>> value = {
      base::make<ShapeTemplate>({.block = "del.line",
                                 .label = "Skillshot line",
                                 .slot = "onHit",
                                 .friendly = false,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double r, double, bool) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"range", clamp(r, 3, 20)}, {"width", 0.8}, {"speed", 24}, {"onHit", base::toJson(p)}},
                                            "del.line"});
                                     }}),
      base::make<ShapeTemplate>({.block = "del.line_area",
                                 .label = "Line sweep",
                                 .slot = "effects",
                                 .friendly = false,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double r, double, bool) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"range", clamp(r, 3, 18)}, {"width", 1.5}, {"effects", base::toJson(p)}},
                                            "del.line_area"});
                                     }}),
      base::make<ShapeTemplate>({.block = "del.cone",
                                 .label = "Cone",
                                 .slot = "effects",
                                 .friendly = false,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double r, double, bool) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"range", clamp(r, 3, 12)}, {"angle", 60}, {"effects", base::toJson(p)}}, "del.cone"});
                                     }}),
      base::make<ShapeTemplate>({.block = "del.circle",
                                 .label = "Ground circle",
                                 .slot = "effects",
                                 .friendly = true,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double r, double rad, bool ally) {
                                       const auto result = base::make<PlainNode>(
                                           {base::JsonObject{{"range", clamp(r, 3, 18)}, {"radius", clamp(rad, 1, 6)}}, "del.circle"});
                                       if (ally) result->set("side", "ally");
                                       result->set("effects", base::toJson(p));
                                       return result;
                                     }}),
      base::make<ShapeTemplate>({.block = "del.nova",
                                 .label = "Nova around self",
                                 .slot = "effects",
                                 .friendly = true,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double /*r*/, double rad, bool ally) {
                                       const auto result = base::make<PlainNode>({base::JsonObject{{"radius", clamp(rad, 1.5, 8)}}, "del.nova"});
                                       if (ally) result->set("side", "ally");
                                       result->set("effects", base::toJson(p));
                                       return result;
                                     }}),
      base::make<ShapeTemplate>({.block = "del.target_enemy",
                                 .label = "Targeted enemy",
                                 .slot = "effects",
                                 .friendly = false,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double r, double, bool) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"range", clamp(r, 3, 14)}, {"effects", base::toJson(p)}}, "del.target_enemy"});
                                     }}),
      base::make<ShapeTemplate>({.block = "del.target_ally",
                                 .label = "Targeted ally",
                                 .slot = "effects",
                                 .friendly = true,
                                 .hostile = false,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double r, double, bool) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"range", clamp(r, 3, 14)}, {"effects", base::toJson(p)}}, "del.target_ally"});
                                     }}),
      base::make<ShapeTemplate>({.block = "del.self",
                                 .label = "Self only",
                                 .slot = "effects",
                                 .friendly = true,
                                 .hostile = false,
                                 .make = [](base::Array<base::Ref<PlainNode>> p, double, double,
                                            bool) { return base::make<PlainNode>({base::JsonObject{{"effects", base::toJson(p)}}, "del.self"}); }}),
      base::make<ShapeTemplate>({.block = "del.global",
                                 .label = "Global",
                                 .slot = "effects",
                                 .friendly = true,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double /*r*/, double /*rad*/, bool ally) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"side", ally ? "ally" : "enemy"}, {"effects", base::toJson(p)}}, "del.global"});
                                     }}),
      base::make<ShapeTemplate>({.block = "del.attack",
                                 .label = "Empower next attack",
                                 .slot = "onHit",
                                 .friendly = false,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double, double, bool) {
                                       return base::make<PlainNode>(
                                           {base::JsonObject{{"count", 1}, {"window", 5}, {"onHit", base::toJson(p)}}, "del.attack"});
                                     }}),
      base::make<ShapeTemplate>({.block = "wld.zone",
                                 .label = "Persistent zone",
                                 .slot = "effects",
                                 .friendly = true,
                                 .hostile = true,
                                 .make =
                                     [](base::Array<base::Ref<PlainNode>> p, double /*r*/, double rad, bool ally) {
                                       const auto result = base::make<PlainNode>(
                                           {base::JsonObject{{"radius", clamp(rad, 1.5, 6)}, {"seconds", 3}, {"interval", 0.5}}, "wld.zone"});
                                       if (ally) result->set("side", "ally");
                                       result->set("effects", base::toJson(p));
                                       return result;
                                     }}),
      base::make<ShapeTemplate>(
          {.block = "wld.trap",
           .label = "Ground trap",
           .slot = "onTrigger",
           .friendly = false,
           .hostile = true,
           .make =
               [](base::Array<base::Ref<PlainNode>> p, double r, double rad, bool) {
                 return base::make<PlainNode>(
                     {base::JsonObject{
                          {"range", clamp(r, 3, 14)}, {"radius", clamp(rad, 1, 3)}, {"arm", 1}, {"seconds", 60}, {"onTrigger", base::toJson(p)}},
                      "wld.trap"});
               }}),
  };
  return value;
}

base::Record<base::Ref<ShapeTemplate>> SHAPE_BY_BLOCK() {
  static thread_local const auto value = [] {
    const base::Record<base::Ref<ShapeTemplate>> result;
    for (const auto& s : SHAPES()) result.set(s->block, s);
    return result;
  }();
  return value;
}

namespace {
struct HitRule {
  std::string block;
  std::string label;
  base::Ref<PlainNode> node;
};
CL_FIELDS(HitRule, block, label, node);
}  // namespace
static base::Array<base::Ref<HitRule>> HIT_RULES() {
  static thread_local const base::Array<base::Ref<HitRule>> value = {
      base::make<HitRule>({.block = "hit.first", .label = "Stop on first hit", .node = base::make<PlainNode>({base::JsonObject{}, "hit.first"})}),
      base::make<HitRule>({.block = "hit.pierce",
                           .label = "Pierce targets",
                           .node = base::make<PlainNode>({base::JsonObject{{"max", 2}, {"falloff", 0.85}}, "hit.pierce"})}),
      base::make<HitRule>({.block = "hit.return",
                           .label = "Return to sender",
                           .node = base::make<PlainNode>({base::JsonObject{{"max", 2}, {"factor", 0.5}}, "hit.return"})}),
      base::make<HitRule>({.block = "hit.bounce",
                           .label = "Bounce between targets",
                           .node = base::make<PlainNode>({base::JsonObject{{"bounces", 2}, {"bounceRange", 5}, {"falloff", 0.85}}, "hit.bounce"})}),
      base::make<HitRule>(
          {.block = "hit.stick", .label = "Stick and detonate", .node = base::make<PlainNode>({base::JsonObject{{"delay", 2}}, "hit.stick"})}),
  };
  return value;
}

base::Array<base::Ref<PlainNode>> payloadOf(base::Ref<PlainNode> node) {
  for (const auto& slot : base::Array<std::string>{"onHit", "effects", "onTrigger", "then", "atPoint"}) {
    const auto v = node->get(slot).orElse(base::Json());
    if (v.isArray() && v.asArray().length() > 0)
      return v.asArray().filter(isPlainNode).map([](base::Json n) { return base::fromJson<base::Ref<PlainNode>>(cloneJson(n)); });
  }
  return {};
}
bool isHelpfulPayload(base::Array<base::Ref<PlainNode>> nodes) {
  if (nodes.length() == 0) return false;
  return nodes.every([](base::Ref<PlainNode> n) {
    const auto spec = BLOCKS().get(n->block);
    return spec && spec->helpful == true;
  });
}

namespace {
struct Wrapper {
  std::string id;
  std::string block;
  std::string label;
  std::string after;
  base::Fn<base::Ref<PlainNode>()> make;
};
CL_FIELDS(Wrapper, id, block, label, after, make);
}  // namespace

/** Emits shape-switch, hit-rule-switch, and condition/delay wrapper steps for `def`. */
void stepShapesAndWrappers(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def,
                           base::Array<base::Ref<VisitedNode>> visited, base::Array<base::Ref<CatalogueStep>> out) {
  const base::Map<std::string, base::Ref<VisitedNode>> byPath;
  for (const auto& item : visited) byPath.set(item->path, item);
  const auto enclosingReach = [&](base::Ref<VisitedNode> v) {
    double reach = base::Infinity;
    auto cur = byPath.get(v->parentPath);
    while (cur) {
      const auto b = cur->node->block;
      const auto range = cur->node->get("range").orElse(base::Json());
      const base::Opt<double> r = range.isNumber() ? base::Opt<double>(range.asNumber()) : base::none;
      const auto radius = cur->node->get("radius").orElse(base::Json());
      const base::Opt<double> rad = radius.isNumber() ? base::Opt<double>(radius.asNumber()) : base::none;
      if (b == "del.circle" && r.has() && rad.has())
        reach = base::min(reach, *r + *rad);
      else if (b == "del.nova" && rad.has())
        reach = base::min(reach, *rad);
      else if ((b == "del.line" || b == "del.line_area" || b == "del.cone" || b == "del.target_enemy" || b == "del.target_ally") && r.has()) {
        reach = base::min(reach, *r);
      }
      cur = !cur->parentPath.empty() ? byPath.get(cur->parentPath) : base::none;
    }
    return reach;
  };
  for (const auto& v : visited) {
    const auto currentShape = SHAPE_BY_BLOCK().get(v->node->block);
    if (currentShape) {
      const auto payload = payloadOf(v->node);
      if (payload.length() > 0) {
        const auto ally = v->node->get("side").orElse(base::Json()) == "ally" || v->node->block == "del.target_ally" ||
                          v->node->block == "del.self" || isHelpfulPayload(payload);
        const auto range = v->node->get("range").orElse(base::Json()).isNumber() ? (*v->node)["range"].asNumber() : 7;
        const auto radius = v->node->get("radius").orElse(base::Json()).isNumber() ? (*v->node)["radius"].asNumber() : 2.5;
        // A trigger has no aim: a delivery that needs a unit to be aimed at would never land below it.
        const bool inTrigger = v->chain.some([](std::string b) {
          const auto spec = BLOCKS().get(b);
          return spec && spec->category == Category::trigger;
        });
        for (const auto& target : SHAPES()) {
          if (target->block == v->node->block) continue;
          if (ally && !target->friendly) continue;
          if (!ally && !target->hostile) continue;
          const auto targetSpec = BLOCKS().get(target->block);
          const bool aimed = targetSpec && (targetSpec->aim == AimKind::enemy || targetSpec->aim == AimKind::ally);
          if (inTrigger && aimed) continue;
          const auto stepId = base::cat("prog:", def->id, ":", v->path, ":shape:", target->block);
          if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
          const auto edited = cloneJson(def);
          if (!replaceNodeAt(edited, v->path, target->make(cloneJson(payload), range, radius, ally))) continue;
          const auto step = validateProgramTransform(base_, progIndex, edited,
                                                     base::make<ValidateProgramTransformMeta>({
                                                         .id = stepId,
                                                         .kind = StepKind::shape,
                                                         .label = base::cat("Shape: ", target->label),
                                                         .targetId = def->id,
                                                         .path = v->path,
                                                         .field = target->block,
                                                         .block = target->block,
                                                         .before = currentShape->label,
                                                         .after = target->label,
                                                     }));
          if (step) out.push(*step);
        }
      }
    } else if (v->parentBlock == "act.active" && v->slot == "do" && BLOCKS().has(v->node->block) && BLOCKS()[v->node->block]->helpful == true) {
      for (const auto& target : SHAPES()) {
        if (!target->friendly || target->block == "del.self") continue;
        const auto stepId = base::cat("prog:", def->id, ":", v->path, ":shape:", target->block);
        if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
        const auto edited = cloneJson(def);
        if (!replaceNodeAt(edited, v->path, target->make({cloneJson(v->node)}, 6, 2.5, true))) continue;
        const auto step = validateProgramTransform(base_, progIndex, edited,
                                                   base::make<ValidateProgramTransformMeta>({
                                                       .id = stepId,
                                                       .kind = StepKind::shape,
                                                       .label = base::cat("Shape: ", target->label),
                                                       .targetId = def->id,
                                                       .path = v->path,
                                                       .field = target->block,
                                                       .block = target->block,
                                                       .before = "Self cast",
                                                       .after = target->label,
                                                   }));
        if (step) out.push(*step);
      }
    }
    if (v->node->block == "del.line") {
      const auto hit = v->node->get("hit").orElse(base::Json());
      const auto curHit = isPlainNode(hit) ? hit["block"].asString() : "hit.first";
      const auto hitRule = HIT_RULES().find([&](base::Ref<HitRule> h) { return h->block == curHit; });
      const auto curHitLabel = hitRule ? hitRule->label : "Stop on first hit";
      for (const auto& hr : HIT_RULES()) {
        if (hr->block == curHit) continue;
        const auto stepId = base::cat("prog:", def->id, ":", v->path, ":hit:", hr->block);
        if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
        const auto edited = cloneJson(def);
        const auto line = nodeAtPath(edited, v->path);
        if (!line) continue;
        line->set("hit", base::toJson(cloneJson(hr->node)));
        if (hr->block == "hit.stick" && (!line->get("onEnd").orElse(base::Json()).isArray() || line->get("onEnd")->asArray().length() == 0)) {
          line->set("onEnd", base::JsonArray{base::JsonObject{
                                 {"block", "del.nova"},
                                 {"radius", 2.5},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}, {"type", "tech"}}}}}});
        }
        const auto step = validateProgramTransform(base_, progIndex, edited,
                                                   base::make<ValidateProgramTransformMeta>({
                                                       .id = stepId,
                                                       .kind = StepKind::hitRule,
                                                       .label = base::cat("Hit rule: ", hr->label),
                                                       .targetId = def->id,
                                                       .path = v->path,
                                                       .field = hr->block,
                                                       .block = hr->block,
                                                       .before = curHitLabel,
                                                       .after = hr->label,
                                                   }));
        if (step) out.push(*step);
      }
    }
    if (v->path != "root" && v->index != base::none && v->chain.length() <= 3 && v->slot != "standing" && v->slot != "while") {
      const auto parentSpec = BLOCKS().get(v->parentBlock);
      const auto slotSpec = parentSpec ? parentSpec->slots.get(v->slot) : base::none;
      if (!slotSpec) continue;
      const auto isCondition = BLOCKS().has(v->node->block) && BLOCKS()[v->node->block]->category == Category::condition;
      if (!isCondition && slotSpec->accepts.indexOf(Category::condition) >= 0) {
        const std::string who = v->hasUnit ? "target" : "self";
        const auto reach = enclosingReach(v);
        const auto belowDist = reach <= 5 ? base::max(1, base::floor(reach * 0.6 * 2) / 2) : 5;
        const auto aboveDist = reach <= 6 ? base::max(1, base::floor(reach * 0.5 * 2) / 2) : 6;
        const auto wrappers = base::Array<base::Ref<Wrapper>>{
            base::make<Wrapper>(
                {.id = "cnd.hp.below", .block = "cnd.hp", .label = "Condition: low Integrity", .after = "Below 50%", .make = [=]() {
                   return base::make<PlainNode>(
                       {base::JsonObject{{"who", who}, {"below", 0.5}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}}, "cnd.hp"});
                 }}),
            base::make<Wrapper>(
                {.id = "cnd.time_in_state", .block = "cnd.time_in_state", .label = "Condition: undamaged", .after = "Undamaged 3 s", .make = [=]() {
                   return base::make<PlainNode>(
                       {base::JsonObject{{"state", "undamaged"}, {"seconds", 3}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}},
                        "cnd.time_in_state"});
                 }}),
            base::make<Wrapper>(
                {.id = "cnd.terrain.wall", .block = "cnd.terrain", .label = "Condition: near wall", .after = "Near wall 1.5 m", .make = [=]() {
                   return base::make<PlainNode>(
                       {base::JsonObject{{"who", who}, {"near", "wall"}, {"radius", 1.5}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}},
                        "cnd.terrain"});
                 }}),
        }.concat(v->hasUnit
            ? base::Array<base::Ref<Wrapper>>{
                base::make<Wrapper>(
                    {.id = "cnd.target_status", .block = "cnd.target_status", .label = "Condition: target CC'd", .after = "Target under CC", .make = [=]() {
                       return base::make<PlainNode>(
                           {base::JsonObject{{"status", "cc"}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}}, "cnd.target_status"});
                     }}),
                base::make<Wrapper>(
                    {.id = "cnd.facing.behind", .block = "cnd.facing", .label = "Condition: from behind", .after = "Behind target", .make = [=]() {
                       return base::make<PlainNode>(
                           {base::JsonObject{{"relation", "behind"}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}}, "cnd.facing"});
                     }}),
                base::make<Wrapper>(
                    {.id = "cnd.isolation", .block = "cnd.isolation", .label = "Condition: isolated target", .after = "Isolated 5 m", .make = [=]() {
                       return base::make<PlainNode>(
                           {base::JsonObject{{"radius", 5}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}}, "cnd.isolation"});
                     }}),
                base::make<Wrapper>(
                    {.id = "cnd.line_of_sight", .block = "cnd.line_of_sight", .label = "Condition: line of sight", .after = "Clear LoS", .make = [=]() {
                       return base::make<PlainNode>(
                           {base::JsonObject{{"from", "caster"}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}}, "cnd.line_of_sight"});
                     }}),
              }.concat(reach > 1
                  ? base::Array<base::Ref<Wrapper>>{
                      base::make<Wrapper>(
                          {.id = "cnd.distance.below",
                           .block = "cnd.distance",
                           .label = "Condition: close range",
                           .after = base::cat("Within ", belowDist, " m"),
                           .make = [=]() {
                             return base::make<PlainNode>(
                                 {base::JsonObject{{"from", "caster"}, {"below", belowDist}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}},
                                  "cnd.distance"});
                           }}),
                      base::make<Wrapper>(
                          {.id = "cnd.distance.above",
                           .block = "cnd.distance",
                           .label = "Condition: long range",
                           .after = base::cat("Beyond ", aboveDist, " m"),
                           .make = [=]() {
                             return base::make<PlainNode>(
                                 {base::JsonObject{{"from", "caster"}, {"above", aboveDist}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}},
                                  "cnd.distance"});
                           }}),
                    }
                  : base::Array<base::Ref<Wrapper>>{})
            : base::Array<base::Ref<Wrapper>>{});
        for (const auto& w : wrappers) {
          const auto stepId = base::cat("prog:", def->id, ":", v->path, ":wrap:", w->id);
          if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
          const auto edited = cloneJson(def);
          if (!replaceNodeAt(edited, v->path, w->make())) continue;
          const auto step = validateProgramTransform(base_, progIndex, edited,
                                                     base::make<ValidateProgramTransformMeta>({
                                                         .id = stepId,
                                                         .kind = StepKind::conditionWrap,
                                                         .label = w->label,
                                                         .targetId = def->id,
                                                         .path = v->path,
                                                         .field = w->block,
                                                         .block = w->block,
                                                         .before = "Always",
                                                         .after = w->after,
                                                     }));
          if (step) out.push(*step);
        }
      }
      if (v->node->block != "del.delay" && !isCondition && slotSpec->accepts.indexOf(Category::delivery) >= 0) {
        const auto stepId = base::cat("prog:", def->id, ":", v->path, ":wrap:del.delay");
        if (!base_->onlyId.has() || stepId == *base_->onlyId) {
          const auto edited = cloneJson(def);
          const auto delayed =
              base::make<PlainNode>({base::JsonObject{{"seconds", 0.5}, {"then", base::JsonArray{base::toJson(cloneJson(v->node))}}}, "del.delay"});
          if (replaceNodeAt(edited, v->path, delayed)) {
            const auto step = validateProgramTransform(base_, progIndex, edited,
                                                       base::make<ValidateProgramTransformMeta>({
                                                           .id = stepId,
                                                           .kind = StepKind::conditionWrap,
                                                           .label = "Add Delay",
                                                           .targetId = def->id,
                                                           .path = v->path,
                                                           .field = "del.delay",
                                                           .block = "del.delay",
                                                           .before = "Immediate",
                                                           .after = "0.5 s delay",
                                                       }));
            if (step) out.push(*step);
          }
        }
      }
    }
  }
}

}  // namespace cl::sim
