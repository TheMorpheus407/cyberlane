// What auto-buy would buy now. Pure: the build, the build order and the wallet go in, a plan comes out.
//
// The plan is the longest run of the order's next entries the wallet pays for, taken as one build: the client
// commits that build in a single transaction, so several entries are bought at once and in order. An entry the
// catalogue no longer offers for the build at hand (a stat at its top level, a Program that was removed, the
// Program limit reached) is passed over and named, so that the order never hangs on it.
//
// An order holds any step of the shop's catalogue, whatever its kind and whichever way its price goes: a switch
// to a cheaper shape, a condition that lowers the price, a level taken off a starter. Such an entry pays
// Credits back, and the plan counts it so. A Program purchase names its instance (entries.ts): an order replayed
// on a build that holds that Program buys nothing for it, so a Program is never bought twice by accident.
#include "client/presets/autoBuyPlan.h"

#include "sim/programs/types.h"

namespace cl::client {

base::Ref<AutoBuyPlan> planAutoBuy(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> build, base::Array<std::string> steps, double pointer,
                                   double credits) {
  const auto plan = base::make<AutoBuyPlan>({.build = build, .bought = {}, .skipped = {}, .pointer = pointer, .cost = 0, .needs = base::none});
  while (plan->pointer < steps.length() && plan->bought.length() < PLAN_LIMIT) {
    const auto id = steps[plan->pointer];
    const auto r = resolveEntry(finder, plan->build, id);
    if (!r.is<ResolvedStep>()) {
      // A Program the build holds is done; an entry that does not fit is passed over, never replaced by another.
      if (r.is<ResolvedMisfit>()) plan->skipped.push(id);
      plan->pointer++;
      continue;
    }
    const auto step = r.as<ResolvedStep>()->step;
    const double price = step->cost - step->refund;
    if (plan->cost + price > credits) {
      plan->needs = plan->cost + price;
      break;
    }
    plan->build = step->build;
    plan->cost += price;
    plan->bought.push(base::make<PlannedStep>({.id = id, .label = stepTitle(step), .cost = price}));
    plan->pointer++;
  }
  return plan;
}

/** How an entry reads in a list or a notice: what it is, and for Program steps on which Program. */
std::string stepTitle(base::Ref<sim::CatalogueStep> step) {
  if (step->kind == sim::StepKind::programAdd) {
    const auto name = step->program ? (*step->program)->name.orElse(step->label) : step->label;
    const auto copy = step->program ? base::RegExp(R"(-(\d+)$)").exec((*step->program)->id) : base::none;
    return copy ? base::cat(name, " (", *(*copy)[1] == "2" ? "a second copy" : base::cat("copy ", *(*copy)[1]), ")") : name;
  }
  if (step->kind == sim::StepKind::stat) return step->label;
  const auto program =
      step->build->programs ? step->build->programs->find([&](base::Ref<sim::ProgramDef> p) { return p->id == step->targetId; }) : base::none;
  return program ? base::cat((*program)->name.orElse("undefined"), ": ", step->label) : step->label;
}

/**
 * How far a purchase reaches into the order when it is not auto-buy's own known commit: as far as one plan buys,
 * so that auto-buy finds its place after its own purchase whatever happened to the answer.
 */
[[maybe_unused]] constexpr double MANUAL_REACH = PLAN_LIMIT;

/**
 * The pointer after the build changed from `before` to `after` without a known commit of auto-buy: if the change
 * is exactly the order's next entries, the order moves on past them; any other purchase leaves it where it was.
 * Entries are read as the plan reads them: a held Program is done, an entry that does not fit is passed over.
 */
double advanceByPurchase(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> before, base::Ref<sim::BuildRequest> after,
                         base::Array<std::string> steps, double pointer,
                         base::Fn<bool(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual)> same, double reach) {
  auto build = before;
  for (double i = pointer; i < steps.length() && i < pointer + reach; i++) {
    const auto r = resolveEntry(finder, build, steps[i]);
    if (const auto rStep = r.tryAs<ResolvedStep>()) build = rStep->step->build;
    if (same(build, after)) return i + 1;
  }
  return pointer;
}

/** The notice for a purchase auto-buy made: the entries by name, repeated ones counted. */
std::string purchaseNotice(base::Array<base::Ref<PlannedStep>> bought, double cost) {
  const base::Map<std::string, double> counts;
  for (const auto& b : bought) counts.set(b->label, counts.get(b->label).orElse(0) + 1);
  const auto names = counts.entries().toArray().map([&](std::pair<std::string, double> entry) {
    const auto [label, n] = entry;
    return n > 1 ? base::cat(label, " ×", n) : label;
  });
  const auto shown = names.length() > 4 ? base::cat(names.slice(0, 4).join(", "), " +", names.length() - 4, " more") : names.join(", ");
  return base::cat("Auto-buy: ", shown, " · ", cost >= 0 ? base::cat(cost, " CR") : base::cat(-cost, " CR back"));
}

}  // namespace cl::client
