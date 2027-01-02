// Price previews outside a match: the same validation and the same P(E) the rules core charges, from the public
// content alone. A client shows prices with it while a player edits a build; a bot plans its purchases with it.
// A preview knows nothing about a running match, so it cannot include reservations; the authoritative figure
// for a transaction is the answer to a `quote` command.
#include "sim/pricing/preview.h"

#include <algorithm>
#include <cmath>

#include "sim/content/rules.h"
#include "sim/pricing/price.h"
#include "sim/pricing/stats.h"
#include "sim/programs/registry.h"
#include "sim/programs/scaling.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/shop/programSteps.h"
#include "sim/shop/scaling.h"

namespace cl::sim {

namespace {

class CreatePreviewObject : public Preview {
 public:
  CreatePreviewObject(base::Ref<BalanceData> balance, base::Ref<PricingData> pricing, double windowTicks, double teamSize)
      : pricing(pricing), rules(compileRules(balance)), pc(createPriceContext(rules, pricing, windowTicks, teamSize)) {
    reaction = pc->reaction;
  }

  base::Union<PriceBreakdown, BuildProblem> explain(base::Json build) override {
    const auto next = normaliseBuild(rules, build);
    if (const auto nextBuildProblem = next.tryAs<BuildProblem>()) return *nextBuildProblem;
    const auto nextNormalisedBuild = next.as<NormalisedBuild>();
    return priceBuild(pc, nextNormalisedBuild->augments, nextNormalisedBuild->programs);
  }

  double price(base::Json build) override {
    const auto r = explain(build);
    return r.is<BuildProblem>() ? -1 : r.as<PriceBreakdown>()->total;
  }

  base::Ref<CompileResult> validate(base::Json program) override { return compileProgram(program, BLOCKS(), rules->programs); }

  double coefficient(std::string name) override {
    const auto v = pc->coefficients.get(name);
    if (!v.has()) throw base::Error(base::cat("pricing: no coefficient \"", name, "\""));
    return *v;
  }

  base::Array<std::string> provisional() override { return provisionalCoefficients(pricing); }

  base::Ref<Standing> standing(base::Opt<base::Record<double>> augmentsArg) override {
    const auto augments = augmentsArg.has() ? *augmentsArg : base::Record<double>{};
    return standingStats(rules, augments);
  }

  base::Ref<AmountBreakdown> describeAmount(base::Json raw, base::Opt<base::Record<double>> augmentsArg) override {
    const auto augments = augmentsArg.has() ? *augmentsArg : base::Record<double>{};
    return sim::describeAmount(raw, standingStats(rules, augments));
  }

  base::Ref<ValueBreakdown> describeValue(std::string blockId, std::string param, base::Record<base::Json> node,
                                          base::Opt<base::Record<double>> augmentsArg) override {
    const auto augments = augmentsArg.has() ? *augmentsArg : base::Record<double>{};
    const auto block = BLOCKS().get(blockId);
    const base::Opt<ParamSpec> ps = block ? block->params.get(param) : base::none;
    if (!ps.has())
      return base::make<ValueBreakdown>(
          {.base_ = 0, .unit = "", .terms = {}, .unclamped = 0, .total = 0, .max = 0, .capped = false, .hasScaling = false, .text = ""});
    const auto rawScale = node.get("scale");
    base::Opt<NodeScaleMap> scales = base::none;
    if (rawScale.has() && rawScale->isObject()) {
      scales = NodeScaleMap{};
      for (const auto& [key, entry] : rawScale->asObject().entries()) {
        if (!entry.isObject()) continue;
        base::Record<double, BodyScaleKey> coefficients;
        for (const auto& [name, value] : entry.asObject().entries()) {
          const auto statKey = base::enumFrom<BodyScaleKey>(name);
          if (statKey.has() && value.isNumber()) coefficients.set(*statKey, value.asNumber());
        }
        scales->set(key, coefficients);
      }
    }
    return sim::describeValue(blockId, param, *ps, node, scales, standingStats(rules, augments));
  }

  base::Ref<BuildCatalogue> catalogue(base::Ref<BuildRequest> build, base::Opt<base::Ref<CatalogueData>> data,
                                      base::Opt<base::Ref<CatalogueOptions>> options) override {
    return buildCatalogue(pc, build, data.has() ? *data : DEFAULT_CATALOGUE(), options);
  }

