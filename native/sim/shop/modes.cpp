// Mode / enum switch steps for blocks whose behaviour branches on an enum parameter
// (damage type including Override true damage, % target Integrity modes, echo damage source, cleanse scope).
#include "sim/shop/modes.h"

namespace cl::sim {

namespace {
struct ModeOption;
}

static base::Array<base::Ref<ModeOption>> DAMAGE_TYPES();
static base::Array<base::Ref<ModeOption>> PCT_OF_MODES();
static base::Array<base::Ref<ModeOption>> ECHO_SOURCES();
static base::Array<base::Ref<ModeOption>> CLEANSE_SCOPES();
static base::Array<base::Ref<ModeOption>> KILL_EVENTS();
static base::Array<base::Ref<ModeOption>> CHANCE_EVENTS();
static base::Array<base::Ref<ModeOption>> TARGET_STATUSES();
static base::Array<base::Ref<ModeOption>> FACING_MODES();
static base::Array<base::Ref<ModeOption>> TERRAIN_MODES();
static base::Array<base::Ref<ModeOption>> DISGUISE_ROLES();
static base::Array<base::Ref<ModeOption>> DASH_DIRECTIONS();
static base::Array<base::Ref<ModeOption>> PICKUP_WHO();
static base::Array<base::Ref<ModeOption>> STOPS_MODES();
static base::Array<base::Ref<ModeOption>> CORE_STAT_MODES();
static void emitEnumSwitch(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v,
                           std::string field, std::string prefix, std::string defVal, base::Array<base::Ref<ModeOption>> options,
                           base::Array<base::Ref<CatalogueStep>> out);

namespace {
struct ModeOption {
  std::string value;
  std::string label;
  base::Opt<base::Fn<void(base::Ref<PlainNode>, std::string)>> apply = base::none;
};
CL_FIELDS(ModeOption, value, label, apply);
}  // namespace

static base::Array<base::Ref<ModeOption>> DAMAGE_TYPES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "kinetic", .label = "Kinetic"}),
      base::make<ModeOption>({.value = "tech", .label = "Tech"}),
      base::make<ModeOption>({.value = "override", .label = "Override (true)"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> PCT_OF_MODES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({
          .value = "none",
          .label = "No % Integrity",
          .apply =
              [=](base::Ref<PlainNode> node, std::string block) {
                node->set("pct", 0);
                const auto scale = node->get("scale").orElse(base::Json{});
                if (scale.truthy() && scale.typeOf() == "object" && !scale.isArray()) {
                  const auto sc = scale.asObject();
                  sc.del("pct");
                  if (sc.keys().length() == 0) node->del("scale");
                }
                const auto amt = node->get("amount").orElse(base::Json{});
                const bool empty =
                    amt.isUndefined() || amt == 0 ||
                    (amt.typeOf() == "object" && !amt.isNull() &&
                     (amt.isArray() ? amt.asArray() : amt.asObject().values()).every([](base::Json x) { return !x.isNumber() || x == 0; }));
                if (empty) node->set("amount", block == "dmg.dot" ? 10 : 20);
              },
      }),
      base::make<ModeOption>({
          .value = "max",
          .label = "% max Integrity",
          .apply =
              [=](base::Ref<PlainNode> node, std::string block) {
                const auto pct = node->get("pct").orElse(base::Json{});
                if (!pct.isNumber() || pct.asNumber() <= 0) node->set("pct", block == "dmg.dot" ? 0.02 : 0.04);
              },
      }),
      base::make<ModeOption>({
          .value = "current",
          .label = "% current Integrity",
          .apply =
              [=](base::Ref<PlainNode> node, std::string block) {
                const auto pct = node->get("pct").orElse(base::Json{});
                if (!pct.isNumber() || pct.asNumber() <= 0) node->set("pct", block == "dmg.dot" ? 0.02 : 0.04);
              },
      }),
      base::make<ModeOption>({
          .value = "missing",
          .label = "% missing Integrity",
          .apply =
              [=](base::Ref<PlainNode> node, std::string block) {
                const auto pct = node->get("pct").orElse(base::Json{});
                if (!pct.isNumber() || pct.asNumber() <= 0) node->set("pct", block == "dmg.dot" ? 0.02 : 0.04);
              },
      }),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> ECHO_SOURCES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "owner", .label = "Own damage"}),
      base::make<ModeOption>({.value = "team", .label = "Team damage"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> CLEANSE_SCOPES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "cc", .label = "Cleanse CC"}),
      base::make<ModeOption>({.value = "all", .label = "Cleanse all"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> KILL_EVENTS() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "kill", .label = "On kill"}),
      base::make<ModeOption>({.value = "takedown", .label = "On takedown"}),
      base::make<ModeOption>({.value = "last_hit", .label = "On last hit"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> CHANCE_EVENTS() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "attack", .label = "On basic attack"}),
      base::make<ModeOption>({.value = "program_hit", .label = "On Program hit"}),
      base::make<ModeOption>({.value = "damage_taken", .label = "On damage taken"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> TARGET_STATUSES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "cc", .label = "Under CC"}),
      base::make<ModeOption>({.value = "slow", .label = "Slowed"}),
      base::make<ModeOption>({.value = "stun", .label = "Stunned"}),
      base::make<ModeOption>({.value = "root", .label = "Rooted"}),
      base::make<ModeOption>({.value = "dot", .label = "Burning / DoT"}),
      base::make<ModeOption>({.value = "shield", .label = "Shielded"}),
      base::make<ModeOption>({.value = "vulnerable", .label = "Vulnerable"}),
      base::make<ModeOption>({.value = "heal_reduction", .label = "Heal reduced"}),
      base::make<ModeOption>({.value = "any_debuff", .label = "Any debuff"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> FACING_MODES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "behind", .label = "From behind"}),
      base::make<ModeOption>({.value = "front", .label = "From front"}),
      base::make<ModeOption>({.value = "facing_caster", .label = "Facing caster"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> TERRAIN_MODES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "wall", .label = "Near wall"}),
      base::make<ModeOption>({.value = "cover", .label = "In cover"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> DISGUISE_ROLES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "melee", .label = "Melee Drone"}),
      base::make<ModeOption>({.value = "ranged", .label = "Ranged Drone"}),
      base::make<ModeOption>({.value = "siege", .label = "Siege Drone"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> DASH_DIRECTIONS() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "aim", .label = "Toward aim"}),
      base::make<ModeOption>({.value = "target", .label = "Toward target"}),
      base::make<ModeOption>({.value = "away", .label = "Away from aim"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> PICKUP_WHO() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "self", .label = "Self only"}),
      base::make<ModeOption>({.value = "ally", .label = "Allies"}),
      base::make<ModeOption>({.value = "any", .label = "Anyone"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> STOPS_MODES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "none", .label = "Nobody"}),
      base::make<ModeOption>({.value = "all", .label = "Everyone"}),
      base::make<ModeOption>({.value = "enemy", .label = "Enemy team only"}),
  };
  return value;
}

