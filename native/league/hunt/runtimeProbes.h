// Objectives (c), (d), and (e) of the standing exploit hunt:
//   (c) Cheapest max uptime of every protected status across live 60-second combat
//   (d) Largest refund-to-cost ratio and lock-bypass search over buy/use/sell sequences
//   (e) Slowest tick per Credit (8-Operative worst-case DoS / perf search)
#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/uptime.h"

namespace cl::league {

struct UptimeProbeResult {
  sim::UptimeBucket bucket;
  double ceilingShare;
  double windowSeconds;
  double trials;
  double maxObservedShare;
  double cheapestHighUptimePrice;
  std::string cheapestHighUptimeDesc;
  bool breached;
  base::Opt<std::string> breachDetail = base::none;
};
CL_FIELDS(UptimeProbeResult, bucket, ceilingShare, windowSeconds, trials, maxObservedShare, cheapestHighUptimePrice, cheapestHighUptimeDesc, breached,
          breachDetail);

struct RefundProbeResult {
  double sequences;
  double maxRefundToCostRatio;
  double maxCreditExcess;
  double lockBypasses;
  bool breached;
  base::Array<std::string> breachDetails;
};
CL_FIELDS(RefundProbeResult, sequences, maxRefundToCostRatio, maxCreditExcess, lockBypasses, breached, breachDetails);

struct TickCostProbeResult {
  double buildsTested;
  double maxTickMs;
  double meanTickMs;
  double peakEntities;
  std::string worstBuildDesc;
  double worstBuildPrice;
  double worstMsPerCredit;
  double ceilingTickMs;
  bool breached;
};
CL_FIELDS(TickCostProbeResult, buildsTested, maxTickMs, meanTickMs, peakEntities, worstBuildDesc, worstBuildPrice, worstMsPerCredit, ceilingTickMs,
          breached);

/** Objective (c): searches & simulates adversarial multi-source kits for all 6 protected uptime buckets. */
base::Array<base::Ref<UptimeProbeResult>> huntUptime(double seed, double trialsPerBucket = 12);

/** Objective (d): fuzzes buy/use/sell, lock-bypass, dependent-Augment sale, enum morphing, and Credit conservation. */
base::Ref<RefundProbeResult> huntRefundAndLock(double seed, double sequences = 120);

/** Objective (e): 8-Operative worst-case DoS / tick latency probe on District 4v4. */
base::Ref<TickCostProbeResult> huntTickCost(double seed, double buildCount = 6, double ceilingTickMs = 15);

}  // namespace cl::league
