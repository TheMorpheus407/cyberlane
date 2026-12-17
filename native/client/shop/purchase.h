#pragma once

#include <string>

#include "base/base.h"
#include "sim/pricing/preview.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"

namespace cl::client {

struct PurchasePlacement {
  double index;
  std::string id;
  std::string key;
};
CL_FIELDS(PurchasePlacement, index, id, key);

struct Intent {
  base::Ref<sim::BuildRequest> build;
  double revision;
  double price;
  base::Opt<double> refund = base::none;
  std::string name;
  base::Opt<base::Ref<PurchasePlacement>> placement = base::none;
  base::Opt<std::string> rowKey = base::none;
};
CL_FIELDS(Intent, build, revision, price, refund, name, placement, rowKey);

CL_ENUM(StepFeedbackKind, buy, sell);
struct StepFeedback {
  base::Null<std::string> rowKey;
  StepFeedbackKind kind;
  double delta;
  std::string text;
  double at;
};
CL_FIELDS(StepFeedback, rowKey, kind, delta, text, at);

struct RowError {
  base::Null<std::string> rowKey;
  std::string text;
  double at;
};
CL_FIELDS(RowError, rowKey, text, at);

namespace purchase_detail {
CL_ENUM(PendingPhase, quote, commit);
struct Pending {
  base::Ref<Intent> intent;
  PendingPhase phase;
  double n;
  base::Null<double> seq;
  double deadline;
};
CL_FIELDS(Pending, intent, phase, n, seq, deadline);
}  // namespace purchase_detail

/** Purchase events carry a revision but no command sequence. Scripts may buy on the same seat. */
bool matchesPurchase(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual, base::Ref<sim::Preview> preview);

struct CheckoutStats {
  double quotes;
  double commits;
  double purchases;
};
CL_FIELDS(CheckoutStats, quotes, commits, purchases);

struct CheckoutRevised {
  std::string build;
  double revision;
  double price;
  double refund;
};
CL_FIELDS(CheckoutRevised, build, revision, price, refund);

CL_ENUM(PriceField, price, refund);

struct BuyWallet {
  double credits;
  bool canShop;
};
CL_FIELDS(BuyWallet, credits, canShop);

class Checkout {
 public:
  const base::Ref<CheckoutStats> stats = base::make<CheckoutStats>({.quotes = 0, .commits = 0, .purchases = 0});
  std::string message = "";
  bool bad = false;
  base::Null<base::Ref<purchase_detail::Pending>> pending = base::none;
  base::Null<base::Ref<Intent>> installed = base::none;
  base::Null<base::Ref<StepFeedback>> feedback = base::none;
  base::Null<base::Ref<RowError>> rowError = base::none;

 private:
  base::Null<base::Ref<CheckoutRevised>> revised = base::none;
  const base::Fn<double(sim::Command cmd)> send;

 public:
  explicit Checkout(base::Fn<double(sim::Command cmd)> send);
  double price(base::Ref<sim::BuildRequest> build, double revision, double estimate, PriceField field = PriceField::price);
  void clearRowError();
  void buy(base::Ref<Intent> intent, base::Ref<BuyWallet> wallet, double now);
  void ack(double n, double seq);
  void refused(double n, double now = base::nowMs());
  void tick(double now);

 private:
  void fail(std::string text, double now);

 public:
  void event(sim::ViewEvent e, double now);
};

}  // namespace cl::client
