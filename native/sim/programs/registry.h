// The block register: every building block of the vocabulary with its state. Implemented blocks are listed with
// their module; blocks of the survey that are not built yet are listed as planned, so that the register shows
// the whole vocabulary of tiers 1 and 2 and what is missing from it.
//
// A block is "done" only if test/blocks/*.test.ts has a resolver test and a price test that name it; the
// register test enforces that. "partial" blocks work for the parameters they declare and say what is missing.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::sim {

/** Every implemented block by id (with core-owned plain-word labels, counterplay, parameter labels, and slot labels attached). */
base::Record<base::Ref<BlockSpec>> BLOCKS();

CL_ENUM(RegisterState, done, partial, parameter, planned);

struct RegisterEntry {
  std::string id;
  double tier;
  RegisterState state;
  /** For "parameter": the block and parameter that cover it. For "partial" and "planned": what is missing. */
  std::string note;
};
CL_FIELDS(RegisterEntry, id, tier, state, note);

/** The register as a list: implemented blocks first in registration order, then parameters, then planned. */
base::Array<base::Ref<RegisterEntry>> blockRegister();

}  // namespace cl::sim
