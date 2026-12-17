#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorDefaults.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

/** Where a node stands: what its place gives it (as for a new block) and the block and slot it sits in. */
base::Null<base::Ref<PlaceContext>> nodeContext(base::Ref<sim::ProgramDef> def, std::string path, Blocks blocks);

/**
 * Parameters of the node at `path` that do nothing in the current combination, with the reason in plain words.
 * Keys are parameter names; "amount.perStack" and "amount.perMetre" name parts of a damage amount. The rules follow
 * the resolvers in packages/sim/src/programs/blocks (what they read, and when).
 */
base::Map<std::string, std::string> inertParams(base::Ref<sim::ProgramDef> def, std::string path, Blocks blocks);

/** True if the Program deals direct hits (the proc coefficient counts them); pulses of damage over time are not hits. */
bool hasDirectHits(base::Ref<sim::ProgramDef> def);

}  // namespace cl::client
