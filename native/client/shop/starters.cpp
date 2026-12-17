#include "client/shop/starters.h"

#include "client/programs/describe.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/shop/index.h"
#include "sim/shop/scaling.h"

namespace cl::client {

base::Array<base::Ref<sim::ProgramDef>> CATALOGUE_PROGRAMS() {
  static thread_local const auto value =
      sim::DEFAULT_CATALOGUE()->programs.map([](base::Ref<sim::CatalogueProgramEntry> entry) { return entry->def; });
  return value;
}

base::Array<base::Ref<sim::ProgramDef>> STARTERS() {
  static thread_local const auto value =
      sim::DEFAULT_CATALOGUE()
          ->programs.filter([](base::Ref<sim::CatalogueProgramEntry> entry) { return entry->kind == sim::CatalogueProgramEntryKind::active; })
          .map([](base::Ref<sim::CatalogueProgramEntry> entry) { return entry->def; });
  return value;
}

base::Array<base::Ref<sim::ProgramDef>> PASSIVES() {
  static thread_local const auto value =
      sim::DEFAULT_CATALOGUE()
          ->programs.filter([](base::Ref<sim::CatalogueProgramEntry> entry) { return entry->kind == sim::CatalogueProgramEntryKind::passive; })
          .map([](base::Ref<sim::CatalogueProgramEntry> entry) { return entry->def; });
  return value;
}

std::string amountLabelForBlock(std::string block) {
  if (block == "dmg.dot") return "Damage/s";
  if (block == "def.heal") return "Heal";
  if (block == "def.shield") return "Shield";
  return "Damage";
}

base::Array<base::Ref<StarterFactsResult>> starterFacts(base::Ref<sim::CompiledProgram> program, base::Opt<base::Ref<sim::Standing>> standing) {
  base::Array<base::Ref<StarterFactsResult>> facts;
  if (standing) {
    const auto amounts = sim::programAmounts(program, *standing);
    if (amounts.length() > 0)
      facts.push(base::make<StarterFactsResult>({.label = amountLabelForBlock(amounts[0]->block), .value = amounts[0]->breakdown->text}));
  }
  if (facts.length() == 0) {
    const auto dash = program->nodes.find([](base::Ref<sim::CNode> node) { return node->block == "mob.dash"; });
    if (dash)
      facts.push(base::make<StarterFactsResult>({.label = "Distance", .value = base::cat(dash->p.get("distance").orElse(base::Json{}), " m")}));
    const auto steal = program->nodes.find([](base::Ref<sim::CNode> node) { return node->block == "def.lifesteal"; });
    if (steal)
      facts.push(base::make<StarterFactsResult>({.label = "Life drain", .value = base::cat(base::round(steal->p["pct"].asNumber() * 100), "%")}));
    const auto slow = program->nodes.find([](base::Ref<sim::CNode> node) { return node->block == "cc.slow"; });
    if (slow) facts.push(base::make<StarterFactsResult>({.label = "Slow", .value = base::cat(base::round(slow->p["pct"].asNumber() * 100), "%")}));
    const auto exec = program->nodes.find([](base::Ref<sim::CNode> node) { return node->block == "dmg.execute"; });
    if (exec)
      facts.push(base::make<StarterFactsResult>({.label = "Execute", .value = base::cat(base::round(exec->p["threshold"].asNumber() * 100), "%")}));
  }
  const auto split = program->nodes.find([](base::Ref<sim::CNode> node) { return node->block == "del.split"; });
  if (split)
    facts.push(base::make<StarterFactsResult>(
        {.label = "Bolts",
         .value = base::cat("+", split->p.get("count").orElse(base::Json{}), " · ", split->p.get("spread").orElse(base::Json{}), " m")}));
  const auto chain = program->nodes.find([](base::Ref<sim::CNode> node) { return node->block == "del.chain"; });
  if (chain)
    facts.push(base::make<StarterFactsResult>(
        {.label = "Arc",
         .value = base::cat(chain->p.get("jumps").orElse(base::Json{}), " jumps · ", chain->p.get("jumpRange").orElse(base::Json{}), " m")}));
  const auto timer = program->sources.find([](base::Ref<sim::CNode> node) { return node->block == "rch.time"; });
  if (timer) facts.push(base::make<StarterFactsResult>({.label = "Recharge", .value = sourceText(*timer)}));
  return facts;
}

}  // namespace cl::client
