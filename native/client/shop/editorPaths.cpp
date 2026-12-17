#include "client/shop/editorPaths.h"

namespace cl::client {

static base::RegExp STEP_PATTERN();

static base::RegExp STEP_PATTERN() {
  static thread_local const base::RegExp value(R"(^([A-Za-z_][A-Za-z0-9_]*)(?:\[(\d+)\])?$)");
  return value;
}

/** "root.do[0].onHit[1]" -> [{ do, 0 }, { onHit, 1 }]; null if it is not a path. */
base::Null<base::Array<base::Ref<PathStep>>> parsePath(std::string path) {
  const auto parts = base::split(path, ".");
  if (parts[0] != "root") return base::none;
  const base::Array<base::Ref<PathStep>> out;
  for (double i = 1; i < parts.length(); i++) {
    const auto m = STEP_PATTERN().exec(parts[i]);
    if (!m) return base::none;
    out.push(base::make<PathStep>({.slot = *(*m)[1], .index = !(*m)[2].has() ? base::none : base::Null<double>(base::toNumber(*(*m)[2]))}));
  }
  return out;
}

std::string formatPath(base::Array<base::Ref<PathStep>> steps) {
  return base::Array<std::string>{"root"}
      .concat(steps.map([](base::Ref<PathStep> s) { return !s->index.has() ? s->slot : base::cat(s->slot, "[", *s->index, "]"); }))
      .join(".");
}

std::string childPath(std::string parent, std::string slot, base::Null<double> index) {
  return !index.has() ? base::cat(parent, ".", slot) : base::cat(parent, ".", slot, "[", *index, "]");
}

/** The value at a path, or undefined if there is nothing there. */
base::Json nodeAt(base::Ref<sim::ProgramDef> def, std::string path) {
  const auto steps = parsePath(path);
  if (!steps || !isObject(base::toJson(def))) return base::Json{};
  base::Json cur = def->root;
  for (const auto& s : *steps) {
    if (!isObject(cur) || !own(cur.asObject(), s->slot)) return base::Json{};
    const auto v = cur[s->slot];
    if (!s->index.has()) {
      if (v.isArray()) return base::Json{};
      cur = v;
    } else {
      if (!v.isArray() || *s->index >= v.asArray().length()) return base::Json{};
      cur = v[*s->index];
    }
  }
  return cur;
}

base::Null<base::Ref<Parent>> parentOf(base::Ref<sim::ProgramDef> def, std::string path) {
  const auto steps = parsePath(path);
  if (!steps || steps->length() == 0) return base::none;
  const auto step = (*steps)[steps->length() - 1];
  const auto node = nodeAt(def, formatPath(steps->slice(0, -1)));
  return isNode(node) ? base::Null<base::Ref<Parent>>(
                            base::make<Parent>({.node = base::make<PlainNode>({node.asObject(), node["block"].asString()}), .step = step}))
                      : base::none;
}

}  // namespace cl::client
