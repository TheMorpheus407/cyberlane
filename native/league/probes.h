// Probes: the question "is this Program worth its Credits?" asked one Program at a time.
//
// A probe is a build of Augments with exactly one Program bought first; its twin is the same Augment order
// without the Program. Both are played by the generic script. If the Program is priced at what it returns, the
// probe wins half of its matches against its twin: the Credits it spent on the Program are Credits its twin
// spent on Augments. A probe that wins clearly more is too cheap, one that wins clearly less too dear, in the
// only currency a price has: what else the Credits would have bought.
//
// The probes cover the classes of the price function with one plain representative each (a cast on a unit, a
// line shot, a piercing shot, a ground zone, an area around the owner, control of each kind, a shield, a heal,
// movement, on-hit Daemons, timed buffs, always-on stats) and, for the question how deliveries relate, the same
// effect in several deliveries. Amounts are flat, so that a probe does not depend on an Augment order that
// feeds it. Run with `scripts.ts probes`.
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "sim/programs/types.h"

namespace cl::league {

/** The Programs of the probes, by probe name. */
base::Record<base::Ref<sim::ProgramDef>> PROBE_PROGRAMS();

/**
 * Augment orders of the twins. "aug" is the first plan of the default bots. "scaled" is the order of the builds
 * the searches kept finding: Compute in every second place, which makes a Program that scales with it grow
 * through the match. Its probes ask what the flat ones cannot: is a scaling Program worth what it costs as the
 * build grows?
 */
base::Record<base::Array<std::string>> PROBE_PLANS();

/**
 * Probes of the "scaled" twin: the zone of the wave specialists (docs/design/league/wave-specialists.json) whole
 * and restricted to one class of units, and a cast on a unit and a line shot that scale with Compute.
 */
base::Record<base::Ref<sim::ProgramDef>> SCALED_PROGRAMS();

/**
 * Augment probes: the twin's order with levels of one Augment bought first, against the twin. They ask the
 * same question of an Augment's price as the Program probes do of a Program's (mobility: the coefficient moveShare).
 */
base::Record<base::Array<std::string>> PROBE_AUGMENTS();

/** Every probe and every twin as a build, by name: "<twin>" and "<twin>+<probe>". */
base::Record<base::Ref<bots::BuildSpec>> probeBook(base::Array<std::string> twins = PROBE_PLANS().keys());

/** The twin of a probe: the part of its name before the "+". */
std::string twinOf(std::string name);

}  // namespace cl::league
