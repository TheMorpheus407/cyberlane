#include "client/shop/editorContext.h"

#include "client/shop/editorEdits.h"
#include "client/shop/editorPaths.h"

namespace cl::client {

static base::Set<std::string> HELD_SECONDS();
static base::Opt<double> num(base::Ref<PlainNode> node, std::string name, base::Opt<base::Ref<sim::BlockSpec>> spec);
static base::Opt<std::string> str(base::Ref<PlainNode> node, std::string name, base::Opt<base::Ref<sim::BlockSpec>> spec);

/** Where a node stands: what its place gives it (as for a new block) and the block and slot it sits in. */
base::Null<base::Ref<PlaceContext>> nodeContext(base::Ref<sim::ProgramDef> def, std::string path, Blocks blocks) {
  const auto steps = parsePath(path);
  if (!steps || steps->length() == 0) return base::none;
  const auto last = (*steps)[steps->length() - 1];
  return placeContext(def, formatPath(steps->slice(0, -1)), last->slot, blocks);
}

/** Durations that an always-on part ignores: what a passive or a toggle puts on directly lasts while it is on. */
static base::Set<std::string> HELD_SECONDS() {
  static thread_local const base::Set<std::string> value = {"st.buff", "st.debuff", "def.lifesteal", "cc.slow", "mob.haste", "stk.stack", "wld.zone"};
  return value;
}

static base::Opt<double> num(base::Ref<PlainNode> node, std::string name, base::Opt<base::Ref<sim::BlockSpec>> spec) {
  if (node->get(name).orElse(base::Json{}).isNumber()) return (*node)[name].asNumber();
  const auto ps = spec ? spec->params.get(name) : base::none;
  return ps.has() && ps->is<sim::ParamSpecNumber>() ? ps->as<sim::ParamSpecNumber>()->def : base::none;
}

static base::Opt<std::string> str(base::Ref<PlainNode> node, std::string name, base::Opt<base::Ref<sim::BlockSpec>> spec) {
  if (node->get(name).orElse(base::Json{}).isString()) return (*node)[name].asString();
  const auto ps = spec ? spec->params.get(name) : base::none;
  if (ps.has() && ps->is<sim::ParamSpecEnum>()) return ps->as<sim::ParamSpecEnum>()->def;
  return ps.has() && ps->is<sim::ParamSpecKey>() ? ps->as<sim::ParamSpecKey>()->def : base::none;
}

/**
 * Parameters of the node at `path` that do nothing in the current combination, with the reason in plain words.
 * Keys are parameter names; "amount.perStack" and "amount.perMetre" name parts of a damage amount. The rules follow
 * the resolvers in packages/sim/src/programs/blocks (what they read, and when).
 */
base::Map<std::string, std::string> inertParams(base::Ref<sim::ProgramDef> def, std::string path, Blocks blocks) {
  const base::Map<std::string, std::string> out;
  const auto nodeValue = nodeAt(def, path);
  if (!isNode(nodeValue)) return out;
  const auto node = base::castJson<base::Ref<PlainNode>>(nodeValue);
  const auto spec = blocks.get(node->block);
  if (!spec) return out;
  const auto ctx = path == "root" ? base::none : nodeContext(def, path, blocks);
  const auto chain = ctx ? ctx->chain : base::Array<std::string>{};
  // The distance a shot flew is known below a skillshot's hits and end; stacks below add, threshold or consume.
  const bool underShot = base::RegExp(R"(\.(onHit|onEnd)\[)").test(path) && chain.indexOf("del.line") >= 0;
  const bool underStacks = base::RegExp(R"(\.(onAdd|onThreshold|onConsume)\[)").test(path);
  if (node->block == "dmg.direct" || node->block == "dmg.dot") {
    const auto pctOf = str(node, "pctOf", spec);
    if (pctOf == "none") {
      out.set("pct", "Only with \"Plus % of target Integrity\" set.");
      out.set("pctCap", "Only with \"Plus % of target Integrity\" set.");
    } else if (num(node, "pct", spec).orElse(0) == 0) {
      out.set("pctCap", "The share is 0: there is nothing to cap.");
    }
  } else if (node->block == "cc.stun") {
    if (!underShot) out.set("perMetre", "Only below a skillshot: it counts the metres the shot flew.");
    if (!underShot || num(node, "perMetre", spec).orElse(0) == 0) out.set("maxSeconds", "Only caps the extra time from \"Extra per metre\".");
  } else if (node->block == "del.circle" || node->block == "wld.trap") {
    if (ctx && !ctx->atCast) out.set("range", "Below another delivery it lies where that delivery hit; the range is not used.");
  } else if (node->block == "del.delay") {
    if (num(node, "repeat", spec).orElse(1) <= 1) out.set("interval", "Only between runs; this timer runs once.");
  } else if (node->block == "hit.pierce") {
    if (num(node, "max", spec).orElse(5) <= 1) out.set("falloff", "Only between units; with one unit the shot stops at the first.");
  } else if (node->block == "stk.stack") {
    if (str(node, "op", spec) == "consume") {
      out.set("add", "Consuming adds no stacks.");
      out.set("seconds", "Consuming removes the stacks; nothing fades.");
      out.set("threshold", "Only for adding stacks.");
    }
  } else if (node->block == "act.channel") {
    const auto ticks = node->get("onTick").orElse(base::Json{});
    if (!ticks.isArray() || ticks.asArray().length() == 0) out.set("interval", "Nothing runs \"Every interval\".");
  } else if (node->block == "st.buff" || node->block == "st.debuff") {
    if (!underStacks) out.set("perStack", "Only below \"On each stack added\", \"When the threshold is reached\" or \"When consumed\" of stacks.");
  }
  if (const auto amount = spec->params.get("amount"); amount.has() && amount->is<sim::ParamSpecAmount>()) {
    if (!underShot) out.set("amount.perMetre", "Only below the hits of a skillshot: it counts the metres the shot flew.");
    if (!underStacks) out.set("amount.perStack", "Only below \"When the threshold is reached\" or \"When consumed\" of stacks.");
  }
  // What an always-on part puts on directly lasts as long as the Program is on.
  if (ctx && HELD_SECONDS().has(node->block) && spec->params.has("seconds") &&
      ((chain.get(chain.length() - 1) == "act.passive" && ctx->slot == "standing") ||
       (chain.get(chain.length() - 1) == "act.toggle" && ctx->slot == "while"))) {
    out.set("seconds", "Directly in the always-on part it lasts as long as the Program is on.");
  }
  return out;
}

/** True if the Program deals direct hits (the proc coefficient counts them); pulses of damage over time are not hits. */
bool hasDirectHits(base::Ref<sim::ProgramDef> def) {
  bool hits = false;
  walkNodes(def, [&](base::Ref<PlainNode> n, std::string) {
    if (n->block == "dmg.direct" || n->block == "dmg.execute") hits = true;
  });
  return hits;
}

}  // namespace cl::client
