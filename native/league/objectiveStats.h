// What the records of a league run say about the neutral objectives (M5): how often each was taken, how often
// the team that got more of one won, how that depends on the Credit lead the team had anyway, and how often a
// team that was behind came back. Everything here is counted from `MatchRecord.objectives`.
//
// These are correlations within matches of scripts. A team that is ahead takes more objectives and wins more
// often for both reasons; the tables therefore set every take against the win rate that the same lead at the
// same match time has across all matches of the run ("reference").
#pragma once

#include <string>

#include "base/base.h"
#include "league/scriptLeague.h"

namespace cl::league {

/** A Credit lead (earned by the team minus earned by the other) counts as level within this many Credits. */
inline constexpr double LEVEL_BAND = 500;

/** The report as text. Records without objective data (from before M5) are left out and counted. */
std::string formatObjectives(base::Array<base::Ref<MatchRecord>> records);

}  // namespace cl::league
