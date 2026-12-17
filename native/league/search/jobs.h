// One match as a job: plain data in, plain data out, so that it can run in this process or in a worker thread
// and be remembered in a journal. A job names both teams (a registered build, or a build given in full), the
// map, the mode, the seed, and optionally coefficients that differ from content/pricing.json (calibration runs).
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/telemetry.h"

namespace cl::league {

struct TeamSpec {
  /** Name of a registered bot type, or a label for `build`. */
  std::string name;
  /** A build given in full; every seat of the team plays it. */
  base::Opt<base::Ref<bots::BuildSpec>> build = base::none;
};
CL_FIELDS(TeamSpec, name, build);

struct MatchJob {
  std::string map;
  std::string mode;
  double seed;
  base::Ref<TeamSpec> a;
  base::Ref<TeamSpec> b;
  base::Array<double> sampleMinutes;
  double maxMinutes;
  base::Opt<bool> telemetry = base::none;
  /** Coefficients that replace those of content/pricing.json for this match. */
  base::Opt<base::Record<double>> coefficients = base::none;
};
CL_FIELDS(MatchJob, map, mode, seed, a, b, sampleMinutes, maxMinutes, telemetry, coefficients);

struct TeamOutcome {
  /** Mean P(E) over the team's seats at each sample time; -1 where the match had ended before. */
  base::Array<double> price;
  /** Means per player. */
  double kills;
  double deaths;
  double casts;
  double lastHits;
  double earned;
  /** Mean P(E) at the end of the match. */
  double finalPrice;
};
CL_FIELDS(TeamOutcome, price, kills, deaths, casts, lastHits, earned, finalPrice);

CL_ENUM(MatchOutcomeWinner, A, B, draw, none);

struct MatchOutcome {
  MatchOutcomeWinner winner;
  double minutes;
  base::Ref<TeamOutcome> a;
  base::Ref<TeamOutcome> b;
  double wallSeconds;
  base::Opt<base::Array<base::Ref<SeatTelemetry>>> telemetry = base::none;
};
CL_FIELDS(MatchOutcome, winner, minutes, a, b, wallSeconds, telemetry);

/** Fingerprint of everything a job's result depends on besides the code: the job and the content files. */
std::string jobKey(base::Ref<MatchJob> job);

/** Runs one job in this thread. */
base::Ref<MatchOutcome> runJob(base::Ref<MatchJob> job);

}  // namespace cl::league
