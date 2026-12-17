// Generic labels, player-facing families (matching docs/rules/buyable.md), one-sentence descriptions,
// and counterplay lines derived directly from @cyberlane/sim BLOCKS and DEFAULT_CATALOGUE.
#include "client/shop/sheetCopy.h"

#include "client/programs/focus.h"
#include "client/shop/editorLabels.h"
#include "sim/shop/index.h"
#include "sim/shop/types.h"

namespace cl::client {

static base::Set<std::string> SIGNATURE_BLOCKS();
static base::Set<std::string> DISTINCTIVE_DELIVERY_BLOCKS();
static base::Map<std::string, base::Ref<sim::BlockAdditionRule>> additions();

base::Array<base::Ref<FamilyMeta>> FAMILY_ORDER() {
  static thread_local const base::Array<base::Ref<FamilyMeta>> value = {
      base::make<FamilyMeta>({.id = ShopFamily::damage, .label = "Damage", .shortLabel = "Damage"}),
      base::make<FamilyMeta>({.id = ShopFamily::control, .label = "Control", .shortLabel = "Control"}),
      base::make<FamilyMeta>({.id = ShopFamily::protection, .label = "Protection", .shortLabel = "Protect"}),
      base::make<FamilyMeta>({.id = ShopFamily::mobility, .label = "Mobility", .shortLabel = "Mobility"}),
      base::make<FamilyMeta>({.id = ShopFamily::vision, .label = "Vision & stealth", .shortLabel = "Vision"}),
      base::make<FamilyMeta>({.id = ShopFamily::summons, .label = "Summons & terrain", .shortLabel = "Summons"}),
      base::make<FamilyMeta>({.id = ShopFamily::signature, .label = "Signature", .shortLabel = "Signature"}),
      base::make<FamilyMeta>({.id = ShopFamily::conditions, .label = "Triggers & timing", .shortLabel = "Timing"}),
      base::make<FamilyMeta>({.id = ShopFamily::other, .label = "Other", .shortLabel = "Other"}),
  };
  return value;
}

static base::Set<std::string> SIGNATURE_BLOCKS() {
  static thread_local const base::Set<std::string> value = {
      "def.revive", "def.rewind", "cc.time_stop", "cc.banish", "frm.stance", "st.steal", "cd.reset",
  };
  return value;
}

static base::Set<std::string> DISTINCTIVE_DELIVERY_BLOCKS() {
  static thread_local const base::Set<std::string> value = {
      "del.split", "del.chain", "del.attack", "hit.bounce", "hit.stick", "hit.return",
  };
  return value;
}

/** Picks the defining mechanic block of a compiled Program (signature > action > non-generic effect > distinctive delivery > damage). */
base::Null<std::string> primaryProgramBlock(base::Null<base::Ref<sim::CompiledProgram>> compiled) {
  if (!compiled) return base::none;
  for (const auto& n : compiled->nodes) {
    if (SIGNATURE_BLOCKS().has(n->block)) return n->block;
  }
  for (const auto& n : compiled->nodes) {
    if (n->spec->category == sim::Category::action) return n->block;
  }
  for (const auto& n : compiled->nodes) {
    if (n->spec->category == sim::Category::effect && n->block != "dmg.direct") return n->block;
  }
  for (const auto& n : compiled->nodes) {
    if (DISTINCTIVE_DELIVERY_BLOCKS().has(n->block) || n->spec->axis == "wld" || n->spec->axis == "ter") return n->block;
  }
  for (const auto& n : compiled->nodes) {
    if (n->spec->category == sim::Category::effect) return n->block;
  }
  return programFocus(*compiled)->block;
}

base::Ref<FamilyMeta> familyMeta(ShopFamily id) {
  const auto found = FAMILY_ORDER().find([&](base::Ref<FamilyMeta> f) { return f->id == id; });
  return found ? *found : FAMILY_ORDER()[FAMILY_ORDER().length() - 1];
}

static base::Map<std::string, base::Ref<sim::BlockAdditionRule>> additions() {
  static thread_local const auto value = [] {
    base::Map<std::string, base::Ref<sim::BlockAdditionRule>> result;
    for (const auto& rule : sim::DEFAULT_CATALOGUE()->additions) {
      result.set(rule->id, rule);
    }
    return result;
  }();
  return value;
}

base::Ref<CopyInfo> describeBlock(std::string block, Blocks blocks) {
  const auto spec = blocks.get(block);
  return base::make<CopyInfo>(
      {.summary = plainText(spec ? spec->summary : "", block, blocks), .counterplay = spec ? spec->counterplay.orElse("") : ""});
}

base::Ref<AdditionInfoResult> additionInfo(base::Ref<AdditionInfoStep> step) {
  const auto rule = additions().get(base::split(step->id, ":add:").at(-1).orElse(""));
  if (rule)
    return base::make<AdditionInfoResult>({
        .family = rule->family.has() ? *base::enumFrom<ShopFamily>(base::str(*rule->family)) : ShopFamily::other,
        .copy = base::make<CopyInfo>({.summary = rule->description.orElse(""), .counterplay = rule->counterplay.orElse("")}),
    });
  return base::make<AdditionInfoResult>({.family = ShopFamily::conditions, .copy = describeBlock(step->block)});
}

base::Ref<CopyInfo> describeStep(base::Ref<DescribeStepStep> step) {
  const auto copy = describeBlock(step->block);
  const auto spec = sim::BLOCKS().get(step->block);
  const base::Opt<sim::ParamSpec> param = spec ? spec->params.get(base::split(step->field, ".")[0]) : base::none;
  const base::Opt<std::string> doc = param.has() ? base::Opt<std::string>(CL_GET(*param, doc)) : base::none;
  if (doc.has() && !doc->empty()) copy->summary = plainText(*doc, step->block, sim::BLOCKS());
  return copy;
}

}  // namespace cl::client
