// Plain-language descriptions of Programs for tooltips, the shop catalog and the build editor: one summary
// sentence, the tree as nested lines, key figures, the damage type, what a cast aims at, and whether the Program
// takes its owner home. Every registered block has one small text template; parameters are read from the
// compiled Program (defaults filled in), numbers keep at most two decimals, and no block id reaches the text.
// Pure: no DOM, so tests and tools use it as the browser does.
#include "client/programs/describe.h"
#include "client/programs/focus.h"
#include "sim/programs/scaling.h"

namespace cl::client {

namespace {
using Line = ProgramDescriptionLines;
using Fact = ProgramDescriptionFacts;
struct Cost;
struct DamagePartsResult;
struct Group;
struct Part;
struct Lead;
CL_ENUM_DECLARED(JoinListConj);
CL_ENUM_DECLARED(UnitNounSide);
}  // namespace

static std::string pct(double share);
static std::string sec(double v);
static std::string metres(double v);
static double num(base::Ref<sim::CNode> n, std::string key);
static std::string str(base::Ref<sim::CNode> n, std::string key);
static base::Array<std::string> list(base::Ref<sim::CNode> n, std::string key);
static bool given(base::Ref<sim::CNode> n, std::string key);
static bool nonDefault(base::Ref<sim::CNode> n, std::string key);
static base::Array<std::string> defaultSet(base::Ref<sim::CNode> n, std::string key);
static bool sameSet(base::Array<std::string> a, base::Array<std::string> b);
static std::string humanise(std::string key);
static std::string word(base::Record<std::string> map, std::string key);
static std::string joinList(base::Array<std::string> items, JoinListConj conj);
static std::string cap(std::string s);
static std::string lower(std::string s);
static std::string plural(double k, std::string one, std::string many);
static std::string ordinal(double k);
static base::Ref<sim::Amount> amountOf(base::Ref<sim::CNode> n, std::string key = "amount");
static base::Array<std::string> scaling(base::Ref<sim::Amount> a);
static std::string pctPart(base::Ref<sim::CNode> n);
static base::Ref<DamagePartsResult> damageParts(base::Ref<sim::CNode> n);
static std::string typeName(base::Ref<sim::CNode> n);
static std::string capNote(base::Ref<sim::CNode> n, bool perSecond);
static std::string damageLine(base::Ref<sim::CNode> n);
static std::string costText(base::Ref<Cost> c);
static std::string slotName(base::Ref<sim::CNode> n);
static bool held(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static bool onOwner(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static bool aroundOwner(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static bool drawback(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static bool inZone(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static base::Array<double> visibleKids(base::Ref<sim::CNode> n);
static std::string whoPhrase(base::Ref<sim::CNode> n);
static std::string withWho(std::string head, base::Ref<sim::CNode> n);
static std::string unitNoun(base::Ref<sim::CNode> n, UnitNounSide side);
static std::string speedNote(base::Ref<sim::CNode> n);
static std::string hitText(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static std::string conditionText(base::Ref<sim::CNode> n);
static std::string attackTriggerText(base::Ref<sim::CNode> n);
static std::string damageTakenTriggerText(base::Ref<sim::CNode> n);
static std::string triggerText(base::Ref<sim::CNode> n);
static std::string delayLabel(base::Ref<sim::CNode> n);
static std::string rechargeClasses(base::Ref<sim::CNode> n);
static std::string genericText(base::Ref<sim::CNode> n);
static base::Array<base::Ref<Group>> slotGroups(base::Ref<sim::CNode> n, base::Record<base::Null<std::string>> labels);
static base::Ref<Part> partOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static void render(base::Ref<sim::CompiledProgram> prog, double idx, double depth, base::Null<std::string> prefix, base::Array<base::Ref<Line>> out);
static std::string baseForm(std::string phrase);
static std::string deliveryVerb(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static std::string effectVerb(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static void collect(base::Ref<sim::CompiledProgram> prog, base::Array<double> ids, base::Array<std::string> out);
static void push(base::Array<std::string> out, std::string phrase);
static std::string joinVerbs(base::Array<std::string> verbs, bool base_ = false);
static void verbsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, base::Array<std::string> out);
static base::Null<base::Ref<Lead>> leadOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static std::string castClause(base::Ref<sim::CompiledProgram> prog, base::Array<double> ids);
static std::string summaryOf(base::Ref<sim::CompiledProgram> prog);
static std::string damageFact(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n);
static std::string controlFact(base::Ref<sim::CNode> n);
static std::string rangeFact(base::Ref<sim::CompiledProgram> prog);
static std::string distinct(base::Array<std::string> items, double most);
static base::Array<base::Ref<Fact>> factsOf(base::Ref<sim::CompiledProgram> prog);
static base::Array<std::string> CAST_ORDINAL();
static base::Record<std::string> TYPE_NAME();
static base::Record<std::string> STAT_NAME();
static base::Record<std::string> CLASS_PLURAL();
static base::Record<std::string> CLASS_ONE();
static base::Record<std::string> RECHARGE_CLASS();
static base::Record<std::string> PCT_OF();
static base::Array<std::string> REACHING();
static base::Array<std::string> HIDDEN_SLOTS();
static base::Record<std::string> SOURCE_NAME();

namespace {
struct Cost {
  double integrity;
  double bandwidth;
  double energy;
  double credits;
};
CL_FIELDS(Cost, integrity, bandwidth, energy, credits);
}  // namespace

// ---- numbers and words ------------------------------------------------------------------------------------------

/** A number with at most two decimals, trailing zeros dropped. Never "NaN". */
std::string fmt(double v) {
  if (!base::isFinite(v)) return "0";
  const auto r = base::round(v * 100) / 100;
  return r == 0 ? "0" : base::str(r);
}

static std::string pct(double share) {
  return base::cat(fmt(share * 100), "%");
}
static std::string sec(double v) {
  return base::cat(fmt(v), " s");
}
static std::string metres(double v) {
  return base::cat(fmt(v), " m");
}

static double num(base::Ref<sim::CNode> n, std::string key) {
  const auto v = n->p.get(key).orElse(base::Json{});
  return v.isNumber() && base::isFinite(v.asNumber()) ? v.asNumber() : 0;
}

static std::string str(base::Ref<sim::CNode> n, std::string key) {
  const auto v = n->p.get(key).orElse(base::Json{});
  return v.isString() ? v.asString() : "";
}

static base::Array<std::string> list(base::Ref<sim::CNode> n, std::string key) {
  const auto v = n->p.get(key).orElse(base::Json{});
  return v.isArray() ? v.asArray().filter([&](base::Json x) { return x.isString(); }).map([&](base::Json x) { return x.asString(); })
                     : base::Array<std::string>{};
}

static bool given(base::Ref<sim::CNode> n, std::string key) {
  return n->p.get(key).orElse(base::Json{}).isNumber();
}

/** True if the parameter differs from the block's default, so that defaults stay out of the text. */
static bool nonDefault(base::Ref<sim::CNode> n, std::string key) {
  const auto s = n->spec->params.get(key);
  if (!s.has()) return true;
  const auto def = base::toJson(*s)["def"];
  return def.isUndefined() || n->p.get(key).orElse(base::Json{}) != def;
}

static base::Array<std::string> defaultSet(base::Ref<sim::CNode> n, std::string key) {
  const auto s = n->spec->params.get(key);
  if (s.has()) {
    if (const auto set = s->tryAs<sim::ParamSpecSet>()) return set->def.orElse({});
  }
  return {};
}

static bool sameSet(base::Array<std::string> a, base::Array<std::string> b) {
  return a.length() == b.length() && a.every([&](std::string x) { return b.indexOf(x) >= 0; });
}

/** "inCover" -> "in cover", "my_mark" -> "my mark". */
static std::string humanise(std::string key) {
  return base::toLowerCase(base::RegExp("([a-z0-9])([A-Z])", "g").replace(base::RegExp("_", "g").replace(key, " "), "$1 $2"));
}

static std::string word(base::Record<std::string> map, std::string key) {
  const auto value = map.get(key);
  return value.has() ? *value : humanise(key);
}

namespace {
CL_ENUM(JoinListConj, and_, or_);
}

static std::string joinList(base::Array<std::string> items, JoinListConj conj) {
  if (items.length() <= 1) return items.get(0).orElse("");
  return base::cat(items.slice(0, -1).join(", "), " ", base::str(conj), " ", items[items.length() - 1]);
}

static std::string cap(std::string s) {
  return base::length(s) > 0 ? base::toUpperCase(base::charAt(s, 0)) + base::slice(s, 1) : s;
}

static std::string lower(std::string s) {
  return base::length(s) > 0 ? base::toLowerCase(base::charAt(s, 0)) + base::slice(s, 1) : s;
}

static std::string plural(double k, std::string one, std::string many) {
  return base::cat(fmt(k), " ", k == 1 ? one : many);
}

static std::string ordinal(double k) {
  const auto t = base::mod(k, 100);
  const auto tail = t >= 11 && t <= 13 ? "th" : base::mod(k, 10) == 1 ? "st" : base::mod(k, 10) == 2 ? "nd" : base::mod(k, 10) == 3 ? "rd" : "th";
  return base::cat(k, tail);
}

static base::Array<std::string> CAST_ORDINAL() {
  static thread_local const base::Array<std::string> value = {"", "First", "Second", "Third", "Fourth", "Fifth"};
  return value;
}
static base::Record<std::string> TYPE_NAME() {
  static thread_local const base::Record<std::string> value = {{"tech", "Tech"}, {"kinetic", "Kinetic"}, {"override", "Override"}};
  return value;
}
static base::Record<std::string> STAT_NAME() {
  static thread_local const base::Record<std::string> value = {
      {"weaponPower", "Weapon Power"}, {"compute", "Compute"},    {"plating", "Plating"},
      {"firewall", "Firewall"},        {"fireRate", "Fire Rate"}, {"regen", "regeneration"},
  };
  return value;
}
static base::Record<std::string> CLASS_PLURAL() {
  static thread_local const base::Record<std::string> value = {
      {"operative", "Operatives"}, {"drone", "Drones"}, {"neutral", "neutrals"}, {"structure", "structures"}};
  return value;
}
static base::Record<std::string> CLASS_ONE() {
  static thread_local const base::Record<std::string> value = {
      {"operative", "Operative"}, {"drone", "Drone"}, {"neutral", "neutral"}, {"structure", "structure"}};
  return value;
}
static base::Record<std::string> RECHARGE_CLASS() {
  static thread_local const base::Record<std::string> value = {
      {"enemyOperative", "enemy Operatives"},
      {"enemyDrone", "enemy Drones"},
      {"ownDrone", "own Drones"},
      {"neutral", "neutrals"},
      {"summon", "summons"},
  };
  return value;
}
static base::Record<std::string> PCT_OF() {
  static thread_local const base::Record<std::string> value = {{"max", "max"}, {"current", "current"}, {"missing", "missing"}};
  return value;
}
/** Deliveries that carry their children away from the owner: areas below them are not the Program's own area. */
static base::Array<std::string> REACHING() {
  static thread_local const base::Array<std::string> value = {"del.line",        "del.line_area", "del.cone",   "del.target_enemy",
                                                              "del.target_ally", "del.attack",    "del.global", "trg.on_attack_hit"};
  return value;
}
/** Slots that are parts of the activation or of a shot (facts and heads), not things that happen. */
static base::Array<std::string> HIDDEN_SLOTS() {
  static thread_local const base::Array<std::string> value = {"charges", "cost", "upkeep", "hit", "sources"};
  return value;
}

// ---- amounts ----------------------------------------------------------------------------------------------------

static base::Ref<sim::Amount> amountOf(base::Ref<sim::CNode> n, std::string key) {
  const auto a = sim::emptyAmount();
  const base::Json v = n->p.get(key).orElse(base::Json{});
  if (v.isNumber() && base::isFinite(v.asNumber()))
    a->flat = v.asNumber();
  else if (v.typeOf() == "object" && !v.isNull()) {
    const auto src = v;
    const auto out = a;
    for (const auto& k : base::toJson(out).asObject().keys()) {
      const auto x = src.isObject() ? src[k] : base::Json{};
      if (x.isNumber() && base::isFinite(x.asNumber())) base::setField(out, k, x.asNumber());
    }
  }
  return a;
}

static base::Array<std::string> scaling(base::Ref<sim::Amount> a) {
  const base::Array<std::string> out{};
  if (a->weaponPower > 0) out.push(base::cat(fmt(a->weaponPower), " x Weapon Power"));
  if (a->compute > 0) out.push(base::cat(fmt(a->compute), " x Compute"));
  if (a->maxIntegrity > 0) out.push(base::cat(pct(a->maxIntegrity), " of max Integrity"));
  if (a->plating > 0) out.push(base::cat(fmt(a->plating), " x Plating"));
  if (a->firewall > 0) out.push(base::cat(fmt(a->firewall), " x Firewall"));
  for (const auto& s : sim::BODY_SCALE_STATS()) {
    if (s->classic) continue;
    const auto v = base::field<double>(a, base::str(s->key));
    if (v <= 0) continue;
    if (s->dim == sim::StatDimension::points)
      out.push(base::cat(pct(v), " of ", s->label));
    else
      out.push(base::cat(fmt(v), " per ", s->unit, " ", s->label));
  }
  if (a->perStack > 0) out.push(base::cat(fmt(a->perStack), " per stack"));
  if (a->perMetre > 0) out.push(base::cat(fmt(a->perMetre), " per metre travelled"));
  return out;
}

/** "70 (+0.6 x Compute, +0.12 x Weapon Power)"; without a flat part "1.3 x Weapon Power"; nothing at all "0". */
std::string amountText(base::Ref<sim::Amount> a) {
  const auto parts = scaling(a);
  if (a->flat > 0) return parts.length() > 0 ? base::cat(fmt(a->flat), " (+", parts.join(", +"), ")") : fmt(a->flat);
  return parts.length() > 0 ? parts.join(" + ") : "0";
}

static std::string pctPart(base::Ref<sim::CNode> n) {
  const auto of = str(n, "pctOf");
  if (of == "" || of == "none" || num(n, "pct") <= 0) return "";
  return base::cat(pct(num(n, "pct")), " of the target's ", word(PCT_OF(), of), " Integrity");
}

namespace {
struct DamagePartsResult {
  std::string lead;
  std::string tail;
  bool flat;
};
CL_FIELDS(DamagePartsResult, lead, tail, flat);
}  // namespace

/** Damage split into a leading figure and a parenthesised tail; `flat` tells which of the two shapes it has. */
static base::Ref<DamagePartsResult> damageParts(base::Ref<sim::CNode> n) {
  const auto a = amountOf(n);
  const auto parts = scaling(a);
  const auto share = pctPart(n);
  if (!share.empty()) parts.push(share);
  if (a->flat > 0)
    return base::make<DamagePartsResult>(
        {.lead = fmt(a->flat), .tail = parts.length() > 0 ? base::cat(" (+", parts.join(", +"), ")") : "", .flat = true});
  return base::make<DamagePartsResult>({.lead = parts.length() > 0 ? parts.join(" + ") : "0", .tail = "", .flat = parts.length() == 0});
}

static std::string typeName(base::Ref<sim::CNode> n) {
  const auto type = str(n, "type");
  return word(TYPE_NAME(), type.empty() ? "tech" : type);
}

/** The cap of a percentage part against anything but Operatives, or "" without a percentage part. */
static std::string capNote(base::Ref<sim::CNode> n, bool perSecond) {
  if (pctPart(n).empty()) return "";
  return base::cat("at most ", fmt(num(n, "pctCap")), perSecond ? " per second" : "", " on non-Operatives");
}

static std::string damageLine(base::Ref<sim::CNode> n) {
  const auto t = typeName(n);
  const auto d = damageParts(n);
  if (n->block == "dmg.dot") {
    const auto every = nonDefault(n, "interval") ? base::cat(", a pulse every ", sec(num(n, "interval"))) : "";
    const auto core = d->flat ? base::cat(d->lead, " ", t, " damage", d->tail, " per second") : base::cat(d->lead, " per second as ", t, " damage");
    const auto limit = capNote(n, true);
    return base::cat(core, " for ", sec(num(n, "seconds")), every, !limit.empty() ? base::cat(" (", limit, ")") : "");
  }
  const auto limit = capNote(n, false);
  if (d->flat && !d->tail.empty() && !limit.empty()) return base::cat(d->lead, " ", t, " damage", base::slice(d->tail, 0, -1), ", ", limit, ")");
  return (d->flat ? base::cat(d->lead, " ", t, " damage", d->tail) : base::cat(d->lead, " as ", t, " damage")) +
         (!limit.empty() ? base::cat(" (", limit, ")") : "");
}

static std::string costText(base::Ref<Cost> c) {
  const base::Array<std::string> parts{};
  if (c->bandwidth > 0) parts.push(base::cat(fmt(c->bandwidth), " Bandwidth"));
  if (c->energy > 0) parts.push(base::cat(fmt(c->energy), " Energy"));
  if (c->integrity > 0) parts.push(base::cat(fmt(c->integrity), " Integrity"));
  if (c->credits > 0) parts.push(base::cat(fmt(c->credits), " Credits per use"));
  return parts.join(", ");
}

// ---- context in the tree ----------------------------------------------------------------------------------------

static std::string slotName(base::Ref<sim::CNode> n) {
  const auto i = base::indexOf(n->slot, "[");
  return i < 0 ? n->slot : base::slice(n->slot, 0, i);
}

/** In the always-on part of a passive or a toggle (and not inside a zone there): what it gives has no end. */
static bool held(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  auto cur = n;
  while (cur->parent >= 0) {
    const auto parent = prog->nodes[cur->parent];
    if (parent->block == "wld.zone") return false;
    if (parent->parent < 0) return slotName(cur) == "standing" || slotName(cur) == "while";
    cur = parent;
  }
  return false;
}

/** Nothing carries the node away from the owner: a helpful effect here lands on the owner. */
static bool onOwner(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto c = carrierOf(prog, n);
  return !c || c->spec->category == sim::Category::root || c->block == "trg.periodic" || c->block == "del.self";
}

/** The node runs at the owner's place: at cast level, on a periodic trigger, or on the owner itself. */
static bool aroundOwner(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  return n->atCast || onOwner(prog, n);
}

/** A hostile effect the owner puts on itself by choice (a drawback inside del.self). */
static bool drawback(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  if (n->spec->hostile != true) return false;
  const auto c = carrierOf(prog, n);
  return c && c->block == "del.self";
}

static bool inZone(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto c = carrierOf(prog, n);
  return c && c->block == "wld.zone";
}

static base::Array<double> visibleKids(base::Ref<sim::CNode> n) {
  const base::Array<double> out{};
  for (const auto& slot : n->kids.keys())
    if (HIDDEN_SLOTS().indexOf(slot) < 0)
      for (const auto& k : n->kids[slot]) out.push(k);
  return out;
}

static std::string whoPhrase(base::Ref<sim::CNode> n) {
  const auto side = [&] {
    const auto value = str(n, "side");
    return value.empty() ? "enemy" : value;
  }();
  const auto affects = list(n, "affects");
  if (side == "enemy" && sameSet(affects, defaultSet(n, "affects"))) return "";
  const std::string sideWord = side == "ally" ? "allied" : side == "any" ? "enemy and allied" : "enemy";
  return base::cat("affects ", sideWord, " ", joinList(affects.map([&](std::string c) { return word(CLASS_PLURAL(), c); }), JoinListConj::and_));
}

static std::string withWho(std::string head, base::Ref<sim::CNode> n) {
  const auto w = whoPhrase(n);
  return !w.empty() ? base::cat(head, ", ", w) : head;
}

namespace {
CL_ENUM(UnitNounSide, enemy, allied);
}

/** "an enemy", "an enemy Operative", "an ally", "an allied Operative or Drone". */
static std::string unitNoun(base::Ref<sim::CNode> n, UnitNounSide side) {
  const auto affects = list(n, "affects");
  if (sameSet(affects, defaultSet(n, "affects"))) return side == UnitNounSide::enemy ? "an enemy" : "an ally";
  return base::cat("an ", base::str(side), " ", joinList(affects.map([&](std::string c) { return word(CLASS_ONE(), c); }), JoinListConj::or_));
}

static std::string speedNote(base::Ref<sim::CNode> n) {
  return nonDefault(n, "speed") ? base::cat(" at ", fmt(num(n, "speed")), " m/s") : "";
}

static std::string hitText(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto k = n->kids.get("hit").orElse({});
  if (k.length() == 0) return "";
  const auto h = prog->nodes[k[0]];
  if (h->block == "hit.pierce") {
    const auto f = num(h, "falloff");
    return base::cat("pierces up to ", plural(num(h, "max"), "unit", "units"), f < 1 ? base::cat(" (-", pct(1 - f), " per unit)") : "");
  }
  if (h->block == "hit.return") {
    const auto f = num(h, "factor");
    return base::cat("returns to you, hitting up to ", plural(num(h, "max"), "unit", "units"), " each way",
                     f != 1 ? base::cat(" (x", fmt(f), " on the way back)") : "");
  }
  return "";
}

static std::string conditionText(base::Ref<sim::CNode> n) {
  if (n->block == "cnd.hp") {
    const auto bound = given(n, "below") ? base::cat("at or below ", pct(num(n, "below"))) : base::cat("at or above ", pct(num(n, "above")));
    return str(n, "who") == "self" ? base::cat("you are ", bound, " Integrity") : base::cat("the target is ", bound, " Integrity");
  }
  const auto s = sec(num(n, "seconds"));
  const auto state = str(n, "state");
  if (state == "undamaged") return base::cat("you have taken no damage for ", s);
  if (state == "still") return base::cat("you have stood still for ", s);
  if (state == "inCover") return base::cat("you have been in cover for ", s);
  return base::cat("you have been ", humanise(state), " for ", s);
}

static std::string attackTriggerText(base::Ref<sim::CNode> n) {
  const auto every = num(n, "every");
  const auto lead = every > 1 ? base::cat("Every ", ordinal(every), " basic attack hit") : "Every basic attack hit";
  const auto affects = list(n, "affects");
  const auto on = sameSet(affects, defaultSet(n, "affects"))
                      ? ""
                      : base::cat(" on ", joinList(affects.map([&](std::string c) { return word(CLASS_PLURAL(), c); }), JoinListConj::or_));
  const auto chain = given(n, "chain") ? base::cat(" (fires again within one chain at most ", plural(num(n, "chain"), "time", "times"), ")") : "";
  return lead + on + chain;
}

static base::Record<std::string> SOURCE_NAME() {
  static thread_local const base::Record<std::string> value = {
      {"basicAttack", "basic attacks"}, {"program", "Programs"}, {"daemon", "Daemons"},
      {"dot", "damage over time"},      {"drone", "Drones"},     {"neutral", "neutrals"},
  };
  return value;
}

static std::string damageTakenTriggerText(base::Ref<sim::CNode> n) {
  const auto sources = joinList(list(n, "sources").map([&](std::string s) { return word(SOURCE_NAME(), s); }), JoinListConj::or_);
  return base::cat("When hit by ", sources);
}

static std::string triggerText(base::Ref<sim::CNode> n) {
  if (n->block == "trg.periodic") return base::cat("Every ", sec(num(n, "seconds")));
  if (n->block == "trg.on_damage_taken") return damageTakenTriggerText(n);
  return attackTriggerText(n);
}

static std::string delayLabel(base::Ref<sim::CNode> n) {
  const auto r = num(n, "repeat");
  if (r <= 0) return "Never (set to 0 runs)";
  if (r == 1) return base::cat("After ", sec(num(n, "seconds")));
  return base::cat("After ", sec(num(n, "seconds")), ", then every ", sec(num(n, "interval")), ", ", fmt(r), " times in total");
}

// ---- recharge ---------------------------------------------------------------------------------------------------

static std::string rechargeClasses(base::Ref<sim::CNode> n) {
  return joinList(list(n, "classes").map([&](std::string c) { return word(RECHARGE_CLASS(), c); }), JoinListConj::or_);
}

/** What one recharge source needs per charge: "5 s", "3 hits on enemy Drones", "1 takedown". */
std::string sourceText(base::Ref<sim::CNode> n) {
  const auto count = num(n, "count");
  if (n->block == "rch.time") {
    return sec(num(n, "seconds"));
  } else if (n->block == "rch.hit") {
    const auto w = str(n, "with");
    const std::string what = w == "attack" ? "basic attack hit" : w == "program" ? "Program hit" : "hit";
    return base::cat(plural(count, what, what + "s"), " on ", rechargeClasses(n));
  } else if (n->block == "rch.last_hit") {
    return base::cat(plural(count, "killing blow", "killing blows"), " on ", rechargeClasses(n));
  } else if (n->block == "rch.takedown") {
    return plural(count, "takedown", "takedowns");
  } else if (n->block == "rch.damage_taken") {
    return base::cat(fmt(num(n, "amount")), " damage taken from ", rechargeClasses(n));
  } else if (n->block == "rch.distance") {
    return base::cat(metres(num(n, "metres")), " walked");
  } else if (n->block == "rch.still") {
    return base::cat(sec(num(n, "seconds")), " standing still");
  } else if (n->block == "rch.cover") {
    return base::cat(sec(num(n, "seconds")), " in cover");
  } else if (n->block == "rch.catch") {
    return plural(count, "catch of the returning shot", "catches of the returning shot");
  } else {
    return genericText(n);
  }
}

/** "1 charge, recharges every 5 s", "3 charges, one more after 3 hits on enemy Drones"; "" without charges. */
std::string chargesSentence(base::Ref<sim::CompiledProgram> prog) {
  if (prog->maxCharges <= 0) return "";
  const auto src = prog->sources.map(
      [&](base::Ref<sim::CNode> s) { return (s->block == "rch.time" ? base::cat("every ", sourceText(s)) : base::cat("after ", sourceText(s))); });
  const auto head = plural(prog->maxCharges, "charge", "charges");
  if (src.length() == 0) return head;
  return base::cat(head, ", ", prog->maxCharges > 1 ? "one more" : "recharges", " ", joinList(src, JoinListConj::or_));
}

/** Text for a block without a template of its own: its name and its numeric parameters with units. */
static std::string genericText(base::Ref<sim::CNode> n) {
  const base::Array<std::string> bits{};
  for (const auto& key : n->spec->params.keys()) {
    const auto s = n->spec->params[key];
    const auto v = n->p.get(key).orElse(base::Json{});
    if (const auto number = s.tryAs<sim::ParamSpecNumber>(); number && v.isNumber())
      bits.push(base::cat(fmt(v.asNumber()), !number->unit.empty() ? " " + number->unit : ""));
  }
  const auto name = cap(humanise(base::slice(n->block, base::indexOf(n->block, ".") + 1)));
  return bits.length() > 0 ? base::cat(name, ": ", bits.join(", ")) : name;
}

// ---- lines ------------------------------------------------------------------------------------------------------

namespace {
struct Group {
  base::Null<std::string> label;
  base::Array<double> kids;
};
CL_FIELDS(Group, label, kids);
}  // namespace

namespace {
struct Part {
  base::Null<std::string> head;
  base::Array<base::Ref<Group>> groups;
};
CL_FIELDS(Part, head, groups);
}  // namespace

/** The visible slots of a node as groups: first those named in `labels` (in that order), then the rest. */
static base::Array<base::Ref<Group>> slotGroups(base::Ref<sim::CNode> n, base::Record<base::Null<std::string>> labels) {
  const auto order = labels.keys().filter([&](std::string s) { return n->kids.has(s); });
  for (const auto& s : n->kids.keys())
    if (order.indexOf(s) < 0 && HIDDEN_SLOTS().indexOf(s) < 0) order.push(s);
  const base::Array<base::Ref<Group>> out{};
  for (const auto& s : order) {
    const auto kids = n->kids[s];
    if (kids.length() > 0) out.push(base::make<Group>({.label = labels.get(s).orElse(base::none), .kids = kids}));
  }
  return out;
}

/** The template of one block: a head line (or none for pure containers) and labelled groups of children. */
static base::Ref<Part> partOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto p = [&](base::Null<std::string> head, base::Record<base::Null<std::string>> labels = {}) {
    return base::make<Part>({.head = head, .groups = slotGroups(n, labels)});
  };
  const auto secs = sec(num(n, "seconds"));
  const auto dist = metres(num(n, "distance"));
  if (n->block == "act.active") {
    return p(base::none, {{"do", base::none}, {"recast", base::none}});
  } else if (n->block == "act.passive") {
    return p(base::none, {{"standing", "Always on"}, {"trigger", base::none}});
  } else if (n->block == "act.channel") {
    return p(
        base::cat("Channels for ", secs, ", standing still", n->p.get("breaksOnDamage").orElse(base::Json{}) == true ? "; damage breaks it" : ""),
        {
            {"onStart", "At the start"},
            {"onTick", base::cat("Every ", sec(num(n, "interval")))},
            {"onComplete", "When complete"},
        });
  } else if (n->block == "act.toggle") {
    return p(base::none, {{"while", "While on"}});
  } else if (n->block == "act.recast") {
    const auto stages = n->kids.get("stages").orElse({});
    const auto window = sec(num(n, "window"));
    const auto label = [&](double i) {
      const auto word = CAST_ORDINAL().get(i + 2);
      return base::cat(word.has() ? *word : cap(ordinal(i + 2)), " cast (within ", window, ")");
    };
    return base::make<Part>(
        {.head = base::none, .groups = stages.map([&](double k, double i) { return base::make<Group>({.label = label(i), .kids = {k}}); })});
  } else if (n->block == "act.stage") {
    return p(base::none, {{"do", base::none}});
  } else if (n->block == "del.self") {
    return p(base::none, {{"effects", "On yourself"}});
  } else if (n->block == "del.target_enemy") {
    const auto homing = num(n, "speed") > 0 ? base::cat(", homing shot at ", fmt(num(n, "speed")), " m/s") : "";
    return p(base::cat("Targets ", unitNoun(n, UnitNounSide::enemy), " within ", metres(num(n, "range")), homing), {{"effects", base::none}});
  } else if (n->block == "del.target_ally") {
    const auto self = n->p.get("includeSelf").orElse(base::Json{}) != false;
    const auto noun = self ? unitNoun(n, UnitNounSide::allied) : base::RegExp("^an ").replace(unitNoun(n, UnitNounSide::allied), "another ");
    return p(base::cat("Targets ", noun, " within ", metres(num(n, "range")), self ? " (or yourself)" : ""), {{"effects", base::none}});
  } else if (n->block == "del.line") {
    const base::Array<std::string> bits = {metres(num(n, "range")), base::cat(metres(num(n, "width")), " wide"),
                                           base::cat(fmt(num(n, "speed")), " m/s")};
    const auto hit = hitText(prog, n);
    if (!hit.empty()) bits.push(hit);
    const auto who = whoPhrase(n);
    if (!who.empty()) bits.push(who);
    return p(base::cat("Skillshot line: ", bits.join(", ")), {{"onHit", "On hit"}, {"onEnd", "Where it ends"}});
  } else if (n->block == "del.line_area") {
    return p(withWho(base::cat("Instant line of ", metres(num(n, "range")), ", ", metres(num(n, "width")), " wide"), n), {{"effects", base::none}});
  } else if (n->block == "del.cone") {
    return p(withWho(base::cat("Cone of ", metres(num(n, "range")), ", ", fmt(num(n, "angle")), " degrees wide"), n), {{"effects", base::none}});
  } else if (n->block == "del.circle") {
    const std::string nested = n->hasUnit ? "around the unit hit" : "around that point";
    const std::string where = !n->atCast ? nested : num(n, "range") > 0 ? base::cat("at a point within ", metres(num(n, "range"))) : "around you";
    const auto when = num(n, "delay") > 0 ? base::cat(", lands after ", sec(num(n, "delay"))) : "";
    return p(withWho(base::cat("Circle of ", metres(num(n, "radius")), " radius ", where, when), n),
             {{"effects", base::none}, {"atPoint", "At the centre"}});
  } else if (n->block == "del.nova") {
    const auto own = aroundOwner(prog, n);
    const std::string where = own ? "around you" : n->hasUnit ? "around the unit hit" : "around that point";
    return p(withWho(base::cat(own ? "Area" : "Burst", " of ", metres(num(n, "radius")), " radius ", where), n), {{"effects", base::none}});
  } else if (n->block == "del.attack") {
    const auto k = num(n, "count");
    const auto window = sec(num(n, "window"));
    const auto head = k > 1 ? base::cat("Empowers the next ", fmt(k), " basic attacks within ", window)
                            : base::cat("Empowers the next basic attack within ", window);
    return p(withWho(head, n), {{"onHit", "On hit"}});
  } else if (n->block == "del.delay") {
    return p(base::none, {{"then", delayLabel(n)}});
  } else if (n->block == "del.global") {
    const auto side = str(n, "side");
    const std::string sideWord = side == "ally" ? "allied " : side == "any" ? "" : "enemy ";
    const auto who = joinList(list(n, "affects").map([&](std::string c) { return word(CLASS_ONE(), c); }), JoinListConj::and_);
    return p(base::cat("Reaches every ", sideWord, who, " on the map",
                       n->p.get("requiresVision").orElse(base::Json{}) == true ? " that your team sees" : ""),
             {{"effects", base::none}});
  } else if (n->block == "del.split") {
    const auto count = num(n, "count");
    const auto head = base::cat("Splits to up to ", plural(count, "other enemy", "other enemies"), " within ", metres(num(n, "spread")), " at ",
                                pct(num(n, "share")), " strength");
    return p(withWho(head, n), {{"effects", base::none}});
  } else if (n->block == "del.chain") {
    const auto jumps = num(n, "jumps");
    const auto fall = num(n, "falloff");
    const auto fade = fall < 1 ? base::cat(" (-", pct(1 - fall), " per jump)") : "";
    const auto head = base::cat("Chains up to ", plural(jumps, "time", "times"), " within ", metres(num(n, "jumpRange")), fade);
    return p(withWho(head, n), {{"effects", base::none}});
  } else if (n->block == "dmg.direct" || n->block == "dmg.dot") {
    return p(damageLine(n));
  } else if (n->block == "dmg.execute") {
    return p(base::cat("Kills the target at or below ", pct(num(n, "threshold")), " of its max Integrity"));
  } else if (n->block == "cc.slow") {
    return p(base::cat("Slow ", pct(num(n, "pct")), held(prog, n) ? "" : base::cat(" for ", secs)));
  } else if (n->block == "cc.stun") {
    const auto grow =
        num(n, "perMetre") > 0 ? base::cat(" (+", fmt(num(n, "perMetre")), " s per metre travelled, up to ", sec(num(n, "maxSeconds")), ")") : "";
    return p(base::cat("Stun for ", secs, grow));
  } else if (n->block == "cc.root") {
    return p(base::cat("Root for ", secs));
  } else if (n->block == "cc.silence") {
    return p(base::cat("Silence for ", secs, ": no Program casts"));
  } else if (n->block == "cc.airborne") {
    return p(base::cat("Knock-up for ", secs));
  } else if (n->block == "cc.knockback") {
    return p(base::cat("Knocks back ", dist, speedNote(n)));
  } else if (n->block == "cc.pull") {
    const auto c = carrierOf(prog, n);
    const auto centre = c != base::none && (c->block == "del.circle" || c->block == "del.nova" || c->block == "wld.zone");
    const std::string to = str(n, "to") == "origin" ? (centre ? "toward the centre" : "toward where the hit came from") : "toward you";
    const auto gap = nonDefault(n, "gap") ? base::cat(", stopping ", metres(num(n, "gap")), " short") : "";
    return p(base::cat("Pulls up to ", dist, " ", to, speedNote(n), gap));
  } else if (n->block == "def.heal") {
    return p(base::cat("Heals ", amountText(amountOf(n)), num(n, "seconds") > 0 ? base::cat(" over ", secs) : ""));
  } else if (n->block == "def.shield") {
    return p(base::cat("Shield of ", amountText(amountOf(n)), " for ", secs));
  } else if (n->block == "def.lifesteal") {
    const auto sources = joinList(list(n, "sources").map([&](std::string s) { return word(SOURCE_NAME(), s); }), JoinListConj::and_);
    return p(base::cat("Heals for ", pct(num(n, "pct")), " of damage dealt by ", sources, held(prog, n) ? "" : base::cat(" for ", secs)));
  } else if (n->block == "st.buff" || n->block == "st.debuff") {
    const std::string sign = n->block == "st.buff" ? "+" : "-";
    const auto stat = str(n, "stat");
    const std::string what = stat == "regen" ? "Integrity regeneration per second" : word(STAT_NAME(), stat);
    const auto base_ = num(n, "amount");
    const auto perStack = num(n, "perStack");
    const auto mag = base_ > 0 && perStack > 0 ? base::cat(fmt(base_), " (+", fmt(perStack), " per stack)")
                     : perStack > 0            ? base::cat(fmt(perStack), " per stack")
                                               : fmt(base_);
    return p(base::cat(sign, mag, " ", what, held(prog, n) ? "" : base::cat(" for ", secs)));
  } else if (n->block == "st.vulnerable") {
    return p(base::cat("Takes ", pct(num(n, "pct")), " more damage for ", secs));
  } else if (n->block == "vis.reveal") {
    return p(base::cat("Reveals the unit for ", secs));
  } else if (n->block == "mob.dash") {
    const auto toward = str(n, "toward");
    const std::string where = toward == "target" ? "to the target" : toward == "away" ? "away from the aim" : "toward the aim";
    return p(base::cat("Dashes up to ", dist, " ", where, speedNote(n)));
  } else if (n->block == "mob.blink") {
    return p(base::cat("Blinks up to ", dist, " toward the aim, through walls"));
  } else if (n->block == "mob.leap") {
    return p(base::cat("Leaps up to ", dist, " toward the aim, over walls", speedNote(n)));
  } else if (n->block == "mob.haste") {
    return p(base::cat("+", pct(num(n, "pct")), " movement speed", held(prog, n) ? "" : base::cat(" for ", secs)));
  } else if (n->block == "mob.teleport") {
    return p(str(n, "to") == "base" ? "Teleports you to your base" : base::cat("Teleports you to ", humanise(str(n, "to"))));
  } else if (n->block == "stk.stack") {
    const auto key = humanise(str(n, "key"));
    const auto onSelf = str(n, "on") == "self";
    if (str(n, "op") == "consume") {
      const auto most = nonDefault(n, "max") ? base::cat(", at most ", fmt(num(n, "max"))) : "";
      return p(base::cat("Consumes all ", key, " stacks", onSelf ? " on you" : "", most), {{"onConsume", base::none}});
    }
    const auto upTo = nonDefault(n, "max") ? base::cat(", up to ", fmt(num(n, "max"))) : "";
    const auto head = base::cat("Adds ", plural(num(n, "add"), base::cat(key, " stack"), base::cat(key, " stacks")), onSelf ? " to you" : "", upTo,
                                ", lasting ", secs);
    return p(head, {
                       {"onAdd", "Per stack"},
                       {"onThreshold",
                        given(n, "threshold") ? base::cat("At ", fmt(num(n, "threshold")), " stacks (consumed)") : base::Null<std::string>{}},
                   });
  } else if (n->block == "cd.reduce") {
    const auto scope = str(n, "scope");
    const std::string whose = scope == "others" ? "your other Programs" : scope == "all" ? "all your Programs" : "this Program";
    const auto s = num(n, "seconds");
    const auto f = num(n, "fill");
    if (s > 0 && f > 0) return p(base::cat("Shortens the recharge of ", whose, " by ", sec(s), " and ", pct(f), " of a charge"));
    if (f > 0) return p(base::cat("Adds ", pct(f), " of a charge to ", whose));
    return p(base::cat("Shortens the recharge of ", whose, " by ", sec(s)));
  } else if (n->block == "cnd.hp" || n->block == "cnd.time_in_state") {
    const auto cond = conditionText(n);
    return p(base::none,
             {{"then", base::cat("If ", cond)}, {"else", (n->kids.get("then").orElse({})).length() > 0 ? "Otherwise" : base::cat("Unless ", cond)}});
  } else if (n->block == "trg.on_attack_hit" || n->block == "trg.on_damage_taken" || n->block == "trg.periodic") {
    return p(base::none, {{"effects", triggerText(n)}});
  } else if (n->block == "wld.zone") {
    const auto shape = n->p.get("follow").orElse(base::Json{}) == true ? base::cat("Aura of ", metres(num(n, "radius")), " radius around you")
                                                                       : base::cat("Zone of ", metres(num(n, "radius")), " radius");
    const auto life = held(prog, n) ? "" : base::cat(" for ", secs);
    return p(withWho(base::cat(shape, life, ", pulses every ", sec(num(n, "interval"))), n), {{"effects", base::none}});
  } else if (n->block == "wld.trap") {
    const base::Array<std::string> bits = {base::cat(metres(num(n, "radius")), " trigger radius"), base::cat("arms after ", sec(num(n, "arm"))),
                                           base::cat("lasts ", secs)};
    bits.push(base::cat("up to ", fmt(num(n, "maxActive")), " at once"));
    if (num(n, "revealRange") > 0) bits.push(base::cat("hidden from enemies beyond ", metres(num(n, "revealRange"))));
    const auto within = n->atCast ? base::cat(" within ", metres(num(n, "range"))) : "";
    return p(base::cat("Places a trap", within, ": ", bits.join(", ")),
             {{"onTrigger", base::cat("When ", unitNoun(n, UnitNounSide::enemy), " steps on it")}});
  } else {
    return p(genericText(n));
  }
}

static void render(base::Ref<sim::CompiledProgram> prog, double idx, double depth, base::Null<std::string> prefix, base::Array<base::Ref<Line>> out) {
  const auto part = partOf(prog, prog->nodes[idx]);
  auto pending = prefix;
  auto inner = depth;
  if (part->head != base::none) {
    out.push(base::make<Line>({.depth = depth, .text = pending.has() && !pending->empty() ? base::cat(*pending, ": ", *part->head) : *part->head}));
    pending = base::none;
    inner = depth + 1;
  }
  for (const auto& g : part->groups) {
    auto label = g->label;
    if (pending.has() && !pending->empty()) {
      // A container without a line of its own hands its label down to its first child: "At the centre, after 1 s".
      label = label.has() && !label->empty() ? base::cat(*pending, ", ", lower(*label)) : pending;
      pending = base::none;
    }
    if (part->head == base::none && label.has() && !label->empty() && g->kids.length() > 1) {
      // Several children of a timer, condition or trigger: the label gets its own line so that all of them sit
      // below it, apart from the siblings of the container.
      out.push(base::make<Line>({.depth = depth, .text = base::cat(*label, ":")}));
      for (const auto& k : g->kids) render(prog, k, depth + 1, base::none, out);
      continue;
    }
    g->kids.forEach([&](double k, double i) { render(prog, k, inner, i == 0 ? label : base::none, out); });
  }
}

// ---- summary ----------------------------------------------------------------------------------------------------

/** "fires a skillshot" -> "fire a skillshot": the base form of the first verb, for "Targets an enemy to ...". */
static std::string baseForm(std::string phrase) {
  const auto i = base::indexOf(phrase, " ");
  const auto verb = i < 0 ? phrase : base::slice(phrase, 0, i);
  const auto rest = i < 0 ? "" : base::slice(phrase, i);
  const auto base_ = base::RegExp("(ch|sh|ss|x)es$").test(verb) ? base::slice(verb, 0, -2)
                     : base::endsWith(verb, "s")                ? base::slice(verb, 0, -1)
                                                                : verb;
  return base_ + rest;
}

static std::string deliveryVerb(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  if (n->block == "del.line") {
    const auto h = (n->kids.get("hit").orElse({})).map([&](double k) { return prog->nodes[k]->block; }).get(0);
    return h == "hit.pierce" ? "fires a piercing skillshot" : h == "hit.return" ? "fires a returning skillshot" : "fires a skillshot";
  } else if (n->block == "del.line_area") {
    return "strikes a straight line";
  } else if (n->block == "del.cone") {
    return "blasts a cone";
  } else if (n->block == "del.circle") {
    return num(n, "delay") > 0 ? "calls down a delayed strike" : "strikes an area";
  } else if (n->block == "del.nova") {
    return aroundOwner(prog, n) ? "strikes everything around you" : "explodes";
  } else if (n->block == "del.target_enemy") {
    return num(n, "speed") > 0 ? "sends a homing shot" : base::cat("strikes ", unitNoun(n, UnitNounSide::enemy));
  } else if (n->block == "del.target_ally") {
    return base::cat("targets ", unitNoun(n, UnitNounSide::allied));
  } else if (n->block == "del.attack") {
    return num(n, "count") > 1 ? base::cat("empowers your next ", fmt(num(n, "count")), " basic attacks") : "empowers your next basic attack";
  } else if (n->block == "del.global") {
    return "reaches every enemy on the map";
  } else if (n->block == "del.split") {
    return base::cat("splits to up to ", plural(num(n, "count"), "extra enemy", "extra enemies"));
  } else if (n->block == "del.chain") {
    return base::cat("chains to up to ", plural(num(n, "jumps"), "extra target", "extra targets"));
  } else {
    return "";
  }
}

static std::string effectVerb(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto self = onOwner(prog, n);
  const auto stat = word(STAT_NAME(), str(n, "stat"));
  if (n->block == "dmg.direct") {
    return base::cat("deals ", typeName(n), " damage");
  } else if (n->block == "dmg.dot") {
    return base::cat("deals ", typeName(n), " damage over time");
  } else if (n->block == "dmg.execute") {
    return base::cat("executes targets at or below ", pct(num(n, "threshold")), " Integrity");
  } else if (n->block == "cc.slow") {
    return "slows";
  } else if (n->block == "cc.stun") {
    return "stuns";
  } else if (n->block == "cc.root") {
    return "roots";
  } else if (n->block == "cc.silence") {
    return self ? "silences you" : "silences";
  } else if (n->block == "cc.airborne") {
    return "knocks up";
  } else if (n->block == "cc.knockback") {
    return "knocks back";
  } else if (n->block == "cc.pull") {
    return "pulls";
  } else if (n->block == "def.heal") {
    return base::cat(self ? "heals you" : "heals", num(n, "seconds") > 0 ? " over time" : "");
  } else if (n->block == "def.shield") {
    return self ? "grants you a shield" : "grants a shield";
  } else if (n->block == "def.lifesteal") {
    return "heals you for a share of damage dealt";
  } else if (n->block == "st.buff") {
    return self ? base::cat("raises your ", stat) : base::cat("raises ", stat);
  } else if (n->block == "st.debuff") {
    return base::cat("lowers ", stat);
  } else if (n->block == "st.vulnerable") {
    return self ? "makes you take more damage" : "makes the target take more damage";
  } else if (n->block == "vis.reveal") {
    return "reveals";
  } else if (n->block == "mob.haste") {
    return self ? "grants you movement speed" : "grants movement speed";
  } else if (n->block == "mob.dash") {
    const auto toward = str(n, "toward");
    return toward == "target" ? "dashes to the target" : toward == "away" ? "dashes away" : "dashes";
  } else if (n->block == "mob.blink") {
    return "blinks";
  } else if (n->block == "mob.leap") {
    return "leaps";
  } else if (n->block == "mob.teleport") {
    return "teleports you to your base";
  } else if (n->block == "cd.reduce") {
    return str(n, "scope") == "self" ? "shortens its own recharge" : "shortens recharges";
  } else {
    return base::cat("applies ", humanise(base::slice(n->block, base::indexOf(n->block, ".") + 1)));
  }
}

static void collect(base::Ref<sim::CompiledProgram> prog, base::Array<double> ids, base::Array<std::string> out) {
  for (const auto& k : ids) verbsOf(prog, prog->nodes[k], out);
}

static void push(base::Array<std::string> out, std::string phrase) {
  if (!phrase.empty() && out.indexOf(phrase) < 0) out.push(phrase);
}

/** Joins verb phrases; a hit and damage over time of one type read as one phrase ("deals Tech damage up front and over time"). */
static std::string joinVerbs(base::Array<std::string> verbs, bool base_) {
  const auto out = verbs.slice();
  for (double i = out.length() - 1; i >= 0; i--) {
    const auto m = base::RegExp(R"(^deals (\w+) damage over time$)").exec(out[i]);
    const auto j = m ? out.indexOf(base::cat("deals ", *(*m)[1], " damage")) : -1;
    if (m && j >= 0) {
      out.set(j, base::cat("deals ", *(*m)[1], " damage up front and over time"));
      out.splice(i, 1);
    }
  }
  return joinList(base_ ? out.map(baseForm) : out, JoinListConj::and_);
}

/** Verb phrases (third person) for what a node and its children do, drawbacks left out. */
static void verbsOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n, base::Array<std::string> out) {
  if (drawback(prog, n)) return;
  const auto cat = n->spec->category;
  if (n->block == "del.delay" || n->block == "del.self" || n->block == "act.stage") {
    collect(prog, visibleKids(n), out);
    return;
  } else if (n->block == "cnd.hp" || n->block == "cnd.time_in_state") {
    const base::Array<std::string> yes{};
    const base::Array<std::string> no{};
    collect(prog, n->kids.get("then").orElse({}), yes);
    collect(prog, n->kids.get("else").orElse({}), no);
    if (no.length() == 0 && yes.length() > 0)
      push(out, base::cat(joinVerbs(yes), " if ", conditionText(n)));
    else if (yes.length() == 0 && no.length() > 0)
      push(out, base::cat(joinVerbs(no), " unless ", conditionText(n)));
    else
      for (const auto& v : yes.concat(no)) push(out, v);
    return;
  } else if (n->block == "stk.stack") {
    const auto key = humanise(str(n, "key"));
    if (str(n, "op") == "consume") {
      push(out, base::cat("consumes ", key, " stacks"));
      collect(prog, n->kids.get("onConsume").orElse({}), out);
      return;
    }
    const base::Array<std::string> perAdd{};
    collect(prog, n->kids.get("onAdd").orElse({}), perAdd);
    const base::Array<std::string> inner{};
    collect(prog, n->kids.get("onThreshold").orElse({}), inner);
    if (given(n, "threshold") && inner.length() > 0)
      push(out, base::cat("adds ", key, " stacks; at ", fmt(num(n, "threshold")), " stacks it ", joinVerbs(inner)));
    else if (perAdd.length() > 0)
      push(out, base::cat("adds ", key, " stacks and ", joinVerbs(perAdd)));
    else
      push(out, base::cat("adds ", key, " stacks"));
    return;
  } else if (n->block == "wld.zone") {
    push(out, n->p.get("follow").orElse(base::Json{}) == true ? "creates an aura" : "creates a zone");
    collect(prog, visibleKids(n), out);
    return;
  } else if (n->block == "wld.trap") {
    push(out, "places a trap");
    collect(prog, visibleKids(n), out);
    return;
  }
  if (cat == sim::Category::delivery) {
    push(out, deliveryVerb(prog, n));
    collect(prog, visibleKids(n), out);
    return;
  }
  if (cat == sim::Category::effect || cat == sim::Category::action) push(out, effectVerb(prog, n));
}

namespace {
CL_ENUM(LeadJoin, that, to, and_);
struct Lead {
  std::string text;
  LeadJoin join;
  base::Array<double> kids;
};
CL_FIELDS(Lead, text, join, kids);
}  // namespace

/** How a sentence starts when its first block delivers or moves: "Fires a skillshot", "Targets an enemy". */
static base::Null<base::Ref<Lead>> leadOf(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  const auto kids = visibleKids(n);
  const auto lead = [&](std::string text, LeadJoin join, base::Opt<base::Array<double>> fromArg = base::none) {
    const auto from = fromArg.orElse(kids);
    return base::make<Lead>({.text = text, .join = join, .kids = from});
  };
  if (n->block == "del.line") {
    return lead(cap(deliveryVerb(prog, n)), LeadJoin::that);
  } else if (n->block == "del.line_area") {
    return lead("Strikes a straight line", LeadJoin::that);
  } else if (n->block == "del.cone") {
    return lead("Blasts a cone", LeadJoin::that);
  } else if (n->block == "del.circle") {
    const auto at = n->kids.get("atPoint").orElse({});
    if ((n->kids.get("effects").orElse({})).length() == 0 && at.length() == 1 && prog->nodes[at[0]]->block == "wld.zone") {
      return lead("Creates a zone at a target point", LeadJoin::that, visibleKids(prog->nodes[at[0]]));
    }
    return lead(num(n, "delay") > 0 ? "Calls down a delayed strike" : "Strikes an area", LeadJoin::that);
  } else if (n->block == "del.nova") {
    return lead("Releases a blast around you", LeadJoin::that);
  } else if (n->block == "del.target_enemy") {
    return num(n, "speed") > 0 ? lead("Sends a homing shot", LeadJoin::that)
                               : lead(base::cat("Targets ", unitNoun(n, UnitNounSide::enemy)), LeadJoin::to);
  } else if (n->block == "del.target_ally") {
    return lead(base::cat("Targets ", unitNoun(n, UnitNounSide::allied)), LeadJoin::to);
  } else if (n->block == "del.attack") {
    return lead(cap(deliveryVerb(prog, n)), LeadJoin::to);
  } else if (n->block == "del.global") {
    const auto side = str(n, "side");
    const std::string sideWord = side == "ally" ? "allied " : side == "any" ? "" : "enemy ";
    return lead(base::cat("Reaches every ", sideWord,
                          joinList(list(n, "affects").map([&](std::string c) { return word(CLASS_ONE(), c); }), JoinListConj::and_), " on the map"),
                LeadJoin::to);
  } else if (n->block == "wld.zone") {
    return lead(n->p.get("follow").orElse(base::Json{}) == true ? "Creates an aura around you" : "Creates a zone around you", LeadJoin::that);
  } else if (n->block == "wld.trap") {
    return lead("Places a trap", LeadJoin::that);
  } else if (n->block == "mob.dash") {
    const auto toward = str(n, "toward");
    return lead(toward == "target" ? "Dashes to the target"
                : toward == "away" ? "Dashes away from the aim"
                                   : "Dashes toward the aim",
                LeadJoin::and_, base::Array<double>{});
  } else if (n->block == "mob.blink") {
    return lead("Blinks toward the aim", LeadJoin::and_, base::Array<double>{});
  } else if (n->block == "mob.leap") {
    return lead("Leaps toward the aim", LeadJoin::and_, base::Array<double>{});
  } else if (n->block == "mob.teleport") {
    return lead("Teleports you to your base", LeadJoin::and_, base::Array<double>{});
  } else {
    return base::none;
  }
}

/** One clause for the blocks of a cast (the `do` of an activation or a stage, the `while` of a toggle). */
static std::string castClause(base::Ref<sim::CompiledProgram> prog, base::Array<double> ids) {
  auto rest = ids.slice();
  std::string prefix = "";
  // A timer in front only shifts the moment: "After 1 s, fires a skillshot ...".
  while (rest.length() > 0 && prog->nodes[rest[0]]->block == "del.delay") {
    const auto d = prog->nodes[rest[0]];
    if (prefix.empty()) prefix = base::cat("After ", sec(num(d, "seconds")), ", ");
    rest = visibleKids(d).concat(rest.slice(1));
  }
  if (rest.length() == 0) return "Has no effect";
  const auto first = prog->nodes[rest[0]];
  const auto lead = leadOf(prog, first);
  const base::Array<std::string> verbs{};
  const base::Array<std::string> others{};
  collect(prog, lead ? lead->kids : base::Array<double>{rest[0]}, verbs);
  collect(prog, rest.slice(1), lead ? others : verbs);
  std::string s;
  if (!lead)
    s = verbs.length() > 0 ? cap(joinVerbs(verbs)) : "Has no effect";
  else if (verbs.length() == 0)
    s = lead->text;
  else if (lead->join == LeadJoin::to)
    s = base::cat(lead->text, " to ", joinVerbs(verbs, true));
  else
    s = base::cat(lead->text, " ", base::str(lead->join), " ", joinVerbs(verbs));
  // Blocks beside the first one are not part of what it delivers: "...; it also grants you movement speed".
  const auto also = others.filter([&](std::string v) { return verbs.indexOf(v) < 0; });
  if (also.length() > 0) s += base::cat("; it also ", joinVerbs(also));
  return !prefix.empty() ? prefix + lower(s) : s;
}

static std::string summaryOf(base::Ref<sim::CompiledProgram> prog) {
  const auto root = prog->nodes[0];
  const auto kids = [&](std::string slot) {
    return root->kids.get(slot).orElse({});
  };
  std::string s = "";
  if (prog->kind == sim::ProgramKind::passive) {
    const base::Array<std::string> parts{};
    if (kids("standing").length() > 0) parts.push(base::cat("Permanently ", lower(castClause(prog, kids("standing")))));
    if (prog->trigger) {
      const base::Array<std::string> verbs{};
      collect(prog, visibleKids(*prog->trigger), verbs);
      const auto subject = prog->trigger->block == "trg.periodic" || prog->trigger->block == "trg.on_damage_taken"
                               ? base::cat(triggerText(*prog->trigger), " it")
                               : triggerText(*prog->trigger);
      if (verbs.length() > 0) parts.push(base::cat(subject, " ", joinVerbs(verbs)));
    }
    s = parts.length() > 0 ? cap(parts.map([&](std::string x, double i) { return (i == 0 ? x : lower(x)); }).join("; ")) : "Has no effect of its own";
  } else if (prog->kind == sim::ProgramKind::toggle) {
    s = base::cat("While on, ", lower(castClause(prog, kids("while"))));
  } else if (prog->kind == sim::ProgramKind::channel) {
    const base::Array<std::string> during{};
    const base::Array<std::string> after{};
    collect(prog, kids("onStart").concat(kids("onTick")), during);
    collect(prog, kids("onComplete"), after);
    s = base::cat("Channels for ", sec(num(root, "seconds")));
    if (during.length() > 0) s += base::cat(" while it ", joinVerbs(during));
    if (after.length() > 0) s += base::cat(", then ", joinVerbs(after));
  } else {
    s = castClause(prog, kids("do"));
    if (prog->recast) {
      const auto stages = prog->recast->kids.get("stages").orElse({});
      const auto window = sec(num(*prog->recast, "window"));
      stages.forEach([&](double k, double i) {
        const auto word = CAST_ORDINAL().get(i + 2);
        const auto word2 = base::toLowerCase(word.has() ? *word : ordinal(i + 2));
        s += base::cat("; a ", word2, " cast within ", window, " ", lower(castClause(prog, prog->nodes[k]->kids.get("do").orElse({}))));
      });
    }
  }
  return base::endsWith(s, ".") ? s : s + ".";
}

// ---- facts ------------------------------------------------------------------------------------------------------

static std::string damageFact(base::Ref<sim::CompiledProgram> prog, base::Ref<sim::CNode> n) {
  if (n->block == "dmg.execute") return base::cat("Kills at or below ", pct(num(n, "threshold")), " Integrity");
  const auto t = typeName(n);
  const auto d = damageParts(n);
  if (n->block == "dmg.dot") {
    const auto forTime = base::cat(" for ", sec(num(n, "seconds")));
    return d->flat ? base::cat(d->lead, " ", t, d->tail, " per second", forTime) : base::cat(d->lead, " per second (", t, ")", forTime);
  }
  const auto s = d->flat ? base::cat(d->lead, " ", t, d->tail) : base::cat(d->lead, " (", t, ")");
  return inZone(prog, n) ? base::cat(s, " per pulse") : s;
}

static std::string controlFact(base::Ref<sim::CNode> n) {
  const auto secs = sec(num(n, "seconds"));
  if (n->block == "cc.slow") {
    return base::cat("Slow ", pct(num(n, "pct")), " for ", secs);
  } else if (n->block == "cc.stun") {
    return base::cat("Stun ", secs);
  } else if (n->block == "cc.root") {
    return base::cat("Root ", secs);
  } else if (n->block == "cc.silence") {
    return base::cat("Silence ", secs);
  } else if (n->block == "cc.airborne") {
    return base::cat("Knock-up ", secs);
  } else if (n->block == "cc.knockback") {
    return base::cat("Knockback ", metres(num(n, "distance")));
  } else if (n->block == "cc.pull") {
    return base::cat("Pull ", metres(num(n, "distance")));
  } else {
    return genericText(n);
  }
}

static std::string rangeFact(base::Ref<sim::CompiledProgram> prog) {
  const auto aim = prog->aims.get(0);
  if (aim && (aim->kind == sim::AimKind::enemy || aim->kind == sim::AimKind::ally) && aim->range > 0) return metres(aim->range);
  for (const auto& n : prog->nodes)
    if (n->atCast && num(n, "range") > 0) return metres(num(n, "range"));
  if (prog->nodes.some([&](base::Ref<sim::CNode> n) { return n->atCast && n->block == "del.global"; })) return "Global";
  return "";
}

static std::string distinct(base::Array<std::string> items, double most) {
  const base::Array<std::string> out{};
  for (const auto& x : items)
    if (!x.empty() && out.indexOf(x) < 0) out.push(x);
  return out.slice(0, most).join(", ");
}

static base::Array<base::Ref<Fact>> factsOf(base::Ref<sim::CompiledProgram> prog) {
  const base::Array<base::Ref<Fact>> facts{};
  const auto add = [&](std::string label, std::string value) {
    if (!value.empty()) facts.push(base::make<Fact>({.label = label, .value = value}));
  };
  const auto nodes = prog->nodes;
  const auto root = nodes[0];
  const auto blocks = [&](base::Array<std::string> ids) {
    return nodes.filter([&](base::Ref<sim::CNode> n) { return ids.indexOf(n->block) >= 0; });
  };

  add("Range", rangeFact(prog));
  const auto own = [&](base::Ref<sim::CNode> n) {
    return !ancestorsOf(prog, n).some([&](base::Ref<sim::CNode> a) { return REACHING().indexOf(a->block) >= 0; });
  };
  const auto area =
      nodes.find([&](base::Ref<sim::CNode> n) { return (n->block == "del.circle" || n->block == "del.nova" || n->block == "wld.zone") && own(n); });
  add("Radius", area ? metres(num(*area, "radius")) : "");
  const auto move =
      nodes.find([&](base::Ref<sim::CNode> n) { return n->atCast && (n->block == "mob.dash" || n->block == "mob.blink" || n->block == "mob.leap"); });
  add("Distance", move ? metres(num(*move, "distance")) : "");
  add("Damage", distinct(nodes.filter([&](base::Ref<sim::CNode> n) { return base::startsWith(n->block, "dmg.") && !selfInflicted(prog, n); })
                             .map([&](base::Ref<sim::CNode> n) { return damageFact(prog, n); }),
                         3));
  const auto healing = [&](base::Ref<sim::CNode> n) {
    const auto over = num(n, "seconds") > 0 ? base::cat(" over ", sec(num(n, "seconds"))) : "";
    return base::cat(amountText(amountOf(n)), over, inZone(prog, n) ? " per pulse" : "");
  };
  add("Healing", distinct(blocks({"def.heal"}).map(healing), 2));
  add("Shield", distinct(blocks({"def.shield"}).map([&](base::Ref<sim::CNode> n) {
        return base::cat(amountText(amountOf(n)), " for ", sec(num(n, "seconds")));
      }),
                         2));
  add("Control",
      distinct(nodes.filter([&](base::Ref<sim::CNode> n) { return base::startsWith(n->block, "cc.") && !drawback(prog, n); }).map(controlFact), 4));

  std::string duration = "";
  for (const auto& n : nodes) {
    if ((n->block == "wld.zone" && !held(prog, n)) || n->block == "wld.trap") {
      duration = sec(num(n, "seconds"));
      break;
    }
  }
  if (duration.empty()) {
    const base::Array<std::string> timed = {"st.buff", "st.debuff", "mob.haste"};
    const auto lasting = nodes.find([&](base::Ref<sim::CNode> n) { return timed.indexOf(n->block) >= 0 && !held(prog, n) && !inZone(prog, n); });
    if (lasting) duration = sec(num(*lasting, "seconds"));
  }
  add("Duration", duration);

  if (prog->trigger) add("Trigger", triggerText(*prog->trigger));
  if (prog->castSeconds > 0) add("Wind-up", sec(prog->castSeconds));
  if (prog->kind == sim::ProgramKind::channel)
    add("Channel", base::cat(sec(num(root, "seconds")), root->p.get("breaksOnDamage").orElse(base::Json{}) == true ? ", broken by damage" : ""));
  if (prog->recast) {
    const auto k = (prog->recast->kids.get("stages").orElse({})).length();
    add("Recast", base::cat(plural(k, "more cast", "more casts"), " within ", sec(num(*prog->recast, "window"))));
  }
  if (prog->maxCharges > 1) add("Charges", fmt(prog->maxCharges));
  add("Recharge", prog->sources.map(sourceText).join(" or "));
  add("Cost",
      costText(base::make<Cost>(
          {.integrity = prog->cost->integrity, .bandwidth = prog->cost->bandwidth, .energy = prog->cost->energy, .credits = prog->cost->credits})));
  const auto upkeep = costText(base::make<Cost>({.integrity = prog->upkeep->integrity,
                                                 .bandwidth = prog->upkeep->bandwidth,
                                                 .energy = prog->upkeep->energy,
                                                 .credits = prog->upkeep->credits}));
  add("Upkeep", !upkeep.empty() ? base::cat(upkeep, " per second") : "");
  if (prog->kind == sim::ProgramKind::toggle && prog->group != "none") add("Group", humanise(prog->group));
  return facts;
}

// ---- entry point ------------------------------------------------------------------------------------------------

/**
 * Describes a compiled Program. With its price breakdown the damage type follows the most expensive damage block
 * (as the icon tint does); without one it is the type of the first damage block.
 */
base::Ref<ProgramDescription> describeProgram(base::Ref<sim::CompiledProgram> prog, base::Opt<base::Ref<sim::ProgramPrice>> price) {
  const base::Array<base::Ref<Line>> lines{};
  render(prog, 0, 0, base::none, lines);
  return base::make<ProgramDescription>({
      .name = prog->name,
      .kind = *base::enumFrom<ProgramDescriptionKind>(base::str(prog->kind)),
      .summary = summaryOf(prog),
      .lines = lines,
      .facts = factsOf(prog),
      .damageType = programDamageType(prog, price),
      .aim = prog->aims.get(0) ? *base::enumFrom<ProgramDescriptionAim>(base::str(prog->aims[0]->kind)) : ProgramDescriptionAim::none,
      .recall =
          prog->nodes.some([&](base::Ref<sim::CNode> n) { return n->block == "mob.teleport" && n->p.get("to").orElse(base::Json{}) == "base"; }),
  });
}

}  // namespace cl::client
