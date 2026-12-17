// Activation mode switching (active/channel/toggle/passive + recast/stages) and recharge/cost source steps.
#include "sim/shop/activations.h"

#include "sim/programs/registry.h"
#include "sim/shop/shapes.h"

namespace cl::sim {

static base::Array<base::Ref<PlainNode>> rootPayload(base::Ref<PlainNode> root);
static base::Array<base::Ref<PlainNode>> stripDeliveryForTrigger(base::Array<base::Ref<PlainNode>> nodes);
static base::Array<base::Ref<PlainNode>> aimlessPayload(base::Array<base::Ref<PlainNode>> nodes);
static base::Array<base::Ref<PlainNode>> sustainablePayload(base::Array<base::Ref<PlainNode>> nodes);
static bool ownersPart(base::Ref<PlainNode> n);
static base::Array<base::Ref<PlainNode>> castPayloadOfUnitTrigger(base::Array<base::Ref<PlainNode>> payload);
static base::Ref<PlainNode> defaultCharges();
static std::string rootLabel(base::Ref<PlainNode> root);

namespace {
struct RechargeSource {
  std::string block;
  std::string label;
  std::string value;
  base::Ref<PlainNode> node;
};
CL_FIELDS(RechargeSource, block, label, value, node);
}  // namespace

static base::Array<base::Ref<RechargeSource>> RECHARGE_SOURCES() {
  static thread_local const base::Array<base::Ref<RechargeSource>> value = {
      base::make<RechargeSource>(
          {.block = "rch.time", .label = "Time recharge", .value = "12 s", .node = base::make<PlainNode>({{{"seconds", 12}}, "rch.time"})}),
      base::make<RechargeSource>(
          {.block = "rch.hit",
           .label = "Hit recharge",
           .value = "4 hits",
           .node = base::make<PlainNode>({{{"count", 4}, {"classes", base::JsonArray{"enemyOperative", "enemyDrone", "neutral"}}}, "rch.hit"})}),
      base::make<RechargeSource>(
          {.block = "rch.last_hit",
           .label = "Last-hit recharge",
           .value = "3 last hits",
           .node = base::make<PlainNode>({{{"count", 3}, {"classes", base::JsonArray{"enemyDrone", "neutral"}}}, "rch.last_hit"})}),
      base::make<RechargeSource>({.block = "rch.takedown",
                                  .label = "Takedown recharge",
                                  .value = "1 takedown",
                                  .node = base::make<PlainNode>({{{"count", 1}}, "rch.takedown"})}),
      base::make<RechargeSource>(
          {.block = "rch.damage_taken",
           .label = "Damage-taken recharge",
           .value = "250 taken",
           .node = base::make<PlainNode>(
               {{{"amount", 250}, {"classes", base::JsonArray{"enemyOperative", "enemyDrone", "neutral"}}}, "rch.damage_taken"})}),
      base::make<RechargeSource>({.block = "rch.distance",
                                  .label = "Distance recharge",
                                  .value = "50 m",
                                  .node = base::make<PlainNode>({{{"metres", 50}}, "rch.distance"})}),
      base::make<RechargeSource>(
          {.block = "rch.still", .label = "Stand-still recharge", .value = "4 s", .node = base::make<PlainNode>({{{"seconds", 4}}, "rch.still"})}),
      base::make<RechargeSource>(
          {.block = "rch.cover", .label = "Cover recharge", .value = "4 s", .node = base::make<PlainNode>({{{"seconds", 4}}, "rch.cover"})}),
      base::make<RechargeSource>(
          {.block = "rch.catch", .label = "Catch recharge", .value = "1 catch", .node = base::make<PlainNode>({{{"count", 1}}, "rch.catch"})}),
  };
  return value;
}

static base::Array<base::Ref<PlainNode>> rootPayload(base::Ref<PlainNode> root) {
  for (const auto& slot : base::Array<std::string>{"do", "onComplete", "onStart", "onTick", "while", "standing"}) {
    const auto v = root->get(slot).orElse(base::Json());
    if (v.isArray() && v.asArray().length() > 0)
      return v.asArray().filter(isPlainNode).map([](base::Json n) { return base::fromJson<base::Ref<PlainNode>>(cloneJson(n)); });
  }
  const auto trigger = root->get("trigger").orElse(base::Json());
  if (isPlainNode(trigger) && trigger["effects"].isArray()) {
    return trigger["effects"].asArray().filter(isPlainNode).map([](base::Json n) { return base::fromJson<base::Ref<PlainNode>>(cloneJson(n)); });
  }
  return {};
}

static base::Array<base::Ref<PlainNode>> stripDeliveryForTrigger(base::Array<base::Ref<PlainNode>> nodes) {
  const base::Array<base::Ref<PlainNode>> out;
  for (const auto& n : nodes) {
    const auto shape = SHAPE_BY_BLOCK().get(n->block);
    // A trigger or a held part has no aim, so an ally delivery in it would never land. What it carried is the
    // owner's there, unless the delivery excludes its owner: then it has no place there.
    const auto spec = BLOCKS().get(n->block);
    const bool ally = spec && spec->aim == AimKind::ally;
    if (ally && n->get("includeSelf").orElse(base::Json()) == base::Json(false)) continue;
    if (shape && (shape->hostile || ally)) {
      const auto inner = payloadOf(n);
      if (inner.length() > 0) {
        for (const auto& k : inner) out.push(k);
        continue;
      }
    }
    out.push(cloneJson(n));
  }
  return out;
}

static base::Array<base::Ref<PlainNode>> aimlessPayload(base::Array<base::Ref<PlainNode>> nodes) {
  return nodes.map([](base::Ref<PlainNode> n) {
    const auto spec = BLOCKS().get(n->block);
    if (!spec || !spec->aim.has() || spec->aim == AimKind::none) return cloneJson(n);
    const auto inner = payloadOf(n);
    if (inner.length() > 0) {
      const auto nova = base::make<PlainNode>({{{"radius", 3.5}}, "del.nova"});
      if (n->get("side").orElse(base::Json()) == "ally") nova->set("side", "ally");
      nova->set("effects", base::toJson(inner));
      return nova;
    }
    return base::make<PlainNode>({{{"amount", 25}, {"seconds", 2}}, "def.shield"});
  });
}

static base::Array<base::Ref<PlainNode>> sustainablePayload(base::Array<base::Ref<PlainNode>> nodes) {
  const auto direct = nodes.filter([](base::Ref<PlainNode> n) {
    const auto spec = BLOCKS().get(n->block);
    return spec && spec->sustainable == true;
  });
  if (direct.length() > 0) {
    return direct.map([](base::Ref<PlainNode> n) {
      const auto copy = cloneJson(n);
      if (copy->block != "wld.zone") copy->del("seconds");
      return copy;
    });
  }
  const auto effects = stripDeliveryForTrigger(nodes);
  const auto auraEffects = effects.filter([](base::Ref<PlainNode> n) {
    const auto spec = BLOCKS().get(n->block);
    return spec && spec->category == Category::effect;
  });
  if (auraEffects.length() > 0) {
    // What helps goes to an aura on the owner's side, what harms to one on the enemies'.
    const auto zone = [](base::Array<base::Ref<PlainNode>> fx, bool ally) {
      const auto z = base::make<PlainNode>({{{"radius", 3}, {"interval", 1}, {"follow", true}}, "wld.zone"});
      if (ally) z->set("side", "ally");
      z->set("effects", base::toJson(fx));
      return z;
    };
    if (isHelpfulPayload(auraEffects)) return {zone(auraEffects, true)};
    const auto own = auraEffects.filter(ownersPart);
    const auto foes = auraEffects.filter([](base::Ref<PlainNode> n) { return !ownersPart(n); });
    return own.length() > 0 ? base::Array<base::Ref<PlainNode>>{zone(foes, false), zone(own, true)}
                            : base::Array<base::Ref<PlainNode>>{zone(foes, false)};
  }
  return {};
}

/** A part of a payload that is the owner's wherever it stands: a helpful effect, or what the owner put on itself (del.self). */
static bool ownersPart(base::Ref<PlainNode> n) {
  const auto spec = BLOCKS().get(n->block);
  return (spec && spec->helpful == true) || n->block == "del.self";
}

/**
 * The effects of a trigger that names a unit, as a cast: what hit that unit goes to an enemy the cast targets, what
 * was the owner's stays the owner's (a shield or a heal in a targeted delivery would land on the enemy).
 */
static base::Array<base::Ref<PlainNode>> castPayloadOfUnitTrigger(base::Array<base::Ref<PlainNode>> payload) {
  const auto own = payload.filter(ownersPart);
  const auto foes = payload.filter([](base::Ref<PlainNode> n) { return !ownersPart(n); });
  if (foes.length() == 0) return own;
  return base::Array<base::Ref<PlainNode>>{base::make<PlainNode>({{{"range", 6}, {"effects", base::toJson(foes)}}, "del.target_enemy"})}.concat(own);
}

static base::Ref<PlainNode> defaultCharges() {
  return base::make<PlainNode>({{{"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 12}}}}}, "act.charges"});
}

static base::Set<std::string> UNIT_TRIGGERS() {
  static thread_local const base::Set<std::string> value = {"trg.on_attack_hit", "trg.on_damage_taken", "trg.on_program_hit", "trg.chance"};
  return value;
}
static base::Record<std::string> TRIGGER_LABELS() {
  static thread_local const base::Record<std::string> value = {
      {"trg.on_attack_hit", "On-hit passive"},
      {"trg.on_damage_taken", "On-damage passive"},
      {"trg.periodic", "Periodic passive"},
      {"trg.on_kill", "On-kill passive"},
      {"trg.on_death", "On-death passive"},
      {"trg.on_cast", "On-cast passive"},
      {"trg.on_program_hit", "On-program-hit passive"},
      {"trg.low_health", "Low-health passive"},
      {"trg.chance", "Rate-proc passive"},
  };
  return value;
}
static std::string rootLabel(base::Ref<PlainNode> root) {
  if (root->block == "act.active") return "Active";
  if (root->block == "act.channel") return "Channel";
  if (root->block == "act.toggle") return "Toggle";
  if (root->block == "act.passive") {
    const auto trigger = root->get("trigger").orElse(base::Json());
    if (isPlainNode(trigger)) return TRIGGER_LABELS().get(trigger["block"].asString()).orElse(trigger["block"].asString());
    return "Always-on passive";
  }
  return root->block;
}

namespace {
struct ActivationMode {
  std::string id;
  std::string label;
  std::string block;
  base::Fn<base::Null<base::Ref<PlainNode>>()> make;
};
CL_FIELDS(ActivationMode, id, label, block, make);
}  // namespace

/** Emits activation mode switches, recast/stage additions, cost/charge additions, and recharge source additions. */
void stepActivationsAndSources(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def,
                               base::Array<base::Ref<VisitedNode>> visited, base::Array<base::Ref<CatalogueStep>> out) {
  const auto root = base::fromJson<base::Ref<PlainNode>>(def->root);
  const auto curLabel = rootLabel(root);
  const auto payload = rootPayload(root);
  const auto charges = isPlainNode(def->root["charges"]) ? cloneJson(def->root["charges"]) : base::toJson(defaultCharges());
  const auto cost = isPlainNode(def->root["cost"]) ? cloneJson(def->root["cost"]) : base::Json();
  const auto curTrigger = root->block == "act.passive" && isPlainNode(def->root["trigger"]) ? def->root["trigger"]["block"].asString() : "";
  const auto activePayload = UNIT_TRIGGERS().has(curTrigger) ? castPayloadOfUnitTrigger(payload) : payload;
  const auto triggerFx = [&] {
    return stripDeliveryForTrigger(payload);
  };
  const auto aimlessFx = [&] {
    return aimlessPayload(payload);
  };

  if (payload.length() > 0) {
    const base::Array<base::Ref<ActivationMode>> modes = {
        base::make<ActivationMode>({.id = "act.active",
                                    .label = "Active cast",
                                    .block = "act.active",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (root->block == "act.active") return base::none;
                                      const auto next = base::make<PlainNode>({{{"castTime", 0.15}, {"charges", charges}}, "act.active"});
                                      if (cost.truthy()) next->set("cost", cost);
                                      next->set("do", base::toJson(activePayload));
                                      return next;
                                    }}),
        base::make<ActivationMode>({.id = "act.channel",
                                    .label = "Channel",
                                    .block = "act.channel",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (root->block == "act.channel") return base::none;
                                      const auto next =
                                          base::make<PlainNode>({{{"seconds", 1.5}, {"interval", 0.5}, {"charges", charges}}, "act.channel"});
                                      if (cost.truthy()) next->set("cost", cost);
                                      next->set("onComplete", base::toJson(activePayload));
                                      return next;
                                    }}),
        base::make<ActivationMode>({.id = "act.toggle",
                                    .label = "Toggle",
                                    .block = "act.toggle",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (root->block == "act.toggle") return base::none;
                                      const auto held = sustainablePayload(payload);
                                      return held.length() > 0 ? base::Null<base::Ref<PlainNode>>(base::make<PlainNode>(
                                                                     {{{"charges", charges},
                                                                       {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", 10}}},
                                                                       {"while", base::toJson(held)}},
                                                                      "act.toggle"}))
                                                               : base::none;
                                    }}),
        base::make<ActivationMode>({.id = "trg.on_attack_hit",
                                    .label = "On-hit passive",
                                    .block = "trg.on_attack_hit",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.on_attack_hit") return base::none;
                                      const base::JsonObject trigger{{"block", "trg.on_attack_hit"}};
                                      if (def->proc.orElse(0) > 0) trigger.set("chain", 0);
                                      trigger.set("affects", base::JsonArray{"operative", "drone", "neutral"});
                                      trigger.set("effects", base::toJson(triggerFx()));
                                      return base::make<PlainNode>({{{"trigger", trigger}}, "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.on_damage_taken",
                                    .label = "On-damage passive",
                                    .block = "trg.on_damage_taken",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.on_damage_taken") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"trigger", base::JsonObject{{"block", "trg.on_damage_taken"},
                                                                         {"sources", base::JsonArray{"basicAttack", "drone"}},
                                                                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                         {"effects", base::toJson(triggerFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.periodic",
                                    .label = "Periodic passive",
                                    .block = "trg.periodic",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.periodic") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"trigger",
                                             base::JsonObject{{"block", "trg.periodic"}, {"seconds", 4}, {"effects", base::toJson(aimlessFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.on_kill",
                                    .label = "On-kill passive",
                                    .block = "trg.on_kill",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.on_kill") return base::none;
                                      return base::make<PlainNode>({{{"trigger", base::JsonObject{{"block", "trg.on_kill"},
                                                                                                  {"on", "takedown"},
                                                                                                  {"at", "self"},
                                                                                                  {"effects", base::toJson(aimlessFx())}}}},
                                                                    "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.on_death",
                                    .label = "On-death passive",
                                    .block = "trg.on_death",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.on_death") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"trigger", base::JsonObject{{"block", "trg.on_death"}, {"effects", base::toJson(aimlessFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.on_cast",
                                    .label = "On-cast passive",
                                    .block = "trg.on_cast",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.on_cast") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"trigger",
                                             base::JsonObject{{"block", "trg.on_cast"}, {"every", 1}, {"effects", base::toJson(aimlessFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.on_program_hit",
                                    .label = "On-program-hit passive",
                                    .block = "trg.on_program_hit",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.on_program_hit") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"trigger", base::JsonObject{{"block", "trg.on_program_hit"},
                                                                         {"every", 1},
                                                                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                         {"effects", base::toJson(triggerFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.low_health",
                                    .label = "Low-health passive",
                                    .block = "trg.low_health",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.low_health") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"charges", base::JsonObject{{"block", "act.charges"},
                                                                         {"max", 1},
                                                                         {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"},
                                                                                                                      {"seconds", 45}}}}}},
                                            {"trigger",
                                             base::JsonObject{{"block", "trg.low_health"}, {"below", 0.3}, {"effects", base::toJson(aimlessFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "trg.chance",
                                    .label = "Rate-proc passive",
                                    .block = "trg.chance",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (curTrigger == "trg.chance") return base::none;
                                      return base::make<PlainNode>(
                                          {{{"trigger", base::JsonObject{{"block", "trg.chance"},
                                                                         {"on", "attack"},
                                                                         {"pct", 0.25},
                                                                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                         {"effects", base::toJson(triggerFx())}}}},
                                           "act.passive"});
                                    }}),
        base::make<ActivationMode>({.id = "act.passive.standing",
                                    .label = "Always-on passive",
                                    .block = "act.passive",
                                    .make = [=]() -> base::Null<base::Ref<PlainNode>> {
                                      if (root->block == "act.passive" && !def->root["trigger"].truthy()) return base::none;
                                      const auto held = sustainablePayload(payload);
                                      return held.length() > 0 ? base::Null<base::Ref<PlainNode>>(
                                                                     base::make<PlainNode>({{{"standing", base::toJson(held)}}, "act.passive"}))
                                                               : base::none;
                                    }}),
    };
    for (const auto& m : modes) {
      const auto stepId = base::cat("prog:", def->id, ":root:act:", m->id);
      if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
      const auto nextRoot = m->make();
      if (!nextRoot) continue;
      const auto edited = cloneJson(def);
      edited->root = base::toJson(*nextRoot);
      const auto step = validateProgramTransform(base_, progIndex, edited,
                                                 base::make<ValidateProgramTransformMeta>({
                                                     .id = stepId,
                                                     .kind = StepKind::activation,
                                                     .label = base::cat("Mode: ", m->label),
                                                     .targetId = def->id,
                                                     .path = "root",
                                                     .field = m->id,
                                                     .block = m->block,
                                                     .before = curLabel,
                                                     .after = m->label,
                                                 }));
      if (step) out.push(*step);
    }
    if (root->block == "act.active") {
      if (!def->root["recast"].truthy()) {
        const auto stepId = base::cat("prog:", def->id, ":root:recast:add:act.recast");
        if (!base_->onlyId.has() || stepId == *base_->onlyId) {
          const auto edited = cloneJson(def);
          edited->root.asObject().set(
              "recast",
              base::JsonObject{{"block", "act.recast"},
                               {"window", 4},
                               {"stages", base::JsonArray{base::JsonObject{{"block", "act.stage"}, {"do", base::toJson(cloneJson(payload))}}}}});
          const auto step = validateProgramStep(base_, progIndex, edited,
                                                base::make<CandidateMeta>({
                                                    .id = stepId,
                                                    .kind = StepKind::blockAdd,
                                                    .direction = StepDirection::up,
                                                    .label = "Add Recast",
                                                    .targetId = def->id,
                                                    .path = "root",
                                                    .field = "act.recast",
                                                    .block = "act.recast",
                                                    .before = "1 cast",
                                                    .after = "2-stage recast",
                                                }));
          if (step) out.push(*step);
        }
      } else if (isPlainNode(def->root["recast"]) && def->root["recast"]["stages"].isArray() &&
                 def->root["recast"]["stages"].asArray().length() < 4) {
        const auto stepId = base::cat("prog:", def->id, ":root.recast:stages:add:act.stage");
        if (!base_->onlyId.has() || stepId == *base_->onlyId) {
          const auto edited = cloneJson(def);
          const auto stages = edited->root["recast"]["stages"].asArray();
          stages.push(cloneJson(stages.get(stages.length() - 1).orElse(base::Json())));
          const auto step = validateProgramStep(base_, progIndex, edited,
                                                base::make<CandidateMeta>({
                                                    .id = stepId,
                                                    .kind = StepKind::blockAdd,
                                                    .direction = StepDirection::up,
                                                    .label = "Add Recast stage",
                                                    .targetId = def->id,
                                                    .path = "root.recast",
                                                    .field = "act.stage",
                                                    .block = "act.stage",
                                                    .before = base::cat(stages.length(), " casts"),
                                                    .after = base::cat(stages.length() + 1, " casts"),
                                                }));
          if (step) out.push(*step);
        }
      }
    }
  }

  if (root->block == "act.passive" && def->root["trigger"].truthy() && !def->root["charges"].truthy()) {
    const auto stepId = base::cat("prog:", def->id, ":root:charges:add:act.charges");
    if (!base_->onlyId.has() || stepId == *base_->onlyId) {
      const auto edited = cloneJson(def);
      edited->root.asObject().set("charges", base::toJson(defaultCharges()));
      const auto step = validateProgramTransform(base_, progIndex, edited,
                                                 base::make<ValidateProgramTransformMeta>({
                                                     .id = stepId,
                                                     .kind = StepKind::blockAdd,
                                                     .label = "Add Charge cap",
                                                     .targetId = def->id,
                                                     .path = "root",
                                                     .field = "act.charges",
                                                     .block = "act.charges",
                                                     .before = "Unbounded",
                                                     .after = "1 charge · 12 s",
                                                 }));
      if (step) out.push(*step);
    }
  }
  if (!def->root["cost"].truthy() && BLOCKS().has(root->block) && BLOCKS()[root->block]->slots.has("cost") &&
      !(root->block == "act.passive" && !def->root["trigger"].truthy())) {
    const auto stepId = base::cat("prog:", def->id, ":root:cost:add:res.cost");
    if (!base_->onlyId.has() || stepId == *base_->onlyId) {
      const auto edited = cloneJson(def);
      edited->root.asObject().set("cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 15}});
      const auto step = validateProgramTransform(base_, progIndex, edited,
                                                 base::make<ValidateProgramTransformMeta>({
                                                     .id = stepId,
                                                     .kind = StepKind::blockAdd,
                                                     .label = "Add Resource cost",
                                                     .targetId = def->id,
                                                     .path = "root",
                                                     .field = "res.cost",
                                                     .block = "res.cost",
                                                     .before = "Free cast",
                                                     .after = "15 Bandwidth",
                                                 }));
      if (step) out.push(*step);
    }
  }

  for (const auto& v : visited) {
    if (v->node->block != "act.charges") continue;
    const auto sources = v->node->get("sources").orElse(base::Json());
    const auto existing = sources.isArray() ? sources.asArray().filter(isPlainNode).map([](base::Json n) { return n["block"].asString(); })
                                            : base::Array<std::string>{};
    for (const auto& src : RECHARGE_SOURCES()) {
      if (existing.indexOf(src->block) >= 0) continue;
      const auto stepId = base::cat("prog:", def->id, ":", v->path, ":sources:add:", src->block);
      if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
      const auto edited = cloneJson(def);
      if (!addChildNode(edited, v->path, "sources", cloneJson(src->node), BLOCKS())) continue;
      const auto step = validateProgramStep(base_, progIndex, edited,
                                            base::make<CandidateMeta>({
                                                .id = stepId,
                                                .kind = StepKind::sourceAdd,
                                                .direction = StepDirection::up,
                                                .label = base::cat("Add ", src->label),
                                                .targetId = def->id,
                                                .path = v->path,
                                                .field = src->block,
                                                .block = src->block,
                                                .before = "—",
                                                .after = src->value,
                                            }));
      if (step) out.push(*step);
    }
  }
}

}  // namespace cl::sim
