// Pure JSON tree helpers for inspecting and editing Program definitions in the catalogue.
// Operates strictly on plain cloned data; every edited tree is later checked by `normaliseBuild`.
#pragma once

#include "base/base.h"
#include "sim/programs/types.h"
#include "sim/shop/types.h"

namespace cl::sim {

bool isPlainObject(base::Json v);

bool isPlainNode(base::Json v);

template <class T>
T cloneJson(T v) {
  const base::Json value = base::toJson(v);
  if (value.isNull() || value.typeOf() != "object") return v;
  if (value.isArray()) {
    const auto list = value.asArray();
    const auto out = base::Array<base::Json>::filled(list.length(), base::Json());
    for (double i = 0; i < list.length(); i++) out.set(i, cloneJson(list[i]));
    return base::fromJson<T>(base::Json(out));
  }
  const auto src = value.asObject();
  const base::Record<base::Json> out;
  for (const auto& k : src.keys()) out.set(k, cloneJson(src[k]));
  return base::fromJson<T>(base::Json(out));
}

struct PathPart {
  std::string slot;
  base::Null<double> index;
};
CL_FIELDS(PathPart, slot, index);

base::Null<base::Array<base::Ref<PathPart>>> parseTreePath(std::string path);

base::Null<base::Ref<PlainNode>> nodeAtPath(base::Ref<ProgramDef> def, std::string path);

/**
 * Returns a new `ProgramDef` with only the ancestor chain along `path` shallow-copied and the target node
 * transformed by `patch` (structural sharing for high-frequency scalar catalogue edits on frozen `def`s).
 */
base::Null<base::Ref<ProgramDef>> patchDefAtPath(base::Ref<ProgramDef> def, std::string path,
                                                 base::Fn<base::Ref<PlainNode>(base::Ref<PlainNode> node)> patch);

struct VisitedNode {
  base::Ref<PlainNode> node;
  std::string path;
  std::string parentPath;
  std::string parentBlock;
  std::string slot;
  base::Null<double> index;
  base::Array<std::string> chain;
  bool atCast;
  bool hasUnit;
};
CL_FIELDS(VisitedNode, node, path, parentPath, parentBlock, slot, index, chain, atCast, hasUnit);

/** Walks every node of a plain Program definition in deterministic pre-order, tracking tree context. */
base::Array<base::Ref<VisitedNode>> walkTree(base::Ref<ProgramDef> def, base::Record<base::Ref<BlockSpec>> blocks);

/** Adds `child` to `slot` of the node at `parentPath`, mutating the cloned `def`. */
bool addChildNode(base::Ref<ProgramDef> def, std::string parentPath, std::string slot, base::Ref<PlainNode> child,
                  base::Record<base::Ref<BlockSpec>> blocks);

/** Removes the node at `path` from its parent slot, mutating the cloned `def`. */
bool removeNodeAt(base::Ref<ProgramDef> def, std::string path);

/** Replaces the node at `path` with `replacement` in its parent slot, mutating the cloned `def`. */
bool replaceNodeAt(base::Ref<ProgramDef> def, std::string path, base::Ref<PlainNode> replacement);

/** Unwraps a wrapper node (condition or del.delay) at `path`, splicing its `innerSlot` children into its parent list. */
bool unwrapNodeAt(base::Ref<ProgramDef> def, std::string path, std::string innerSlot);

/**
 * Parameter keys (and amount-part keys such as "amount.perStack") that have no runtime effect at this node's
 * location in the tree, mirroring the resolvers in packages/sim/src/programs/blocks/.
 */
base::Set<std::string> inertParamKeys(base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, base::Record<base::Ref<BlockSpec>> blocks);

/** Picks a unique valid Program id derived from `base` that collides with neither `existing` nor `reserved`. */
std::string freeProgramId(std::string base_, base::Array<std::string> existing, base::Array<std::string> reserved);

}  // namespace cl::sim
