// Candidates that carry a wanted block: the hunt's way into the blocks its free search rarely reaches. A random
// build that happens to contain the block is preferred; where the genome does not produce one, a starter of the
// shop catalogue that contains the block is put in front of a random Augment order.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/hunt/seeds.h"
#include "league/search/genome.h"
#include "sim/math/prng.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"

namespace cl::league {

/** The ready-made Programs of the shop catalogue. */
base::Array<base::Ref<sim::ProgramDef>> catalogueStarters();

struct TargetedCandidateResult {
  base::Ref<Genome> genome;
  base::Ref<bots::BuildSpec> spec;
  std::string origin;
};
CL_FIELDS(TargetedCandidateResult, genome, spec, origin);

/** A legal build inside the band whose played opening contains `block`, or null if none could be made. */
base::Null<base::Ref<TargetedCandidateResult>> targetedCandidate(base::Ref<sim::Prng> rng, base::Ref<sim::Preview> preview, base::Ref<PriceBand> band,
                                                                 std::string block);

}  // namespace cl::league
