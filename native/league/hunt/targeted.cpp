// Candidates that carry a wanted block: the hunt's way into the blocks its free search rarely reaches. A random
// build that happens to contain the block is preferred; where the genome does not produce one, a starter of the
// shop catalogue that contains the block is put in front of a random Augment order.
#include "league/hunt/targeted.h"

#include "base/host.h"
#include "bots/shop.h"
#include "league/content.h"
#include "league/host.h"
#include "league/hunt/blockCoverage.h"

namespace cl::league {

static base::Cell<base::Null<base::Array<base::Ref<sim::ProgramDef>>>> starters();
static bool carries(base::Ref<bots::BuildSpec> spec, std::string block);

/** Random builds tried per wanted block before the catalogue's starters are used. */
constexpr double RANDOM_TRIES = 40;

static base::Cell<base::Null<base::Array<base::Ref<sim::ProgramDef>>>> starters() {
  static thread_local const base::Cell<base::Null<base::Array<base::Ref<sim::ProgramDef>>>> value(base::none);
  return value;
}

/** The ready-made Programs of the shop catalogue. */
base::Array<base::Ref<sim::ProgramDef>> catalogueStarters() {
  if (starters().get() == base::none) {
    const base::Json raw = base::Json::parse(base::readTextFile(joinPath(CONTENT_DIR(), "catalogue.json")));
    starters().set(raw["programs"].asArray().map([&](base::Json p) { return base::fromJson<base::Ref<sim::ProgramDef>>(p["def"]); }));
  }
  return *starters().get();
}

static bool carries(base::Ref<bots::BuildSpec> spec, std::string block) {
  return blocksOfSpec(spec).includes(block);
}

/** A legal build inside the band whose played opening contains `block`, or null if none could be made. */
base::Null<base::Ref<TargetedCandidateResult>> targetedCandidate(base::Ref<sim::Prng> rng, base::Ref<sim::Preview> preview, base::Ref<PriceBand> band,
                                                                 std::string block) {
  for (double i = 0; i < RANDOM_TRIES; i++) {
    const auto randomBandGenomeResult = randomBandGenome(rng, preview, band);
    const base::Ref<Genome> genome = randomBandGenomeResult->genome;
    const auto spec = fitSpecToBand(preview, toBuildSpec(genome, "tmp"), band->maxCredits);
    if (carries(spec, block))
      return base::make<TargetedCandidateResult>({.genome = genome, .spec = spec, .origin = base::cat("random with ", block)});
  }
  const auto withBlock = catalogueStarters().filter([&](base::Ref<sim::ProgramDef> def) {
    return carries(base::make<bots::BuildSpec>(
                       *toBuildSpec(base::make<Genome>({.steps = {base::make<bots::StepProgram>({.program = def})}, .plan = {"weapon"}}), "tmp")),
                   block);
  });
  for (double i = 0; i < withBlock.length(); i++) {
    const auto def = withBlock[base::mod(rng->int_(withBlock.length()) + i, withBlock.length())];
    const auto base_ = randomLegalGenome(rng, preview);
    // The starter first, then the random build's Augment steps: its Programs would only dilute the block.
    const auto genome = base::make<Genome>({.steps = base::Array<bots::Step>{base::make<bots::StepProgram>({.program = def})}.concat(
                                                base_->steps.filter([&](bots::Step s) { return s.is<bots::StepAugment>(); })),
                                            .plan = base_->plan});
    const auto spec = fitSpecToBand(preview, toBuildSpec(genome, "tmp"), band->maxCredits);
    if (carries(spec, block) && openingBuildPrice(preview, spec) >= 0)
      return base::make<TargetedCandidateResult>(
          {.genome = fromBuildSpec(spec), .spec = spec, .origin = base::cat("starter ", def->id, " for ", block)});
  }
  return base::none;
}

}  // namespace cl::league
