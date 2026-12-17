// Pure JSON tree helpers for inspecting and editing Program definitions in the catalogue.
// Operates strictly on plain cloned data; every edited tree is later checked by `normaliseBuild`.
#include "sim/shop/tree.h"

namespace cl::sim {

static base::RegExp PATH_STEP();
static base::Map<std::string, base::Null<base::Array<base::Ref<PathPart>>>> PATH_CACHE();
static base::Set<std::string> HELD_SECONDS_BLOCKS();
static base::Opt<double> numVal(base::Ref<PlainNode> node, std::string key, base::Ref<BlockSpec> spec);
static base::Opt<std::string> strVal(base::Ref<PlainNode> node, std::string key, base::Ref<BlockSpec> spec);

bool isPlainObject(base::Json v) {
  return v.typeOf() == "object" && !v.isNull() && !v.isArray();
}

bool isPlainNode(base::Json v) {
  return isPlainObject(v) && v["block"].isString();
}

static base::RegExp PATH_STEP() {
  static thread_local const base::RegExp value(R"(^([A-Za-z_][A-Za-z0-9_]*)(?:\[(\d+)\])?$)");
  return value;
}

static base::Map<std::string, base::Null<base::Array<base::Ref<PathPart>>>> PATH_CACHE() {
  static thread_local const base::Map<std::string, base::Null<base::Array<base::Ref<PathPart>>>> value;
  return value;
}

base::Null<base::Array<base::Ref<PathPart>>> parseTreePath(std::string path) {
  const auto hit = PATH_CACHE().get(path);
  if (hit.has()) return *hit;
  const auto segs = base::split(path, ".");
  if (segs[0] != "root") {
    PATH_CACHE().set(path, base::none);
    return base::none;
  }
  const base::Array<base::Ref<PathPart>> out;
  for (double i = 1; i < segs.length(); i++) {
    const auto m = PATH_STEP().exec(segs[i]);
    if (!m) {
      PATH_CACHE().set(path, base::none);
      return base::none;
    }
    out.push(base::make<PathPart>({.slot = *(*m)[1], .index = (*m)[2].has() ? base::Null<double>(base::toNumber(*(*m)[2])) : base::none}));
  }
  if (PATH_CACHE().size() < 4096) PATH_CACHE().set(path, out);
  return out;
}

base::Null<base::Ref<PlainNode>> nodeAtPath(base::Ref<ProgramDef> def, std::string path) {
  const auto parts = parseTreePath(path);
  if (!parts) return base::none;
  base::Json cur = def->root;
  for (const auto& p : *parts) {
    if (!isPlainNode(cur)) return base::none;
    const auto child = cur[p->slot];
    cur = !p->index.has() ? child : child.isArray() ? child[*p->index] : base::Json();
  }
  return isPlainNode(cur) ? base::Null<base::Ref<PlainNode>>(base::make<PlainNode>({cur.asObject(), cur["block"].asString()})) : base::none;
}

/**
 * Returns a new `ProgramDef` with only the ancestor chain along `path` shallow-copied and the target node
 * transformed by `patch` (structural sharing for high-frequency scalar catalogue edits on frozen `def`s).
 */
base::Null<base::Ref<ProgramDef>> patchDefAtPath(base::Ref<ProgramDef> def, std::string path,
                                                 base::Fn<base::Ref<PlainNode>(base::Ref<PlainNode> node)> patch) {
  const auto parts = parseTreePath(path);
  if (!parts) return base::none;
  base::Fn<base::Null<base::Ref<PlainNode>>(base::Json, double)> apply;
  apply = [&](base::Json cur, double depth) -> base::Null<base::Ref<PlainNode>> {
    if (!isPlainNode(cur)) return base::none;
    if (depth == parts->length()) return patch(base::make<PlainNode>({cur.asObject().clone(), cur["block"].asString()}));
    const auto p = (*parts)[depth];
    if (!p->index.has()) {
      const auto nextChild = apply(cur[p->slot], depth + 1);
      if (!nextChild) return base::none;
      const auto copy = base::make<PlainNode>({cur.asObject().clone(), cur["block"].asString()});
      copy->set(p->slot, base::toJson(*nextChild));
      return copy;
    }
    const auto list = cur[p->slot];
    if (!list.isArray() || *p->index < 0 || *p->index >= list.asArray().length()) return base::none;
    const auto nextChild = apply(list[*p->index], depth + 1);
    if (!nextChild) return base::none;
    const auto nextList = list.asArray().slice();
    nextList.set(*p->index, base::toJson(*nextChild));
    const auto copy = base::make<PlainNode>({cur.asObject().clone(), cur["block"].asString()});
    copy->set(p->slot, nextList);
    return copy;
  };
  const auto nextRoot = apply(def->root, 0);
  if (!nextRoot) return base::none;
  const auto copy = base::make<ProgramDef>(*def);
  copy->root = base::toJson(*nextRoot);
  return copy;
}

/** Walks every node of a plain Program definition in deterministic pre-order, tracking tree context. */
base::Array<base::Ref<VisitedNode>> walkTree(base::Ref<ProgramDef> def, base::Record<base::Ref<BlockSpec>> blocks) {
  const base::Array<base::Ref<VisitedNode>> out;
  base::Fn<void(base::Json, std::string, std::string, std::string, std::string, base::Null<double>, base::Array<std::string>, bool, bool)> visit;
  visit = [&](base::Json raw, std::string path, std::string parentPath, std::string parentBlock, std::string slot, base::Null<double> index,
              base::Array<std::string> chain, bool atCast, bool hasUnit) {
    if (!isPlainNode(raw)) return;
    const auto spec = blocks.get(raw["block"].asString());
    if (!spec) return;
    out.push(base::make<VisitedNode>({.node = base::make<PlainNode>({raw.asObject(), raw["block"].asString()}),
                                      .path = path,
                                      .parentPath = parentPath,
                                      .parentBlock = parentBlock,
                                      .slot = slot,
                                      .index = index,
                                      .chain = chain,
                                      .atCast = atCast,
                                      .hasUnit = hasUnit}));
    const auto nextChain = chain.concat(base::Array<std::string>{raw["block"].asString()});
    const auto cat = spec->category;
    for (const auto& slotName : spec->slots.keys()) {
      const auto ss = spec->slots[slotName];
      const auto val = raw[slotName];
      if (val.isUndefined()) continue;
      const bool childHasUnit = ss->target == SlotSpecTarget::unit ? true : ss->target == SlotSpecTarget::none ? false : hasUnit;
      const bool childAtCast =
          atCast && ss->target != SlotSpecTarget::unit &&
          (cat == Category::root || cat == Category::recast || cat == Category::stage || cat == Category::condition || spec->keepsAim == true);
      if (ss->many && val.isArray()) {
        for (double i = 0; i < val.asArray().length(); i++) {
          visit(val[i], base::cat(path, ".", slotName, "[", i, "]"), path, raw["block"].asString(), slotName, i, nextChain, childAtCast,
                childHasUnit);
        }
      } else if (!ss->many) {
        visit(val, base::cat(path, ".", slotName), path, raw["block"].asString(), slotName, base::none, nextChain, childAtCast, childHasUnit);
      }
    }
  };
  visit(def->root, "root", "", "", "root", base::none, {}, true, false);
  return out;
}

/** Adds `child` to `slot` of the node at `parentPath`, mutating the cloned `def`. */
bool addChildNode(base::Ref<ProgramDef> def, std::string parentPath, std::string slot, base::Ref<PlainNode> child,
                  base::Record<base::Ref<BlockSpec>> blocks) {
  const auto parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  const auto spec = blocks.get(parent->block);
  const auto ss = spec ? spec->slots.get(slot) : base::Opt<base::Ref<SlotSpec>>(base::none);
  if (!ss) return false;
  if (ss->many) {
    if (!base::Json(**parent)[slot].isArray()) parent->set(slot, base::Array<base::Json>{});
    base::Json(**parent)[slot].asArray().push(base::toJson(child));
  } else {
    parent->set(slot, base::toJson(child));
  }
  return true;
}

/** Removes the node at `path` from its parent slot, mutating the cloned `def`. */
bool removeNodeAt(base::Ref<ProgramDef> def, std::string path) {
  const auto parts = parseTreePath(path);
  if (!parts || parts->length() == 0) return false;
  const auto last = (*parts)[parts->length() - 1];
  const auto parentPath =
      parts->length() == 1
          ? "root"
          : base::cat("root.", parts->slice(0, -1)
                                   .map([&](base::Ref<PathPart> p) { return !p->index.has() ? p->slot : base::cat(p->slot, "[", *p->index, "]"); })
                                   .join("."));
  const auto parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  if (!last->index.has()) {
    if (base::Json(**parent)[last->slot].isUndefined()) return false;
    parent->del(last->slot);
    return true;
  }
  const auto list = base::Json(**parent)[last->slot];
  if (!list.isArray() || *last->index < 0 || *last->index >= list.asArray().length()) return false;
  list.asArray().splice(*last->index, 1);
  if (list.asArray().length() == 0) parent->del(last->slot);
  return true;
}

/** Replaces the node at `path` with `replacement` in its parent slot, mutating the cloned `def`. */
bool replaceNodeAt(base::Ref<ProgramDef> def, std::string path, base::Ref<PlainNode> replacement) {
  if (path == "root") {
    def->root = base::toJson(replacement);
    return true;
  }
  const auto parts = parseTreePath(path);
  if (!parts || parts->length() == 0) return false;
  const auto last = (*parts)[parts->length() - 1];
  const auto parentPath =
      parts->length() == 1
          ? "root"
          : base::cat("root.", parts->slice(0, -1)
                                   .map([&](base::Ref<PathPart> p) { return !p->index.has() ? p->slot : base::cat(p->slot, "[", *p->index, "]"); })
                                   .join("."));
  const auto parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  if (!last->index.has()) {
    parent->set(last->slot, base::toJson(replacement));
    return true;
  }
  const auto list = base::Json(**parent)[last->slot];
  if (!list.isArray() || *last->index < 0 || *last->index >= list.asArray().length()) return false;
  list.asArray().set(*last->index, base::toJson(replacement));
  return true;
}

/** Unwraps a wrapper node (condition or del.delay) at `path`, splicing its `innerSlot` children into its parent list. */
bool unwrapNodeAt(base::Ref<ProgramDef> def, std::string path, std::string innerSlot) {
  const auto parts = parseTreePath(path);
  if (!parts || parts->length() == 0) return false;
  const auto target = nodeAtPath(def, path);
  if (!target) return false;
  const auto inner = base::Json(**target)[innerSlot];
  if (!inner.isArray() || inner.asArray().length() == 0) return false;
  const auto last = (*parts)[parts->length() - 1];
  if (!last->index.has()) return false;
  const auto parentPath =
      parts->length() == 1
          ? "root"
          : base::cat("root.", parts->slice(0, -1)
                                   .map([&](base::Ref<PathPart> p) { return !p->index.has() ? p->slot : base::cat(p->slot, "[", *p->index, "]"); })
                                   .join("."));
  const auto parent = nodeAtPath(def, parentPath);
  if (!parent) return false;
  const auto list = base::Json(**parent)[last->slot];
  if (!list.isArray() || *last->index < 0 || *last->index >= list.asArray().length()) return false;
  list.asArray().splice(*last->index, 1, inner.asArray());
  return true;
}

static base::Set<std::string> HELD_SECONDS_BLOCKS() {
  static thread_local const base::Set<std::string> value = {
      "st.buff",     "st.debuff", "st.boost",  "st.heal_reduction", "vis.camouflage",   "def.lifesteal", "def.spell_shield", "def.damage_reduction",
      "def.evasion", "cc.slow",   "cc.ground", "mob.haste",         "mob.terrain_pass", "frm.stance",    "stk.stack",        "wld.zone",
  };
  return value;
}

static base::Opt<double> numVal(base::Ref<PlainNode> node, std::string key, base::Ref<BlockSpec> spec) {
  if (base::Json(*node)[key].isNumber()) return base::Json(*node)[key].asNumber();
  const auto p = spec->params.get(key);
  return p.has() && p->is<ParamSpecNumber>() ? p->as<ParamSpecNumber>()->def : base::none;
}

static base::Opt<std::string> strVal(base::Ref<PlainNode> node, std::string key, base::Ref<BlockSpec> spec) {
  if (base::Json(*node)[key].isString()) return base::Json(*node)[key].asString();
  const auto p = spec->params.get(key);
  if (p.has() && p->is<ParamSpecEnum>()) return p->as<ParamSpecEnum>()->def;
  return p.has() && p->is<ParamSpecKey>() ? p->as<ParamSpecKey>()->def : base::none;
}

/**
 * Parameter keys (and amount-part keys such as "amount.perStack") that have no runtime effect at this node's
 * location in the tree, mirroring the resolvers in packages/sim/src/programs/blocks/.
 */
base::Set<std::string> inertParamKeys(base::Ref<ProgramDef> def, base::Ref<VisitedNode> v, base::Record<base::Ref<BlockSpec>> blocks) {
  const base::Set<std::string> out;
  const auto node = v->node;
  const auto path = v->path;
  const auto chain = v->chain;
  const bool atCast = v->atCast;
  const auto spec = blocks.get(node->block);
  if (!spec) return out;
  const bool underShot = base::RegExp(R"(\.(onHit|onEnd)\[)").test(path) && chain.indexOf("del.line") >= 0;
  const bool underStacks = base::RegExp(R"(\.(onAdd|onThreshold|onConsume)\[)").test(path);
  if (node->block == "dmg.direct" || node->block == "dmg.dot") {
    const auto pctOf = strVal(node, "pctOf", *spec);
    if (pctOf == "none") {
      out.add("pct");
      out.add("pctCap");
    } else if (numVal(node, "pct", *spec).orElse(0) == 0) {
      out.add("pctCap");
    }
  } else if (node->block == "cc.stun") {
    if (!underShot) out.add("perMetre");
    if (!underShot || numVal(node, "perMetre", *spec).orElse(0) == 0) out.add("maxSeconds");
  } else if (node->block == "del.circle" || node->block == "wld.trap") {
    if (!atCast) {
      out.add("range");
    }
  } else if (node->block == "def.projectile_block") {
    if (!atCast || base::Json(*node)["follow"] == true) out.add("range");
  } else if (node->block == "vis.remote_view" || node->block == "wld.turret" || node->block == "wld.wall" || node->block == "wld.enclosure" ||
             node->block == "wld.pickup" || node->block == "wld.smoke" || node->block == "ter.brush" || node->block == "cc.time_stop") {
    if (!atCast) out.add("range");
  } else if (node->block == "del.delay") {
    if (numVal(node, "repeat", *spec).orElse(1) <= 1) out.add("interval");
  } else if (node->block == "hit.pierce") {
    if (numVal(node, "max", *spec).orElse(5) <= 1) out.add("falloff");
  } else if (node->block == "stk.stack") {
    if (strVal(node, "op", *spec) == "consume") {
      out.add("add");
      out.add("seconds");
      out.add("threshold");
    } else {
      if (base::Json(*node)["threshold"].isUndefined() &&
          (!base::Json(*node)["onThreshold"].isArray() || base::Json(*node)["onThreshold"].asArray().length() == 0)) {
        out.add("threshold");
      }
      if (!base::Json(*node)["threshold"].isUndefined() &&
          (!base::Json(*node)["onAdd"].isArray() || base::Json(*node)["onAdd"].asArray().length() == 0)) {
        out.add("max");
      }
    }
  } else if (node->block == "act.channel") {
    const auto ticks = base::Json(*node)["onTick"];
    if (!ticks.isArray() || ticks.asArray().length() == 0) out.add("interval");
  } else if (node->block == "st.buff" || node->block == "st.debuff") {
    if (!underStacks) out.add("perStack");
  } else if (node->block == "trg.on_attack_hit") {
    if ((def->proc.orElse(0)) <= 0) out.add("chain");
  } else if (node->block == "cnd.hp" || node->block == "cnd.distance") {
    if (base::Json(*node)["below"].isUndefined()) out.add("below");
    if (base::Json(*node)["above"].isUndefined()) out.add("above");
  } else if (node->block == "cnd.terrain") {
    if (strVal(node, "near", *spec) == "cover") out.add("radius");
  }
  if (spec->params.has("amount") && spec->params["amount"].is<ParamSpecAmount>()) {
    if (!underShot) out.add("amount.perMetre");
    if (!underStacks) out.add("amount.perStack");
  }
  const bool inHeld = (base::startsWith(path, "root.standing[") || base::startsWith(path, "root.while[")) && chain.indexOf("wld.zone") < 0;
  if (HELD_SECONDS_BLOCKS().has(node->block) && spec->params.has("seconds") && inHeld) {
    out.add("seconds");
  }
  return out;
}

/** Picks a unique valid Program id derived from `base` that collides with neither `existing` nor `reserved`. */
std::string freeProgramId(std::string base_, base::Array<std::string> existing, base::Array<std::string> reserved) {
  const base::Set<std::string> taken;
  for (const auto& id : existing) taken.add(id);
  for (const auto& id : reserved) taken.add(id);
  if (!taken.has(base_)) return base_;
  for (double i = 2; i < 100; i++) {
    const auto cand = base::cat(base_, "-", i);
    if (!taken.has(cand)) return cand;
  }
  return base::cat(base_, "-99");
}

}  // namespace cl::sim
