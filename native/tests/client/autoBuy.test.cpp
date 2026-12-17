// Auto-buy: the plan (pure), and the controller against the rules core's own purchase path.
#include "client/presets/autoBuy.h"
#include "base/test.h"
#include "client/presets/autoBuyPlan.h"
#include "client/shop/purchase.h"
#include "sim/pricing/preview.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.cpp"  // NOLINT(bugprone-suspicious-include): client tests link only their own test support.
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Array<double> costs(base::Array<std::string> steps);

// No passive income, so that the wallets below hold exactly what the tests put into them.
static base::Ref<sim::Scene> still() {
  return sim::scene(base::make<sim::SceneOptions>({.balance = base::JsonObject{{"credits", base::JsonObject{{"passivePerSecond", 0}}}}}));
}
static base::Ref<sim::Scene> base_() {
  static thread_local const auto value = still();
  return value;
}
static base::Ref<sim::Preview> preview() {
  static thread_local const auto value =
      sim::createPreview(base_()->ctx->balance, base_()->ctx->pricingData, base_()->ctx->windowTicks, base_()->ctx->teamSize);
  return value;
}
namespace {
class PreviewStepFinder : public StepFinder {
 public:
  base::Null<base::Ref<sim::CatalogueStep>> findStep(base::Ref<sim::BuildRequest> build, std::string stepId) override {
    return preview()->findStep(build, stepId);
  }
};
}  // namespace
static base::Ref<StepFinder> finder() {
  static thread_local const auto value = base::create<PreviewStepFinder>();
  return value;
}
static base::Ref<sim::BuildRequest> EMPTY() {
  static thread_local const auto value = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
  return value;
}
/** A step up of the Needle the catalogue offers once it is bought (which one does not matter here). */
static std::string NEEDLE_UP() {
  static thread_local const auto value = [] {
    const auto withNeedle = preview()->findStep(EMPTY(), "add:needle")->build;
    const auto catalogue = preview()->programCatalogue(withNeedle, "needle");
    const auto step = catalogue ? catalogue->steps.find([](base::Ref<sim::CatalogueStep> s) {
      return s->direction == sim::StepDirection::up && s->kind == sim::StepKind::param;
    })
                                : base::none;
    test::ok(step, "the Needle has a parameter step up");
    return step->id;
  }();
  return value;
}
static base::Array<std::string> ORDER() {
  static thread_local const base::Array<std::string> value{"stat:weapon:up", "add:needle", "stat:weapon:up", NEEDLE_UP(), "stat:fireRate:up"};
  return value;
}
static bool same(base::Ref<sim::BuildRequest> a, base::Ref<sim::BuildRequest> b) {
  return matchesPurchase(a, b, preview());
}

static base::Array<double> costs(base::Array<std::string> steps) {
  auto build = EMPTY();
  return steps.map([&](std::string id) {
    const auto step = preview()->findStep(build, id);
    test::ok(step, id);
    build = step->build;
    return step->cost;
  });
}

CL_TEST("plan: the longest prefix the wallet pays for, in order, as one build") {
  const auto c = costs(ORDER());
  const auto none = planAutoBuy(finder(), EMPTY(), ORDER(), 0, c[0] - 1);
  test::deepEqual(base::JsonArray{none->bought.length(), none->pointer, none->cost, base::toJson(none->needs)}, base::JsonArray{0, 0, 0, c[0]});
  const auto two = planAutoBuy(finder(), EMPTY(), ORDER(), 0, c[0] + c[1] + c[2] - 1);
  test::deepEqual(two->bought.map([](base::Ref<PlannedStep> b) { return b->id; }), ORDER().slice(0, 2));
  test::deepEqual(base::JsonArray{two->pointer, two->cost, base::toJson(two->needs)}, base::JsonArray{2, c[0] + c[1], c[0] + c[1] + c[2]});
  test::equal(two->build->augments.get("weapon"), 1);
  test::equal(two->build->programs ? base::Opt<double>(two->build->programs->length()) : base::none, 1);
  test::equal(two->cost, preview()->price(base::toJson(two->build)) - preview()->price(base::toJson(EMPTY())),
              "the plan's cost is the price difference of the builds");
  const auto all = planAutoBuy(finder(), EMPTY(), ORDER(), 0, 1e6);
  test::deepEqual(base::JsonArray{all->pointer, base::toJson(all->needs), base::toJson(all->build->augments.get("weapon"))},
                  base::JsonArray{ORDER().length(), nullptr, 2});
  const auto rest = planAutoBuy(finder(), two->build, ORDER(), two->pointer, 1e6);
  test::ok(same(rest->build, all->build), "bought in two goes ends at the same build");
  test::equal(rest->cost + two->cost, all->cost);
}

