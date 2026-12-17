// What the league's commands share: the defaults of an evaluation per map, the price preview of a mode (with
// coefficients replaced on the command line), and the parsing of those replacements.
#include "league/search/setup.h"

#include "league/content.h"
#include "league/search/search.h"
#include "sim/content/rules.h"

namespace cl::league {

/** "--set stunPerSecond=140,droneValue=0.1" as a record. */
base::Opt<base::Record<double>> coefficientOverrides(base::Opt<std::string> spec) {
  if (spec == base::none) return base::none;
  const base::Record<double> out{};
  for (const auto& part : base::split(*spec, ",")) {
    const double eq = base::indexOf(part, "=");
    const double value = base::toNumber(base::slice(part, eq + 1));
    if (eq <= 0 || !base::isFinite(value)) throw base::Error(base::cat("--set expects name=number pairs, got \"", part, "\""));
    out.set(base::slice(part, 0, eq), value);
  }
  return out;
}

/** Defaults of an evaluation per map: sample times, safety limit, rounds, and the budget for breakdowns. */
base::Ref<EvaluationDefaultsResult> evaluationDefaults(std::string mapId, std::string modeId) {
  const bool district = mapId == "district";
  return base::make<EvaluationDefaultsResult>({
      .evaluation = base::make<EvalOptions>({
          .map = mapId,
          .mode = modeId,
          .refs = referenceGroup(),
          .sampleMinutes = district ? base::Array<double>{5, 10, 15, 20} : base::Array<double>{3, 6, 9, 12},
          .maxMinutes = district ? 60.0 : 40.0,
          .seedBase = 101,
          .minRounds = district ? 1.0 : 2.0,
          .maxRounds = district ? 2.0 : 5.0,
          .band = base::make<Interval>({.low = 0.3, .high = 0.7}),
          .z = 1.64,
      }),
      .budget = district ? 2500.0 : 4500.0,
  });
}

/** The public price function of a mode, as bots and clients have it. */
base::Ref<sim::Preview> previewFor(std::string mapId, std::string modeId, base::Opt<base::Record<double>> coefficients) {
  const auto content = loadContent(mapId, modeId);
  const auto pricing = base::make<sim::PricingData>({
      .version = content->pricing->version,
      .coefficients = content->pricing->coefficients.clone(),
  });
  if (coefficients)
    for (const auto& name : coefficients->keys()) {
      pricing->coefficients.set(name, base::make<sim::PricingCoefficient>({.value = (*coefficients)[name], .why = "set on the command line"}));
    }
  return sim::createPreview(sim::mergeBalance(content->balance, base::toJson(content->mode->balanceOverrides)), pricing, content->mode->windowTicks,
                            content->mode->teamSize);
}

}  // namespace cl::league
