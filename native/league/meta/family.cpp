// What kind of play a build is: read from its Program definitions and from where its Credits go.
//
// The balance target counts "clearly different ways to play" in the stable mixture. Two builds that differ in a
// radius are not two ways to play; a skillshot build and a zone build are. A Program gets its kinds from its
// blocks; a build gets the kinds that carry a real share of what it spends on Programs, and its family is the
// set of those kinds. Search results are grouped by family before they enter a population.
#include "league/meta/family.h"

#include "sim/pricing/stats.h"

namespace cl::league {

namespace {
struct Node;
}

static base::Set<std::string> DODGEABLE();
static base::Set<std::string> HARD_CONTROL();
static base::Set<std::string> DAMAGE();
static base::Set<std::string> MOVES();
static base::Set<std::string> ATTACK_STATS();
static base::Array<base::Ref<Node>> children(base::Ref<Node> n);

base::Array<Kind> KINDS() {
  static thread_local const base::Array<Kind> value = {
      Kind::skillshot, Kind::targeted_control, Kind::targeted_damage,   Kind::on_hit, Kind::zone, Kind::siege,
      Kind::mobility,  Kind::sustain,          Kind::few_or_no_Programs};
  return value;
}

namespace {
struct Node : base::Record<base::Json> {
  base::Opt<std::string> block = base::none;
};
CL_FIELDS(Node, block);
}  // namespace

static base::Set<std::string> DODGEABLE() {
  static thread_local const base::Set<std::string> value = {"del.line", "del.line_area", "del.cone", "del.circle",
                                                            "del.nova", "del.global",    "wld.trap"};
  return value;
}

static base::Set<std::string> HARD_CONTROL() {
  static thread_local const base::Set<std::string> value = {"cc.stun", "cc.root", "cc.airborne", "cc.pull", "cc.knockback"};
  return value;
}

static base::Set<std::string> DAMAGE() {
  static thread_local const base::Set<std::string> value = {"dmg.direct", "dmg.dot", "dmg.execute"};
  return value;
}

static base::Set<std::string> MOVES() {
  static thread_local const base::Set<std::string> value = {"mob.dash", "mob.blink", "mob.leap", "mob.haste"};
  return value;
}

static base::Set<std::string> ATTACK_STATS() {
  static thread_local const base::Set<std::string> value = {"weaponPower", "attackDamage", "fireRate", "attacksPerSecond"};
  return value;
}

namespace {
CL_ENUM(ContextHostile, target, area, attack);

struct Context {
  /** The hostile delivery the walk is inside: "target" (a cast on a unit), "area" (anything that can be left), "attack" (it rides on a basic attack), or null. */
  base::Null<ContextHostile> hostile;
  /** Inside a delivery on the owner or an ally. */
  bool helpful;
  bool structures;
};
CL_FIELDS(Context, hostile, helpful, structures);
}  // namespace

static base::Array<base::Ref<Node>> children(base::Ref<Node> n) {
  const base::Array<base::Ref<Node>> out = {};
  for (const auto& key : base::toJson(n).asObject().keys()) {
    const auto v = base::toJson(n)[key];
    if (v.isArray()) {
      for (const auto& item : v.asArray()) {
        if (!item.isNull() && item.isObject() && item["block"].isString()) out.push(base::castJson<base::Ref<Node>>(item));
      }
    } else if (!v.isNull() && v.isObject() && v["block"].isString())
      out.push(base::castJson<base::Ref<Node>>(v));
  }
  return out;
}

/** True if a Program does nothing but take its owner home (an Uplink). */
bool isUplink(base::Ref<sim::ProgramDef> def) {
  bool teleport = false;
  bool other = false;
  // Declared before it is given its body, which calls it: MSVC refuses a lambda that names the variable it initializes.
  base::Fn<void(base::Ref<Node>)> walk;
  walk = [&](base::Ref<Node> n) {
    const auto b = n->block.orElse("");
    if (b == "mob.teleport")
      teleport = true;
    else if (base::startsWith(b, "dmg.") || base::startsWith(b, "cc.") || base::startsWith(b, "def.") || base::startsWith(b, "del.") ||
             base::startsWith(b, "wld.") || base::startsWith(b, "st.") || MOVES().has(b))
      other = true;
    for (const auto& c : children(n)) walk(c);
  };
  walk(base::castJson<base::Ref<Node>>(def->root));
  return teleport && !other;
}

/** The kinds of play one Program stands for (several are possible; an Uplink has none). */
base::Array<Kind> programKinds(base::Ref<sim::ProgramDef> def) {
  const base::Set<Kind> found;
  if (isUplink(def)) return {};
  base::Fn<void(base::Ref<Node>, base::Ref<Context>)> walk;
  walk = [&](base::Ref<Node> n, base::Ref<Context> c) {
    const auto b = n->block.orElse("");
    auto next = c;
    const auto side = n->get("side").orElse(base::Json{});
    if (b == "trg.on_attack_hit" || b == "del.attack") {
      // What rides on a basic attack is on-hit, whatever it is: its damage is not a cast on a unit.
      found.add(Kind::on_hit);
      next = base::make<Context>({.hostile = base::enumFrom<ContextHostile>("attack"), .helpful = false, .structures = false});
    } else if (b == "del.target_enemy") {
      next = base::make<Context>({.hostile = ContextHostile::target,
                                  .helpful = false,
                                  .structures = n->get("affects").orElse(base::Json{}).isArray() && (*n)["affects"].asArray().includes("structure")});
    } else if (b == "wld.zone") {
      if (side == "ally")
        next = base::make<Context>({.hostile = base::none, .helpful = true, .structures = false});
      else {
        found.add(Kind::zone);
        next =
            base::make<Context>({.hostile = ContextHostile::area,
                                 .helpful = false,
                                 .structures = n->get("affects").orElse(base::Json{}).isArray() && (*n)["affects"].asArray().includes("structure")});
      }
    } else if (DODGEABLE().has(b)) {
      if (side == "ally")
        next = base::make<Context>({.hostile = base::none, .helpful = true, .structures = false});
      else
        next =
            base::make<Context>({.hostile = ContextHostile::area,
                                 .helpful = false,
                                 .structures = n->get("affects").orElse(base::Json{}).isArray() && (*n)["affects"].asArray().includes("structure")});
    } else if (b == "del.self" || b == "del.target_ally") {
      next = base::make<Context>({.hostile = base::none, .helpful = true, .structures = false});
    } else if (MOVES().has(b)) {
      found.add(Kind::mobility);
    } else if (b == "def.heal" || b == "def.shield") {
      if (c->helpful || c->hostile == base::none) found.add(Kind::sustain);
    } else if (b == "st.buff") {
      const auto stat = base::str(n->get("stat").orElse(base::Json{}).isNullish() ? base::Json("") : (*n)["stat"]);
      if (ATTACK_STATS().has(stat))
        found.add(Kind::on_hit);
      else if (stat == "regen" || stat == "integrityRegen" || stat == "plating" || stat == "firewall" || stat == "integrity" ||
               stat == "maxIntegrity")
        found.add(Kind::sustain);
      else if (stat == "moveSpeed")
        found.add(Kind::mobility);
    } else if (HARD_CONTROL().has(b)) {
      if (c->hostile == ContextHostile::target)
        found.add(Kind::targeted_control);
      else if (c->hostile == ContextHostile::area)
        found.add(Kind::skillshot);
    } else if (DAMAGE().has(b)) {
      if (c->hostile == ContextHostile::target) found.add(Kind::targeted_damage);
      // A zone's damage is the zone's; any other area that deals damage is a skillshot.
      else if (c->hostile == ContextHostile::area)
        found.add(Kind::skillshot);
      if (c->structures) found.add(Kind::siege);
    } else if (b == "cc.slow") {
      if (c->hostile == ContextHostile::area) found.add(Kind::skillshot);
    }
    for (const auto& kid : children(n)) walk(kid, next);
  };
  walk(base::castJson<base::Ref<Node>>(def->root), base::make<Context>({.hostile = base::none, .helpful = false, .structures = false}));
  // A zone on the ground is a zone; the circle that places it does not make it a skillshot.
  if (found.has(Kind::zone) && found.has(Kind::skillshot)) {
    bool onlyZoneDamage = true;
    base::Fn<void(base::Ref<Node>, bool, bool)> scan;
    scan = [&](base::Ref<Node> n, bool inZone, bool inArea) {
      const auto b = n->block.orElse("");
      const bool zone = inZone || b == "wld.zone";
      const bool area = inArea || (DODGEABLE().has(b) && n->get("side").orElse(base::Json{}) != "ally");
      if ((DAMAGE().has(b) || HARD_CONTROL().has(b) || b == "cc.slow") && area && !zone) onlyZoneDamage = false;
      for (const auto& kid : children(n)) scan(kid, zone, area);
    };
    scan(base::castJson<base::Ref<Node>>(def->root), false, false);
    if (onlyZoneDamage) found.del(Kind::skillshot);
  }
  // Control cast on a unit with a little damage next to it is control.
  if (found.has(Kind::targeted_control)) found.del(Kind::targeted_damage);
  return KINDS().filter([&](Kind k) { return found.has(k); });
}

/** A build's Programs and Augment levels after its opening, as a build request. */
base::Ref<OpeningBuildResult> openingBuild(base::Array<bots::Step> opening) {
  const base::Record<double> augments = {};
  const base::Array<base::Ref<sim::ProgramDef>> programs = {};
  for (const auto& step : opening) {
    if (const auto stepReplace = step.tryAs<bots::StepReplace>()) {
      const double at = programs.findIndex([&](base::Ref<sim::ProgramDef> p) { return p->id == stepReplace->replace; });
      if (at >= 0) programs.splice(at, 1, {stepReplace->program});
    } else if (const auto stepProgram = step.tryAs<bots::StepProgram>()) {
      if (!programs.some([&](base::Ref<sim::ProgramDef> p) { return p->id == stepProgram->program->id; })) programs.push(stepProgram->program);
    } else if (const auto stepRemove = step.tryAs<bots::StepRemove>()) {
      const double at = programs.findIndex([&](base::Ref<sim::ProgramDef> p) { return p->id == stepRemove->remove; });
      if (at >= 0) programs.splice(at, 1);
    } else if (const auto stepAugment = step.tryAs<bots::StepAugment>())
      augments.set(stepAugment->augment, augments.get(stepAugment->augment).orElse(0) + 1);
  }
  return base::make<OpeningBuildResult>({.augments = augments, .programs = programs});
}

/** Share of a build's Program spend a kind needs to be one of the build's kinds. */
constexpr double KIND_SHARE = 0.25;
/** Share of the whole price that Programs need before a build counts as a build with Programs. */
constexpr double PROGRAM_SHARE = 0.12;

/**
 * The family of a build: what `programs` and `augments` (the build at some budget) spend on which kind of
 * Program. `explain` is the public price function.
 */
base::Ref<Family> familyOf(base::Ref<sim::Preview> preview, base::Ref<FamilyOfBuild> build) {
  const auto programs = build->programs.filter([&](base::Ref<sim::ProgramDef> p) { return !isUplink(p); });
  const auto r = preview->explain(base::JsonObject{{"augments", base::toJson(build->augments)}, {"programs", base::toJson(programs)}});
  const auto none = base::make<Family>({.kinds = {Kind::few_or_no_Programs}, .key = "few or no Programs", .programShare = 0, .credits = {}});
  if (r.is<sim::BuildProblem>()) return none;
  const auto b = r.as<sim::PriceBreakdown>();
  const base::Record<double, Kind> credits = {};
  double spent = 0;
  for (const auto& pp : b->programs) {
    const auto def = programs.find([&](base::Ref<sim::ProgramDef> p) { return p->id == pp->id; });
    if (!def) continue;
    const double c = base::max(0, pp->credits);
    spent += c;
    for (const auto& k : programKinds(*def)) credits.set(k, credits.get(k).orElse(0) + c);
  }
  const double programShare = b->total > 0 ? base::min(1, spent / b->total) : 0;
  if (programs.length() == 0 || programShare < PROGRAM_SHARE) {
    const auto copy = base::make<Family>(*none);
    copy->programShare = programShare;
    copy->credits = credits;
    return copy;
  }
  const auto kinds = KINDS().filter([&](Kind k) { return credits.get(k).orElse(0) >= KIND_SHARE * spent; }).sort([&](Kind x, Kind y) {
    return base::truthyOr(credits.get(y).orElse(0) - credits.get(x).orElse(0), KINDS().indexOf(x) - KINDS().indexOf(y));
  });
  if (kinds.length() == 0) {
    const auto copy = base::make<Family>(*none);
    copy->programShare = programShare;
    copy->credits = credits;
    return copy;
  }
  return base::make<Family>({.kinds = kinds, .key = kinds.join(" + "), .programShare = programShare, .credits = credits});
}

/** The family of a build spec, read after its whole opening. */
base::Ref<Family> familyOfSpec(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec) {
  const auto build = openingBuild(spec->opening);
  return familyOf(preview, base::make<FamilyOfBuild>({.augments = build->augments, .programs = build->programs}));
}

}  // namespace cl::league
