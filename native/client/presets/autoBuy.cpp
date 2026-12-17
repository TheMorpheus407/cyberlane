// Auto-buy in a match: buys the next entries of the active build order whenever the shop is in reach and the
// wallet pays for them. No DOM: the game hands in views, acknowledgements and events, and gets commands and
// notices back, so that the whole run can be tested in Node against the rules core.
//
// The purchase is an ordinary `commit` of the build after the entries, bound to the build revision and the cost
// the plan was made for. The server prices and checks it like a purchase made by hand; if the build changed in
// between (a purchase by hand in the same moment) it is refused as stale instead of overwriting that purchase,
// and if the server's price differs (a reservation is in force) its own figure is taken when the wallet pays it.
#include "client/presets/autoBuy.h"

#include "sim/programs/types.h"
#include "sim/systems/transaction.h"

namespace cl::client {

static std::string skippedNotice(double count);

/** The notice for entries passed over: they are said, and nothing is bought in their place. */
static std::string skippedNotice(double count) {
  return base::cat("Auto-buy: ", count, " ", count == 1 ? "entry does" : "entries do", " not fit this build, skipped");
}

constexpr double FIRST_RETRY_MS = 1500;
constexpr double LONGEST_RETRY_MS = 12000;
constexpr double ANSWER_MS = 4000;

AutoBuy::AutoBuy(base::Ref<StepFinder> finder, base::Ref<AutoBuyPreset> preset, base::Ref<AutoBuyHost> host)
    : finder(finder), steps(preset->steps), host(host), name(preset->name) {
  retryMs = FIRST_RETRY_MS;
}

bool AutoBuy::done() const {
  return pointer >= steps.length();
}

base::Ref<ProgressResult> AutoBuy::progress() const {
  return base::make<ProgressResult>({.bought = pointer, .total = steps.length()});
}

/** The shop's pause control: how far the order is, and what a click does. */
std::string AutoBuy::label() const {
  if (done()) return "Auto-buy complete";
  return base::cat("Auto-buy ", pointer, "/", steps.length(), " ", paused ? "paused · resume" : "· pause");
}

void AutoBuy::toggle() {
  paused = !paused;
  waitFor = base::none;
  retryAt = 0;
}

/** Once per view. `shopBusy`: a purchase by hand is on its way, which auto-buy never crosses. */
void AutoBuy::onView(base::Ref<Wallet> self, bool shopBusy, double now) {
  follow(self);
  if (pending) {
    if (now < pending->deadline) return;
    pending = base::none;
    backOff(now);
  }
  if (paused || done() || shopBusy || !self->canShop || now < retryAt) return;
  const auto w = waitFor;
  if (w && w->revision == self->revision && w->pointer == pointer && self->credits < w->credits) return;
  const auto plan = planAutoBuy(finder, base::make<sim::BuildRequest>({.augments = self->build->augments, .programs = self->build->programs}), steps,
                                pointer, self->credits);
  if (plan->bought.length() == 0) {
    // Entries passed over are consumed even when nothing is bought, and said once.
    if (plan->skipped.length() > 0) host->notice(skippedNotice(plan->skipped.length()));
    pointer = plan->pointer;
    waitFor = plan->needs == base::none ? base::Null<base::Ref<AutoBuyWaitFor>>(base::none)
                                        : base::make<AutoBuyWaitFor>({.revision = self->revision, .pointer = pointer, .credits = *plan->needs});
    return;
  }
  commit(plan, self->revision, plan->cost, now, false);
}

void AutoBuy::commit(base::Ref<AutoBuyPlan> plan, double revision, double cost, double now, bool repriced) {
  // A plan whose switches make the build cheaper is a transaction that pays back: the core checks both figures.
  const auto quote = cost >= 0 ? base::make<sim::QuoteRef>({.revision = revision, .cost = cost})
                               : base::make<sim::QuoteRef>({.revision = revision, .cost = 0, .refund = -cost});
  const double n = host->send(base::make<sim::CommandCommit>({.type = sim::CommandTag::commit, .build = base::toJson(plan->build), .quote = quote}));
  pending = base::make<Pending>(
      {.n = n, .seq = base::none, .revision = revision, .plan = plan, .cost = cost, .deadline = now + ANSWER_MS, .repriced = repriced});
}

/** Keeps the pointer in step with what the build became: the own purchase, or one made by hand or by a script. */
void AutoBuy::follow(base::Ref<Wallet> self) {
  const auto known = this->known;
  if (known && known->revision == self->revision) return;
  this->known = base::make<AutoBuyKnown>(
      {.revision = self->revision, .build = base::make<sim::BuildRequest>({.augments = self->build->augments, .programs = self->build->programs})});
  waitFor = base::none;
  if (!known) {
    // The first view. After a page reload in a running match the build already holds the order's first
    // entries: the order goes on behind them instead of buying them a second time.
    pointer = advanceByPurchase(
        finder, base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}}),
        base::make<sim::BuildRequest>({.augments = self->build->augments, .programs = self->build->programs}), steps, 0,
        [this](base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual) { return host->same(wanted, actual); }, steps.length());
    return;
  }
  const auto p = pending;
  if (p && self->revision == p->revision + 1 &&
      host->same(p->plan->build, base::make<sim::BuildRequest>({.augments = self->build->augments, .programs = self->build->programs}))) {
    pointer = p->plan->pointer;
    pending = base::none;
    retryMs = FIRST_RETRY_MS;
    host->notice(purchaseNotice(p->plan->bought, p->cost));
    if (p->plan->skipped.length() > 0) host->notice(skippedNotice(p->plan->skipped.length()));
    return;
  }
  pointer = advanceByPurchase(
      finder, known->build, base::make<sim::BuildRequest>({.augments = self->build->augments, .programs = self->build->programs}), steps, pointer,
      [this](base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual) { return host->same(wanted, actual); });
}

void AutoBuy::onAck(double n, double seq) {
  if (pending && pending->n == n) pending->seq = seq;
}

/** The server refused the command before the core saw it. */
void AutoBuy::onRefused(double n, double now) {
  if (!pending || pending->n != n) return;
  pending = base::none;
  backOff(now);
}

void AutoBuy::onEvent(sim::ViewEvent e, double credits, double now) {
  const auto p = pending;
  if (!p || p->seq == base::none) return;
  if (const auto eQuote = e.tryAs<sim::ViewEventQuote>(); eQuote && eQuote->seq == *p->seq) {
    // The figures that come with a refusal for a changed price: taken once, if the wallet pays them.
    if (!p->repriced && eQuote->ok && eQuote->revision == p->revision && eQuote->cost - eQuote->refund <= credits) {
      commit(p->plan, p->revision, eQuote->cost - eQuote->refund, now, true);
    } else {
      pending = base::none;
      backOff(now);
    }
    return;
  }
  const auto eRejected = e.tryAs<sim::ViewEventRejected>();
  if (!eRejected || eRejected->seq != *p->seq) return;
  if (eRejected->reason == "priceChanged" && !p->repriced) return;
  pending = base::none;
  backOff(now);
}

void AutoBuy::backOff(double now) {
  retryAt = now + retryMs;
  retryMs = base::min(LONGEST_RETRY_MS, retryMs * 2);
}

}  // namespace cl::client
