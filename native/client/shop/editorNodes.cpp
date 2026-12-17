#include "client/shop/editorNodes.h"

#include "client/shop/editorDefaults.h"
#include "client/shop/editorPrimitives.h"
#include "sim/programs/types.h"

namespace cl::client {

static base::Array<Category> PART_CATEGORIES();
static base::Null<std::string> autoFill(base::Ref<sim::SlotSpec> ss, Blocks blocks);
static base::Array<std::string> MAIN_SLOTS();
static bool accepts(base::Ref<sim::SlotSpec> ss, base::Json kid, Blocks blocks);
static bool targetsFit(base::Null<SlotTarget> a, SlotTarget b);

/** Blocks a slot takes, grouped by category in the order the slot lists them, registry order inside a group. */
base::Array<base::Ref<sim::BlockSpec>> acceptedBlocks(base::Ref<sim::SlotSpec> ss, Blocks blocks) {
  const base::Array<base::Ref<sim::BlockSpec>> out{};
  for (const auto& c : ss->accepts)
    for (const auto& id : blocks.keys())
      if (blocks[id]->category == c) out.push(blocks[id]);
  return out;
}

base::Array<base::Ref<sim::BlockSpec>> blocksOfCategory(Category c, Blocks blocks) {
  return blocks.keys().filter([&](std::string id) { return blocks[id]->category == c; }).map([&](std::string id) { return blocks[id]; });
}

/** Categories that are parts of an activation; a required list of these is filled with one entry on creation. */
static base::Array<Category> PART_CATEGORIES() {
  static thread_local const base::Array<Category> value = {Category::charges, Category::source, Category::cost,   Category::recast,
                                                           Category::stage,   Category::hit,    Category::trigger};
  return value;
}

/** The block a new node puts into a required slot by itself, or null. */
static base::Null<std::string> autoFill(base::Ref<sim::SlotSpec> ss, Blocks blocks) {
  if (!ss->required.orElse(false)) return base::none;
  const auto options = acceptedBlocks(ss, blocks);
  if (options.length() == 0) return base::none;
  if (!ss->many) return options.length() == 1 ? base::Null<std::string>(options[0]->id) : base::none;
  return ss->accepts.length() == 1 && PART_CATEGORIES().indexOf(ss->accepts[0]) >= 0 ? base::Null<std::string>(options[0]->id) : base::none;
}

/**
 * A new node of a block: every parameter at its starting value, and the required parts filled in where there is
 * only one sensible choice (charges -> act.charges with one rch.time source).
 */
base::Ref<PlainNode> createNode(std::string blockId, Blocks blocks, double depth, base::Opt<base::Ref<PlaceContext>> ctx) {
  const auto node = base::make<PlainNode>({{}, blockId});
  const auto spec = blocks.get(blockId);
  if (!spec) return node;
  for (const auto& name : spec->params.keys()) {
    const auto v = startValue(blockId, name, spec->params[name], depth == 0 ? ctx : base::none);
    if (!v.isUndefined()) node->set(name, v);
  }
  if (depth < 4) {
    for (const auto& name : spec->slots.keys()) {
      const auto ss = spec->slots[name];
      const auto fill = autoFill(ss, blocks);
      if (fill == base::none) continue;
      const auto kid = createNode(*fill, blocks, depth + 1);
      node->set(name, ss->many ? base::Json(base::Array<base::Json>{base::toJson(kid)}) : base::toJson(kid));
    }
  }
  return node;
}

/** Number of blocks in a subtree (for "3 blocks were removed"). */
double countNodes(base::Json v) {
  if (v.isArray()) return v.asArray().reduce([](double s, base::Json x) { return s + countNodes(x); }, 0.0);
  if (!isObject(v)) return 0;
  double n = isNode(v) ? 1 : 0;
  for (const auto& key : v.asObject().keys())
    if (key != "block" && (isObject(v[key]) || v[key].isArray())) n += countNodes(v[key]);
  return n;
}

/** Where children of a slot that the new block lacks go first: the main effect lists. */
static base::Array<std::string> MAIN_SLOTS() {
  static thread_local const base::Array<std::string> value = {"do",          "effects",    "onHit",     "then",   "while",
                                                              "standing",    "onComplete", "onTrigger", "onTick", "onStart",
                                                              "onThreshold", "onConsume",  "atPoint",   "onEnd",  "else"};
  return value;
}

static bool accepts(base::Ref<sim::SlotSpec> ss, base::Json kid, Blocks blocks) {
  if (!isNode(kid)) return false;
  const auto spec = blocks.get(kid["block"].asString());
  return spec && ss->accepts.indexOf(spec->category) >= 0;
}

static bool targetsFit(base::Null<SlotTarget> a, SlotTarget b) {
  return a == base::none || *a == b || *a == SlotTarget::inherit || b == SlotTarget::inherit;
}

namespace {

struct ChangeTypeLeftover {
  base::Json kid;
  std::string from;
  base::Null<SlotTarget> target;
};
CL_FIELDS(ChangeTypeLeftover, kid, from, target);

}  // namespace

/**
 * Rebuilds a node as another block of the same category: parameters with the same name are kept (repaired into the
 * new domain if needed), children stay in slots with the same name, children of slots the new block lacks move to
 * the best slot that takes them (the effect list moves between do, standing, while and onComplete), and the rest
 * is dropped. Required parts the new block needs are filled in like for a new block.
 */
base::Ref<TypeChange> changeType(base::Json old, std::string newId, Blocks blocks) {
  const auto fresh = createNode(newId, blocks);
  const auto spec = blocks.get(newId);
  if (!spec || !isNode(old)) return base::make<TypeChange>({.node = fresh, .dropped = isNode(old) ? countNodes(old) - 1 : 0, .moved = {}});
  const auto oldSpec = blocks.get(old["block"].asString());
  const auto node = base::make<PlainNode>({{}, newId});

  for (const auto& name : spec->params.keys()) {
    const auto ps = spec->params[name];
    if (own(old.asObject(), name)) {
      const auto v = fitParam(ps, old[name]);
      if (!v.isUndefined()) {
        node->set(name, v);
        continue;
      }
    } else if (oldSpec && oldSpec->params.has(name) && hasDefault(ps)) {
      // Left out before, left out now: the compiler fills it in as it did.
      continue;
    }
    if (!fresh->get(name).orElse(base::Json{}).isUndefined()) node->set(name, clone((*fresh)[name]));
  }

  const base::Array<base::Ref<ChangeTypeLeftover>> leftovers{};
  const auto slotNames =
      oldSpec ? oldSpec->slots.keys() : old.asObject().keys().filter([&](std::string k) { return k != "block" && !spec->params.has(k); });
  for (const auto& name : slotNames) {
    if (!own(old.asObject(), name)) continue;
    const auto value = old[name];
    const auto kids = value.isArray() ? value.asArray() : base::Array<base::Json>{value};
    const auto target = oldSpec ? base::Null<SlotTarget>(oldSpec->slots[name]->target) : base::none;
    const auto ss = spec->slots.get(name);
    if (!ss) {
      for (const auto& kid : kids) leftovers.push(base::make<ChangeTypeLeftover>({.kid = kid, .from = name, .target = target}));
      continue;
    }
    if (ss->many) {
      const base::Array<base::Json> list{};
      for (const auto& kid : kids) {
        // Unknown blocks stay where they were: the compiler names them, the player decides.
        if (accepts(*ss, kid, blocks) || (isNode(kid) && !blocks.has(kid["block"].asString())))
          list.push(clone(kid));
        else
          leftovers.push(base::make<ChangeTypeLeftover>({.kid = kid, .from = name, .target = target}));
      }
      node->set(name, list);
    } else {
      for (const auto& kid : kids) {
        if (node->get(name).orElse(base::Json{}).isUndefined() && accepts(*ss, kid, blocks))
          node->set(name, clone(kid));
        else
          leftovers.push(base::make<ChangeTypeLeftover>({.kid = kid, .from = name, .target = target}));
      }
    }
  }

  double dropped = 0;
  const base::Map<std::string, base::Ref<TypeChangeMoved>> moved{};
  for (const auto& leftover : leftovers) {
    const auto kid = leftover->kid;
    const auto from = leftover->from;
    const auto target = leftover->target;
    base::Null<std::string> best = base::none;
    double bestRank = base::Infinity;
    const auto names = spec->slots.keys();
    for (double i = 0; i < names.length(); i++) {
      const auto name = names[i];
      const auto ss = spec->slots[name];
      if (!accepts(ss, kid, blocks) || !targetsFit(target, ss->target)) continue;
      if (!ss->many && !node->get(name).orElse(base::Json{}).isUndefined()) continue;
      const double main = MAIN_SLOTS().indexOf(name);
      const double rank = (main >= 0 ? main : MAIN_SLOTS().length()) * 100 + i;
      if (rank < bestRank) {
        bestRank = rank;
        best = name;
      }
    }
    if (best == base::none) {
      dropped += countNodes(kid);
      continue;
    }
    if (spec->slots[*best]->many) {
      if (!node->get(*best).orElse(base::Json{}).isArray()) node->set(*best, base::Array<base::Json>{});
      (*node)[*best].asArray().push(clone(kid));
    } else {
      node->set(*best, clone(kid));
    }
    const auto key = base::cat(from, ">", *best);
    const auto m = moved.get(key);
    if (m)
      m->count++;
    else
      moved.set(key, base::make<TypeChangeMoved>({.from = from, .to = *best, .count = 1}));
  }

  for (const auto& name : spec->slots.keys()) {
    if (node->get(name).orElse(base::Json{}).isUndefined() && !fresh->get(name).orElse(base::Json{}).isUndefined())
      node->set(name, clone((*fresh)[name]));
  }
  return base::make<TypeChange>({.node = node, .dropped = dropped, .moved = moved.values().toArray()});
}

}  // namespace cl::client
