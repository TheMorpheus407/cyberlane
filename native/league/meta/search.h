// The search against a mixture: which build beats the field as it stands?
//
// The search of chapter 9 (search/search.ts) looks for builds that win more than their price lets expect, against
// a fixed group. This one asks the question the balance target asks: the field is the stable mixture of a
// population, every opponent weighs what the mixture gives it, and a candidate's score is its win rate against
// that. It plays with the fast TypeScript tactic; what it finds counts only once the generic script has
// confirmed it against the same mixture (meta/loop.ts).
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/meta/orders.h"
#include "league/search/genome.h"
#include "league/search/pool.h"
#include "sim/math/prng.h"
#include "sim/pricing/preview.h"

namespace cl::league {

struct MixtureSearchOptions {
  std::string map;
  std::string mode;
  double generations;
  /** New builds per generation. */
  double population;
  double elites;
  /** Share of every generation after the first that is drawn at random. */
  double fresh;
  /** Seeds every build plays, seeds for the better half, and seeds for the best at the end. */
  base::Array<double> rounds;
  /** How many builds get the last stage. */
  double finalists;
  double seedBase;
  double maxMinutes;
};
CL_FIELDS(MixtureSearchOptions, map, mode, generations, population, elites, fresh, rounds, finalists, seedBase, maxMinutes);

base::Ref<MixtureSearchOptions> mixtureSearchDefaults(std::string map, std::string mode);

struct Found {
  std::string id;
  std::string origin;
  base::Ref<Genome> genome;
  base::Ref<bots::BuildSpec> build;
  double rate;
  double low;
  double high;
  double games;
};
CL_FIELDS(Found, id, origin, genome, build, rate, low, high, games);

/** A build of a population as a genome the search can start from: its purchases without upgrades, its first cycle. */
base::Ref<Genome> genomeOfSpec(base::Ref<bots::BuildSpec> spec);

struct SearchAgainstSeeds {
  std::string origin;
  base::Ref<Genome> genome;
};
CL_FIELDS(SearchAgainstSeeds, origin, genome);

struct SearchAgainstOnGenerationBest {
  std::string id;
  double rate;
};
CL_FIELDS(SearchAgainstOnGenerationBest, id, rate);

/**
 * Evolves builds against a weighted field. `seeds` are builds to start from (the population's own, and what
 * earlier passes found). Returns the finalists, best first, each with its rate against the field.
 */
base::Array<base::Ref<Found>> searchAgainst(
    base::Ref<Pool> pool, base::Ref<sim::Preview> preview, base::Ref<sim::Prng> rng, std::string prefix, base::Array<base::Ref<Opponent>> field,
    base::Array<base::Ref<SearchAgainstSeeds>> seeds, base::Ref<MixtureSearchOptions> o,
    base::Opt<base::Fn<void(double generation, double measured, base::Array<base::Ref<SearchAgainstOnGenerationBest>> best)>> onGeneration =
        base::none);

}  // namespace cl::league
