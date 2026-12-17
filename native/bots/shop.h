// Shopping. A bot has an opening (Programs and Augments in a fixed order) and after that buys Augments in the
// cyclic order of its persona's plan. Every purchase is one whole-build transaction.
//
// Prices are not a list: the price of a build is P(E) over the whole build, so the cost of the next step is the
// difference between two builds. The bot computes it with the public price function (a preview, exactly what a
// client shows) and binds its commit to the build revision and the cost it expects. If the server answers that
// the price has changed (a reservation, for example), the next attempt goes out unbound.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::bots {

struct Brain;

struct StepAugment {
  std::string augment;
};
CL_FIELDS(StepAugment, augment);

struct StepStep {
  std::string step;
  base::Opt<base::Fn<bool(base::Ref<sim::BuildRequest> build)>> done = base::none;
  base::Opt<double> at = base::none;
};
CL_FIELDS(StepStep, step, done, at);

struct StepProgram {
  base::Ref<sim::ProgramDef> program;
};
CL_FIELDS(StepProgram, program);

struct StepReplace {
  std::string replace;
  base::Ref<sim::ProgramDef> program;
  base::Opt<double> at = base::none;
};
CL_FIELDS(StepReplace, replace, program, at);

struct StepRemove {
  std::string remove;
  base::Opt<double> at = base::none;
};
CL_FIELDS(StepRemove, remove, at);

/**
 * One purchase (or sale) of an opening: an Augment level, a core catalogue step id (`stat:*`, `add:*`,
 * `prog:*`, `remove:*`), a Program, a removal, or an upgrade: the Program with the id `replace` is swapped for
 * `program` once build and purse together are worth `at` Credits (0 if left out). An upgrade whose moment has
 * not come is passed over; one whose moment has come and that the purse cannot pay yet is waited for.
 */
using Step = base::Union<StepAugment, StepStep, StepProgram, StepReplace, StepRemove>;

double nextCost(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

/** One transaction for everything the bot can afford right now, or null. Sending it twice costs nothing. */
base::Null<sim::Command> shopCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);

}  // namespace cl::bots
