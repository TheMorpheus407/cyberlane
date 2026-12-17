// The build order being edited: a list of entries (entries.ts) replayed from the empty build. Pure.
//
// The editor is the shop with a wallet that never runs out: every purchase appends its entry, and the build
// shown is always the replay of the list. Taking something back is taking entries out of the list; entries that
// no longer resolve after that (an upgrade of a Program whose purchase was removed) go with it. A stored order
// whose entries do not fit any more keeps them, marked with the reason, until the player removes or fixes them:
// nothing vanishes unseen and nothing else is bought in their place.

#include "client/presets/orderModel.h"

#include "client/presets/autoBuyPlan.h"
#include "client/presets/entries.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

namespace cl::client {

static base::Ref<Order> boughtEntry(base::Ref<Order> order, std::string id, base::Ref<sim::CatalogueStep> step);
static std::string entryLabel(base::Ref<StepFinder> finder, std::string id);

base::Ref<sim::BuildRequest> emptyBuild() {
  return base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
}

static base::Ref<Order> boughtEntry(base::Ref<Order> order, std::string id, base::Ref<sim::CatalogueStep> step) {
  const double price = step->cost - step->refund;
  const auto last = order->entries.at(-1);
  const double total = (last ? last->total : 0) + price;
  const auto before = base::Set<std::string>::from(order->build->programs.orElse({}).map([&](base::Ref<sim::ProgramDef> p) { return p->id; }));
  const auto added = step->kind == sim::StepKind::programAdd
                         ? step->build->programs.orElse({}).find([&](base::Ref<sim::ProgramDef> p) { return !before.has(p->id); })
                         : base::Opt<base::Ref<sim::ProgramDef>>{};
  const auto entry = base::make<OrderEntry>({.id = id,
                                             .label = stepTitle(step),
                                             .detail = step->kind == sim::StepKind::programAdd ? "" : step->after,
                                             .cost = price,
                                             .total = total,
                                             .adds = added ? base::Null<std::string>(added->id) : base::none,
                                             .problem = base::none,
                                             .furtherCopy = isFurtherCopy(id),
                                             .waiting = false});
  return base::make<Order>(
      {.build = step->build, .steps = order->steps.concat({id}), .entries = order->entries.concat({entry}), .problems = order->problems});
}

/**
 * The order with one more entry, or null if the shop does not offer that step for the order's build. A click on a
 * starter (`add:<entry>`) is recorded with the instance it buys; on a Program the build holds, that is a further copy.
 */
base::Null<base::Ref<Order>> appendEntry(base::Ref<StepFinder> finder, base::Ref<Order> order, std::string id) {
  const auto entryId = entryForClick(finder, order->build, id);
  const auto r = resolveEntry(finder, order->build, entryId);
  return r.is<ResolvedStep>() ? base::Null<base::Ref<Order>>(boughtEntry(order, entryId, r.as<ResolvedStep>()->step)) : base::none;
}

/** How a stored entry that does not fit reads in the list: a Program by its shop name where the shop knows it. */
static std::string entryLabel(base::Ref<StepFinder> finder, std::string id) {
  const auto purchase = programPurchase(id);
  if (purchase) {
    const auto step = finder->findStep(emptyBuild(), base::cat("add:", purchase->entry));
    const auto name = step && step->program ? step->program->name.orElse(purchase->entry) : purchase->entry;
    return purchase->instance == base::none ? base::cat(name, " again (a repeat)") : base::cat(name, " (", *purchase->instance, ")");
  }
  const auto parts = base::split(id, ":");
  return parts.length() > 1 ? base::cat(parts[1], ": ", parts.slice(2).join(" ")) : id;
}

/** A stored order replayed from the empty build: what fits is bought, what does not is kept and marked. */
base::Ref<Order> replayOrder(base::Ref<StepFinder> finder, base::Array<std::string> steps) {
  auto order = base::make<Order>({.build = emptyBuild(), .steps = {}, .entries = {}, .problems = 0});
  for (const auto& id : steps) {
    const auto r = resolveEntry(finder, order->build, id);
    if (const auto rStep = r.tryAs<ResolvedStep>()) {
      order = boughtEntry(order, id, rStep->step);
      continue;
    }
    const auto problem = r.is<ResolvedHeld>() ? "the order bought this Program already" : r.as<ResolvedMisfit>()->reason;
    const bool waiting = r.is<ResolvedMisfit>() && r.as<ResolvedMisfit>()->repeat == true;
    const auto label = entryLabel(finder, id);
    const auto last = order->entries.at(-1);
    const auto entry = base::make<OrderEntry>({.id = id,
                                               .label = label,
                                               .detail = "",
                                               .cost = 0,
                                               .total = last ? last->total : 0,
                                               .adds = base::none,
                                               .problem = problem,
                                               .furtherCopy = false,
                                               .waiting = waiting});
    order = base::make<Order>(*order);
    order->steps = order->steps.concat({id});
    order->entries = order->entries.concat({entry});
    order->problems = order->problems + 1;
  }
  return order;
}

/** The catalogue id of a row's purchase: the shop lists a new Program under its entry id. */
std::string stepIdOf(base::Ref<StepIdOfOffer> offer) {
  return offer->kind == sim::StepKind::programAdd && !base::startsWith(offer->id, "add:") ? base::cat("add:", offer->id) : offer->id;
}

namespace {
struct RemoveEntryKept {
  std::string id;
  bool fitted;
};
CL_FIELDS(RemoveEntryKept, id, fitted);
}  // namespace

/**
 * The order without entry `index`, and without the entries that only fitted because of it (an upgrade of the
 * Program it bought). Entries that did not fit before stay as they were, marked.
 */
base::Ref<Order> removeEntry(base::Ref<StepFinder> finder, base::Ref<Order> order, double index) {
  auto kept = order->entries.flatMap([&](base::Ref<OrderEntry> e, double i) {
    return i == index ? base::Array<base::Ref<RemoveEntryKept>>{}
                      : base::Array<base::Ref<RemoveEntryKept>>{base::make<RemoveEntryKept>({.id = e->id, .fitted = e->problem == base::none})};
  });
  for (;;) {
    const auto next = replayOrder(finder, kept.map([&](base::Ref<RemoveEntryKept> k) { return k->id; }));
    const auto gone = base::Set<double>::from(next->entries.flatMap([&](base::Ref<OrderEntry> e, double i) {
      return e->problem != base::none && kept[i]->fitted ? base::Array<double>{i} : base::Array<double>{};
    }));
    if (gone.size() == 0) return next;
    kept = kept.filter([&](base::Ref<RemoveEntryKept>, double i) { return !gone.has(i); });
  }
}

/**
 * A click in the editor that undoes something bought in this order, as a change to the list: a level down takes
 * the last matching step up out; removing a Program takes out its purchase and everything bought for it. Null
 * when the order holds nothing to take out (a level the starter came with, a switch, an effect of the starter):
 * the click is then a purchase of its own and becomes an entry.
 */
base::Null<base::Ref<Order>> takeBack(base::Ref<StepFinder> finder, base::Ref<Order> order, std::string offerId,
                                      base::Opt<base::Ref<sim::BuildRequest>> wanted,
                                      base::Opt<base::Fn<bool(base::Ref<sim::BuildRequest>, base::Ref<sim::BuildRequest>)>> same) {
  if (base::startsWith(offerId, "remove:")) {
    const auto program = base::slice(offerId, base::length("remove:"));
    const double from = order->entries.findIndex([&](base::Ref<OrderEntry> e) { return e->adds == program; });
    if (from < 0) return base::none;
    return replayOrder(finder, order->steps.filter([&](std::string id, double i) {
      return i != from && !(i > from && base::startsWith(id, base::cat("prog:", program, ":")));
    }));
  }
  if (base::endsWith(offerId, ":remove") && wanted && same.has()) {
    // Removing an effect this order added: the entry that added it goes (the latest whose absence gives the
    // build the click asks for), and what was bought for the effect goes with it.
    const auto program = base::split(offerId, ":")[1];
    for (double i = order->steps.length() - 1; i >= 0; i--) {
      if (!base::startsWith(order->steps[i], base::cat("prog:", program, ":")) || !base::includes(order->steps[i], ":add:")) continue;
      const auto without = removeEntry(finder, order, i);
      if ((*same)(*wanted, without->build)) return without;
    }
    return base::none;
  }
  if (!base::endsWith(offerId, ":down")) return base::none;
  const auto up = base::cat(base::slice(offerId, 0, -base::length(":down")), ":up");
  const double index = order->steps.lastIndexOf(up);
  return index < 0 ? base::Null<base::Ref<Order>>(base::none) : removeEntry(finder, order, index);
}

}  // namespace cl::client
