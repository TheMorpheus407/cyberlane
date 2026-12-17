// What the league's commands share: the defaults of an evaluation per map, the price preview of a mode (with
// coefficients replaced on the command line), and the parsing of those replacements.
#pragma once

#include <string>

#include "base/base.h"
#include "league/search/evaluate.h"
#include "sim/pricing/preview.h"

namespace cl::league {

/** "--set stunPerSecond=140,droneValue=0.1" as a record. */
base::Opt<base::Record<double>> coefficientOverrides(base::Opt<std::string> spec = base::none);

struct EvaluationDefaultsResult {
  base::Ref<EvalOptions> evaluation;
  double budget;
};
CL_FIELDS(EvaluationDefaultsResult, evaluation, budget);

/** Defaults of an evaluation per map: sample times, safety limit, rounds, and the budget for breakdowns. */
base::Ref<EvaluationDefaultsResult> evaluationDefaults(std::string mapId, std::string modeId);

/** The public price function of a mode, as bots and clients have it. */
base::Ref<sim::Preview> previewFor(std::string mapId, std::string modeId, base::Opt<base::Record<double>> coefficients = base::none);

}  // namespace cl::league
