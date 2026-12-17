#pragma once

#include <string>

#include "base/base.h"
#include "sim/programs/types.h"

namespace cl::client {

/** Ids no Program of a build may have in this match: the innate Uplink's (the core refuses another Program under it). */
base::Array<std::string> reservedIds(base::Null<base::Ref<sim::ProgramDef>> innate);

/** A starting point for "New Program": a plain skillshot that the editor turns into anything. */
base::Ref<sim::ProgramDef> starterProgram(std::string id);

/**
 * An id that is not yet used in `taken` and is none of `reserved`, derived from `base` (lower-case letters, digits,
 * "-" and "_").
 */
std::string freeId(std::string base_, base::Array<std::string> taken, base::Array<std::string> reserved = base::Array<std::string>{});

}  // namespace cl::client
