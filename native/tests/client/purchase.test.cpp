#include "client/shop/purchase.h"
#include "base/test.h"
#include "client/shop/starters.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/systems/transaction.h"

namespace cl::client {

static base::Ref<Intent> intent() {
  static thread_local const auto value = base::make<Intent>({
      .build = base::make<sim::BuildRequest>({.augments = {{"weapon", 1}}}),
      .revision = 4,
      .price = 20,
      .name = "Weapon power",
  });
  return value;
}

static base::Ref<BuyWallet> wallet() {
  static thread_local const auto value = base::make<BuyWallet>({.credits = 20, .canShop = true});
  return value;
}

static base::Ref<sim::ViewEventQuote> quote() {
  static thread_local const auto value = base::make<sim::ViewEventQuote>({
      .tick = 10,
      .seq = 8,
      .ok = true,
      .cost = 20,
      .refund = 0,
      .price = 200,
      .revision = 4,
      .reason = base::none,
      .errors = {},
  });
  return value;
}

CL_TEST("one click binds one commit to its own quote and ignores duplicate and unrelated answers") {
  const base::Array<sim::Command> sent{};
  const auto c = base::create<Checkout>([=](sim::Command cmd) { return sent.push(cmd); });
  const auto shortWallet = base::make<BuyWallet>(*wallet());
  shortWallet->credits = 19;
  c->buy(intent(), shortWallet, 0);
  const auto closedWallet = base::make<BuyWallet>(*wallet());
  closedWallet->canShop = false;
  c->buy(intent(), closedWallet, 0);
  test::equal(sent.length(), 0);
  c->buy(intent(), wallet(), 0);
  c->buy(intent(), wallet(), 1);
  c->ack(1, 8);
  const auto unrelated = base::make<sim::ViewEventQuote>(*quote());
  unrelated->seq = 7;
  c->event(unrelated, 2);
  c->event(quote(), 3);
  c->event(quote(), 4);
  test::deepEqual(
      sent,
      base::Array<sim::Command>{
          base::make<sim::CommandQuote>({.build = base::toJson(intent()->build)}),
          base::make<sim::CommandCommit>({.build = base::toJson(intent()->build), .quote = base::make<sim::QuoteRef>({.revision = 4, .cost = 20})}),
      });
  c->event(base::make<sim::ViewEventPurchase>({.tick = 11, .cost = 20, .credits = 0, .revision = 5}), 5);
  test::equal(c->installed, intent());
  test::equal(c->message, "Weapon power installed · 20 CR");
  test::deepEqual(c->stats, base::make<CheckoutStats>({.quotes = 1, .commits = 1, .purchases = 1}));
}

CL_TEST("the starter receipt names the bound key chosen at purchase and the confirmed cost") {
  const auto checkout = base::create<Checkout>([](sim::Command) { return 1; });
  const auto contact = STARTERS().find([](base::Ref<sim::ProgramDef> s) { return s->id == "contact"; });
  test::ok(contact);
  const auto placement = base::make<PurchasePlacement>({.index = 3, .id = contact->id, .key = "T"});
  const auto build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{*contact}});
  checkout->buy(base::make<Intent>({.build = build, .revision = 4, .price = 20, .name = "Contact", .placement = placement}), wallet(), 0);
  checkout->ack(1, quote()->seq);
  const auto confirmed = base::make<sim::ViewEventQuote>(*quote());
  confirmed->cost = 18;
  checkout->event(confirmed, 1);
  checkout->event(base::make<sim::ViewEventPurchase>({.tick = 11, .cost = 18, .credits = 2, .revision = 5}), 2);
  test::deepEqual(checkout->installed ? checkout->installed->placement : base::none, placement);
  test::equal(checkout->message, "Contact installed on T · 18 CR");
}