CL_TEST("plan: entries the catalogue does not offer for the build at hand are passed over and named") {
  const auto plan = planAutoBuy(finder(), EMPTY(), {NEEDLE_UP(), "stat:weapon:down", "stat:nothing:up", "stat:weapon:up"}, 0, 1e6);
  test::deepEqual(plan->skipped, base::Array<std::string>{NEEDLE_UP(), "stat:weapon:down", "stat:nothing:up"});
  test::deepEqual(plan->bought.map([](base::Ref<PlannedStep> b) { return b->id; }), base::Array<std::string>{"stat:weapon:up"});
  test::equal(plan->pointer, 4);
}

CL_TEST("a purchase by hand that is the next entry moves the order on; any other leaves it") {
  const auto next = preview()->findStep(EMPTY(), ORDER()[0])->build;
  test::equal(advanceByPurchase(finder(), EMPTY(), next, ORDER(), 0, same), 1);
  const auto two = preview()->findStep(next, ORDER()[1])->build;
  test::equal(advanceByPurchase(finder(), EMPTY(), two, ORDER(), 0, same), 2, "two entries bought by hand in one go");
  const auto other = preview()->findStep(EMPTY(), "stat:integrity:up")->build;
  test::equal(advanceByPurchase(finder(), EMPTY(), other, ORDER(), 0, same), 0);
  test::equal(advanceByPurchase(finder(), next, EMPTY(), ORDER(), 1, same), 1, "selling does not move it");
}

CL_TEST("the notice names what was bought and counts repeats") {
  const auto plan = planAutoBuy(finder(), EMPTY(), ORDER(), 0, 1e6);
  const auto labels = plan->bought.map([](base::Ref<PlannedStep> b) { return b->label; });
  const auto weapon = labels[0];
  const auto needle = labels[1];
  const auto upgrade = labels[3];
  const auto fireRate = labels[4];
  test::equal(base::startsWith(upgrade, base::cat(needle, ": ")), true, "a Program step is named with its Program");
  test::equal(purchaseNotice(plan->bought, plan->cost),
              base::cat("Auto-buy: ", weapon, " ×2, ", needle, ", ", upgrade, ", ", fireRate, " · ", plan->cost, " CR"));
  const base::Array<base::Ref<PlannedStep>> many;
  for (double i = 0; i < 6; i++) many.push(base::make<PlannedStep>({.id = base::cat("s", i), .label = base::cat("Step ", i), .cost = 1}));
  test::equal(purchaseNotice(many, 6), "Auto-buy: Step 0, Step 1, Step 2, Step 3 +2 more · 6 CR");
}

namespace {
class TestHost : public AutoBuyHost {
 public:
  TestHost(base::Fn<double(sim::Command)> send, base::Fn<void(std::string)> notice) : sendCommand(send), showNotice(notice) {}
  double send(sim::Command cmd) override { return sendCommand(cmd); }
  void notice(std::string text) override { showNotice(text); }
  bool same(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual) override { return client::same(wanted, actual); }

 private:
  base::Fn<double(sim::Command)> sendCommand;
  base::Fn<void(std::string)> showNotice;
};

class SeatWithAutoBuyResult {
 public:
  base::Ref<sim::Scene> s = still();
  base::Array<std::string> notices;
  base::Array<sim::Command> sent;
  double n = 0;
  double clock = 0;
  base::Array<base::Array<double>> acks;
  base::Ref<AutoBuy> auto_;
  base::Ref<sim::Player> player = s->world->players[0];

