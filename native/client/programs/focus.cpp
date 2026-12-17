// Which block a Program's icon stands for, and which tile and tint show it. The focus is the block that carries
// most of the Program's price: the most expensive effect or action, else its delivery, else the root. The tile
// for the focus comes from content/program-icons.json, which can pick a different tile by context (the delivery
// that carries the block, its hit rule, a parameter). Pure functions of the compiled Program and, optionally, its
// price breakdown; no DOM, so the same code runs in the browser, in tests and in tools.
#include "client/programs/focus.h"

namespace cl::client {

static base::Opt<std::string> hitRuleOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static sim::DamageType damageTypeOf(base::Ref<sim::CNode> n);
static bool testParam(base::Json v, ParamTest t);
static bool paramsMatch(base::Record<base::Json> p, base::Record<ParamTest> tests);
static bool ruleMatches(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, base::Ref<IconRule> r);

base::Ref<ProgramIconData> PROGRAM_ICONS() {
  static thread_local const auto data = base::castJson<base::Ref<ProgramIconData>>(base::readJsonFile(base::contentPath("program-icons.json")));
  return data;
}

base::Array<IconSet> ICON_SETS() {
  static thread_local const base::Array<IconSet> value = {IconSet::attack, IconSet::control, IconSet::utility};
  return value;
}

base::Array<std::string> FOCUS_CATEGORIES() {
  static thread_local const base::Array<std::string> value = {"effect", "action", "delivery", "root"};
  return value;
}

/** "attack/02" -> { set: "attack", tile: 2 }. Throws on anything that does not name one of the 48 tiles. */
base::Ref<TileRef> parseTile(std::string ref) {
  const auto m = base::RegExp("^(attack|control|utility)/(\\d\\d)$").exec(ref);
  const double tile = m ? base::toNumber(*(*m)[2]) : 0;
  if (!m || tile < 1 || tile > 16)
    throw base::Error(base::cat("program icons: \"", ref, "\" is not a tile (expected attack, control or utility and 01 to 16)"));
  return base::make<TileRef>({.set = *base::enumFrom<IconSet>(*(*m)[1]), .tile = tile});
}

// ---- the tree ---------------------------------------------------------------------------------------------------

/** Ancestors of a node, nearest first, the root last. */
base::Array<base::Ref<sim::CNode>> ancestorsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const base::Array<base::Ref<sim::CNode>> out;
  for (double p = n->parent; p >= 0; p = prog->nodes[p]->parent) out.push(prog->nodes[p]);
  return out;
}

/** Every node below `n`, in tree order. */
base::Array<base::Ref<sim::CNode>> descendantsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const base::Array<base::Ref<sim::CNode>> out;
  base::Fn<void(double)> visit;
  visit = [&](double k) {
    const auto c = prog->nodes[k];
    out.push(c);
    for (const auto& slot : c->kids.keys())
      for (const auto& g : c->kids[slot]) visit(g);
  };
  for (const auto& slot : n->kids.keys())
    for (const auto& k : n->kids[slot]) visit(k);
  return out;
}

/** The nearest ancestor that is not a timer, condition or recast stage: the delivery, trigger or root carrying `n`. */
base::Null<base::Ref<sim::CNode>> carrierOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  for (const auto& a : ancestorsOf(prog, n))
    if (PROGRAM_ICONS()->transparent.indexOf(a->block) < 0) return a;
  return base::none;
}

/** Hit rule of a line delivery ("hit.first" when it has none), or undefined for blocks without a hit rule. */
static base::Opt<std::string> hitRuleOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  if (!n->spec->slots.has("hit")) return base::none;
  const auto k = n->kids.get("hit").orElse({});
  return k.length() > 0 ? prog->nodes[k[0]]->block : "hit.first";
}

/** True if a damage block hurts the owner by choice (inside del.self): a drawback, not damage the Program deals. */
bool selfInflicted(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  for (const auto& a : ancestorsOf(prog, n)) {
    if (a->spec->category != sim::Category::delivery || a->block == "del.delay") continue;
    return a->block == "del.self";
  }
  return false;
}

// ---- focus ------------------------------------------------------------------------------------------------------

/** Credits of a Program's breakdown summed by tree path (a block can have several lines: value, waves, synergies). */
base::Record<double> creditsByPath(base::Opt<base::Ref<sim::ProgramPrice>> price) {
  const base::Record<double> out;
  if (!price) return out;
  for (const auto& l : price->lines) out.set(l->path, out.get(l->path).orElse(0) + l->credits);
  return out;
}

/**
 * The block a Program is about: the most expensive effect or action (credits of all breakdown lines at its path;
 * ties go to the first in tree order). Without a priced effect (no price given, or nothing above zero), the first
 * delivery in tree order, where del.self and del.delay count only if there is no other; otherwise the root.
 */
base::Ref<sim::CNode> programFocus(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price) {
  const auto credits = creditsByPath(price);
  base::Null<base::Ref<sim::CNode>> best = base::none;
  double most = 0;
  for (const auto& n : prog->nodes) {
    const sim::Category cat = n->spec->category;
    if (cat != sim::Category::effect && cat != sim::Category::action) continue;
    const double c = credits.get(n->path).orElse(0);
    if (c > most) {
      best = n;
      most = c;
    }
  }
  if (best) return *best;
  base::Null<base::Ref<sim::CNode>> timer = base::none;
  base::Null<base::Ref<sim::CNode>> self = base::none;
  for (const auto& n : prog->nodes) {
    if (n->spec->category != sim::Category::delivery) continue;
    if (n->block == "del.self")
      self = self.orElse(n);
    else if (n->block == "del.delay")
      timer = timer.orElse(n);
    else
      return n;
  }
  return timer ? *timer : self ? *self : prog->nodes[0];
}

