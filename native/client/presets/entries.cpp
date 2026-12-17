// The entries of a build order and what each means for a build. Pure.
//
// An entry is a shop catalogue step id (docs/shop-catalogue.md, "Stable Step ID Grammar") with one exception: a
// Program purchase names the instance it buys, `add:<entry>:<instance>` (`add:needle:needle`, a second copy
// `add:needle:needle-2`). Upgrades name their instance already (`prog:needle:…`). So an order says in plain words
// which Program each entry is about, and replaying it on a build that already holds the Program buys nothing.
//
// Format 1 (the build of 2026-11-23) stored a Program purchase as `add:<entry>`,
// which buys one more copy whenever it is replayed. Migrating keeps the first purchase of each Program and marks
// every later one as a repeat: it is not bought until the player confirms it as a second copy in the editor (in
// play a Program had been bought twice where the second entry was meant as an upgrade).
#include "client/presets/entries.h"

#include "sim/programs/types.h"

namespace cl::client {

namespace {

class PreviewStepFinder : public StepFinder {
 public:
  explicit PreviewStepFinder(base::Ref<sim::Preview> preview) : preview(preview) {}

  base::Null<base::Ref<sim::CatalogueStep>> findStep(base::Ref<sim::BuildRequest> build, std::string stepId) override {
    return preview->findStep(build, stepId);
  }

