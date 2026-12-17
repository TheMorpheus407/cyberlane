#include "client/shop/editorLabels.h"

#include "sim/programs/registry.h"

namespace cl::client {

static base::Record<std::string> VALUE_LABELS();
static base::Record<std::string> VALUE_LABELS_BY_PARAM();
static base::RegExp BLOCK_ID();
static base::Array<std::string> SLOT_ORDER();

base::Record<std::string, Category> CATEGORY_NAMES() {
  static thread_local const base::Record<std::string, Category> value = {
      {Category::root, "Activation"},   {Category::charges, "Charges"},    {Category::source, "Recharge source"}, {Category::cost, "Cost"},
      {Category::recast, "Recast"},     {Category::stage, "Recast stage"}, {Category::hit, "Hit rule"},           {Category::trigger, "Trigger"},
      {Category::delivery, "Delivery"}, {Category::effect, "Effect"},      {Category::action, "Action"},          {Category::condition, "Condition"},
  };
  return value;
}

static base::Record<std::string> VALUE_LABELS() {
  static thread_local const base::Record<std::string> value = {
      {"enemy", "Enemies"},
      {"ally", "Allies"},
      {"any", "Any"},
      {"operative", "Operatives"},
      {"drone", "Drones"},
      {"neutral", "Neutrals"},
      {"structure", "Structures"},
      {"enemyOperative", "Enemy Operatives"},
      {"enemyDrone", "Enemy Drones"},
      {"ownDrone", "Own Drones (denies)"},
      {"summon", "Summons"},
      {"attack", "Basic attacks"},
      {"program", "Programs"},
      {"tech", "Tech"},
      {"kinetic", "Kinetic"},
      {"override", "Override (ignores defences)"},
      {"none", "None"},
      {"max", "Max Integrity"},
      {"current", "Current Integrity"},
      {"missing", "Missing Integrity"},
      {"caster", "Toward me"},
      {"origin", "Toward where it came from"},
      {"aim", "Toward the aim point"},
      {"target", "Toward the unit"},
      {"away", "Away from the aim point"},
      {"self", "Me"},
      {"add", "Add stacks"},
      {"consume", "Consume all"},
      {"others", "My other Programs"},
      {"all", "All my Programs"},
      {"undamaged", "Undamaged"},
      {"still", "Standing still"},
      {"inCover", "In cover"},
      {"base", "Base"},
      {"weaponPower", "Weapon Power"},
      {"compute", "Compute"},
      {"plating", "Plating"},
      {"firewall", "Firewall"},
      {"fireRate", "Fire Rate"},
      {"regen", "Regeneration"},
      {"basicAttack", "Basic attacks"},
      {"daemon", "Daemons"},
      {"dot", "Damage over time"},
  };
  return value;
}

/** Value labels that depend on the parameter they belong to. */
static base::Record<std::string> VALUE_LABELS_BY_PARAM() {
  static thread_local const base::Record<std::string> value = {
      {"on.target", "The unit hit"},  {"on.self", "Me"},
      {"who.target", "The unit hit"}, {"who.self", "Mine"},
      {"scope.self", "This Program"}, {"toward.target", "Toward the unit"},
      {"pctOf.none", "No"},           {"group.none", "None"},
  };
  return value;
}

std::string humanizeName(std::string name) {
  const auto spaced =
      base::RegExp(R"(\baps\b)", "g")
          .replace(base::RegExp(R"(\bcc\b)", "g")
                       .replace(base::RegExp(R"(\bhp\b)", "g")
                                    .replace(base::trim(base::toLowerCase(
                                                 base::RegExp("([a-z0-9])([A-Z])", "g").replace(base::RegExp("_", "g").replace(name, " "), "$1 $2"))),
                                             "HP"),
                                "CC"),
                   "attacks/s");
  return base::toUpperCase(base::charAt(spaced, 0)) + base::slice(spaced, 1);
}

std::string blockName(std::string id, Blocks blocks) {
  const auto block = blocks.get(id);
  return block && block->label.has() ? *block->label : humanizeName(base::split(id, ".").at(-1).orElse(id));
}

std::string categoryName(std::string c) {
  const auto category = base::enumFrom<Category>(c);
  const auto label = category.has() ? CATEGORY_NAMES().get(*category) : base::none;
  return label.has() ? *label : humanizeName(c);
}

std::string slotTitle(std::string blockId, std::string slot) {
  const auto block = sim::BLOCKS().get(blockId);
  const auto entry = block ? block->slots.get(slot) : base::none;
  return entry && entry->label.has() ? *entry->label : humanizeName(slot);
}

/** True when a slot resolves to a non-empty readable plain-words title. */
bool hasSlotTitle(std::string blockId, std::string slot) {
  const auto title = slotTitle(blockId, slot);
  return base::length(title) > 0 && !base::RegExp("[._]").test(title);
}

std::string paramLabel(std::string blockId, std::string param) {
  const auto block = sim::BLOCKS().get(blockId);
  const auto entry = block ? block->params.get(param) : base::none;
  const auto label = entry.has() ? CL_GET(*entry, label) : base::none;
  return label.has() ? *label : humanizeName(param);
}

/** True when a parameter resolves to a non-empty readable plain-words label. */
bool hasParamLabel(std::string blockId, std::string param) {
  const auto label = paramLabel(blockId, param);
  return base::length(label) > 0 && !base::RegExp("[._]").test(label);
}

std::string valueLabel(std::string value, base::Opt<std::string> param) {
  if (param.has()) {
    const auto special = VALUE_LABELS_BY_PARAM().get(base::cat(*param, ".", value));
    if (special.has() && !special->empty()) return *special;
  }
  const auto label = VALUE_LABELS().get(value);
  return label.has() ? *label : humanizeName(value);
}

/** Unit text next to a number field. Shares are shown as percentages by the editor instead. */
std::string unitLabel(std::string unit) {
  if (unit == "degrees") return "°";
  return unit;
}

/** "share" units are shown as a percentage: 0.3 share -> "30%", 0.02 "share per second" -> "2% per second". */
std::string readout(double value, std::string unit) {
  if (base::startsWith(unit, "share")) {
    const double pct = base::round(value * 1000) / 10;
    return base::cat(pct, "%", base::slice(unit, 5));
  }
  return unitLabel(unit);
}

static base::RegExp BLOCK_ID() {
  static thread_local const base::RegExp value(R"(\b([a-z]{2,4}\.[a-z_]+)\b)", "g");
  return value;
}

/**
 * Text from a spec (summary or doc) for players: remarks about the survey and the spec dropped, `names` and block
 * ids in plain words.
 */
std::string plainText(std::string text, base::Null<std::string> blockId, Blocks blocks) {
  const auto spec = blockId.has() && !blockId->empty() ? blocks.get(*blockId) : base::none;
  const auto parts = base::RegExp(R"(\.\s+)").split(text);
  const auto sentences = parts.map([&](std::string s, double i) { return i + 1 < parts.length() ? s + "." : s; }).filter([](std::string s) {
    return !base::RegExp(R"(\bsurvey\b)").test(s) || base::RegExp(R"(\([^()]*survey[^()]*\))").test(s);
  });
  auto out = sentences.join(" ");
  out = base::RegExp(R"(\s*\([^()]*\bsurvey\b[^()]*\))", "g").replace(out, "");
  out = base::RegExp(R"(\s*\(v\d+ section [^()]*\))", "g").replace(out, "");
  // Parenthetical remarks about ids that are not blocks ("res.health_cost is the Integrity part").
  out = base::RegExp(R"(\s*\(([^()]*)\))", "g").replace(out, [&](base::Array<base::Opt<std::string>> groups) {
    const auto all = *groups[0];
    const auto inner = *groups[1];
    const base::Array<std::string> ids;
    (void)BLOCK_ID().replace(inner, [&](base::Array<base::Opt<std::string>> match) {
      ids.push(*match[0]);
      return *match[0];
    });
    return ids.some([&](std::string id) { return !blocks.get(id); }) ? "" : all;
  });
  // `names`: plain lower-case words read well as they are ("up to max units"), the others by their labels.
  out = base::RegExp(R"(`([^`]+)`)", "g").replace(out, [&](base::Array<base::Opt<std::string>> groups) {
    const auto name = *groups[1];
    if (spec && spec->slots.get(name)) return base::cat("\"", slotTitle(spec->id, name), "\"");
    if (spec && spec->params.has(name)) return base::RegExp("^[a-z]+$").test(name) ? name : base::cat("\"", paramLabel(spec->id, name), "\"");
    const auto opt = base::RegExp(R"(^(\w+): (\w+)$)").exec(name);
    if (spec && opt && spec->params.has(*(*opt)[1]))
      return base::cat("\"", paramLabel(spec->id, *(*opt)[1]), ": ", valueLabel(*(*opt)[2], (*opt)[1]), "\"");
    return name;
  });
  out = BLOCK_ID().replace(out, [&](base::Array<base::Opt<std::string>> groups) {
    const auto id = *groups[0];
    return blocks.get(id) ? blockName(id, blocks) : id;
  });
  return base::trim(out);
}

std::string capitalize(std::string s) {
  return base::toUpperCase(base::charAt(s, 0)) + base::slice(s, 1);
}

std::string lowerFirst(std::string s) {
  return base::toLowerCase(base::charAt(s, 0)) + base::slice(s, 1);
}

/** Doc line of a slot without the leading "act.charges: " that names the block it takes. */
std::string slotDoc(std::string doc, Blocks blocks) {
  const auto m = base::RegExp(R"(^[a-z]+\.[a-z_*]+: ([\s\S]+)$)").exec(doc);
  return capitalize(plainText(m ? *(*m)[1] : doc, base::none, blocks));
}

/** Readable order of a block's slots: activation parts first, then the slots in the order of the spec. */
static base::Array<std::string> SLOT_ORDER() {
  static thread_local const base::Array<std::string> value = {"charges", "sources", "cost", "upkeep", "recast", "stages", "trigger", "hit"};
  return value;
}

base::Array<std::string> orderedSlots(base::Ref<sim::BlockSpec> spec) {
  const auto names = spec->slots.keys();
  const auto rank = [&](std::string s) {
    const double i = SLOT_ORDER().indexOf(s);
    return i >= 0 ? i : SLOT_ORDER().length() + names.indexOf(s);
  };
  return names.slice().sort([&](std::string a, std::string b) { return rank(a) - rank(b); });
}

}  // namespace cl::client
