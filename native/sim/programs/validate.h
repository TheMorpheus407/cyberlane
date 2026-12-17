// Validation and compilation of Program definitions. `compileProgram` turns untrusted JSON into a compiled
// Program or a list of reasons why it cannot be executed; `checkBuild` adds the checks that need the whole build
// (unique ids, trigger cycles without a finite repetition count). Nothing is accepted that the runtime could not
// run to its end.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/programs/types.h"

namespace cl::sim {

struct CompileResult {
  bool ok;
  /** Reasons for rejection, each naming the place in the tree. Empty if ok. */
  base::Array<std::string> errors;
  base::Null<base::Ref<CompiledProgram>> program;
};
CL_FIELDS(CompileResult, ok, errors, program);

/** Compiles and validates a leaf block's parameter map (no slots, no scales). Returns null on error. */
base::Null<base::Record<base::Json>> compileLeafParams(base::Record<base::Json> raw, base::Ref<BlockSpec> spec);

/** Upper bound of effect resolutions that one run of the node sets off, itself included. */
double expansion(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n);

/**
 * Checks a definition and compiles it. `blocks` is the vocabulary (the registry), `settings` the engineering
 * limits. The result either carries a compiled Program or the reasons for the rejection.
 */
base::Ref<CompileResult> compileProgram(base::Json raw, base::Record<base::Ref<BlockSpec>> blocks, base::Ref<ProgramSettings> settings,
                                        bool forPricing = false);

/**
 * Checks that need the whole build: unique ids, the number of Programs, and trigger cycles. A Program whose
 * hits trigger on-hit Daemons (proc above 0) and that is an on-hit Daemon itself can trigger itself, directly
 * or through other Daemons. That is legal only with a finite re-entry count (`chain`) on its trigger
 * (v2 section 32); without one the build is rejected.
 */
base::Array<std::string> checkBuild(base::Array<base::Ref<CompiledProgram>> programs, base::Ref<ProgramSettings> settings);

}  // namespace cl::sim
