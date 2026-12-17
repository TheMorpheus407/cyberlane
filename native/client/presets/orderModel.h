// The build order being edited: a list of entries (entries.ts) replayed from the empty build. Pure.
//
// The editor is the shop with a wallet that never runs out: every purchase appends its entry, and the build
// shown is always the replay of the list. Taking something back is taking entries out of the list; entries that
// no longer resolve after that (an upgrade of a Program whose purchase was removed) go with it. A stored order
// whose entries do not fit any more keeps them, marked with the reason, until the player removes or fixes them:
// nothing vanishes unseen and nothing else is bought in their place.
#pragma once

#include <string>

#include "base/base.h"
#include "client/presets/entries.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"

namespace cl::client {

struct OrderEntry {
  std::string id;
  std::string label;
  /** What the value becomes, e.g. "40%" or "9 m"; empty for a new Program. */
  std::string detail;
  /** Negative for a switch that pays Credits back. */
  double cost;
  /** Credits spent up to and including this entry. */
  double total;
  /** For an entry that adds a Program: the id that Program got. */
  base::Null<std::string> adds;
  /** Why the entry is not bought when the order is replayed (it is kept in the list, marked); null when it is. */
  base::Null<std::string> problem;
  /** A purchase of a further copy of a Program the order bought already (said in the list in plain words). */
  bool furtherCopy;
  /** A repeated Program purchase from an older order that waits for the player's word. */
  bool waiting;
};
CL_FIELDS(OrderEntry, id, label, detail, cost, total, adds, problem, furtherCopy, waiting);

struct Order {
  base::Ref<sim::BuildRequest> build;
  /** The entries in order, those that do not fit included. */
  base::Array<std::string> steps;
  base::Array<base::Ref<OrderEntry>> entries;
  /** How many entries do not fit (they carry `problem`). */
  double problems;
};
CL_FIELDS(Order, build, steps, entries, problems);

base::Ref<sim::BuildRequest> emptyBuild();

/**
 * The order with one more entry, or null if the shop does not offer that step for the order's build. A click on a
 * starter (`add:<entry>`) is recorded with the instance it buys; on a Program the build holds, that is a further copy.
 */
base::Null<base::Ref<Order>> appendEntry(base::Ref<StepFinder> finder, base::Ref<Order> order, std::string id);

/** A stored order replayed from the empty build: what fits is bought, what does not is kept and marked. */
base::Ref<Order> replayOrder(base::Ref<StepFinder> finder, base::Array<std::string> steps);

struct StepIdOfOffer {
  std::string id;
  sim::StepKind kind;
};
CL_FIELDS(StepIdOfOffer, id, kind);

/** The catalogue id of a row's purchase: the shop lists a new Program under its entry id. */
std::string stepIdOf(base::Ref<StepIdOfOffer> offer);

/**
 * The order without entry `index`, and without the entries that only fitted because of it (an upgrade of the
 * Program it bought). Entries that did not fit before stay as they were, marked.
 */
base::Ref<Order> removeEntry(base::Ref<StepFinder> finder, base::Ref<Order> order, double index);

/**
 * A click in the editor that undoes something bought in this order, as a change to the list: a level down takes
 * the last matching step up out; removing a Program takes out its purchase and everything bought for it. Null
 * when the order holds nothing to take out (a level the starter came with, a switch, an effect of the starter):
 * the click is then a purchase of its own and becomes an entry.
 */
base::Null<base::Ref<Order>> takeBack(base::Ref<StepFinder> finder, base::Ref<Order> order, std::string offerId,
                                      base::Opt<base::Ref<sim::BuildRequest>> wanted = base::none,
                                      base::Opt<base::Fn<bool(base::Ref<sim::BuildRequest> a, base::Ref<sim::BuildRequest> b)>> same = base::none);

}  // namespace cl::client
