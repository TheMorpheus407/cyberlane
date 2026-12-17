// Loads maps, balance and modes from content/. The only file access the match runner needs besides its output.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"

namespace cl::league {

std::string CONTENT_DIR();

struct MatchContentFingerprint {
  std::string map;
  std::string balance;
  std::string mode;
  std::string pricing;
};
CL_FIELDS(MatchContentFingerprint, map, balance, mode, pricing);

struct MatchContent {
  std::string mapId;
  std::string modeId;
  base::Ref<sim::MapData> map;
  base::Ref<sim::BalanceData> balance;
  base::Ref<sim::ModeData> mode;
  /** Coefficients of the price function (content/pricing.json). */
  base::Ref<sim::PricingData> pricing;
  /** Fingerprints of the content files, so that a replay can tell whether it runs on the same data. */
  base::Ref<MatchContentFingerprint> fingerprint;
};
CL_FIELDS(MatchContent, mapId, modeId, map, balance, mode, pricing, fingerprint);

base::Ref<MatchContent> loadContent(std::string mapId, std::string modeId, std::string dir = CONTENT_DIR());

}  // namespace cl::league
