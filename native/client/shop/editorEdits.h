#pragma once

#include <string>

#include "base/base.h"
#include "client/shop/editorNodes.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

/** Adds a node to a slot of the node at `parentPath` (appended to lists). Returns the new node's path, or null. */
base::Null<std::string> addChild(base::Ref<sim::ProgramDef> def, std::string parentPath, std::string slot, base::Ref<PlainNode> node, Blocks blocks,
                                 base::Opt<double> index = base::none);

/** Removes the node at a path (never the root). An emptied list is removed as well. */
bool removeAt(base::Ref<sim::ProgramDef> def, std::string path);

/** Moves a node inside its list by `delta` places. Returns its new path, or null if it cannot move. */
base::Null<std::string> moveAt(base::Ref<sim::ProgramDef> def, std::string path, double delta);

/** Puts `node` at a path, replacing what is there (the root included). */
bool replaceAt(base::Ref<sim::ProgramDef> def, std::string path, base::Json node);

/** changeType on the node at a path, written back in place. */
base::Null<base::Ref<TypeChange>> changeTypeAt(base::Ref<sim::ProgramDef> def, std::string path, std::string newId, Blocks blocks);

/** Calls `fn` for every block node of the tree, depth first, in the order of the definition. */
void walkNodes(base::Ref<sim::ProgramDef> def, base::Fn<void(base::Ref<PlainNode> node, std::string path)> fn);

}  // namespace cl::client
