// What kind of play a build is: read from its Program definitions and from where its Credits go.
//
// The balance target counts "clearly different ways to play" in the stable mixture. Two builds that differ in a
// radius are not two ways to play; a skillshot build and a zone build are. A Program gets its kinds from its
// blocks; a build gets the kinds that carry a real share of what it spends on Programs, and its family is the
// set of those kinds. Search results are grouped by family before they enter a population.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "bots/shop.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"

namespace cl::league {

CL_ENUM_DECLARED(Kind);

/** Kinds of play, in the order they are listed in reports. */
base::Array<Kind> KINDS();

CL_ENUM_NAMED(Kind, (skillshot, "skillshot"), (targeted_control, "targeted control"), (targeted_damage, "targeted damage"), (on_hit, "on-hit"),
              (zone, "zone"), (siege, "siege"), (mobility, "mobility"), (sustain, "sustain"), (few_or_no_Programs, "few or no Programs"));

/** True if a Program does nothing but take its owner home (an Uplink). */
bool isUplink(base::Ref<sim::ProgramDef> def);

/** The kinds of play one Program stands for (several are possible; an Uplink has none). */
base::Array<Kind> programKinds(base::Ref<sim::ProgramDef> def);

struct OpeningBuildResult {
  base::Record<double> augments;
  base::Array<base::Ref<sim::ProgramDef>> programs;
};
CL_FIELDS(OpeningBuildResult, augments, programs);

/** A build's Programs and Augment levels after its opening, as a build request. */
base::Ref<OpeningBuildResult> openingBuild(base::Array<bots::Step> opening);

struct Family {
  /** The kinds that carry the build, largest share first; "few or no Programs" alone if Programs carry little. */
  base::Array<Kind> kinds;
  /** The family's name: its kinds joined with " + ". */
  std::string key;
  /** Share of the build's price that its Programs are, at the budget it was read at. */
  double programShare;
  /** Credits per kind (a Program with two kinds counts for both). */
  base::Record<double, Kind> credits;
};
CL_FIELDS(Family, kinds, key, programShare, credits);

struct FamilyOfBuild {
  base::Record<double> augments;
  base::Array<base::Ref<sim::ProgramDef>> programs;
};
CL_FIELDS(FamilyOfBuild, augments, programs);

/**
 * The family of a build: what `programs` and `augments` (the build at some budget) spend on which kind of
 * Program. `explain` is the public price function.
 */
base::Ref<Family> familyOf(base::Ref<sim::Preview> preview, base::Ref<FamilyOfBuild> build);

/** The family of a build spec, read after its whole opening. */
base::Ref<Family> familyOfSpec(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec);

}  // namespace cl::league
