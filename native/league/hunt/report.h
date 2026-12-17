// Markdown and JSON report formatter for standing exploit hunt runs.
#pragma once

#include <string>

#include "base/base.h"
#include "league/hunt/combatSearch.h"
#include "league/hunt/runtimeProbes.h"

namespace cl::league {

struct HuntRunReport {
  std::string runId;
  std::string commit;
  std::string startedAt;
  std::string finishedAt;
  double elapsedSeconds;
  double workers;
  double seed;
  double winRateCeiling;
  double confirmLowerBound;
  base::Ref<CombatHuntResult> combat;
  base::Array<base::Ref<UptimeProbeResult>> uptime;
  base::Ref<RefundProbeResult> refund;
  base::Ref<TickCostProbeResult> tickCost;
  bool clean;
};
CL_FIELDS(HuntRunReport, runId, commit, startedAt, finishedAt, elapsedSeconds, workers, seed, winRateCeiling, confirmLowerBound, combat, uptime,
          refund, tickCost, clean);

std::string formatHuntMarkdown(base::Ref<HuntRunReport> r);

}  // namespace cl::league
