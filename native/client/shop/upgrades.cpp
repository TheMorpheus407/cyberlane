#include "client/shop/upgrades.h"
#include "sim/systems/commands.h"

namespace cl::client {

static base::Ref<Upgrade> toUpgrade(base::Ref<sim::CatalogueStep> step, std::string programId);

static base::Ref<Upgrade> toUpgrade(base::Ref<sim::CatalogueStep> step, std::string programId) {
  return base::make<Upgrade>({
      .id = step->id,
      .label = step->label,
      .block = step->block,
      .field = step->field,
      .kind = step->kind,
      .direction = step->direction,
      .addition = step->kind == sim::StepKind::blockAdd,
      .before = step->before,
      .after = step->after,
      .resolvedBefore = step->resolvedBefore,
      .resolvedAfter = step->resolvedAfter,
      .cost = step->cost,
      .refund = step->refund,
      .apply = [=](base::Ref<sim::ProgramDef> source) -> base::Ref<sim::ProgramDef> {
        return step->build->programs ? step->build->programs->find([&](base::Ref<sim::ProgramDef> p) { return p->id == programId; }).orElse(source)
                                     : source;
      },
  });
}

/** All valid catalogue steps (up, down, scaling, additions, removals) for one Program, delegated to the core catalogue. */
base::Array<base::Ref<Upgrade>> upgrades(base::Ref<sim::ProgramDef> def, base::Ref<sim::Preview> preview, base::Record<double> augments) {
  const auto cat = preview->programCatalogue(
      base::make<sim::BuildRequest>({.augments = augments, .programs = base::Array<base::Ref<sim::ProgramDef>>{def}}), def->id);
  if (!cat) return {};
  return cat->steps.filter([&](base::Ref<sim::CatalogueStep> s) { return s->kind != sim::StepKind::programRemove; })
      .map([&](base::Ref<sim::CatalogueStep> s) { return toUpgrade(s, def->id); });
}

}  // namespace cl::client
