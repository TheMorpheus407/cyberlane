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
#pragma once

#include <string>

#include "base/base.h"
#include "sim/pricing/preview.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

namespace cl::client {

class StepFinder {
 public:
  virtual ~StepFinder() = default;
  virtual base::Null<base::Ref<sim::CatalogueStep>> findStep(base::Ref<sim::BuildRequest> build, std::string stepId) = 0;
};

struct ProgramPurchase {
  std::string entry;
  /** The instance it buys; null for a repeat of an older order that waits for the player's word. */
  base::Null<std::string> instance;
};
CL_FIELDS(ProgramPurchase, entry, instance);

/** A Program purchase entry, or null for any other entry. */
base::Null<base::Ref<ProgramPurchase>> programPurchase(std::string id);

std::string purchaseEntry(std::string entry, std::string instance);

CL_ENUM(ResolvedTag, step, held, misfit);

struct ResolvedStep {
  ResolvedTag kind = ResolvedTag::step;
  base::Ref<sim::CatalogueStep> step;
};
CL_FIELDS(ResolvedStep, kind, step);
CL_TAG(ResolvedStep, kind);

struct ResolvedHeld {
  ResolvedTag kind = ResolvedTag::held;
};
CL_FIELDS(ResolvedHeld, kind);
CL_TAG(ResolvedHeld, kind);

/** `repeat`: a repeated purchase from an older order that waits for the player's word (it may be kept as a copy). */
struct ResolvedMisfit {
  ResolvedTag kind = ResolvedTag::misfit;
  std::string reason;
  base::Opt<bool> repeat = base::none;
};
CL_FIELDS(ResolvedMisfit, kind, reason, repeat);
CL_TAG(ResolvedMisfit, kind);

/** What an entry does to a build: a step to buy, nothing to buy (it is in the build already), or a reason it does not fit. */
using Resolved = base::Union<ResolvedStep, ResolvedHeld, ResolvedMisfit>;

/**
 * The rules' preview as a StepFinder. The source hands a `Preview` in wherever a `StepFinder` is asked for (it has
 * the one method by its shape); here the two are joined by this one adapter, for every caller.
 */
base::Ref<StepFinder> stepFinderOf(base::Ref<sim::Preview> preview);

/**
 * Resolves one entry against a build. A Program purchase buys exactly its instance: nothing if the build holds
 * it, a misfit if the purchase would make another instance (the order's earlier copy is missing). The old form
 * without an instance buys the Program only while the build holds none of its kind; otherwise it is a repeat
 * that waits for the player's word and is never bought. Any other entry is the shop's step or a misfit.
 */
Resolved resolveEntry(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> build, std::string id);

/** True when an entry buys a further copy of a Program the order already bought: shown as such, in plain words. */
bool isFurtherCopy(std::string id);

/**
 * The entry the editor records for a click on a starter: the instance the shop's step creates. A click on a
 * Program the build holds already records a further copy, which the editor says.
 */
std::string entryForClick(base::Ref<StepFinder> finder, base::Ref<sim::BuildRequest> build, std::string id);

/** A repeat of an older order confirmed by the player: the next free copy of the Program after the entries before it. */
base::Array<std::string> confirmRepeat(base::Array<std::string> steps, double index);

struct MigrateStepsResult {
  base::Array<std::string> steps;
  double repeats;
};
CL_FIELDS(MigrateStepsResult, steps, repeats);

/**
 * Format 1 to format 2, without the shop: the first purchase of each Program (or the first after the order removed
 * it) names its instance; every further one stays a repeat that waits for the player. Returns the entries and how
 * many repeats wait.
 */
base::Ref<MigrateStepsResult> migrateSteps(base::Array<std::string> steps);

struct OrderProblem {
  double index;
  std::string id;
  std::string reason;
  /** A repeated Program purchase that waits for the player's word. */
  bool repeat;
};
CL_FIELDS(OrderProblem, index, id, reason, repeat);

/** The entries of an order that would not be bought when it is replayed from the empty build, with the reason. */
base::Array<base::Ref<OrderProblem>> checkOrder(base::Ref<StepFinder> finder, base::Array<std::string> steps);

/** One line for the player about the problems of an order (empty when there are none). */
std::string problemNote(base::Array<base::Ref<OrderProblem>> problems, std::string fix = "Open the editor to fix it");

}  // namespace cl::client