static sim::DamageType damageTypeOf(base::Ref<sim::CNode> n) {
  const auto t = n->p.get("type").orElse(base::Json{});
  // dmg.execute has no type parameter: it is dealt as Override damage (see its block note).
  return t == "kinetic" || t == "tech" || t == "override" ? *base::enumFrom<sim::DamageType>(t.asString()) : sim::DamageType::override_;
}

/**
 * The damage type of a Program: the type of its most expensive damage block, else of its first damage block in
 * tree order; null if it deals no damage. Damage the owner deals to itself (inside del.self) does not count.
 */
base::Null<sim::DamageType> programDamageType(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price) {
  const auto credits = creditsByPath(price);
  base::Null<base::Ref<sim::CNode>> first = base::none;
  base::Null<base::Ref<sim::CNode>> best = base::none;
  double most = 0;
  for (const auto& n : prog->nodes) {
    if (!base::startsWith(n->block, "dmg.") || selfInflicted(prog, n)) continue;
    first = first.orElse(n);
    const double c = credits.get(n->path).orElse(0);
    if (c > most) {
      best = n;
      most = c;
    }
  }
  const auto pick = best ? best : first;
  return pick ? base::Null<sim::DamageType>(damageTypeOf(*pick)) : base::none;
}

// ---- mapping ----------------------------------------------------------------------------------------------------

static bool testParam(base::Json v, ParamTest t) {
  if (std::holds_alternative<base::Array<ParamValue>>(t)) {
    if (!v.isString() && !v.isNumber() && !v.isBool()) return false;
    return std::get<base::Array<ParamValue>>(t).indexOf(base::castJson<ParamValue>(v)) >= 0;
  }
  if (std::holds_alternative<base::Ref<ParamTestRange>>(t)) {
    const auto range = std::get<base::Ref<ParamTestRange>>(t);
    if (!v.isNumber()) return false;
    return (!range->min.has() || v.asNumber() >= *range->min) && (!range->max.has() || v.asNumber() <= *range->max);
  }
  return v == base::toJson(t);
}

static bool paramsMatch(base::Record<base::Json> p, base::Record<ParamTest> tests) {
  for (const auto& key : tests.keys())
    if (!testParam(p.get(key).orElse(base::Json{}), tests[key])) return false;
  return true;
}

static bool ruleMatches(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, base::Ref<IconRule> r) {
  if (r->params && !paramsMatch(n->p, *r->params)) return false;
  if (r->atCast.has() && n->atCast != *r->atCast) return false;
  if (r->rootParams && !paramsMatch(prog->nodes[0]->p, *r->rootParams)) return false;
  if (r->within) {
    const auto ids = *r->within;
    if (!ancestorsOf(prog, n).some([&](base::Ref<sim::CNode> a) { return ids.indexOf(a->block) >= 0; })) return false;
  }
  if (r->contains) {
    const auto ids = *r->contains;
    if (!descendantsOf(prog, n).some([&](base::Ref<sim::CNode> d) { return ids.indexOf(d->block) >= 0; })) return false;
  }
  const auto via = carrierOf(prog, n);
  if (r->via && (!via || r->via->indexOf(via->block) < 0)) return false;
  if (r->viaParams && (!via || !paramsMatch(via->p, *r->viaParams))) return false;
  if (r->viaAtCast.has() && (!via || via->atCast != *r->viaAtCast)) return false;
  if (r->hit) {
    const auto own = hitRuleOf(prog, n);
    const auto h = own.has() ? own : via ? hitRuleOf(prog, *via) : base::none;
    if (!h.has() || r->hit->indexOf(*h) < 0) return false;
  }
  return true;
}

/** The tile for one node of a Program: overrides, then the block's rules, then its default, then the fallback. */
base::Ref<TileRef> iconTile(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto entry = PROGRAM_ICONS()->blocks.get(n->block);
  if (!entry) return parseTile(PROGRAM_ICONS()->fallback);
  for (const auto& r : PROGRAM_ICONS()->overrides)
    if (ruleMatches(prog, n, r)) return parseTile(r->tile);
  for (const auto& r : entry->rules.orElse({}))
    if (ruleMatches(prog, n, r)) return parseTile(r->tile);
  return parseTile(entry->tile);
}

/** Icon of a Program: the tile of its focus block and the damage type that tints it. */
base::Ref<ProgramIcon> programIcon(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price) {
  const auto focus = programFocus(prog, price);
  const auto t = iconTile(prog, focus);
  return base::make<ProgramIcon>({{.set = t->set, .tile = t->tile}, focus, programDamageType(prog, price)});
}

/** Tint colour for a damage type ("neutral" for Programs without damage), or null if the mapping gives none. */
base::Null<std::string> tintColour(base::Null<sim::DamageType> damageType) {
  const auto tint =
      PROGRAM_ICONS()->tints.get(damageType.has() ? *base::enumFrom<ProgramIconDataTints>(base::str(*damageType)) : ProgramIconDataTints::neutral);
  return tint.has() ? base::Null<std::string>(*tint) : base::none;
}

}  // namespace cl::client
