#include "client/shop/purchase.h"

#include "client/shop/characterModel.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/systems/transaction.h"

namespace cl::client {

static std::string reason(std::string code);

/** Purchase events carry a revision but no command sequence. Scripts may buy on the same seat. */
bool matchesPurchase(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual, base::Ref<sim::Preview> preview) {
  const auto ids = base::Set<std::string>::from(wanted->augments.keys().concat(actual->augments.keys()));
  for (const auto& id : ids) {
    if (wanted->augments.get(id).orElse(0) != actual->augments.get(id).orElse(0)) return false;
  }
  const auto requested = wanted->programs.orElse(base::Array<base::Ref<sim::ProgramDef>>{});
  const auto installed = actual->programs.orElse(base::Array<base::Ref<sim::ProgramDef>>{});
  return requested.length() == installed.length() && requested.every([&](base::Ref<sim::ProgramDef> def) {
    const auto other = installed.find([&](base::Ref<sim::ProgramDef> p) { return p->id == def->id; });
    if (!other) return false;
    const auto a = preview->validate(base::toJson(def))->program;
    const auto b = preview->validate(base::toJson(*other))->program;
    if (!a || !b || a->name != b->name) return false;
    return a->key == b->key;
  });
}

Checkout::Checkout(base::Fn<double(sim::Command cmd)> send) : send(send) {}

double Checkout::price(base::Ref<sim::BuildRequest> build, double revision, double estimate, PriceField field) {
  const auto q = this->revised;
  return q && q->revision == revision && q->build == base::stringify(build) ? base::field<double>(*q, base::str(field)) : estimate;
}

void Checkout::clearRowError() {
  this->rowError = base::none;
}

void Checkout::buy(base::Ref<Intent> intent, base::Ref<BuyWallet> wallet, double now) {
  if (!purchaseLock(base::make<characterModel_detail::Wallet>({.canShop = wallet->canShop, .credits = wallet->credits}), intent->price,
                    !!this->pending)
           .orElse("")
           .empty())
    return;
  this->bad = false;
  this->rowError = base::none;
  this->message =
      intent->refund.orElse(0) > 0 && intent->price == 0 ? base::cat("Selling ", intent->name, "…") : base::cat("Buying ", intent->name, "…");
  this->pending = base::make<purchase_detail::Pending>({
      .intent = intent,
      .phase = purchase_detail::PendingPhase::quote,
      .n = this->send(base::make<sim::CommandQuote>({.build = base::toJson(intent->build)})),
      .seq = base::none,
      .deadline = now + 15000,
  });
  this->stats->quotes++;
}

void Checkout::ack(double n, double seq) {
  if (this->pending && this->pending->n == n) this->pending->seq = seq;
}

void Checkout::refused(double n, double now) {
  if (this->pending && this->pending->n == n) this->fail("Purchase refused by the server.", now);
}

void Checkout::tick(double now) {
  if (this->pending && now >= this->pending->deadline) this->fail("No purchase confirmation. Check your connection.", now);
}

void Checkout::fail(std::string text, double now) {
  const base::Null<std::string> rowKey = this->pending ? this->pending->intent->rowKey : base::none;
  this->message = text;
  this->bad = true;
  this->rowError = base::make<RowError>({.rowKey = rowKey, .text = text, .at = now});
  this->pending = base::none;
}

void Checkout::event(sim::ViewEvent e, double now) {
  const auto p = this->pending;
  if (!p) return;
  const auto i = p->intent;
  if (const auto ePurchase = e.tryAs<sim::ViewEventPurchase>();
      ePurchase && p->phase == purchase_detail::PendingPhase::commit && ePurchase->revision == i->revision + 1) {
    this->installed = i;
    this->stats->purchases++;
    this->pending = base::none;
    this->rowError = base::none;
    const auto target = i->placement ? base::cat(" on ", i->placement->key) : "";
    const double refund = ePurchase->refund.orElse(0);
    const bool isSell = refund > 0 && ePurchase->cost == 0;
    this->message = isSell ? base::cat(i->name, " sold · +", refund, " CR") : base::cat(i->name, " installed", target, " · ", ePurchase->cost, " CR");
    this->feedback = base::make<StepFeedback>({
        .rowKey = i->rowKey,
        .kind = isSell ? StepFeedbackKind::sell : StepFeedbackKind::buy,
        .delta = refund - ePurchase->cost,
        .text = isSell                ? base::cat("+", refund, " CR")
                : ePurchase->cost > 0 ? base::cat("−", ePurchase->cost, " CR")
                                      : "Done",
        .at = now,
    });
    this->bad = false;
    return;
  }
  if (const auto eRejected = e.tryAs<sim::ViewEventRejected>(); eRejected && eRejected->seq == p->seq) {
    const auto error = eRejected->errors ? eRejected->errors->get(0) : base::none;
    this->fail(error.has() ? *error : reason(eRejected->reason), now);
    return;
  }
  const auto eQuote = e.tryAs<sim::ViewEventQuote>();
  if (!eQuote || p->phase != purchase_detail::PendingPhase::quote || eQuote->seq != p->seq) return;
  if (eQuote->revision != i->revision) {
    this->fail(reason("staleQuote"), now);
    return;
  }
  if (eQuote->cost > i->price || eQuote->refund < i->refund.orElse(0) || eQuote->reason == "insufficientCredits") {
    this->revised =
        base::make<CheckoutRevised>({.build = base::stringify(i->build), .revision = i->revision, .price = eQuote->cost, .refund = eQuote->refund});
  }
  if (!eQuote->ok) {
    const auto error = eQuote->errors.get(0);
    this->fail(error.has() ? *error : reason(eQuote->reason.orElse("")), now);
    return;
  }
  if (eQuote->cost > i->price) {
    this->fail(base::cat("Server price is ", eQuote->cost, " CR. Select again to buy."), now);
    return;
  }
  if (i->refund.orElse(0) > 0 && eQuote->refund < i->refund.orElse(0)) {
    this->fail(base::cat("Server refund is ", eQuote->refund, " CR. Select again to sell."), now);
    return;
  }
  const auto quote = eQuote->refund > 0 ? base::make<sim::QuoteRef>({.revision = eQuote->revision, .cost = eQuote->cost, .refund = eQuote->refund})
                                        : base::make<sim::QuoteRef>({.revision = eQuote->revision, .cost = eQuote->cost});
  const auto pending = base::make<purchase_detail::Pending>(**p);
  pending->phase = purchase_detail::PendingPhase::commit;
  pending->seq = base::none;
  pending->deadline = now + 15000;
  pending->n = this->send(base::make<sim::CommandCommit>({.build = base::toJson(i->build), .quote = quote}));
  this->pending = pending;
  this->stats->commits++;
}

static std::string reason(std::string code) {
  if (code == "notInBase") return "Return to your base or buy while offline.";
  if (code == "programSellLocked") return "This Program was used recently and is still locked for sale.";
  if (code == "insufficientCredits") return "Not enough Credits for the server price.";
  if (code == "priceChanged") return "Price changed. Try again for a fresh quote.";
  if (code == "staleQuote") return "Your build changed. Try that step again.";
  if (code == "invalidBuild") return "That change is not valid for your current build.";
  return base::cat("Could not apply change", !code.empty() ? " · " + code : ".");
}

}  // namespace cl::client