CL_TEST("a changed price needs a new click, refusals and timeouts allow retry") {
  const base::Array<sim::Command> sent{};
  const auto c = base::create<Checkout>([=](sim::Command cmd) { return sent.push(cmd); });
  c->buy(intent(), wallet(), 0);
  c->ack(1, 8);
  const auto changed = base::make<sim::ViewEventQuote>(*quote());
  changed->cost = 22;
  c->event(changed, 4);
  test::equal(c->price(intent()->build, 4, 20), 22);
  test::equal(c->price(intent()->build, 5, 20), 20);
  test::equal(c->stats->commits, 0);
  test::equal(c->bad, true);
  const auto revisedIntent = base::make<Intent>(*intent());
  revisedIntent->price = 22;
  const auto fundedWallet = base::make<BuyWallet>(*wallet());
  fundedWallet->credits = 22;
  c->buy(revisedIntent, fundedWallet, 5);
  c->refused(2);
  test::equal(c->pending, base::none);
  c->buy(intent(), wallet(), 6);
  c->tick(20000);
  test::equal(c->pending, base::none);
}

CL_TEST("selling binds refund in commit.quote and reports the refunded Credits even at 0 Credits") {
  const base::Array<sim::Command> sent{};
  const auto c = base::create<Checkout>([=](sim::Command cmd) { return sent.push(cmd); });
  const auto sellIntent = base::make<Intent>({
      .build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}}),
      .revision = 4,
      .price = 0,
      .refund = 250,
      .name = "Weapon power",
  });
  c->buy(sellIntent, base::make<BuyWallet>({.credits = 0, .canShop = true}), 0);
  test::equal(c->message, "Selling Weapon power…");
  c->ack(1, 8);
  const auto offered = base::make<sim::ViewEventQuote>(*quote());
  offered->cost = 0;
  offered->refund = 250;
  c->event(offered, 2);
  test::deepEqual(sent, base::Array<sim::Command>{
                            base::make<sim::CommandQuote>({.build = base::toJson(sellIntent->build)}),
                            base::make<sim::CommandCommit>({.build = base::toJson(sellIntent->build),
                                                            .quote = base::make<sim::QuoteRef>({.revision = 4, .cost = 0, .refund = 250})}),
                        });
  c->event(base::make<sim::ViewEventPurchase>({.tick = 11, .cost = 0, .refund = 250, .credits = 250, .revision = 5}), 5);
  test::equal(c->message, "Weapon power sold · +250 CR");
  test::equal(c->bad, false);
}

CL_TEST("a revised refund binds the next sale to the amount actually offered") {
  const auto c = base::create<Checkout>([](sim::Command) { return 1; });
  const auto sell = base::make<Intent>(*intent());
  sell->price = 0;
  sell->refund = 25;
  sell->rowKey = "stat:weapon";
  c->buy(sell, wallet(), 0);
  c->ack(1, quote()->seq);
  const auto offered = base::make<sim::ViewEventQuote>(*quote());
  offered->cost = 0;
  offered->refund = 18;
  c->event(offered, 1);
  test::equal(c->rowError ? c->rowError->rowKey : base::none, *sell->rowKey);
  test::match(c->rowError ? c->rowError->text : "", "18 CR");
  const auto revisedSell = base::make<Intent>(*sell);
  revisedSell->refund = c->price(sell->build, sell->revision, *sell->refund, PriceField::refund);
  c->buy(revisedSell, wallet(), 2);
  c->ack(1, quote()->seq);
  const auto confirmed = base::make<sim::ViewEventQuote>(*quote());
  confirmed->cost = 0;
  confirmed->refund = 18;
  c->event(confirmed, 3);
  test::equal(c->stats->commits, 1);
}

CL_TEST("a late sell-lock rejection explains the refusal on the originating row") {
  const auto c = base::create<Checkout>([](sim::Command) { return 1; });
  const auto rowIntent = base::make<Intent>(*intent());
  rowIntent->rowKey = "slot:0";
  c->buy(rowIntent, wallet(), 0);
  c->ack(1, quote()->seq);
  const auto rejected = base::make<sim::ViewEventQuote>(*quote());
  rejected->ok = false;
  rejected->reason = "programSellLocked";
  c->event(rejected, 1);
  test::equal(c->rowError ? c->rowError->rowKey : base::none, "slot:0");
  test::match(c->rowError ? c->rowError->text : "", "used recently");
  test::equal(c->stats->commits, 0);
}

}  // namespace cl::client
