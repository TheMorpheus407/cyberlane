// Builds as the search sees them: a list of purchases in order (Programs and Augment levels) and the Augment
// cycle that follows. With the Credits of a match that order decides what a player owns when. This file makes
// random builds from the registered blocks, changes them (mutation), combines two of them (crossover) and
// describes them. All randomness comes from a seeded generator, so a search can be repeated exactly.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "bots/shop.h"
#include "sim/math/prng.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"

namespace cl::league {

struct Genome {
  /** Purchases in order. */
  base::Array<bots::Step> steps;
  /** Augments bought in this order, cyclically, once the steps are done. */
  base::Array<std::string> plan;
};
CL_FIELDS(Genome, steps, plan);

/**
 * What a search looks at in particular: `credits` gives every cast Program a cost in Credits per use,
 * `drawbacks` gives every cast Program one to three self-inflicted drawbacks. Without a focus both appear now
 * and then. Set once before a search; the generator is otherwise a pure function of its seed.
 */
CL_ENUM(Focus, none, credits, drawbacks);

void setFocus(Focus focus);

/** One random Program of the kinds the generic tactic can play. */
base::Ref<sim::ProgramDef> randomProgram(base::Ref<sim::Prng> rng, std::string id);

base::Array<base::Ref<sim::ProgramDef>> programsOf(base::Ref<Genome> g);

base::Ref<Genome> randomGenome(base::Ref<sim::Prng> rng);

/** A build without Programs: the control group of a search. */
base::Ref<Genome> augmentGenome(base::Array<std::string> plan);

/** True if every prefix of the purchase order is a legal build (the bot buys them one after another). */
bool isLegal(base::Ref<Genome> g, base::Ref<sim::Preview> preview);

/** Draws random genomes until one is legal. */
base::Ref<Genome> randomLegalGenome(base::Ref<sim::Prng> rng, base::Ref<sim::Preview> preview);

/** A changed copy of a genome that is a legal build; the genome itself if no legal change is found. */
base::Ref<Genome> mutate(base::Ref<sim::Prng> rng, base::Ref<Genome> g, base::Ref<sim::Preview> preview);

/** A child of two genomes: the purchase order of the first up to a point, then that of the second. */
base::Ref<Genome> crossover(base::Ref<sim::Prng> rng, base::Ref<Genome> a, base::Ref<Genome> b, base::Ref<sim::Preview> preview);

/** Fingerprint of a genome: equal purchases in equal order give an equal key. */
std::string genomeKey(base::Ref<Genome> g);

/** A Program as one line: its blocks with the parameters that matter. */
std::string describeProgram(base::Ref<sim::ProgramDef> def);

/** A genome as text: its purchases in order, then the cycle. */
std::string describeGenome(base::Ref<Genome> g);

/** Ids of all blocks a genome uses. */
base::Array<std::string> blocksOf(base::Ref<Genome> g);

/** The genome as a build a bot can play: generic tactic, dodging on (prices assume a perfect opponent). */
base::Ref<bots::BuildSpec> toBuildSpec(base::Ref<Genome> g, std::string name);

/** The purchase order of a registered build as a genome (its first Augment plan as the cycle). */
base::Ref<Genome> fromBuildSpec(base::Ref<bots::BuildSpec> spec);

struct BuildAtResult {
  base::Record<double> augments;
  base::Array<base::Ref<sim::ProgramDef>> programs;
  double price;
};
CL_FIELDS(BuildAtResult, augments, programs, price);

/**
 * What a genome owns once `budget` Credits have been spent on it in order: the build, and its price. This is the
 * build "at a given Credit curve"; reports read price terms from it.
 */
base::Ref<BuildAtResult> buildAt(base::Ref<Genome> g, double budget, base::Ref<sim::Preview> preview);

}  // namespace cl::league
