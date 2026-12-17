// Shopping. A bot has an opening (Programs and Augments in a fixed order) and after that buys Augments in the
// cyclic order of its persona's plan. Every purchase is one whole-build transaction.
//
// Prices are not a list: the price of a build is P(E) over the whole build, so the cost of the next step is the
// difference between two builds. The bot computes it with the public price function (a preview, exactly what a
// client shows) and binds its commit to the build revision and the cost it expects. If the server answers that
// the price has changed (a reservation, for example), the next attempt goes out unbound.
#include "bots/shop.h"

#include "bots/brain.h"
#include "sim/systems/transaction.h"

namespace cl::bots {

namespace {
struct ApplyStepResult;
}  // namespace

static base::Ref<sim::BuildRequest> cloneBuild(base::Ref<sim::PlayerView> view);
static bool hasProgram(base::Ref<sim::BuildRequest> build, std::string id);
static bool catalogueStepDone(base::Ref<Brain> b, base::Ref<sim::BuildRequest> build, base::Ref<StepStep> step, base::Record<double> need,
                              base::Record<bool> retired);
static base::Null<Step> nextStep(base::Ref<Brain> b, base::Ref<sim::BuildRequest> build, double worth, base::Set<std::string> locked);
static base::Null<base::Ref<ApplyStepResult>> applyStep(base::Ref<Brain> b, base::Ref<sim::BuildRequest> build, Step step);
static base::Set<std::string> sellLocked(base::Ref<sim::PlayerView> view);
static bool keepsLockedPrograms(base::Ref<sim::PlayerView> view, base::Ref<sim::BuildRequest> build);

static base::Ref<sim::BuildRequest> cloneBuild(base::Ref<sim::PlayerView> view) {
  return base::make<sim::BuildRequest>({.augments = view->self->build->augments.clone(), .programs = view->self->build->programs.slice()});
}

static bool hasProgram(base::Ref<sim::BuildRequest> build, std::string id) {
  for (const auto& p : build->programs.orElse({}))
    if (p->id == id) return true;
  return false;
}

static bool catalogueStepDone(base::Ref<Brain> b, base::Ref<sim::BuildRequest> build, base::Ref<StepStep> step, base::Record<double> need,
                              base::Record<bool> retired) {
  if (step->done.has()) return (*step->done)(build);
  const auto id = step->step;
  if (base::startsWith(id, "add:")) {
    const auto target = base::slice(id, 4);
    return hasProgram(build, target) || retired.get(target) == true;
  }
  if (base::startsWith(id, "remove:")) return !hasProgram(build, base::slice(id, 7));
  if (base::startsWith(id, "stat:") && base::endsWith(id, ":up")) {
    const auto aug = base::slice(id, 5, -3);
    need.set(aug, need.get(aug).orElse(0) + 1);
    return build->augments.get(aug).orElse(0) >= need[aug];
  }
  if (base::startsWith(id, "stat:") && base::endsWith(id, ":down")) {
    const auto aug = base::slice(id, 5, -5);
    return build->augments.get(aug).orElse(0) <= 0;
  }
  return b->preview->findStep(build, id) == base::none;
}

/**
 * The next step of the bot for a given build: the first step of the opening that the build does not have yet,
 * then the persona's cyclic Augment plan. Null when nothing is left to buy. `worth` is what build and purse are
 * worth together: the moment of an upgrade is read against it. `locked` are the Programs that cannot be sold
 * right now; a step that would sell one is passed over until it can.
 */
static base::Null<Step> nextStep(base::Ref<Brain> b, base::Ref<sim::BuildRequest> build, double worth, base::Set<std::string> locked) {
  const base::Record<double> need;
  // A Program that an upgrade has swapped out is not bought back by the step that first bought it.
  const base::Record<bool> retired;
  for (const auto& step : b->opening) {
    if (const auto s = step.tryAs<StepReplace>(); s && !hasProgram(build, s->replace) && hasProgram(build, s->program->id))
      retired.set(s->replace, true);
  }
  for (const auto& step : b->opening) {
    if (const auto stepReplace = step.tryAs<StepReplace>()) {
      // A Program used in the last 45 seconds cannot be sold: the swap waits and the plan goes on behind it.
      if (hasProgram(build, stepReplace->replace) && !hasProgram(build, stepReplace->program->id) && worth >= stepReplace->at.orElse(0) &&
          !locked.has(stepReplace->replace))
        return step;
    } else if (const auto stepRemove = step.tryAs<StepRemove>()) {
      if (hasProgram(build, stepRemove->remove) && worth >= stepRemove->at.orElse(0) && !locked.has(stepRemove->remove)) return step;
    } else if (const auto stepStep = step.tryAs<StepStep>()) {
      if (!catalogueStepDone(b, build, *stepStep, need, retired) && worth >= stepStep->at.orElse(0)) return step;
    } else if (const auto stepProgram = step.tryAs<StepProgram>()) {
      if (!hasProgram(build, stepProgram->program->id) && !retired.get(stepProgram->program->id).orElse(false)) return step;
    } else {
      const auto stepAugment = step.as<StepAugment>();
      need.set(stepAugment->augment, need.get(stepAugment->augment).orElse(0) + 1);
      if (build->augments.get(stepAugment->augment).orElse(0) < need[stepAugment->augment]) return step;
    }
  }
  const auto plan = b->persona->plan;
  double total = 0;
  for (const auto& id : build->augments.keys()) total += build->augments[id];
  for (double k = 0; k < plan.length(); k++) {
    const auto id = plan[base::mod(total + k, plan.length())];
    const auto data = b->init->balance->augments.get(id);
    // Levels have no cap: a stat drops out of the cycle only when the shop offers no further level of it.
    if (data && b->preview->findStep(build, base::cat("stat:", id, ":up"))) return Step{base::make<StepAugment>({.augment = id})};
  }
  return base::none;
}

namespace {
struct ApplyStepResult {
  base::Ref<sim::BuildRequest> build;
  double price;
};
CL_FIELDS(ApplyStepResult, build, price);
}  // namespace

static base::Null<base::Ref<ApplyStepResult>> applyStep(base::Ref<Brain> b, base::Ref<sim::BuildRequest> build, Step step) {
  if (const auto stepStep = step.tryAs<StepStep>()) {
    const auto found = b->preview->findStep(build, stepStep->step);
    return found ? base::make<ApplyStepResult>({.build = found->build, .price = found->price}) : base::Null<base::Ref<ApplyStepResult>>(base::none);
  }
  if (const auto stepAugment = step.tryAs<StepAugment>()) {
    const auto found = b->preview->findStep(build, base::cat("stat:", stepAugment->augment, ":up"));
    return found ? base::make<ApplyStepResult>({.build = found->build, .price = found->price}) : base::Null<base::Ref<ApplyStepResult>>(base::none);
  }
  if (const auto stepRemove = step.tryAs<StepRemove>()) {
    const auto found = b->preview->findStep(build, base::cat("remove:", stepRemove->remove));
    return found ? base::make<ApplyStepResult>({.build = found->build, .price = found->price}) : base::Null<base::Ref<ApplyStepResult>>(base::none);
  }
  const auto candidate = base::make<sim::BuildRequest>({.augments = build->augments.clone(), .programs = build->programs.orElse({}).slice()});
  const auto list = *candidate->programs;
  if (const auto stepReplace = step.tryAs<StepReplace>()) {
    const auto at = list.findIndex([&](base::Ref<sim::ProgramDef> p) { return p->id == stepReplace->replace; });
    if (at >= 0)
      list.splice(at, 1, {stepReplace->program});
    else
      list.push(stepReplace->program);
  } else {
    list.push(step.as<StepProgram>()->program);
  }
  const double price = b->preview->price(base::toJson(candidate));
  return price < 0 ? base::Null<base::Ref<ApplyStepResult>>(base::none) : base::make<ApplyStepResult>({.build = candidate, .price = price});
}

/**
 * Price of the bot's next purchase, or Infinity if its plan is complete. It only changes when the build
 * changes, so it is computed once per build revision; an opening with upgrades is asked again once a second,
 * because the moment of an upgrade comes with the purse and not with the build.
 */
static base::Set<std::string> sellLocked(base::Ref<sim::PlayerView> view) {
  return base::Set<std::string>::from(
      view->self->programs.filter([&](base::Ref<sim::ProgramStateView> state) { return state->sellLockedUntil.orElse(0) > view->tick; })
          .map([&](base::Ref<sim::ProgramStateView> state) { return state->id; }));
}

static bool keepsLockedPrograms(base::Ref<sim::PlayerView> view, base::Ref<sim::BuildRequest> build) {
  return view->self->programs.every([&](base::Ref<sim::ProgramStateView> state) {
    return state->sellLockedUntil.orElse(0) <= view->tick ||
           (build->programs && build->programs->some([&](base::Ref<sim::ProgramDef> p) { return p->id == state->id; }));
  });
}

double nextCost(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  if (b->shop->revision == view->self->revision && (!b->shop->freshUntil.has() || view->tick < *b->shop->freshUntil)) return b->shop->next;
  if (b->opening.some([&](Step s) { return s.is<StepReplace>() || s.is<StepRemove>() || (s.is<StepStep>() && s.as<StepStep>()->at.has()); }))
    b->shop->freshUntil = view->tick + b->init->tickRate;
  const auto build = cloneBuild(view);
  const auto step = nextStep(b, build, view->self->buildPrice + view->self->credits, sellLocked(view));
  double cost = base::Infinity;
  if (step != base::none) {
    const auto next = applyStep(b, build, *step);
    if (next != base::none && keepsLockedPrograms(view, next->build)) cost = base::max(0, next->price - view->self->buildPrice);
  }
  b->shop->revision = view->self->revision;
  b->shop->next = cost;
  return cost;
}

/** One transaction for everything the bot can afford right now, or null. Sending it twice costs nothing. */
base::Null<sim::Command> shopCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  if (!view->self->canShop) return base::none;
  for (const auto& ev : view->events) {
    if (const auto evRejected = ev.tryAs<sim::ViewEventRejected>();
        evRejected && evRejected->command == "commit" && (evRejected->reason == "priceChanged" || evRejected->reason == "staleQuote"))
      b->shop->unbound = true;
    if (ev.is<sim::ViewEventPurchase>()) b->shop->unbound = false;
  }
  // A commit sent in the last window has not been applied yet; sending it again would only arrive stale.
  if (view->window - b->shop->sentWindow < 2) return base::none;
  if (nextCost(b, view) > view->self->credits) return base::none;
  // Take steps in order for as long as the whole transaction stays affordable.
  auto build = cloneBuild(view);
  const double base_ = view->self->buildPrice;
  double finalPrice = base_;
  double bought = 0;
  const auto locked = sellLocked(view);
  for (double i = 0; i < 40; i++) {
    const auto step = nextStep(b, build, base_ + view->self->credits, locked);
    if (step == base::none) break;
    const auto next = applyStep(b, build, *step);
    // A step the rules refuse (it should not happen with a tested opening) ends the shopping trip.
    if (next == base::none || base::max(0, next->price - base_) > view->self->credits) break;
    if (!keepsLockedPrograms(view, next->build)) break;
    build = next->build;
    finalPrice = next->price;
    bought++;
  }
  if (bought == 0) return base::none;
  b->shop->sentWindow = view->window;
  if (b->shop->unbound) return sim::Command{base::make<sim::CommandCommit>({.type = sim::CommandTag::commit, .build = base::toJson(build)})};
  const double cost = base::max(0, finalPrice - base_);
  const double sellRefund = b->init->balance->credits->sellRefund.orElse(0);
  const double refund = finalPrice < base_ ? base::floor(sellRefund * (base_ - finalPrice)) : 0;
  const auto quote = base::make<sim::QuoteRef>({.revision = view->self->revision, .cost = cost, .refund = refund});
  return sim::Command{base::make<sim::CommandCommit>({.type = sim::CommandTag::commit, .build = base::toJson(build), .quote = quote})};
}

}  // namespace cl::bots
