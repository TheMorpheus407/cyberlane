// Plays a command log again without bots and compares the state hash at every window boundary.
#pragma once

#include <string>

#include "base/base.h"
#include "league/content.h"
#include "league/log.h"

namespace cl::league {

struct ReplayResult {
  bool ok;
  double windowsChecked;
  /** First window whose hash differs, or -1. */
  base::Json firstMismatch;
  base::Json expected;
  std::string actual;
  double finalTick;
  std::string finalHash;
  base::Null<std::string> winner;
  base::Array<std::string> problems;
};
CL_FIELDS(ReplayResult, ok, windowsChecked, firstMismatch, expected, actual, finalTick, finalHash, winner, problems);

base::Ref<ReplayResult> replayMatch(base::Ref<MatchContent> content, base::Ref<MatchLog> log);

}  // namespace cl::league