  explicit SeatWithAutoBuyResult(base::Array<std::string> steps)
      : auto_(base::create<AutoBuy>(finder(), base::make<AutoBuyPreset>({.name = "Test", .steps = steps}),
                                    base::create<TestHost>(
                                        [this](sim::Command cmd) {
                                          sent.push(cmd);
                                          test::equal(sim::send(s, 0, cmd), true);
                                          // The acknowledgement comes after the command went out, as over the wire. The core numbers a seat's
                                          // commands from 0; the helper scene sends nothing else for this seat.
                                          acks.push({n, sent.length() - 1});
                                          return n++;
                                        },
                                        [this](std::string text) { notices.push(text); }))) {}
  void window(bool shopBusy = false) {
    for (const auto& ack : acks.splice(0)) auto_->onAck(ack[0], ack[1]);
    // Two command windows: a command sent after the last call is applied at the boundary in the middle, and its
    // answers are still there at the end.
    sim::run(s, 2 * s->ctx->windowTicks);
    clock += 300;
    // The private events of the window that just ended, in the order the core emitted them.
    for (const auto& type : base::Array<std::string>{"rejected", "quote"}) {
      for (const auto& e : sim::privateEvents(s, 0, type)) auto_->onEvent(base::castJson<sim::ViewEvent>(base::toJson(e)), player->credits, clock);
    }
    const auto self = sim::view(s, 0)->self;
    auto_->onView(base::make<Wallet>({.canShop = self->canShop, .credits = self->credits, .build = self->build, .revision = self->revision}),
                  shopBusy, clock);
  }
  double advance(double ms) { return clock += ms; }
};
}  // namespace

/** A seat of a core match played by the controller: commands go into the core, its private events come back. */
static base::Ref<SeatWithAutoBuyResult> seatWithAutoBuy(base::Array<std::string> steps) {
  return base::create<SeatWithAutoBuyResult>(steps);
}

CL_TEST("match: in the base the order is bought in bulk, in order, as income allows, through the core's commit") {
  const auto c = costs(ORDER());
  const auto seat = seatWithAutoBuy(ORDER());
  const auto player = seat->player;
  player->credits = c[0] + c[1];
  seat->window();
  test::equal(seat->sent.length(), 1, "one commit for the two entries the wallet pays for");
  test::deepEqual(seat->sent[0],
                  base::make<sim::CommandCommit>({.build = base::toJson(planAutoBuy(finder(), EMPTY(), ORDER(), 0, c[0] + c[1])->build),
                                                  .quote = base::make<sim::QuoteRef>({.revision = 0, .cost = c[0] + c[1]})}));
  seat->window();
  test::deepEqual(seat->auto_->progress(), base::make<ProgressResult>({.bought = 2, .total = ORDER().length()}));
  test::equal(player->build->augments.get("weapon"), 1);
  test::deepEqual(player->build->programs.map([](base::Ref<sim::ProgramDef> p) { return p->id; }), base::Array<std::string>{"needle"});
  test::match(seat->notices.at(-1).orElse(""), base::cat("^Auto-buy: .+, .+ · ", c[0] + c[1], " CR$"));
  const auto before = player->credits;
  seat->window();
  seat->window();
  test::equal(seat->sent.length(), 1, "nothing is sent while the wallet is short of the next entry");
  player->credits = before + c[2] + c[3] + c[4];
  seat->window();
  seat->window();
  test::equal(seat->auto_->done(), true);
  test::equal(seat->sent.length(), 2);
  test::deepEqual(base::Array<double>{player->build->augments["weapon"], player->build->augments["fireRate"]}, base::Array<double>{2, 1});
  test::equal(player->credits, before, "the wallet paid exactly the three entries");
}

CL_TEST("match: paused or with a purchase by hand under way nothing is bought; outside the base it waits") {
  const auto c = costs(ORDER());
  const auto seat = seatWithAutoBuy(ORDER());
  seat->player->credits = c[0];
  seat->auto_->toggle();
  seat->window();
  test::equal(seat->sent.length(), 0);
  seat->auto_->toggle();
  seat->window(true);
  test::equal(seat->sent.length(), 0, "the hand's purchase goes first");
  const auto self = sim::view(seat->s, 0)->self;
  seat->auto_->onView(base::make<Wallet>({.canShop = false, .credits = self->credits, .build = self->build, .revision = self->revision}), false,
                      10000);
  test::equal(seat->sent.length(), 0);
  seat->window();
  test::equal(seat->sent.length(), 1);
}

