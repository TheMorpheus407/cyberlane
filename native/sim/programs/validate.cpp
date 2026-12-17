// Validation and compilation of Program definitions. `compileProgram` turns untrusted JSON into a compiled
// Program or a list of reasons why it cannot be executed; `checkBuild` adds the checks that need the whole build
// (unique ids, trigger cycles without a finite repetition count). Nothing is accepted that the runtime could not
// run to its end.
#include "sim/programs/validate.h"

#include "sim/math/hash.h"
#include "sim/programs/scaling.h"

namespace cl::sim {
namespace {
struct SpecKeys;
struct Walk;
}  // namespace

static base::RegExp ID_PATTERN();
static base::RegExp KEY_PATTERN();
static base::WeakMap<base::Ref<BlockSpec>, base::Ref<SpecKeys>> specKeyCache();
static base::Ref<SpecKeys> keysOfSpec(base::Ref<BlockSpec> spec);
template <class T>
static T deepFreeze(T v);
static bool isObject(base::Json v);
static bool isFiniteNumber(base::Json v);
static std::string describeDomain(ParamSpec s);
static std::string show(base::Json v);
static base::Json readParam(ParamSpec s, base::Json v);
static base::Json defaultOf(ParamSpec s);
static double walk(base::Ref<Walk> w, base::Json raw, double parent, std::string slotLabel, std::string path, base::Array<Category> accepts,
                   bool hasUnit, base::Array<std::string> chain, bool atCast);
static base::Record<base::Json> toPlain(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n);
static base::Record<base::Json> toSkeleton(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n);
static base::Record<double, AimKind> AIM_RANK();
static base::Array<base::Ref<CNode>> castLevel(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> start, base::Array<std::string> slots);
static base::Set<std::string> HOSTILE_ACTION_BLOCKS();
static bool isPureCleanseProgram(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> root, std::string kind, base::Array<base::Ref<CastAim>> aims);
static base::Ref<CastAim> aimFor(base::Array<base::Ref<CNode>> level, std::string label, std::string which, base::Array<std::string> errors);

static base::RegExp ID_PATTERN() {
  static thread_local const base::RegExp value("^[a-z0-9][a-z0-9_-]{0,31}$");
  return value;
}
static base::RegExp KEY_PATTERN() {
  static thread_local const base::RegExp value("^[a-z0-9_]{1,24}$");
  return value;
}
/** Maximum block-tree nesting depth (always well within protocol MAX_DEFINITION_DEPTH = 32). */
constexpr double MAX_TREE_DEPTH = 12;

namespace {
struct SpecKeys {
  base::Array<std::string> params;
  base::Array<std::string> slots;
};
CL_FIELDS(SpecKeys, params, slots);
}  // namespace

static base::WeakMap<base::Ref<BlockSpec>, base::Ref<SpecKeys>> specKeyCache() {
  static thread_local const base::WeakMap<base::Ref<BlockSpec>, base::Ref<SpecKeys>> value;
  return value;
}

static base::Ref<SpecKeys> keysOfSpec(base::Ref<BlockSpec> spec) {
  auto hit = specKeyCache().get(spec);
  if (!hit) {
    hit = base::make<SpecKeys>({.params = spec->params.keys(), .slots = spec->slots.keys()});
    specKeyCache().set(spec, *hit);
  }
  return *hit;
}

template <class T>
static T deepFreeze(T v) {
  const auto value = base::toJson(v);
  if (value.isObject()) {
    for (const auto& key : value.asObject().keys()) deepFreeze(value[key]);
  } else if (value.isArray()) {
    for (const auto& item : value.asArray()) deepFreeze(item);
  }
  return v;
}

static bool isObject(base::Json v) {
  return v.isObject();
}

static bool isFiniteNumber(base::Json v) {
  return v.isNumber() && !base::isNaN(v.asNumber()) && v != base::Infinity && v != -base::Infinity;
}

static std::string describeDomain(ParamSpec s) {
  switch (CL_GET(s, kind)) {
    case ParamSpecTag::number: {
      const auto sNumber = s.as<ParamSpecNumber>();
      return base::cat(sNumber->integer == true ? "a whole number" : "a number", " between ", sNumber->min, " and ", sNumber->max,
                       sNumber->unit.empty() ? "" : " " + sNumber->unit);
    }
    case ParamSpecTag::enum_:
      return base::cat("one of ", s.as<ParamSpecEnum>()->values.join(", "));
    case ParamSpecTag::bool_:
      return "true or false";
    case ParamSpecTag::key:
      return "a short name of lower-case letters, digits and underscores (at most 24)";
    case ParamSpecTag::set:
      return base::cat("a list with one or more of ", s.as<ParamSpecSet>()->values.join(", "));
    case ParamSpecTag::amount:
      return base::cat("a number up to ", s.as<ParamSpecAmount>()->max, ", or an object with any of ", AMOUNT_KEYS().join(", "));
  }
}

static std::string show(base::Json v) {
  const auto text = base::stringify(v);
  if (v.isUndefined()) return base::str(v);
  return base::length(text) > 60 ? base::slice(text, 0, 57) + "..." : text;
}

/** Checks one parameter value against its domain. Returns the normalised value, or undefined if it is illegal. */
static base::Json readParam(ParamSpec s, base::Json v) {
  switch (CL_GET(s, kind)) {
    case ParamSpecTag::number: {
      const auto sNumber = s.as<ParamSpecNumber>();
      if (!isFiniteNumber(v) || v.asNumber() < sNumber->min || v.asNumber() > sNumber->max) return base::none;
      if (sNumber->integer == true && base::floor(v.asNumber()) != v.asNumber()) return base::none;
      return v;
    }
    case ParamSpecTag::enum_:
      return v.isString() && s.as<ParamSpecEnum>()->values.indexOf(v.asString()) >= 0 ? v : base::Json{};
    case ParamSpecTag::bool_:
      return v.isBool() ? v : base::Json{};
    case ParamSpecTag::key:
      return v.isString() && KEY_PATTERN().test(v.asString()) ? v : base::Json{};
    case ParamSpecTag::set: {
      const auto sSet = s.as<ParamSpecSet>();
      if (!v.isArray() || v.asArray().length() == 0) return base::none;
      const base::Array<std::string> out;
      for (const auto& item : v.asArray()) {
        if (!item.isString() || sSet->values.indexOf(item.asString()) < 0 || out.indexOf(item.asString()) >= 0) return base::none;
        out.push(item.asString());
      }
      // Stored in the order of the spec, so that two spellings of the same set compile to the same Program.
      return base::toJson(sSet->values.filter([&](std::string x) { return out.indexOf(x) >= 0; }));
    }
    case ParamSpecTag::amount: {
      const auto a = emptyAmount();
      if (isFiniteNumber(v)) {
        if (v.asNumber() < 0 || v.asNumber() > amountPartMax("flat")) return base::none;
        a->flat = v.asNumber();
        return base::toJson(a);
      }
      if (!isObject(v)) return base::none;
      double bodyParts = 0;
      for (const auto& key : v.asObject().keys()) {
        if (!v.asObject().has(key)) continue;
        const auto x = v[key];
        if (!AMOUNT_KEY_SET().has(key) || !isFiniteNumber(x) || x.asNumber() < 0) return base::none;
        const double cap = amountPartMax(key);
        if (x.asNumber() > cap) return base::none;
        if (x.asNumber() > 0 && BODY_SCALE_KEY_SET().has(key)) bodyParts++;
        base::setField(a, key, x.asNumber());
      }
      if (bodyParts > MAX_PARAM_SCALE_PARTS) return base::none;
      return base::toJson(a);
    }
  }
}

static base::Json defaultOf(ParamSpec s) {
  if (const auto sAmount = s.tryAs<ParamSpecAmount>()) return sAmount->def.has() ? readParam(s, *sAmount->def) : base::Json{};
  if (const auto sSet = s.tryAs<ParamSpecSet>()) return sSet->def ? base::toJson(sSet->def->slice()) : base::Json{};
  return s.visit([](const auto& sAlternative) { return base::toJson(sAlternative->def); });
}

namespace {
struct Walk {
  base::Record<base::Ref<BlockSpec>> blocks;
  base::Array<base::Ref<CNode>> nodes;
  base::Array<std::string> errors;
  double limit;
};
CL_FIELDS(Walk, blocks, nodes, errors, limit);
}  // namespace

static double walk(base::Ref<Walk> w, base::Json raw, double parent, std::string slotLabel, std::string path, base::Array<Category> accepts,
                   bool hasUnit, base::Array<std::string> chain, bool atCast) {
  if (!isObject(raw) || !raw["block"].isString()) {
    w->errors.push(base::cat(path, ": expected a block, that is an object with a \"block\" id, got ", show(raw)));
    return -1;
  }
  const auto spec = w->blocks.get(raw["block"].asString());
  if (!spec) {
    w->errors.push(base::cat(path, ": unknown block \"", raw["block"], "\""));
    return -1;
  }
  const auto where = [&] {
    return base::cat(path, " (", spec->id, ")");
  };
  if (accepts.indexOf(spec->category) < 0) {
    w->errors.push(base::cat(where(), ": a ", spec->category, " block cannot stand here; this place takes ", accepts.join(" or "), " blocks"));
    return -1;
  }
  if (w->nodes.length() >= w->limit) {
    if (w->nodes.length() == w->limit)
      w->errors.push(base::cat(where(), ": the Program has more than ", w->limit, " blocks, which is the server's limit per Program"));
    return -1;
  }
  if (chain.length() >= MAX_TREE_DEPTH) {
    w->errors.push(base::cat(where(), ": nesting is deeper than ", MAX_TREE_DEPTH, " blocks"));
    return -1;
  }
  const auto skeys = keysOfSpec(*spec);
  const auto nextChain = chain.slice();
  nextChain.push(spec->id);
  const auto node = base::make<CNode>({.idx = w->nodes.length(),
                                       .parent = parent,
                                       .slot = slotLabel,
                                       .block = spec->id,
                                       .spec = *spec,
                                       .p = {},
                                       .kids = {},
                                       .chain = nextChain,
                                       .path = path,
                                       .hasUnit = hasUnit,
                                       .atCast = atCast});
  w->nodes.push(node);
  const double errorsBefore = w->errors.length();
  for (const auto& key : raw.asObject().keys()) {
    if (key == "block" || key == "scale") continue;
    if (!spec->params.has(key) && !spec->slots.has(key) && raw.asObject().has(key)) {
      const auto known = skeys->params.concat(skeys->slots);
      w->errors.push(base::cat(where(), ": unknown parameter \"", key, "\" (this block has: ", known.length() > 0 ? known.join(", ") : "none", ")"));
    }
  }
  for (double pi = 0; pi < skeys->params.length(); pi++) {
    const auto name = skeys->params[pi];
    const auto ps = spec->params[name];
    const auto rawVal = raw[name];
    if (!rawVal.isUndefined() || raw.asObject().has(name)) {
      const auto value = readParam(ps, rawVal);
      if (value.isUndefined())
        w->errors.push(base::cat(where(), ": \"", name, "\" must be ", describeDomain(ps), ", got ", show(rawVal)));
      else
        node->p.set(name, value);
    } else {
      const auto def = defaultOf(ps);
      if (!def.isUndefined())
        node->p.set(name, def);
      else if (!(ps.is<ParamSpecNumber>() && ps.as<ParamSpecNumber>()->optional == true))
        w->errors.push(base::cat(where(), ": parameter \"", name, "\" is missing (", describeDomain(ps), ")"));
    }
  }
  if (!raw["scale"].isUndefined()) {
    if (!isObject(raw["scale"])) {
      w->errors.push(base::cat(where(), ": \"scale\" must be an object mapping parameter names to stat scaling maps"));
    } else {
      const bool inHeld = (base::startsWith(path, "root.standing[") || base::startsWith(path, "root.while[")) && node->chain.indexOf("wld.zone") < 0;
      const NodeScaleMap scales;
      bool anyScale = false;
      for (const auto& paramName : raw["scale"].asObject().keys()) {
        if (!raw["scale"].asObject().has(paramName)) continue;
        const auto ps = spec->params.get(paramName);
        if (!ps || !isScalableNumberParam(spec->id, base::str(spec->category), paramName, *ps, node->p, atCast, inHeld)) {
          w->errors.push(base::cat(where(), ": parameter \"", paramName, "\" does not support stat scaling here"));
          continue;
        }
        const auto rawMap = raw["scale"][paramName];
        if (!isObject(rawMap)) {
          w->errors.push(base::cat(where(), ": scale.", paramName, " must be an object mapping body stat names to positive coefficients"));
          continue;
        }
        const base::Record<double, BodyScaleKey> entry;
        double entryCount = 0;
        for (const auto& statKey : rawMap.asObject().keys()) {
          if (!rawMap.asObject().has(statKey)) continue;
          if (!BODY_SCALE_KEY_SET().has(statKey)) {
            w->errors.push(base::cat(where(), ": scale.", paramName, ".", statKey, ": unknown body stat \"", statKey, "\""));
            continue;
          }
          const auto sk = *base::enumFrom<BodyScaleKey>(statKey);
          const auto coeff = rawMap[statKey];
          const double maxCoeff = scaleCoeffMax(spec->id, paramName, (*ps).as<ParamSpecNumber>(), sk, node->p);
          if (!isFiniteNumber(coeff) || coeff.asNumber() < 0 || coeff.asNumber() > maxCoeff) {
            w->errors.push(
                base::cat(where(), ": scale.", paramName, ".", statKey, " must be a number between 0 and ", maxCoeff, ", got ", show(coeff)));
            continue;
          }
          if (inHeld && ((spec->id == "st.buff" && base::Json(node->p)["stat"] == statKey) ||
                         (spec->id == "frm.stance" && base::Json(node->p)["gainStat"] == statKey))) {
            w->errors.push(base::cat(where(), ": standing buff cannot scale ", sk, " from itself"));
            continue;
          }
          if (coeff.asNumber() > 0) {
            entry.set(sk, coeff.asNumber());
            entryCount++;
          }
        }
        if (entryCount > MAX_PARAM_SCALE_PARTS) {
          w->errors.push(base::cat(where(), ": scale.", paramName, " may combine at most ", MAX_PARAM_SCALE_PARTS, " body stats, got ", entryCount));
        } else if (entryCount > 0) {
          scales.set(paramName, entry);
          anyScale = true;
        }
      }
      if (anyScale) node->scales = scales;
    }
  }
  if (spec->category == Category::effect && spec->hostile == true && !hasUnit) {
    w->errors.push(base::cat(where(), ": this effect needs a unit to land on; put it inside a delivery (del.*) or a trigger"));
  }
  for (double si = 0; si < skeys->slots.length(); si++) {
    const auto name = skeys->slots[si];
    const auto ss = spec->slots[name];
    const auto value = raw[name];
    const base::Array<double> kids;
    node->kids.set(name, kids);
    const bool unit = ss->target == SlotSpecTarget::unit ? true : ss->target == SlotSpecTarget::none ? false : hasUnit;
    // Children keep the aim of the cast below activations, recasts, stages, conditions and delays, not below
    // anything that delivers to units or places.
    const auto cat = spec->category;
    const bool kidsAtCast =
        atCast && ss->target != SlotSpecTarget::unit &&
        (cat == Category::root || cat == Category::recast || cat == Category::stage || cat == Category::condition || spec->keepsAim == true);
    if (value.isUndefined()) {
      if (ss->required == true) w->errors.push(base::cat(where(), ": \"", name, "\" is missing (", ss->doc, ")"));
      continue;
    }
    if (ss->many) {
      if (!value.isArray()) {
        w->errors.push(base::cat(where(), ": \"", name, "\" must be a list of blocks"));
        continue;
      }
      if (ss->required == true && value.asArray().length() == 0)
        w->errors.push(base::cat(where(), ": \"", name, "\" must not be empty (", ss->doc, ")"));
      for (double i = 0; i < value.asArray().length(); i++) {
        const double k = walk(w, value[i], node->idx, base::cat(name, "[", i, "]"), base::cat(path, ".", name, "[", i, "]"), ss->accepts, unit,
                              node->chain, kidsAtCast);
        if (k >= 0) kids.push(k);
      }
    } else {
      const double k = walk(w, value, node->idx, name, base::cat(path, ".", name), ss->accepts, unit, node->chain, kidsAtCast);
      if (k >= 0) kids.push(k);
    }
  }
  // A block's own checks read its parameters and children, so they run only if those were in order.
  if (spec->check && w->errors.length() == errorsBefore)
    (*spec->check)(node, w->nodes, [&](std::string message) { w->errors.push(base::cat(where(), ": ", message)); });
  return node->idx;
}

/** Rebuilds the plain definition of a node with all defaults filled in, keys in a fixed order. */
static base::Record<base::Json> toPlain(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n) {
  const base::Record<base::Json> out{{"block", n->block}};
  for (const auto& name : n->spec->params.keys().sort()) {
    const auto v = base::Json(n->p)[name];
    if (v.isUndefined()) continue;
    if (isObject(v)) {
      // Amounts: only the parts that are not zero, in a fixed order.
      const base::Record<double> a;
      for (const auto& key : AMOUNT_KEYS())
        if (v[key] != 0) a.set(key, v[key].asNumber());
      out.set(name, base::toJson(a));
    } else {
      out.set(name, v.isArray() ? base::Json(v.asArray().slice()) : v);
    }
  }
  if (n->scales) {
    const base::Record<base::Record<double>> scOut;
    for (const auto& pName : n->scales->keys().sort()) {
      const auto entry = n->scales->get(pName);
      if (!entry) continue;
      const base::Record<double> eOut;
      for (const auto& sk : BODY_SCALE_KEYS()) {
        const auto v = entry->get(sk);
        if (v.has() && *v > 0) eOut.set(base::str(sk), *v);
      }
      if (eOut.keys().length() > 0) scOut.set(pName, eOut);
    }
    if (scOut.keys().length() > 0) out.set("scale", base::toJson(scOut));
  }
  for (const auto& name : n->spec->slots.keys().sort()) {
    const auto kids = n->kids.get(name);
    if (!kids || kids->length() == 0) continue;
    if (n->spec->slots[name]->many)
      out.set(name, kids->map([&](double k) { return base::Json(toPlain(nodes, nodes[k])); }));
    else
      out.set(name, toPlain(nodes, nodes[(*kids)[0]]));
  }
  return out;
}

/** Structural skeleton of a Program tree: block ids, slots, and non-numeric structural parameters (for charge transfer). */
static base::Record<base::Json> toSkeleton(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n) {
  const base::Record<base::Json> out{{"block", n->block}};
  for (const auto& name : n->spec->params.keys().sort()) {
    const auto ps = n->spec->params[name];
    if (ps.is<ParamSpecNumber>() || ps.is<ParamSpecAmount>()) continue;
    const auto v = base::Json(n->p)[name];
    if (!v.isUndefined()) out.set(name, v.isArray() ? base::Json(v.asArray().slice()) : v);
  }
  for (const auto& name : n->spec->slots.keys().sort()) {
    const auto kids = n->kids.get(name);
    if (!kids || kids->length() == 0) continue;
    if (n->spec->slots[name]->many)
      out.set(name, kids->map([&](double k) { return base::Json(toSkeleton(nodes, nodes[k])); }));
    else
      out.set(name, toSkeleton(nodes, nodes[(*kids)[0]]));
  }
  return out;
}

/** Compiles and validates a leaf block's parameter map (no slots, no scales). Returns null on error. */
base::Null<base::Record<base::Json>> compileLeafParams(base::Record<base::Json> raw, base::Ref<BlockSpec> spec) {
  const auto skeys = keysOfSpec(spec);
  if (skeys->slots.length() > 0 || !base::Json(raw)["scale"].isUndefined()) return base::none;
  for (const auto& key : raw.keys()) {
    if (key == "block") continue;
    if (!spec->params.has(key) && raw.has(key)) return base::none;
  }
  const base::Record<base::Json> p;
  for (double pi = 0; pi < skeys->params.length(); pi++) {
    const auto name = skeys->params[pi];
    const auto ps = spec->params[name];
    const auto rawVal = base::Json(raw)[name];
    if (!rawVal.isUndefined() || raw.has(name)) {
      const auto value = readParam(ps, rawVal);
      if (value.isUndefined()) return base::none;
      p.set(name, value);
    } else {
      const auto def = defaultOf(ps);
      if (!def.isUndefined())
        p.set(name, def);
      else if (!(ps.is<ParamSpecNumber>() && ps.as<ParamSpecNumber>()->optional == true))
        return base::none;
    }
  }
  return p;
}

/** Upper bound of effect resolutions that one run of the node sets off, itself included. */
double expansion(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> n) {
  double total = 1;
  for (const auto& name : n->kids.keys()) {
    double sum = 0;
    for (const auto& k : n->kids[name]) sum += expansion(nodes, nodes[k]);
    if (sum == 0) continue;
    total += sum * (n->spec->multiplicity ? (*n->spec->multiplicity)(n, name, nodes) : 1);
  }
  return total;
}

static base::Record<double, AimKind> AIM_RANK() {
  static thread_local const base::Record<double, AimKind> value{{AimKind::none, 0}, {AimKind::point, 1}, {AimKind::ally, 2}, {AimKind::enemy, 3}};
  return value;
}

/** Nodes that run with the aim of a cast: everything below `start` that is marked as being at cast level. */
static base::Array<base::Ref<CNode>> castLevel(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> start, base::Array<std::string> slots) {
  const base::Array<base::Ref<CNode>> out;
  base::Fn<void(base::Ref<CNode>)> visit;
  visit = [&](base::Ref<CNode> n) {
    if (!n->atCast) return;
    out.push(n);
    for (const auto& name : n->kids.keys())
      for (const auto& k : n->kids[name]) visit(nodes[k]);
  };
  for (const auto& slot : slots)
    for (const auto& k : start->kids.get(slot).orElse({})) visit(nodes[k]);
  return out;
}

static base::Set<std::string> HOSTILE_ACTION_BLOCKS() {
  static thread_local const base::Set<std::string> value{
      "cc.time_stop", "wld.trap", "wld.turret", "wld.pet", "wld.clone", "wld.decoy", "wld.wall", "wld.enclosure", "mob.grapple", "mob.swap",
  };
  return value;
}

/** True only when the cast unconditionally cleanses the caster right away and contains no hostile effects or deliveries. */
static bool isPureCleanseProgram(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> root, std::string kind, base::Array<base::Ref<CastAim>> aims) {
  if (kind != "active") return false;
  if (aims[0]->kind != AimKind::none && !(aims[0]->kind == AimKind::ally && aims[0]->includeSelf)) return false;
  const bool hasDirectCleanse = root->kids.get("do").orElse({}).some([&](double idx) {
    const auto n = nodes[idx];
    if (n->block == "def.cleanse") return true;
    if (n->block == "del.self" || (n->block == "del.target_ally" && base::Json(n->p)["includeSelf"] == true)) {
      return n->kids.get("effects").orElse({}).some([&](double k) { return nodes[k]->block == "def.cleanse"; });
    }
    return false;
  });
  if (!hasDirectCleanse) return false;
  for (const auto& n : nodes) {
    if (n->spec->hostile == true) return false;
    if (HOSTILE_ACTION_BLOCKS().has(n->block)) return false;
    if ((n->spec->category == Category::delivery || n->block == "wld.zone") && !base::Json(n->p)["side"].isUndefined() &&
        base::Json(n->p)["side"] != "ally")
      return false;
  }
  return true;
}

/** What one cast has to name: the strongest need among the blocks that run at cast time. */
static base::Ref<CastAim> aimFor(base::Array<base::Ref<CNode>> level, std::string label, std::string which, base::Array<std::string> errors) {
  const auto aim =
      base::make<CastAim>({.kind = AimKind::none, .range = 0, .classes = {}, .includeSelf = false, .groundMobility = false, .anyMobility = false});
  bool wantsEnemy = false;
  bool wantsAlly = false;
  for (const auto& n : level) {
    const auto a = n->spec->aim.orElse(AimKind::none);
    if (a == AimKind::enemy) wantsEnemy = true;
    if (a == AimKind::ally) wantsAlly = true;
    if (n->spec->groundMobility == true) aim->groundMobility = true;
    if (n->spec->axis == "mob" && n->block != "mob.haste") aim->anyMobility = true;
    const bool targeted = a == AimKind::enemy || a == AimKind::ally;
    if (AIM_RANK()[a] > AIM_RANK()[aim->kind]) {
      aim->kind = a;
      if (targeted) {
        aim->range = n->p["range"].asNumber();
        aim->rangeNodes = n->scales && n->scales->has("range") ? base::Opt<base::Array<double>>(base::Array<double>{n->idx}) : base::none;
        aim->classes = base::fromJson<base::Array<std::string>>(n->p.get("affects").orElse(base::JsonArray{})).slice();
        aim->includeSelf = base::Json(n->p)["includeSelf"] == true;
      }
    } else if (a == aim->kind && targeted) {
      // Several targeted deliveries in one cast: the cast is legal where all of them reach.
      aim->range = base::min(aim->range, n->p["range"].asNumber());
      if (n->scales && n->scales->has("range")) {
        aim->rangeNodes = aim->rangeNodes ? aim->rangeNodes->concat({n->idx}) : base::Array<double>{n->idx};
      }
      aim->classes = aim->classes.filter(
          [&](std::string c) { return base::fromJson<base::Array<std::string>>(n->p.get("affects").orElse(base::JsonArray{})).indexOf(c) >= 0; });
      aim->includeSelf = aim->includeSelf && base::Json(n->p)["includeSelf"] == true;
    }
  }
  if (wantsEnemy && wantsAlly)
    errors.push(
        base::cat(label, ": ", which, " names one unit, but it asks for an enemy (del.target_enemy) and for an ally (del.target_ally) at once"));
  if ((aim->kind == AimKind::enemy || aim->kind == AimKind::ally) && aim->classes.length() == 0)
    errors.push(base::cat(label, ": the targeted deliveries of ", which, " have no unit class in common, so no cast could ever be legal"));
  return aim;
}

/** Find the block that restricted a helpful effect's target to enemies, if any. */
static base::Null<base::Ref<CNode>> enemyOnlySource(base::Array<base::Ref<CNode>> nodes, base::Ref<CNode> child) {
  bool directTrigger = true;
  while (child->parent >= 0) {
    const auto parent = nodes[child->parent];
    const auto slot = child->slot.substr(0, child->slot.find('['));
    const auto target = parent->spec->slots[slot]->target;
    if (target == SlotSpecTarget::none) break;
    if (target == SlotSpecTarget::unit) {
      // Triggers redirect helpful effects to the owner through conditions and delays only.
      if (directTrigger && parent->spec->category == Category::trigger) break;
      if (parent->block != "cc.tether" && parent->block != "stk.stack") {
        if (base::Json(parent->p)["side"] == "enemy") return parent;
        break;
      }
      // Tethers and stack callbacks keep the hit unit. Only onAdd switches to the stack holder.
      if (slot == "onAdd" && parent->p["on"] == "self") break;
      directTrigger = false;
    }
    child = parent;
  }
  return base::none;
}

/**
 * Checks a definition and compiles it. `blocks` is the vocabulary (the registry), `settings` the engineering
 * limits. The result either carries a compiled Program or the reasons for the rejection.
 */
base::Ref<CompileResult> compileProgram(base::Json raw, base::Record<base::Ref<BlockSpec>> blocks, base::Ref<ProgramSettings> settings,
                                        bool forPricing) {
  const base::Array<std::string> errors;
  const auto fail = [&] {
    return base::make<CompileResult>({.ok = false, .errors = errors, .program = base::none});
  };
  if (!isObject(raw)) {
    errors.push("a Program must be an object with an id and a root block");
    return fail();
  }
  const auto id = raw["id"];
  if (!id.isString() || !ID_PATTERN().test(id.asString())) {
    errors.push(base::cat("id must be 1 to 32 lower-case letters, digits, \"-\" or \"_\", starting with a letter or digit; got ", show(id)));
    return fail();
  }
  const auto label = base::cat("Program \"", id, "\"");
  auto name = id.asString();
  if (!raw["name"].isUndefined()) {
    if (!raw["name"].isString() || base::length(raw["name"].asString()) == 0 || base::length(raw["name"].asString()) > 48 ||
        base::RegExp(R"([\u0000-\u001f])").test(raw["name"].asString())) {
      errors.push(base::cat(label, ": name must be a text of 1 to 48 characters"));
    } else {
      name = raw["name"].asString();
    }
  }
  double proc = 0;
  if (!raw["proc"].isUndefined()) {
    if (!isFiniteNumber(raw["proc"]) || raw["proc"].asNumber() < 0 || raw["proc"].asNumber() > 1)
      errors.push(base::cat(label, ": proc must be a number between 0 and 1, got ", show(raw["proc"])));
    else
      proc = raw["proc"].asNumber();
  }
  for (const auto& key : raw.asObject().keys()) {
    if (key != "id" && key != "name" && key != "proc" && key != "root")
      errors.push(base::cat(label, ": unknown field \"", key, "\" (a Program has id, name, proc and root)"));
  }
  const auto w = base::make<Walk>({.blocks = blocks, .nodes = {}, .errors = {}, .limit = settings->maxNodesPerProgram});
  const double rootIdx = walk(w, raw["root"], -1, "root", "root", {Category::root}, false, {}, true);
  for (const auto& e : w->errors) errors.push(base::cat(label, ": ", e));
  if (rootIdx < 0 || errors.length() > 0) return fail();
  const auto nodes = w->nodes;
  const auto root = nodes[0];

  const auto kind = root->spec->rootKind.orElse(ProgramKind::active);
  const auto chargesNode =
      root->kids.has("charges") && root->kids["charges"].length() > 0 ? base::Null<base::Ref<CNode>>(nodes[root->kids["charges"][0]]) : base::none;
  const auto sources =
      chargesNode ? chargesNode->kids.get("sources").orElse({}).map([&](double k) { return nodes[k]; }) : base::Array<base::Ref<CNode>>{};
  const auto costOf = [&](std::string slot) {
    const auto k = root->kids.get(slot);
    if (!k || k->length() == 0) return base::make<RuntimeCost>({.integrity = 0, .bandwidth = 0, .energy = 0, .credits = 0});
    const auto p = nodes[(*k)[0]]->p;
    return base::make<RuntimeCost>({.integrity = p["integrity"].asNumber(),
                                    .bandwidth = p["bandwidth"].asNumber(),
                                    .energy = p["energy"].asNumber(),
                                    .credits = p["credits"].asNumber()});
  };

  // One aim per cast: the first cast, then each recast stage.
  const base::Array<base::Ref<CastAim>> aims{
      aimFor(castLevel(nodes, root, {"do", "onStart", "onTick", "onComplete", "while"}), label, "the cast", errors)};
  for (const auto& r : root->kids.get("recast").orElse({})) {
    const auto stages = nodes[r]->kids.get("stages").orElse({});
    for (double i = 0; i < stages.length(); i++)
      aims.push(aimFor(castLevel(nodes, nodes[stages[i]], {"do"}), label, base::cat("recast ", i + 1), errors));
  }
  // Checks that need the finished tree.
  for (const auto& n : nodes) {
    if (n->spec->category == Category::effect && n->spec->helpful == true && n->hasUnit) {
      if (const auto source = enemyOnlySource(nodes, n))
        errors.push(base::cat(label, ": ", n->path, " (", n->block, "): this effect helps allies, but ", source->block, " reaches only enemies"));
    }
    if (n->spec->checkProgram)
      (*n->spec->checkProgram)(n, nodes, [&](std::string message) { errors.push(base::cat(label, ": ", n->path, " (", n->block, "): ", message)); });
  }

  const double exp = expansion(nodes, root);
  if (exp > settings->expansionLimit) {
    errors.push(base::cat(label, ": one activation can set off up to ", exp, " effect resolutions; the server's limit is ", settings->expansionLimit,
                          ". Lower a repeat count, a duration or a pierce count"));
  }
  if (errors.length() > 0) return fail();

  const auto def = forPricing ? base::make<ProgramDef>({.id = id.asString(), .name = name, .proc = proc, .root = raw["root"]})
                              : deepFreeze(base::make<ProgramDef>({.id = id.asString(), .name = name, .proc = proc, .root = toPlain(nodes, root)}));
  std::string key;
  double keyHash = 0;
  std::string chargeKey;
  std::string skeletonKey;
  if (!forPricing) {
    key = base::stringify(base::JsonObject{{"proc", proc}, {"root", def->root}});
    const auto hasher = createHasher();
    hasher->str(key);
    const auto digest = hasher->digest();
    for (double i = 0; i < 8; i++) keyHash = base::bitOr(keyHash * 16 + base::indexOf("0123456789abcdef", base::charAt(digest, i)), 0);
    chargeKey = chargesNode ? base::stringify(toPlain(nodes, *chargesNode)) : "";
    skeletonKey = base::stringify(toSkeleton(nodes, root));
  }
  const auto recastNode =
      root->kids.has("recast") && root->kids["recast"].length() > 0 ? base::Null<base::Ref<CNode>>(nodes[root->kids["recast"][0]]) : base::none;
  const auto triggerNode =
      root->kids.has("trigger") && root->kids["trigger"].length() > 0 ? base::Null<base::Ref<CNode>>(nodes[root->kids["trigger"][0]]) : base::none;
  const bool usableWhileDisabled = forPricing ? false : isPureCleanseProgram(nodes, root, base::str(kind), aims);
  bool hasScales = false;
  bool hasPass1Stats = false;
  for (double i = 0; i < nodes.length(); i++) {
    const auto nd = nodes[i];
    if (nd->scales) hasScales = true;
    const auto b = nd->block;
    if (b == "st.buff" || b == "mob.haste" || b == "frm.stance" || b == "st.steal") hasPass1Stats = true;
  }
  const double scaleParts = countProgramScaleParts(nodes);
  const auto program = base::make<CompiledProgram>({.id = id.asString(),
                                                    .name = name,
                                                    .proc = proc,
                                                    .def = def,
                                                    .key = key,
                                                    .keyHash = keyHash,
                                                    .nodes = nodes,
                                                    .kind = kind,
                                                    .maxCharges = chargesNode ? chargesNode->p["max"].asNumber() : 0,
                                                    .sources = sources,
                                                    .chargeKey = chargeKey,
                                                    .skeletonKey = skeletonKey,
                                                    .cost = costOf("cost"),
                                                    .upkeep = costOf("upkeep"),
                                                    .castSeconds = root->p.get("castTime").orElse(0).asNumber(),
                                                    .aims = aims,
                                                    .group = root->p.get("group").orElse("none").asString(),
                                                    .recast = recastNode,
                                                    .trigger = triggerNode,
                                                    .expansion = exp,
                                                    .usableWhileDisabled = usableWhileDisabled,
                                                    .hasScales = hasScales,
                                                    .scaleParts = scaleParts,
                                                    .hasPass1Stats = hasPass1Stats});
  return base::make<CompileResult>({.ok = true, .errors = {}, .program = program});
}

/**
 * Checks that need the whole build: unique ids, the number of Programs, and trigger cycles. A Program whose
 * hits trigger on-hit Daemons (proc above 0) and that is an on-hit Daemon itself can trigger itself, directly
 * or through other Daemons. That is legal only with a finite re-entry count (`chain`) on its trigger
 * (v2 section 32); without one the build is rejected.
 */
base::Array<std::string> checkBuild(base::Array<base::Ref<CompiledProgram>> programs, base::Ref<ProgramSettings> settings) {
  const base::Array<std::string> errors;
  if (programs.length() > settings->maxProgramsPerBuild) {
    errors.push(base::cat("a build may hold at most ", settings->maxProgramsPerBuild, " Programs on this server; this one has ", programs.length()));
  }
  const base::Record<bool> seen;
  double totalScaleParts = 0;
  for (const auto& p : programs) {
    if (seen.get(p->id) == true) errors.push(base::cat("two Programs share the id \"", p->id, "\"; ids must be unique within a build"));
    seen.set(p->id, true);
    totalScaleParts += p->scaleParts.has() ? *p->scaleParts : countProgramScaleParts(p->nodes);
  }
  if (totalScaleParts > MAX_BUILD_SCALE_PARTS) {
    errors.push(
        base::cat("a build may carry at most ", MAX_BUILD_SCALE_PARTS, " stat-scaling parts across all Programs; this build has ", totalScaleParts));
  }
  // Edge a -> b: a's hits can fire b's trigger.
  const double n = programs.length();
  const auto edge = [&](base::Ref<CompiledProgram> a, base::Ref<CompiledProgram> b) {
    return a->proc > 0 && b->trigger && b->trigger->spec->listens == "hit";
  };
  for (double s = 0; s < n; s++) {
    const auto start = programs[s];
    if (!start->trigger || start->trigger->spec->listens != "hit" || start->proc <= 0) continue;
    // Can `start` reach itself?
    const auto visited = base::Array<bool>::filled(n, false);
    const base::Array<double> stack{s};
    bool cyclic = false;
    const base::Array<std::string> via;
    while (stack.length() > 0 && !cyclic) {
      const double i = *stack.pop();
      for (double j = 0; j < n; j++) {
        if (!edge(programs[i], programs[j])) continue;
        if (j == s) {
          cyclic = true;
          if (i != s) via.push(programs[i]->id);
          break;
        }
        if (!visited[j]) {
          visited.set(j, true);
          stack.push(j);
        }
      }
    }
    if (cyclic && base::Json(start->trigger->p)["chain"].isUndefined()) {
      const auto how = via.length() > 0 ? base::cat(" through \"", via[0], "\"") : "";
      errors.push(base::cat("Program \"", start->id, "\": its hits trigger on-hit Daemons (proc ", start->proc,
                            ") and it is an on-hit Daemon itself, so it can trigger itself", how, " without end. ") +
                  "Give its trigger a finite \"chain\" count (0 = never re-enter within one causal chain) or set proc to 0");
    }
  }
  return errors;
}

}  // namespace cl::sim