static base::Array<base::Ref<ModeOption>> CORE_STAT_MODES() {
  static thread_local const base::Array<base::Ref<ModeOption>> value = {
      base::make<ModeOption>({.value = "weaponPower", .label = "Weapon power"}),
      base::make<ModeOption>({.value = "plating", .label = "Plating"}),
      base::make<ModeOption>({.value = "firewall", .label = "Firewall"}),
  };
  return value;
}

static void emitEnumSwitch(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Ref<VisitedNode> v,
                           std::string field, std::string prefix, std::string defVal, base::Array<base::Ref<ModeOption>> options,
                           base::Array<base::Ref<CatalogueStep>> out) {
  const auto fieldValue = v->node->get(field).orElse(base::Json{});
  const auto cur = fieldValue.isString() ? fieldValue.asString() : defVal;
  const auto found = options.find([&](base::Ref<ModeOption> o) { return o->value == cur; });
  const auto curLabel = found ? found->label : cur;
  for (const auto& opt : options) {
    if (opt->value == cur) continue;
    const auto stepId = base::cat("prog:", def->id, ":", v->path, ":", field, ":set:", opt->value);
    if (base_->onlyId.has() && stepId != *base_->onlyId) continue;
    const auto edited = cloneJson(def);
    const auto target = nodeAtPath(edited, v->path);
    if (!target) continue;
    target->set(field, opt->value);
    if (opt->apply) (*opt->apply)(*target, v->node->block);
    const auto step = validateProgramTransform(base_, progIndex, edited,
                                               base::make<ValidateProgramTransformMeta>({
                                                   .id = stepId,
                                                   .kind = StepKind::mode,
                                                   .label = base::cat(prefix, ": ", opt->label),
                                                   .targetId = def->id,
                                                   .path = v->path,
                                                   .field = field,
                                                   .block = v->node->block,
                                                   .before = curLabel,
                                                   .after = opt->label,
                                               }));
    if (step) out.push(*step);
  }
}

