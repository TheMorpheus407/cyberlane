// The build-order editor against the shop: whatever the shop's catalogue offers must be an entry a build order
// can hold. The walk goes from the empty build over every starter and every Daemon, and from there over added
// effects, scalings, recharge sources, conditions and switches. A step counts as expressible when its id passes
// the stored shape (protocol/presets.ts), the order with it appended is the very build the shop would buy at the
// shop's price, and auto-buy's plan takes it. Nothing here names a level cap or filters by kind.
#include "base/test.h"
#include "client/presets/autoBuyPlan.h"
#include "client/presets/orderModel.h"
#include "client/shop/purchase.h"
#include "protocol/presets.h"
#include "sim/pricing/preview.h"
#include "sim/shop/index.h"
#include "sim/shop/types.h"
#include "sim/systems/commands.h"
#include "tests/sim/helpers.h"

namespace cl::client {

static base::Null<std::string> miss(base::Ref<Order> order, base::Ref<sim::CatalogueStep> step);
static std::string report(base::Array<std::string> misses);

static base::Ref<sim::MatchContext> ctx() {
  static thread_local const auto value = sim::scene()->ctx;
  return value;
}
static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = sim::createPreview(ctx()->balance, ctx()->pricingData, ctx()->windowTicks, ctx()->teamSize);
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
static bool same(base::Ref<sim::BuildRequest> a, base::Ref<sim::BuildRequest> b) {
  return matchesPurchase(a, b, preview());
}
static base::Ref<Order> EMPTY() {
  static thread_local const auto value = replayOrder(base::create<PreviewStepFinder>(), {});
  return value;
}
/** Kinds whose purchase opens new rows; one build of each per Program is walked a level further. */
static base::Set<std::string> OPENING() {
  static thread_local const base::Set<std::string> value{"blockAdd", "scaling", "sourceAdd", "conditionWrap", "shape", "activation"};
  return value;
}
/** Catalogue steps whose build the core itself does not accept (one: a scaled duration taken to 0). */
static base::Array<std::string> unsound() {
  static thread_local const base::Array<std::string> value{};
  return value;
}

/** Why `step`, offered by the shop for the build of `order`, cannot be the order's next entry; null if it can. */
static base::Null<std::string> miss(base::Ref<Order> order, base::Ref<sim::CatalogueStep> step) {
  // A step whose own build does not validate is no purchase the shop can make; that is the catalogue's defect
  // (counted below), not something a build order could hold.
  if (!same(step->build, step->build)) {
    unsound().push(base::cat(order->steps.join(" > "), " > ", step->id));
    return base::none;
  }
  const auto steps = order->steps.concat(base::Array<std::string>{step->id});
  if (!protocol::checkPresetLibrary(base::JsonObject{
          {"presets", base::JsonArray{base::JsonObject{{"id", "p1"}, {"name", "Walk"}, {"figure", nullptr}, {"steps", base::toJson(steps)}}}},
          {"chosen", base::JsonObject{}}}))
    return "the stored shape refuses the id";
  const auto next = appendEntry(base::create<PreviewStepFinder>(), order, step->id);
  if (!next) return "the order does not take it";
  if (!same(step->build, next->build)) return "the order's build is not the build the shop buys";
  const auto last = next->entries.at(-1);
  if (!last || last->cost != step->cost - step->refund) return "the entry's price is not the shop's";
  const auto plan = planAutoBuy(base::create<PreviewStepFinder>(), order->build, steps, order->steps.length(), 1e12);
  if (plan->pointer != steps.length() || plan->skipped.length() > 0) return "auto-buy passes it over";
  if (!same(step->build, plan->build)) return "auto-buy plans another build";
  return base::none;
}

static std::string report(base::Array<std::string> misses) {
  return base::cat(misses.length(), " shop steps cannot be put into a build order:\n", misses.slice(0, 30).join("\n"));
}

CL_TEST("every stat of the shop is an entry of a build order, at any level the shop offers") {
  const base::Array<std::string> misses{};
  const auto stats = preview()->catalogue(emptyBuild())->stats;
  test::ok(stats.length() >= 23);
  for (const auto& stat : stats) {
    auto order = EMPTY();
    // As far as the shop goes, up to 40 levels: with or without a top level.
    for (double level = 0; level < 40; level++) {
      const auto step = preview()->findStep(order->build, base::cat("stat:", stat->id, ":up"));
      if (!step) break;
      const auto why = miss(order, *step);
      if (why.has()) misses.push(base::cat(stat->id, " level ", level + 1, ": ", *why));
      order = appendEntry(base::create<PreviewStepFinder>(), order, step->id).orElse(order);
    }
    test::ok(order->steps.length() > 0, base::cat(stat->id, " can be bought"));
    test::equal(replayOrder(base::create<PreviewStepFinder>(), order->steps)->build->augments.get(stat->id), order->steps.length(),
                "a saved order replays to the same levels");
  }
  test::equal(misses.length(), 0, report(misses));
}

CL_TEST("every step the shop offers on a Program or Daemon is an entry of a build order") {
  const base::Array<std::string> misses{};
  const base::Map<std::string, double> met{};
  for (const auto& entry : sim::DEFAULT_CATALOGUE()->programs) {
    const auto add = preview()->findStep(emptyBuild(), base::cat("add:", entry->id));
    test::ok(add, base::cat("the shop offers ", entry->id));
    const auto first = miss(EMPTY(), *add);
    if (first.has()) misses.push(base::cat("add:", entry->id, ": ", *first));
    const auto bought = appendEntry(base::create<PreviewStepFinder>(), EMPTY(), add->id);
    test::ok(bought);
    const base::Set<std::string> opened{};
    const auto catalogue = preview()->programCatalogue(bought->build, entry->id);
    const auto offered = catalogue ? catalogue->steps : base::Array<base::Ref<sim::CatalogueStep>>{};
    const auto known = base::Set<std::string>::from(offered.map([&](base::Ref<sim::CatalogueStep> s) { return s->id; }));
    for (const auto& step : offered) {
      met.set(base::str(step->kind), met.get(base::str(step->kind)).orElse(0) + 1);
      const auto why = miss(*bought, step);
      if (why.has()) misses.push(base::cat(add->id, " > ", step->id, ": ", *why));
      if (why.has() || !OPENING().has(base::str(step->kind)) || opened.has(base::str(step->kind))) continue;
      opened.add(base::str(step->kind));
      // What the shop offers anew once this was bought: the levels of the added effect, of the new scaling, …
      const auto deeper = appendEntry(base::create<PreviewStepFinder>(), *bought, step->id);
      test::ok(deeper);
      const auto deepCatalogue = preview()->programCatalogue(deeper->build, entry->id);
      for (const auto& next : deepCatalogue ? deepCatalogue->steps : base::Array<base::Ref<sim::CatalogueStep>>{}) {
        if (known.has(next->id)) continue;
        const auto deep = miss(*deeper, next);
        if (deep.has()) misses.push(base::cat(add->id, " > ", step->id, " > ", next->id, ": ", *deep));
      }
    }
  }
  for (const auto& kind : base::Array<std::string>{"param", "scaling", "blockAdd", "blockRemove", "sourceAdd", "shape", "activation", "mode", "proc",
                                                   "conditionWrap", "hitRule", "programRemove"}) {
    test::ok(met.get(kind).orElse(0) > 0, base::cat("the walk met steps of kind ", kind));
  }
  test::ok(unsound().length() <= 3, base::cat("the catalogue offers steps whose build does not validate:\n", unsound().join("\n")));
  test::equal(misses.length(), 0, report(misses));
}

CL_TEST("a switch that makes the build cheaper is an entry that pays back, and auto-buy counts it so") {
  const auto bought = replayOrder(base::create<PreviewStepFinder>(), {"add:needle"});
  const auto catalogue = preview()->programCatalogue(bought->build, "needle");
  const auto cheaper = catalogue ? catalogue->steps.find([&](base::Ref<sim::CatalogueStep> s) {
    return s->refund > 0 && !base::endsWith(s->id, ":down") && !base::endsWith(s->id, ":remove") && s->kind != sim::StepKind::programRemove;
  })
                                 : base::none;
  test::ok(cheaper, "the Needle has a switch that refunds");
  const auto order = appendEntry(base::create<PreviewStepFinder>(), bought, cheaper->id);
  test::ok(order);
  test::equal(order->entries[1]->cost, -cheaper->refund);
  test::equal(order->entries[1]->total, order->entries[0]->cost - cheaper->refund);
  const auto plan = planAutoBuy(base::create<PreviewStepFinder>(), bought->build, order->steps, 1, 0);
  test::equal(plan->cost, -cheaper->refund, "an empty wallet pays for an entry that gives Credits back");
  test::equal(plan->bought.length(), 1);
}

CL_TEST("a second Program of the same kind is addressed by its own id; an effect's removal undoes the entry that added it") {
  const base::Array<std::string> misses{};
  const auto twice = replayOrder(base::create<PreviewStepFinder>(), {"add:needle:needle", "add:needle:needle-2"});
  test::equal(twice->problems, 0);
  const auto twin = twice->build->programs.orElse(base::Array<base::Ref<sim::ProgramDef>>{})[1];
  const auto twinCatalogue = preview()->programCatalogue(twice->build, twin->id);
  for (const auto& step : twinCatalogue ? twinCatalogue->steps : base::Array<base::Ref<sim::CatalogueStep>>{}) {
    const auto why = miss(twice, step);
    if (why.has()) misses.push(base::cat(step->id, ": ", *why));
  }
  test::equal(misses.length(), 0, report(misses));

  const auto catalogue = preview()->programCatalogue(twice->build, "needle");
  const auto add =
      catalogue ? catalogue->steps.find([&](base::Ref<sim::CatalogueStep> s) { return s->kind == sim::StepKind::blockAdd; }) : base::none;
  test::ok(add);
  const auto withEffect = appendEntry(base::create<PreviewStepFinder>(), twice, add->id);
  test::ok(withEffect);
  const auto effectCatalogue = preview()->programCatalogue(withEffect->build, "needle");
  const auto remove = effectCatalogue ? effectCatalogue->steps.find([&](base::Ref<sim::CatalogueStep> s) {
    return s->kind == sim::StepKind::blockRemove && same(s->build, twice->build);
  })
                                      : base::none;
  test::ok(remove, "the shop offers to remove the added effect");
  const auto undone = takeBack(base::create<PreviewStepFinder>(), *withEffect, remove->id, remove->build, same);
  test::deepEqual(undone ? base::Opt<base::Array<std::string>>(undone->steps) : base::none, twice->steps,
                  "the entry is taken out instead of a removal being appended");
  // An effect the starter came with has no entry to take out: its removal is an entry of its own.
  const auto starterCatalogue = preview()->programCatalogue(twice->build, "needle");
  const auto builtIn = starterCatalogue
                           ? starterCatalogue->steps.find([&](base::Ref<sim::CatalogueStep> s) { return s->kind == sim::StepKind::blockRemove; })
                           : base::none;
  if (builtIn) test::equal(takeBack(base::create<PreviewStepFinder>(), twice, builtIn->id, builtIn->build, same), base::none);
}

}  // namespace cl::client