CL_TEST("match: a refusal leaves the order where it was and is retried after a pause, not every window") {
  const auto c = costs(ORDER());
  const auto seat = seatWithAutoBuy(ORDER());
  seat->player->credits = c[0];
  seat->window();
  test::equal(seat->sent.length(), 1);
  // The wallet is emptied before the window ends: the core refuses the commit.
  seat->player->credits = 0;
  seat->window();
  test::deepEqual(seat->auto_->progress()->bought, 0.0);
  seat->player->credits = c[0];
  seat->window();
  seat->window();
  test::equal(seat->sent.length(), 1, "no new attempt during the pause");
  seat->advance(2000);
  seat->window();
  test::equal(seat->sent.length(), 2);
  seat->window();
  test::equal(seat->auto_->progress()->bought, 1);
}

CL_TEST("match: a purchase by hand in the same moment is never overwritten") {
  const auto c = costs(ORDER());
  const auto seat = seatWithAutoBuy(ORDER());
  seat->player->credits = c[0] + 500;
  seat->window();
  test::equal(seat->sent.length(), 1);
  // The hand's purchase reaches the core first: the build revision moves on before the bound commit applies.
  const auto hand = preview()->findStep(EMPTY(), "stat:integrity:up")->build;
  test::equal(sim::commitBuild(seat->s->ctx, seat->s->world, 0, base::toJson(hand))->ok, true);
  seat->window();
  test::equal(seat->player->build->augments.get("integrity"), 1, "the hand's purchase stands");
  test::equal(seat->player->build->augments.get("weapon").orElse(0), 0, "the stale plan was refused");
  test::equal(seat->auto_->progress()->bought, 0);
}

CL_TEST("core: a bulk commit of a prefix costs exactly what its entries cost one by one") {
  const auto c = costs(ORDER());
  const auto total = c.reduce([](double a, double b) { return a + b; }, 0.0);
  const auto bulk = still();
  bulk->world->players[0]->credits = total;
  const auto plan = planAutoBuy(finder(), EMPTY(), ORDER(), 0, total);
  const auto quote =
      sim::commitBuild(bulk->ctx, bulk->world, 0, base::toJson(plan->build), base::make<sim::QuoteRef>({.revision = 0, .cost = plan->cost}));
  test::deepEqual(base::JsonArray{quote->ok, quote->cost, bulk->world->players[0]->credits}, base::JsonArray{true, total, 0});

  const auto single = still();
  single->world->players[0]->credits = total;
  auto build = EMPTY();
  ORDER().forEach([&](std::string id, double i) {
    build = preview()->findStep(build, id)->build;
    const auto q = sim::commitBuild(single->ctx, single->world, 0, base::toJson(build), base::make<sim::QuoteRef>({.revision = i, .cost = c[i]}));
    test::deepEqual(base::JsonArray{q->ok, q->cost}, base::JsonArray{true, c[i]}, id);
  });
  test::equal(single->world->players[0]->credits, 0);
  test::equal(single->world->players[0]->price, bulk->world->players[0]->price);
  const auto singleBuild = single->world->players[0]->build;
  const auto bulkBuild = bulk->world->players[0]->build;
  test::ok(same(base::make<sim::BuildRequest>({.augments = singleBuild->augments, .programs = singleBuild->programs}),
                base::make<sim::BuildRequest>({.augments = bulkBuild->augments, .programs = bulkBuild->programs})));
}

CL_TEST("match: a controller that starts on a build already holding the order's first entries goes on behind them") {
  const auto c = costs(ORDER());
  const auto first = seatWithAutoBuy(ORDER());
  first->player->credits = c[0] + c[1];
  first->window();
  first->window();
  test::equal(first->auto_->progress()->bought, 2);
  // The page was reloaded: a new controller meets the build the first one bought.
  const auto again =
      base::create<AutoBuy>(finder(), base::make<AutoBuyPreset>({.name = "Test", .steps = ORDER()}),
                            base::create<TestHost>([](sim::Command) -> double { test::fail("nothing is bought twice"); }, [](std::string) {}));
  const auto self = sim::view(first->s, 0)->self;
  again->onView(base::make<Wallet>({.canShop = self->canShop, .credits = self->credits, .build = self->build, .revision = self->revision}), false, 0);
  test::equal(again->progress()->bought, 2);
}

}  // namespace cl::client
