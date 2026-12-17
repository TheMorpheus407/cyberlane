// Auto-buy in a match: buys the next entries of the active build order whenever the shop is in reach and the
// wallet pays for them. No DOM: the game hands in views, acknowledgements and events, and gets commands and
// notices back, so that the whole run can be tested in Node against the rules core.
//
// The purchase is an ordinary `commit` of the build after the entries, bound to the build revision and the cost
// the plan was made for. The server prices and checks it like a purchase made by hand; if the build changed in
// between (a purchase by hand in the same moment) it is refused as stale instead of overwriting that purchase,
// and if the server's price differs (a reservation is in force) its own figure is taken when the wallet pays it.
#pragma once

#include <string>

#include "base/base.h"
#include "client/presets/autoBuyPlan.h"
#include "client/presets/entries.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

class AutoBuyHost {
 public:
  virtual ~AutoBuyHost() = default;
  virtual double send(sim::Command cmd) = 0;
  virtual void notice(std::string text) = 0;
  /** True when two builds are the same purchase state (shop/purchase.ts). */
  virtual bool same(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual) = 0;
};

struct Wallet {
  bool canShop;
  double credits;
  base::Ref<sim::BuildView> build;
  double revision;
};
CL_FIELDS(Wallet, canShop, credits, build, revision);

struct Pending {
  double n;
  base::Null<double> seq;
  double revision;
  base::Ref<AutoBuyPlan> plan;
  double cost;
  double deadline;
  /** The server's own price was already taken once for this plan. */
  bool repriced;
};
CL_FIELDS(Pending, n, seq, revision, plan, cost, deadline, repriced);

struct AutoBuyKnown {
  double revision;
  base::Ref<sim::BuildRequest> build;
};
CL_FIELDS(AutoBuyKnown, revision, build);

struct AutoBuyWaitFor {
  double revision;
  double pointer;
  double credits;
};
CL_FIELDS(AutoBuyWaitFor, revision, pointer, credits);

struct AutoBuyPreset {
  std::string name;
  base::Array<std::string> steps;
};
CL_FIELDS(AutoBuyPreset, name, steps);

struct ProgressResult {
  double bought;
  double total;
};
CL_FIELDS(ProgressResult, bought, total);

class AutoBuy {
 public:
  bool paused = false;

 private:
  double pointer = 0;
  base::Null<base::Ref<Pending>> pending = base::none;
  base::Null<base::Ref<AutoBuyKnown>> known = base::none;
  /** Nothing is planned again before the wallet holds this much, for this revision and pointer. */
  base::Null<base::Ref<AutoBuyWaitFor>> waitFor = base::none;
  double retryAt = 0;
  double retryMs;
  const base::Ref<StepFinder> finder;
  const base::Array<std::string> steps;
  const base::Ref<AutoBuyHost> host;

 public:
  const std::string name;

  AutoBuy(base::Ref<StepFinder> finder, base::Ref<AutoBuyPreset> preset, base::Ref<AutoBuyHost> host);
  bool done() const;
  base::Ref<ProgressResult> progress() const;
  /** The shop's pause control: how far the order is, and what a click does. */
  std::string label() const;
  void toggle();

  /** Once per view. `shopBusy`: a purchase by hand is on its way, which auto-buy never crosses. */
  void onView(base::Ref<Wallet> self, bool shopBusy, double now);

 private:
  void commit(base::Ref<AutoBuyPlan> plan, double revision, double cost, double now, bool repriced);
  /** Keeps the pointer in step with what the build became: the own purchase, or one made by hand or by a script. */
  void follow(base::Ref<Wallet> self);

 public:
  void onAck(double n, double seq);
  /** The server refused the command before the core saw it. */
  void onRefused(double n, double now);
  void onEvent(sim::ViewEvent e, double credits, double now);

 private:
  void backOff(double now);
};

}  // namespace cl::client