/** Emits mode-switch steps for damage types, % target Integrity, echo sources, and cleanse scope. */
void stepBlockModes(base::Ref<CompiledShopBase> base_, double progIndex, base::Ref<ProgramDef> def, base::Array<base::Ref<VisitedNode>> visited,
                    base::Array<base::Ref<CatalogueStep>> out) {
  for (const auto& v : visited) {
    const auto b = v->node->block;
    if (b == "dmg.direct" || b == "dmg.dot" || b == "dmg.echo") {
      emitEnumSwitch(base_, progIndex, def, v, "type", "Damage type", "tech", DAMAGE_TYPES(), out);
    }
    if (b == "dmg.direct" || b == "dmg.dot") {
      emitEnumSwitch(base_, progIndex, def, v, "pctOf", "Target % Integrity", "none", PCT_OF_MODES(), out);
    }
    if (b == "dmg.echo") {
      emitEnumSwitch(base_, progIndex, def, v, "from", "Echo source", "owner", ECHO_SOURCES(), out);
    }
    if (b == "def.cleanse") {
      emitEnumSwitch(base_, progIndex, def, v, "scope", "Cleanse scope", "cc", CLEANSE_SCOPES(), out);
    }
    if (b == "trg.on_kill") {
      emitEnumSwitch(base_, progIndex, def, v, "on", "Trigger event", "takedown", KILL_EVENTS(), out);
    }
    if (b == "trg.chance") {
      emitEnumSwitch(base_, progIndex, def, v, "on", "Event source", "attack", CHANCE_EVENTS(), out);
    }
    if (b == "cnd.target_status") {
      emitEnumSwitch(base_, progIndex, def, v, "status", "Status check", "cc", TARGET_STATUSES(), out);
    }
    if (b == "cnd.facing") {
      emitEnumSwitch(base_, progIndex, def, v, "relation", "Facing", "behind", FACING_MODES(), out);
    }
    if (b == "cnd.terrain") {
      emitEnumSwitch(base_, progIndex, def, v, "near", "Terrain", "wall", TERRAIN_MODES(), out);
    }
    if (b == "vis.disguise") {
      emitEnumSwitch(base_, progIndex, def, v, "as", "Disguise as", "melee", DISGUISE_ROLES(), out);
    }
    if (b == "mob.dash") {
      emitEnumSwitch(base_, progIndex, def, v, "toward", "Dash direction", "aim", DASH_DIRECTIONS(), out);
    }
    if (b == "wld.pickup") {
      emitEnumSwitch(base_, progIndex, def, v, "who", "Pickup collector", "ally", PICKUP_WHO(), out);
    }
    if (b == "wld.wall" || b == "wld.enclosure") {
      emitEnumSwitch(base_, progIndex, def, v, "stopsMove", "Stops movement of", "all", STOPS_MODES(), out);
      emitEnumSwitch(base_, progIndex, def, v, "stopsShots", "Stops projectiles of", "none", STOPS_MODES(), out);
    }
    if (b == "frm.stance") {
      emitEnumSwitch(base_, progIndex, def, v, "gainStat", "Gain stat", "weaponPower", CORE_STAT_MODES(), out);
      emitEnumSwitch(base_, progIndex, def, v, "tradeStat", "Trade stat", "plating", CORE_STAT_MODES(), out);
    }
    if (b == "st.steal") {
      emitEnumSwitch(base_, progIndex, def, v, "stat", "Drained stat", "weaponPower", CORE_STAT_MODES(), out);
    }
  }
}

}  // namespace cl::sim
