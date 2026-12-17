#include "client/shop/editorEdits.h"

#include "client/shop/editorPaths.h"

namespace cl::client {

/** Adds a node to a slot of the node at `parentPath` (appended to lists). Returns the new node's path, or null. */
base::Null<std::string> addChild(base::Ref<sim::ProgramDef> def, std::string parentPath, std::string slot, base::Ref<PlainNode> node, Blocks blocks,
                                 base::Opt<double> index) {
  const auto parent = nodeAt(def, parentPath);
  if (!isNode(parent)) return base::none;
  const auto block = blocks.get(parent["block"].asString());
  const auto ss = block ? block->slots.get(slot) : base::none;
  if (!ss) return base::none;
  if (!ss->many) {
    parent.asObject().set(slot, base::toJson(node));
    return childPath(parentPath, slot, base::none);
  }
  auto list = parent[slot];
  if (!list.isArray()) {
    list = base::Array<base::Json>{};
    parent.asObject().set(slot, list);
  }
  const auto arr = list.asArray();
  const double i = index == base::none ? arr.length() : base::max(0, base::min(arr.length(), *index));
  arr.splice(i, 0, {base::toJson(node)});
  return childPath(parentPath, slot, i);
}

/** Removes the node at a path (never the root). An emptied list is removed as well. */
bool removeAt(base::Ref<sim::ProgramDef> def, std::string path) {
  const auto p = parentOf(def, path);
  if (!p || !own(base::toJson(p->node).asObject(), p->step->slot)) return false;
  if (p->step->index == base::none) {
    p->node->del(p->step->slot);
    return true;
  }
  const auto list = p->node->get(p->step->slot).orElse(base::Json{});
  if (!list.isArray() || *p->step->index >= list.asArray().length()) return false;
  list.asArray().splice(*p->step->index, 1);
  if (list.asArray().length() == 0) p->node->del(p->step->slot);
  return true;
}

/** Moves a node inside its list by `delta` places. Returns its new path, or null if it cannot move. */
base::Null<std::string> moveAt(base::Ref<sim::ProgramDef> def, std::string path, double delta) {
  const auto p = parentOf(def, path);
  if (!p || p->step->index == base::none) return base::none;
  const auto list = p->node->get(p->step->slot).orElse(base::Json{});
  const double i = *p->step->index;
  const double j = i + delta;
  if (!list.isArray() || i >= list.asArray().length() || j < 0 || j >= list.asArray().length()) return base::none;
  const auto item = list.asArray().splice(i, 1)[0];
  list.asArray().splice(j, 0, {item});
  const auto steps = *parsePath(path);
  steps.set(steps.length() - 1, base::make<PathStep>({.slot = p->step->slot, .index = j}));
  return formatPath(steps);
}

/** Puts `node` at a path, replacing what is there (the root included). */
bool replaceAt(base::Ref<sim::ProgramDef> def, std::string path, base::Json node) {
  if (path == "root") {
    def->root = node;
    return true;
  }
  const auto p = parentOf(def, path);
  if (!p) return false;
  if (p->step->index == base::none) {
    p->node->set(p->step->slot, node);
    return true;
  }
  const auto list = p->node->get(p->step->slot).orElse(base::Json{});
  if (!list.isArray() || *p->step->index >= list.asArray().length()) return false;
  list.asArray().set(*p->step->index, node);
  return true;
}

/** changeType on the node at a path, written back in place. */
base::Null<base::Ref<TypeChange>> changeTypeAt(base::Ref<sim::ProgramDef> def, std::string path, std::string newId, Blocks blocks) {
  const auto old = nodeAt(def, path);
  if (old.isUndefined()) return base::none;
  const auto r = changeType(old, newId, blocks);
  return replaceAt(def, path, base::toJson(r->node)) ? base::Null<base::Ref<TypeChange>>(r) : base::none;
}

/** Calls `fn` for every block node of the tree, depth first, in the order of the definition. */
void walkNodes(base::Ref<sim::ProgramDef> def, base::Fn<void(base::Ref<PlainNode> node, std::string path)> fn) {
  base::Fn<void(base::Json, std::string)> visit;
  visit = [&](base::Json v, std::string path) {
    if (!isNode(v)) return;
    fn(base::castJson<base::Ref<PlainNode>>(v), path);
    for (const auto& key : v.asObject().keys()) {
      if (key == "block") continue;
      const auto x = v[key];
      if (x.isArray())
        x.asArray().forEach([&](base::Json k, double i) { visit(k, childPath(path, key, i)); });
      else if (isNode(x))
        visit(x, childPath(path, key, base::none));
    }
  };
  if (isObject(base::toJson(def))) visit(def->root, "root");
}

}  // namespace cl::client
