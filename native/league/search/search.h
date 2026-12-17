// The search for price errors: an evolutionary loop over builds. Every generation is measured against the
// reference group; the builds that win most above what their price lets expect become parents of the next one
// (mutation and crossover), and a share of each generation is drawn fresh so that the search keeps looking
// elsewhere too. Everything that was measured is kept: the report is made from all of it, not from the winners.
//
// The loop is deterministic: the generator is seeded and matches are deterministic. Together with the pool's
// journal that makes a search interruptible: started again with the same options it replays the matches it has
// from the journal and continues.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/search/evaluate.h"
#include "league/search/genome.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/report.h"
#include "sim/pricing/preview.h"

namespace cl::league {

struct SearchOptions {
  double seed;
  double generations;
  /** New builds per generation. */
  double population;
  /** Parents taken from everything measured so far. */
  double elites;
  /** Share of every generation after the first that is drawn at random instead of bred. */
  double fresh;
  base::Ref<EvalOptions> evaluation;
  /** What the generator adds to every cast Program: a cost in Credits, or self-inflicted drawbacks. */
  base::Opt<Focus> focus = base::none;
  /** Credits at which builds are priced for the report. */
  double budget;
  double margin;
};
CL_FIELDS(SearchOptions, seed, generations, population, elites, fresh, evaluation, focus, budget, margin);

/** Augment orders without Programs: the control group. Their excess shows what plain stats are worth. */
base::Array<base::Array<std::string>> CONTROL_PLANS();

/**
 * The reference group: the registered builds, all of them dodging. Prices assume an opponent who plays and
 * counters perfectly, so a candidate is measured against opponents that step out of what can be dodged.
 */
base::Array<base::Ref<TeamSpec>> referenceGroup(base::Array<std::string> names = bots::BUILD_NAMES());

base::Ref<TeamSpec> searchTeamOf(std::string id, base::Ref<Genome> g);

struct SearchProgressBest {
  std::string id;
  double excess;
  double rate;
};
CL_FIELDS(SearchProgressBest, id, excess, rate);

struct SearchProgress {
  double generation;
  double evaluated;
  base::Array<base::Ref<SearchProgressBest>> best;
};
CL_FIELDS(SearchProgress, generation, evaluated, best);

base::Array<base::Ref<Entry>> runSearch(
    base::Ref<Pool> pool, base::Ref<sim::Preview> preview, base::Ref<SearchOptions> o,
    base::Opt<base::Fn<void(base::Ref<SearchProgress> p, base::Array<base::Ref<Entry>> entries)>> onGeneration = base::none);

}  // namespace cl::league