 private:
  const base::Ref<sim::Preview> preview;
};

}  // namespace

base::Ref<StepFinder> stepFinderOf(base::Ref<sim::Preview> preview) {
  return base::create<PreviewStepFinder>(preview);
}

static std::string entryOf(std::string programId);

/** A Program purchase entry, or null for any other entry. */
base::Null<base::Ref<ProgramPurchase>> programPurchase(std::string id) {
  if (!base::startsWith(id, "add:")) return base::none;
  const auto splitResult = base::split(id, ":");
  const auto entry = splitResult[1];
  const auto instance = splitResult.get(2);
  const auto rest = splitResult.slice(3);
  if (entry.empty() || rest.length() > 0 || instance == "") return base::none;
  return base::make<ProgramPurchase>({.entry = entry, .instance = instance});
}

std::string purchaseEntry(std::string entry, std::string instance) {
  return base::cat("add:", entry, ":", instance);
}

/** The instance a Program id belongs to, as the catalogue names copies: `needle`, `needle-2`, `needle-3`. */
static std::string entryOf(std::string programId) {
  return base::RegExp(R"(-\d+$)").replace(programId, "");
}

const std::string NOT_IN_SHOP = "not in this game's shop for the build at that point";

/**
 * Resolves one entry against a build. A Program purchase buys exactly its instance: nothing if the build holds
 * it, a misfit if the purchase would make another instance (the order's earlier copy is missing). The old form
 * without an instance buys the Program only while the build holds none of its kind; otherwise it is a repeat
 * that waits for the player's word and is never bought. Any other entry is the shop's step or a misfit.
 */
Resolved resolveEntry(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> build, std::string id) {
  const auto purchase = programPurchase(id);
  if (!purchase) {
    const auto step = finder->findStep(build, id);
    return step ? Resolved(base::make<ResolvedStep>({.step = *step})) : Resolved(base::make<ResolvedMisfit>({.reason = NOT_IN_SHOP}));
  }
  const auto held = build->programs.orElse({}).map([&](base::Ref<sim::ProgramDef> p) { return p->id; });
  if (purchase->instance == base::none) {
    if (held.some([&](std::string p) { return entryOf(p) == purchase->entry; }))
      return base::make<ResolvedMisfit>(
          {.reason = "a repeat purchase from an older build order: keep it as a second copy or remove it", .repeat = true});
    return resolveEntry(finder, build, purchaseEntry(purchase->entry, purchase->entry));
  }
  if (held.includes(*purchase->instance)) return base::make<ResolvedHeld>({});
  const auto step = finder->findStep(build, base::cat("add:", purchase->entry));
  if (!step) return base::make<ResolvedMisfit>({.reason = NOT_IN_SHOP});
  const auto found = step->build->programs.orElse({}).find([&](base::Ref<sim::ProgramDef> p) { return !held.includes(p->id); });
  const auto added = found ? base::Opt<std::string>(found->id) : base::none;
  if (added != *purchase->instance)
    return base::make<ResolvedMisfit>(
        {.reason = base::cat("it is the copy ", *purchase->instance, ", and the order's earlier copy is not in the build")});
  return base::make<ResolvedStep>({.step = *step});
}

/** True when an entry buys a further copy of a Program the order already bought: shown as such, in plain words. */
bool isFurtherCopy(std::string id) {
  const auto purchase = programPurchase(id);
  return purchase != base::none && purchase->instance != base::none && purchase->instance != purchase->entry;
}

/**
 * The entry the editor records for a click on a starter: the instance the shop's step creates. A click on a
 * Program the build holds already records a further copy, which the editor says.
 */
std::string entryForClick(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> build, std::string id) {
  const auto purchase = programPurchase(id);
  if (!purchase || purchase->instance != base::none) return id;
  const auto step = finder->findStep(build, id);
  const auto held = base::Set<std::string>::from(build->programs.orElse({}).map([&](base::Ref<sim::ProgramDef> p) { return p->id; }));
  const auto found = step ? step->build->programs.orElse({}).find([&](base::Ref<sim::ProgramDef> p) { return !held.has(p->id); }) : base::none;
  const auto added = found ? base::Opt<std::string>(found->id) : base::none;
  return added.has() && !added->empty() ? purchaseEntry(purchase->entry, *added) : id;
}

/** A repeat of an older order confirmed by the player: the next free copy of the Program after the entries before it. */
base::Array<std::string> confirmRepeat(base::Array<std::string> steps, double index) {
  const auto purchase = programPurchase(steps[index]);
  if (!purchase || purchase->instance != base::none) return steps.slice();
  const base::Set<std::string> taken;
  for (double i = 0; i < index; i++) {
    const auto p = programPurchase(steps[i]);
    // An old-form entry before it bought the first copy if none was bought yet; otherwise it was a waiting repeat.
    if (p && p->instance.has() && !p->instance->empty())
      taken.add(*p->instance);
    else if (p && !taken.has(p->entry))
      taken.add(p->entry);
  }
  double n = 2;
  while (taken.has(base::cat(purchase->entry, "-", n))) n++;
  const auto out = steps.slice();
  out.set(index, purchaseEntry(purchase->entry, taken.has(purchase->entry) ? base::cat(purchase->entry, "-", n) : purchase->entry));
  return out;
}

/**
 * Format 1 to format 2, without the shop: the first purchase of each Program (or the first after the order removed
 * it) names its instance; every further one stays a repeat that waits for the player. Returns the entries and how
 * many repeats wait.
 */
base::Ref<MigrateStepsResult> migrateSteps(base::Array<std::string> steps) {
  const base::Set<std::string> held;
  double repeats = 0;
  const auto out = steps.map([&](std::string id) {
    if (base::startsWith(id, "remove:")) {
      held.del(base::slice(id, base::length("remove:")));
      return id;
    }
    const auto purchase = programPurchase(id);
    if (!purchase || purchase->instance != base::none) {
      if (purchase && purchase->instance.has() && !purchase->instance->empty()) held.add(*purchase->instance);
      return id;
    }
    if (held.values().toArray().some([&](std::string instance) { return entryOf(instance) == purchase->entry; })) {
      repeats++;
      return id;
    }
    held.add(purchase->entry);
    return purchaseEntry(purchase->entry, purchase->entry);
  });
  return base::make<MigrateStepsResult>({.steps = out, .repeats = repeats});
}

/** The entries of an order that would not be bought when it is replayed from the empty build, with the reason. */
base::Array<base::Ref<OrderProblem>> checkOrder(base::Ref<StepFinder> finder, base::Array<std::string> steps) {
  auto build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
  const base::Array<base::Ref<OrderProblem>> problems;
  steps.forEach([&](std::string id, double index) {
    const auto r = resolveEntry(finder, build, id);
    if (const auto rStep = r.tryAs<ResolvedStep>())
      build = rStep->step->build;
    else if (const auto rMisfit = r.tryAs<ResolvedMisfit>())
      problems.push(base::make<OrderProblem>({.index = index, .id = id, .reason = rMisfit->reason, .repeat = rMisfit->repeat == true}));
  });
  return problems;
}

/** One line for the player about the problems of an order (empty when there are none). */
std::string problemNote(base::Array<base::Ref<OrderProblem>> problems, std::string fix) {
  if (problems.length() == 0) return "";
  const auto repeats = problems.filter([&](base::Ref<OrderProblem> p) { return p->repeat; }).length();
  const auto misfits = problems.length() - repeats;
  const base::Array<std::string> parts;
  if (repeats > 0)
    parts.push(base::cat(repeats, " repeat ", repeats == 1 ? "purchase waits" : "purchases wait", " for your word (second copy or remove)"));
  if (misfits > 0)
    parts.push(
        base::cat(misfits, " ", misfits == 1 ? "entry no longer fits" : "entries no longer fit", " and ", misfits == 1 ? "is" : "are", " skipped"));
  return base::cat(parts.join("; "), ". ", fix, "; nothing else is bought instead.");
}

}  // namespace cl::client