  base::Array<base::Ref<StatEntry>> statEntries(base::Ref<BuildRequest> build, base::Opt<base::Ref<CatalogueData>> data) override {
    return sim::statEntries(pc, build, data.has() ? *data : DEFAULT_CATALOGUE());
  }

  base::Null<base::Ref<ProgramCatalogue>> programCatalogue(base::Ref<BuildRequest> build, std::string programId,
                                                           base::Opt<base::Ref<CatalogueData>> data,
                                                           base::Opt<base::Ref<CatalogueOptions>> options) override {
    return sim::programCatalogue(pc, build, programId, data.has() ? *data : DEFAULT_CATALOGUE(), options);
  }

  base::Array<base::Ref<CatalogueStep>> additionSteps(base::Ref<BuildRequest> build, base::Opt<base::Ref<CatalogueData>> data) override {
    return sim::additionSteps(pc, build, data.has() ? *data : DEFAULT_CATALOGUE());
  }

  base::Null<base::Ref<CatalogueStep>> findStep(base::Ref<BuildRequest> build, std::string stepId, base::Opt<base::Ref<CatalogueData>> data,
                                                base::Opt<base::Ref<CatalogueOptions>> options) override {
    return sim::findStep(pc, build, stepId, data.has() ? *data : DEFAULT_CATALOGUE(), options);
  }

 private:
  base::Ref<PricingData> pricing;
  base::Ref<Rules> rules;
  base::Ref<PriceContext> pc;
};

/** Whether the JSON text says everything about a value: it knows no -0, no number that is not finite, no undefined. */
bool textTellsAll(const base::Json& value) {
  if (value.isUndefined()) return false;
  if (const double* number = value.ifNumber()) return base::isFinite(*number) && !(*number == 0 && std::signbit(*number));
  if (const auto* list = value.ifArray()) return std::ranges::all_of(list->peek(), textTellsAll);
  bool all = true;
  if (const auto* object = value.ifObject())
    object->eachEntry([&](const std::string&, const base::Json& member) { return all = textTellsAll(member); });
  return all;
}

class SharedPreviewObject : public CreatePreviewObject {
 public:
  using CreatePreviewObject::CreatePreviewObject;

  double price(base::Json build) override {
    return remembered(prices, build, "", [&] { return CreatePreviewObject::price(build); });
  }

  base::Null<base::Ref<CatalogueStep>> findStep(base::Ref<BuildRequest> build, std::string stepId, base::Opt<base::Ref<CatalogueData>> data,
                                                base::Opt<base::Ref<CatalogueOptions>> options) override {
    const auto look = [&] {
      return CreatePreviewObject::findStep(build, stepId, data, options);
    };
    return data.has() || options.has() ? look() : remembered(steps, base::toJson(build), stepId, look);
  }

 private:
  /** Many times what the bots of a match ask in one window; then the memory starts anew, so that it cannot grow. */
  static constexpr double kRemembered = 128;

  template <class T, class Look>
  static T remembered(base::Map<std::string, T> answers, const base::Json& build, const std::string& stepId, Look look) {
    if (!textTellsAll(build)) return look();
    const std::string question = stepId + "\n" + base::stringify(build);
    const auto known = answers.get(question);
    if (known.has()) return *known;
    const T answer = look();
    if (answers.size() >= kRemembered) answers.clear();
    answers.set(question, answer);
    return answer;
  }

  const base::Map<std::string, double> prices;
  const base::Map<std::string, base::Null<base::Ref<CatalogueStep>>> steps;
};

}  // namespace

/**
 * `balance` is the balance in effect for the match (with the mode's overrides), `windowTicks` the length of the
 * mode's command window: both shape prices.
 */
base::Ref<Preview> createPreview(base::Ref<BalanceData> balance, base::Ref<PricingData> pricing, double windowTicks, double teamSize) {
  return base::create<CreatePreviewObject>(balance, pricing, windowTicks, teamSize);
}

base::Ref<Preview> createSharedPreview(base::Ref<BalanceData> balance, base::Ref<PricingData> pricing, double windowTicks, double teamSize) {
  return base::create<SharedPreviewObject>(balance, pricing, windowTicks, teamSize);
}

}  // namespace cl::sim
