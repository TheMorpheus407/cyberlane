#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

/** Mirrors the compiler's domain check (validate.ts, readParam). */
bool validParam(sim::ParamSpec ps, base::Json v);

/** A legal value for `ps` made from `v`: `v` itself if it is legal, a repaired copy (clamped, filtered), or undefined. */
base::Json fitParam(sim::ParamSpec ps, base::Json v);

/** True if the compiler fills the parameter in when it is left out. */
bool hasDefault(sim::ParamSpec ps);

/** Where a new block is put: what the place gives it (a unit or none), and how often it runs per cast. */
struct PlaceContext {
  /** The children run with a unit as target (inside a delivery or a trigger). */
  bool hasUnit;
  /** The children run at the moment of the cast, with its aim (not below a delivery). */
  bool atCast;
  /** Times the place runs per cast: the pulses of a zone or a channel, the runs of a timer (1 otherwise). */
  double runs;
  /** The place reaches several units at once (an area, a zone, a global delivery). */
  bool area;
  /** Block ids from the root down to the parent, and the slot the new block goes into. */
  base::Array<std::string> chain;
  std::string slot;
};
CL_FIELDS(PlaceContext, hasUnit, atCast, runs, area, chain, slot);

/**
 * What the place at `parentPath`, slot `slot`, gives a new block (mirrors the compiler's walk, validate.ts): a unit,
 * the aim of the cast, and how often it runs per cast.
 */
base::Ref<PlaceContext> placeContext(base::Ref<sim::ProgramDef> def, std::string parentPath, std::string slot, Blocks blocks);

/** Value a new block starts with for one parameter, or undefined to leave it out (an optional number). */
base::Json startValue(std::string blockId, std::string name, sim::ParamSpec ps, base::Opt<base::Ref<PlaceContext>> ctx = base::none);

/** Value the editor shows for a parameter that is not in the definition (what the compiler would use). */
base::Json shownDefault(std::string blockId, std::string name, sim::ParamSpec ps);

}  // namespace cl::client
