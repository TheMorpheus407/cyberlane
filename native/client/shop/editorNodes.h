#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorDefaults.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

/** Blocks a slot takes, grouped by category in the order the slot lists them, registry order inside a group. */
base::Array<base::Ref<sim::BlockSpec>> acceptedBlocks(base::Ref<sim::SlotSpec> ss, Blocks blocks);

base::Array<base::Ref<sim::BlockSpec>> blocksOfCategory(Category c, Blocks blocks);

/**
 * A new node of a block: every parameter at its starting value, and the required parts filled in where there is
 * only one sensible choice (charges -> act.charges with one rch.time source).
 */
base::Ref<PlainNode> createNode(std::string blockId, Blocks blocks, double depth = 0, base::Opt<base::Ref<PlaceContext>> ctx = base::none);

/** Number of blocks in a subtree (for "3 blocks were removed"). */
double countNodes(base::Json v);

struct TypeChangeMoved {
  std::string from;
  std::string to;
  double count;
};
CL_FIELDS(TypeChangeMoved, from, to, count);

struct TypeChange {
  base::Ref<PlainNode> node;
  /** Blocks (counted with their children) the new type has no place for. */
  double dropped;
  /** Children that went to a slot of another name: "do" -> "standing". */
  base::Array<base::Ref<TypeChangeMoved>> moved;
};
CL_FIELDS(TypeChange, node, dropped, moved);

/**
 * Rebuilds a node as another block of the same category: parameters with the same name are kept (repaired into the
 * new domain if needed), children stay in slots with the same name, children of slots the new block lacks move to
 * the best slot that takes them (the effect list moves between do, standing, while and onComplete), and the rest
 * is dropped. Required parts the new block needs are filled in like for a new block.
 */
base::Ref<TypeChange> changeType(base::Json old, std::string newId, Blocks blocks);

}  // namespace cl::client
