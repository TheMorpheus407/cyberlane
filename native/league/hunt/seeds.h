// Adversarial red-team seed builds and price-band helpers for the standing exploit hunt.
// Every seed uses only legal blocks and covers combinations historically prone to pricing or mechanical exploits.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/search/genome.h"
#include "sim/math/prng.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"

namespace cl::league {

struct PriceBand {
  std::string id;
  std::string label;
  /** Maximum opening build price in Credits (`Infinity` for uncapped). */
  double maxCredits;
};
CL_FIELDS(PriceBand, id, label, maxCredits);

base::Array<base::Ref<PriceBand>> PRICE_BANDS();

struct SeedCandidate {
  std::string id;
  std::string origin;
  base::Ref<bots::BuildSpec> spec;
  base::Ref<Genome> genome;
  double openingPrice;
};
CL_FIELDS(SeedCandidate, id, origin, spec, genome, openingPrice);

/** Computes the exact P(E) of a BuildSpec's opening (all opening Augments and Programs combined). */
double openingBuildPrice(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec);

struct SpecOpeningRequestResult {
  base::Record<double> augments;
  base::Array<base::Ref<sim::ProgramDef>> programs;
};
CL_FIELDS(SpecOpeningRequestResult, augments, programs);

/** Exact P(E) of an opening against a MatchContext (used by runtime probes). */
base::Ref<SpecOpeningRequestResult> specOpeningRequest(base::Ref<bots::BuildSpec> spec);

/** Trims a Genome's Programs/Augments if needed so its opening price fits inside `maxCredits`. */
base::Ref<bots::BuildSpec> fitSpecToBand(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec, double maxCredits);

/** Curated adversarial red-team archetypes spanning all 132 blocks, universal scaling, and known failure modes. */
base::Array<base::Ref<SeedCandidate>> adversarialSeeds(base::Ref<sim::Preview> preview);

struct RandomBandGenomeResult {
  base::Ref<Genome> genome;
  double openingPrice;
};
CL_FIELDS(RandomBandGenomeResult, genome, openingPrice);

/** Generates a random legal genome fitted into a target price band. */
base::Ref<RandomBandGenomeResult> randomBandGenome(base::Ref<sim::Prng> rng, base::Ref<sim::Preview> preview, base::Ref<PriceBand> band);

}  // namespace cl::league
