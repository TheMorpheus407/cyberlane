#include "client/shop/editorDefaults.h"

#include "client/shop/editorAmounts.h"
#include "client/shop/editorNumbers.h"
#include "client/shop/editorPaths.h"

namespace cl::client {

static base::RegExp KEY_PATTERN();
static base::Record<base::Json> START();
static base::Set<std::string> AREA_BLOCKS();
static base::Json placedStart(std::string blockId, std::string name, base::Ref<PlaceContext> ctx);

static base::RegExp KEY_PATTERN() {
  static thread_local const base::RegExp value("^[a-z0-9_]{1,24}$");
  return value;
}

/** Mirrors the compiler's domain check (validate.ts, readParam). */
bool validParam(sim::ParamSpec ps, base::Json v) {
  switch (CL_GET(ps, kind)) {
    case sim::ParamSpecTag::number: {
      const auto psNumber = ps.as<sim::ParamSpecNumber>();
      return isFiniteNumber(v) && v.asNumber() >= psNumber->min && v.asNumber() <= psNumber->max &&
             (!psNumber->integer.orElse(false) || base::floor(v.asNumber()) == v.asNumber());
    }
    case sim::ParamSpecTag::enum_:
      return v.isString() && ps.as<sim::ParamSpecEnum>()->values.indexOf(v.asString()) >= 0;
    case sim::ParamSpecTag::bool_:
      return v.isBool();
    case sim::ParamSpecTag::key:
      return v.isString() && KEY_PATTERN().test(v.asString());
    case sim::ParamSpecTag::set: {
      if (!v.isArray() || v.asArray().length() == 0) return false;
      const base::Array<std::string> seen;
      for (const auto& x : v.asArray()) {
        if (!x.isString() || ps.as<sim::ParamSpecSet>()->values.indexOf(x.asString()) < 0 || seen.indexOf(x.asString()) >= 0) return false;
        seen.push(x.asString());
      }
      return true;
    }
    case sim::ParamSpecTag::amount: {
      if (isFiniteNumber(v)) return v.asNumber() >= 0 && v.asNumber() <= ps.as<sim::ParamSpecAmount>()->max;
      if (!isObject(v)) return false;
      for (const auto& key : v.asObject().keys()) {
        const auto x = v[key];
        const auto part = AMOUNT_PARTS().find([&](base::Ref<AmountPart> p) { return p->key == key; });
        if (!part.has() || !isFiniteNumber(x) || x.asNumber() < 0 || x.asNumber() > amountCap(key)) return false;
      }
      return true;
    }
  }
}

/** A legal value for `ps` made from `v`: `v` itself if it is legal, a repaired copy (clamped, filtered), or undefined. */
base::Json fitParam(sim::ParamSpec ps, base::Json v) {
  if (validParam(ps, v)) return clone(v);
  switch (CL_GET(ps, kind)) {
    case sim::ParamSpecTag::number: {
      const auto psNumber = ps.as<sim::ParamSpecNumber>();
      return isFiniteNumber(v)
                 ? base::Json(clampNumber(base::make<NumberDomain>({.min = psNumber->min, .max = psNumber->max, .integer = psNumber->integer}),
                                          v.asNumber()))
                 : base::Json{};
    }
    case sim::ParamSpecTag::set: {
      if (!v.isArray()) return {};
      const auto out = ps.as<sim::ParamSpecSet>()->values.filter([&](std::string x) { return v.asArray().indexOf(x) >= 0; });
      return out.length() > 0 ? base::toJson(out) : base::Json{};
    }
    case sim::ParamSpecTag::amount: {
      if (!isFiniteNumber(v) && !isObject(v)) return {};
      const auto parts = amountParts(v);
      for (const auto& p : AMOUNT_PARTS()) parts.set(p->key, base::min(parts[p->key], amountCap(p->key)));
      return base::toJson(amountValue(parts));
    }
    default:
      return {};
  }
}

/** True if the compiler fills the parameter in when it is left out. */
bool hasDefault(sim::ParamSpec ps) {
  if (ps.is<sim::ParamSpecBool>()) return true;
  if (const auto psNumber = ps.tryAs<sim::ParamSpecNumber>()) return psNumber->def.has() || psNumber->optional == true;
  return !base::toJson(ps)["def"].isUndefined();
}

/**
 * Starting values of new blocks where the spec has no default or where the default alone would do nothing
 * (a damage block with 0 damage). Everything else starts at the spec's default or at sensibleNumber.
 */
static base::Record<base::Json> START() {
  static thread_local const base::Record<base::Json> value = {
      {"rch.time.seconds", 8},          {"act.channel.seconds", 2},   {"act.recast.window", 3},      {"del.line.range", 12},
      {"del.line.width", 1.2},          {"del.line.speed", 25},       {"del.target_enemy.range", 8}, {"del.target_ally.range", 8},
      {"del.line_area.range", 8},       {"del.line_area.width", 2},   {"del.cone.range", 6},         {"del.cone.angle", 60},
      {"del.circle.range", 10},         {"del.circle.radius", 2.5},   {"del.nova.radius", 4},        {"del.delay.seconds", 1},
      {"dmg.direct.amount", 60},        {"dmg.dot.amount", 20},       {"dmg.dot.seconds", 3},        {"dmg.execute.threshold", 0.1},
      {"def.heal.amount", 80},          {"def.shield.amount", 80},    {"def.shield.seconds", 3},     {"cc.slow.pct", 0.3},
      {"cc.slow.seconds", 1.5},         {"cc.stun.seconds", 1},       {"cc.root.seconds", 1},        {"cc.silence.seconds", 1.5},
      {"cc.airborne.seconds", 0.75},    {"cc.knockback.distance", 3}, {"cc.pull.distance", 5},       {"st.buff.amount", 20},
      {"st.debuff.amount", 20},         {"st.vulnerable.pct", 0.2},   {"st.vulnerable.seconds", 4},  {"vis.reveal.seconds", 3},
      {"mob.dash.distance", 6},         {"mob.blink.distance", 5},    {"mob.leap.distance", 6},      {"mob.haste.pct", 0.3},
      {"trg.periodic.seconds", 5},      {"stk.stack.key", "mark"},    {"cd.reduce.fill", 0.25},      {"cnd.hp.below", 0.3},
      {"cnd.time_in_state.seconds", 3}, {"wld.zone.radius", 3},       {"wld.trap.radius", 1.5},      {"rch.damage_taken.amount", 300},
      {"rch.distance.metres", 100},     {"rch.still.seconds", 3},     {"rch.cover.seconds", 3},
  };
  return value;
}

/** Damage of one hit on one target that a new damage block starts with. */
constexpr double SINGLE_HIT_DAMAGE = 60;
static base::Set<std::string> AREA_BLOCKS() {
  static thread_local const base::Set<std::string> value = {"del.nova", "del.cone", "del.circle", "del.line_area", "del.global", "wld.zone"};
  return value;
}

/**
 * The value a new block starts with where the place matters: damage below a zone, a channel's ticks or a repeating
 * timer is split over the runs (60 per cast in all), so that a zone does not deal sixty on every pulse; an area
 * starts a little lower than a single target; conditions and stacks look at "the unit hit" only where there is
 * one, else at the owner; a slow below a zone lasts a little longer than one pulse.
 */
static base::Json placedStart(std::string blockId, std::string name, base::Ref<PlaceContext> ctx) {
  const auto key = base::cat(blockId, ".", name);
  if (key == "dmg.direct.amount") {
    const double base_ = ctx->area ? 45 : SINGLE_HIT_DAMAGE;
    return base::max(5, base::round(base_ / base::max(1, ctx->runs)));
  }
  if (key == "cnd.hp.who" || key == "stk.stack.on") return ctx->hasUnit ? "target" : "self";
  return {};
}

/**
 * What the place at `parentPath`, slot `slot`, gives a new block (mirrors the compiler's walk, validate.ts): a unit,
 * the aim of the cast, and how often it runs per cast.
 */
base::Ref<PlaceContext> placeContext(base::Ref<sim::ProgramDef> def, std::string parentPath, std::string slot, Blocks blocks) {
  const auto steps = parsePath(parentPath).orElse({});
  base::Json node = isObject(base::toJson(def)) ? def->root : base::Json{};
  bool hasUnit = false;
  bool atCast = true;
  double runs = 1;
  bool area = false;
  const base::Array<std::string> chain;
  const auto enter = [&](base::Ref<PlainNode> n, std::string s) {
    const auto spec = blocks.get(n->block);
    chain.push(n->block);
    if (!spec.has() || !(*spec)->slots.has(s)) return;
    const auto ss = (*spec)->slots[s];
    hasUnit = ss->target == SlotTarget::unit ? true : ss->target == SlotTarget::none ? false : hasUnit;
    const Category cat = (*spec)->category;
    atCast = atCast && ss->target != SlotTarget::unit &&
             (cat == Category::root || cat == Category::recast || cat == Category::stage || cat == Category::condition || (*spec)->keepsAim == true);
    if (AREA_BLOCKS().has(n->block)) area = true;
    const auto num = [&](std::string k, double d) {
      if (n->get(k).orElse({}).isNumber()) return (*n)[k].asNumber();
      const auto param = (*spec)->params.get(k);
      const auto value = param.has() ? base::toJson(*param)["def"] : base::Json{};
      return value.isNullish() ? d : value.asNumber();
    };
    if (n->block == "wld.zone" && s == "effects") runs *= base::max(1, base::ceil(num("seconds", 3) / num("interval", 0.5)));
    if (n->block == "act.channel" && s == "onTick") runs *= base::max(1, base::floor(num("seconds", 2) / num("interval", 1)));
    if (n->block == "del.delay" && s == "then") runs *= base::max(1, num("repeat", 1));
  };
  for (const auto& st : steps) {
    if (!isNode(node)) break;
    enter(base::castJson<base::Ref<PlainNode>>(node), st->slot);
    const auto v = node[st->slot];
    node = st->index == base::none ? v : v.isArray() ? v.asArray().get(*st->index).orElse(base::Json{}) : base::Json{};
  }
  if (isNode(node)) enter(base::castJson<base::Ref<PlainNode>>(node), slot);
  return base::make<PlaceContext>({.hasUnit = hasUnit, .atCast = atCast, .runs = runs, .area = area, .chain = chain, .slot = slot});
}

/** Value a new block starts with for one parameter, or undefined to leave it out (an optional number). */
base::Json startValue(std::string blockId, std::string name, sim::ParamSpec ps, base::Opt<base::Ref<PlaceContext>> ctx) {
  if (ctx.has()) {
    const auto placed = placedStart(blockId, name, *ctx);
    if (!placed.isUndefined()) {
      const auto v = fitParam(ps, placed);
      if (!v.isUndefined()) return v;
    }
  }
  const auto start = START().get(base::cat(blockId, ".", name)).orElse({});
  if (!start.isUndefined()) {
    const auto v = fitParam(ps, start);
    if (!v.isUndefined()) return v;
  }
  switch (CL_GET(ps, kind)) {
    case sim::ParamSpecTag::number: {
      const auto psNumber = ps.as<sim::ParamSpecNumber>();
      if (psNumber->def.has()) return *psNumber->def;
      return psNumber->optional.orElse(false)
                 ? base::Json{}
                 : base::Json(sensibleNumber(base::make<NumberDomain>({.min = psNumber->min, .max = psNumber->max, .integer = psNumber->integer})));
    }
    case sim::ParamSpecTag::enum_: {
      const auto psEnum = ps.as<sim::ParamSpecEnum>();
      return psEnum->def.has() ? base::Json(*psEnum->def) : base::toJson(psEnum->values.get(0));
    }
    case sim::ParamSpecTag::bool_:
      return ps.as<sim::ParamSpecBool>()->def;
    case sim::ParamSpecTag::key:
      return ps.as<sim::ParamSpecKey>()->def.orElse("mark");
    case sim::ParamSpecTag::set: {
      const auto psSet = ps.as<sim::ParamSpecSet>();
      return psSet->def.has() ? base::toJson((*psSet->def).slice()) : base::JsonArray{base::toJson(psSet->values.get(0))};
    }
    case sim::ParamSpecTag::amount: {
      const auto psAmount = ps.as<sim::ParamSpecAmount>();
      return psAmount->def.has() ? *psAmount->def : sensibleNumber(base::make<NumberDomain>({.min = 0, .max = psAmount->max}));
    }
  }
}

/** Value the editor shows for a parameter that is not in the definition (what the compiler would use). */
base::Json shownDefault(std::string blockId, std::string name, sim::ParamSpec ps) {
  switch (CL_GET(ps, kind)) {
    case sim::ParamSpecTag::number: {
      const auto psNumber = ps.as<sim::ParamSpecNumber>();
      if (psNumber->def.has()) return *psNumber->def;
      const auto copy = base::make<sim::ParamSpecNumber>(*psNumber);
      copy->optional = false;
      return startValue(blockId, name, copy);
    }
    case sim::ParamSpecTag::amount:
      return ps.as<sim::ParamSpecAmount>()->def.orElse(0);
    case sim::ParamSpecTag::bool_:
      return ps.as<sim::ParamSpecBool>()->def;
    default: {
      const auto def = base::toJson(ps)["def"];
      return !def.isUndefined() ? clone(def) : base::Json{};
    }
  }
}

}  // namespace cl::client
