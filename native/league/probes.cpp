// Probes: the question "is this Program worth its Credits?" asked one Program at a time.
//
// A probe is a build of Augments with exactly one Program bought first; its twin is the same Augment order
// without the Program. Both are played by the generic script. If the Program is priced at what it returns, the
// probe wins half of its matches against its twin: the Credits it spent on the Program are Credits its twin
// spent on Augments. A probe that wins clearly more is too cheap, one that wins clearly less too dear, in the
// only currency a price has: what else the Credits would have bought.
//
// The probes cover the classes of the price function with one plain representative each (a cast on a unit, a
// line shot, a piercing shot, a ground zone, an area around the owner, control of each kind, a shield, a heal,
// movement, on-hit Daemons, timed buffs, always-on stats) and, for the question how deliveries relate, the same
// effect in several deliveries. Amounts are flat, so that a probe does not depend on an Augment order that
// feeds it. Run with `scripts.ts probes`.
#include "league/probes.h"

#include "bots/builds.h"
#include "bots/shop.h"
#include "sim/programs/types.h"

namespace cl::league {

static base::Json time(double seconds, double max = 1);
static base::Ref<sim::ProgramDef> active(std::string id, double seconds, base::Record<double> cost, base::Array<base::Json> effects,
                                         double castTime = 0);
static base::JsonObject HIT();
static base::JsonArray OPERATIVES();
static base::Ref<sim::ProgramDef> scaledZone(base::Null<base::Array<std::string>> affects);
static base::Ref<bots::BuildSpec> build(std::string name, base::Array<bots::Step> opening, base::Array<std::string> plan);

static base::Json time(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static base::Ref<sim::ProgramDef> active(std::string id, double seconds, base::Record<double> cost, base::Array<base::Json> effects,
                                         double castTime) {
  const base::JsonObject root{{"block", "act.active"}};
  if (castTime > 0) root.set("castTime", castTime);
  root.set("charges", time(seconds));
  const base::JsonObject resourceCost{{"block", "res.cost"}};
  resourceCost.assign(base::toJson(cost).asObject());
  root.set("cost", resourceCost);
  root.set("do", effects);
  return base::make<sim::ProgramDef>({.id = id, .name = id, .root = root});
}

static base::JsonObject HIT() {
  static thread_local const base::JsonObject value{{"block", "dmg.direct"}, {"amount", 150}};
  return value;
}

static base::JsonArray OPERATIVES() {
  static thread_local const base::JsonArray value{"operative"};
  return value;
}

base::Record<base::Ref<sim::ProgramDef>> PROBE_PROGRAMS() {
  static thread_local const base::Record<base::Ref<sim::ProgramDef>> value = {
      // ---- one effect, several deliveries: 150 damage every 8 s for 45 Bandwidth
      {"hit-target",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{{"block", "del.target_enemy"}, {"range", 8}, {"affects", OPERATIVES()}, {"effects", base::JsonArray{HIT()}}}})},
      // The same cast on a unit from nearer and from further: what reach is worth (the reference range is 8 m).
      {"hit-target-6",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{{"block", "del.target_enemy"}, {"range", 6}, {"affects", OPERATIVES()}, {"effects", base::JsonArray{HIT()}}}})},
      {"hit-target-11",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{{"block", "del.target_enemy"}, {"range", 11}, {"affects", OPERATIVES()}, {"effects", base::JsonArray{HIT()}}}})},
      {"hit-target-14",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{{"block", "del.target_enemy"}, {"range", 14}, {"affects", OPERATIVES()}, {"effects", base::JsonArray{HIT()}}}})},
      {"hit-line",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{
                  {"block", "del.line"}, {"range", 13}, {"width", 1.2}, {"speed", 26}, {"affects", OPERATIVES()}, {"onHit", base::JsonArray{HIT()}}}},
              0.1)},
      {"hit-line-slow",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{
                  {"block", "del.line"}, {"range", 13}, {"width", 1.6}, {"speed", 16}, {"affects", OPERATIVES()}, {"onHit", base::JsonArray{HIT()}}}},
              0.25)},
      {"hit-circle", active("p", 8, {{"bandwidth", 45}},
                            {base::JsonObject{{"block", "del.circle"},
                                              {"range", 10},
                                              {"radius", 2.2},
                                              {"delay", 0.5},
                                              {"affects", OPERATIVES()},
                                              {"effects", base::JsonArray{HIT()}}}})},
      {"hit-nova", active("p", 8, {{"bandwidth", 45}},
                          {base::JsonObject{{"block", "del.nova"}, {"radius", 4}, {"affects", OPERATIVES()}, {"effects", base::JsonArray{HIT()}}}})},
      // ---- control on a unit and by shot
      {"stun-target", active("p", 12, {{"bandwidth", 50}},
                             {base::JsonObject{{"block", "del.target_enemy"},
                                               {"range", 8},
                                               {"affects", OPERATIVES()},
                                               {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}},
                                                                           base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}}}}}})},
      {"root-line", active("p", 10, {{"bandwidth", 40}},
                           {base::JsonObject{{"block", "del.line"},
                                             {"range", 11},
                                             {"width", 1.6},
                                             {"speed", 24},
                                             {"affects", OPERATIVES()},
                                             {"onHit", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 1.4}},
                                                                       base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}}}}}},
                           0.15)},
      {"slow-target", active("p", 9, {{"bandwidth", 40}},
                             {base::JsonObject{{"block", "del.target_enemy"},
                                               {"range", 8},
                                               {"affects", OPERATIVES()},
                                               {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.4}, {"seconds", 2.5}},
                                                                           base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}}}})},
      // ---- damage over time, an execute
      {"dot-target",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 8},
                                {"affects", OPERATIVES()},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"}, {"amount", 40}, {"seconds", 4}}}}}})},
      // ---- waves: a piercing shot, a ground zone, an area around the owner
      {"wave-pierce", active("p", 9, {{"bandwidth", 45}},
                             {base::JsonObject{{"block", "del.line"},
                                               {"range", 14},
                                               {"width", 1.6},
                                               {"speed", 22},
                                               {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 0.85}}},
                                               {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}}}}}},
                             0.2)},
      {"wave-zone",
       active("p", 10, {{"bandwidth", 50}},
              {base::JsonObject{{"block", "del.circle"},
                                {"range", 11},
                                {"radius", 2.6},
                                {"delay", 0.4},
                                {"atPoint", base::JsonArray{base::JsonObject{
                                                {"block", "wld.zone"},
                                                {"radius", 2.6},
                                                {"seconds", 3},
                                                {"interval", 0.5},
                                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 16}}}}}}}}})},
      {"wave-nova",
       active("p", 9, {{"bandwidth", 40}},
              {base::JsonObject{
                  {"block", "del.nova"}, {"radius", 3.5}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 70}}}}}})},
      // ---- protection and movement
      {"shield", active("p", 12, {{"bandwidth", 40}}, {base::JsonObject{{"block", "def.shield"}, {"amount", 140}, {"seconds", 4}}})},
      {"heal", active("p", 14, {{"bandwidth", 50}}, {base::JsonObject{{"block", "def.heal"}, {"amount", 150}, {"seconds", 3}}})},
      {"dash", active("p", 14, {{"energy", 40}}, {base::JsonObject{{"block", "mob.dash"}, {"distance", 7}, {"speed", 35}}})},
      {"haste", active("p", 16, {{"energy", 30}}, {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.4}, {"seconds", 3}}})},
      // ---- the way home: is the Uplink a purchase like any other, or one that every build has to make?
      {"uplink", bots::UPLINK()},
      // ---- attacks: Daemons, a timed buff, empowered attacks
      {"onhit-all",
       base::make<sim::ProgramDef>(
           {.id = "p",
            .name = "p",
            .root = base::JsonObject{{"block", "act.passive"},
                                     {"trigger",
                                      base::JsonObject{{"block", "trg.on_attack_hit"},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}}})},
      {"onhit-operative",
       base::make<sim::ProgramDef>(
           {.id = "p",
            .name = "p",
            .root = base::JsonObject{{"block", "act.passive"},
                                     {"trigger",
                                      base::JsonObject{{"block", "trg.on_attack_hit"},
                                                       {"affects", OPERATIVES()},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}}}}}})},
      {"buff-firerate",
       active("p", 14, {{"energy", 40}}, {base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.6}, {"seconds", 4}}})},
      {"empower",
       active("p", 9, {{"energy", 40}},
              {base::JsonObject{{"block", "del.attack"},
                                {"count", 3},
                                {"window", 6},
                                {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", 70}}}}}})},
      // ---- always on: regeneration at two sizes (the coefficient regenPerPoint), and a stat an Augment also sells
      {"regen-4",
       base::make<sim::ProgramDef>(
           {.id = "p",
            .name = "p",
            .root = base::JsonObject{{"block", "act.passive"},
                                     {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "regen"}, {"amount", 4}}}}}})},
      {"regen-10",
       base::make<sim::ProgramDef>(
           {.id = "p",
            .name = "p",
            .root = base::JsonObject{{"block", "act.passive"},
                                     {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "regen"}, {"amount", 10}}}}}})},
      {"passive-weapon",
       base::make<sim::ProgramDef>({.id = "p",
                                    .name = "p",
                                    .root = base::JsonObject{{"block", "act.passive"},
                                                             {"standing", base::JsonArray{base::JsonObject{
                                                                              {"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}}}}}})},
  };
  return value;
}

base::Record<base::Array<std::string>> PROBE_PLANS() {
  static thread_local const base::Record<base::Array<std::string>> value = {
      {"aug", {"weapon", "integrity", "weapon", "fireRate", "plating"}},
      {"scaled", {"compute", "integrity", "compute", "weapon", "plating", "bandwidth"}},
  };
  return value;
}

static base::Ref<sim::ProgramDef> scaledZone(base::Null<base::Array<std::string>> affects) {
  const base::JsonObject zone{{"block", "wld.zone"}, {"radius", 1.85}, {"seconds", 4.55}, {"interval", 0.7}};
  if (affects) zone.set("affects", base::toJson(*affects));
  zone.set("effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 8}, {"compute", 0.1}}}}});
  return active("p", 10, {{"bandwidth", 79}},
                {base::JsonObject{{"block", "del.circle"}, {"range", 11}, {"radius", 2.6}, {"delay", 0.4}, {"atPoint", base::JsonArray{zone}}}});
}

base::Record<base::Ref<sim::ProgramDef>> SCALED_PROGRAMS() {
  static thread_local const base::Record<base::Ref<sim::ProgramDef>> value = {
      {"zone", scaledZone(base::none)},
      {"zone-drones", scaledZone(base::Array<std::string>{"drone", "neutral"})},
      {"zone-operatives", scaledZone(base::Array<std::string>{"operative"})},
      {"hit-target",
       active("p", 8, {{"bandwidth", 45}},
              {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 8},
                                {"affects", OPERATIVES()},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                             {"amount", base::JsonObject{{"flat", 110}, {"compute", 0.8}}}}}}}})},
      {"hit-line", active("p", 5, {{"bandwidth", 25}},
                          {base::JsonObject{{"block", "del.line"},
                                            {"range", 13},
                                            {"width", 1.2},
                                            {"speed", 26},
                                            {"affects", OPERATIVES()},
                                            {"onHit", base::JsonArray{base::JsonObject{
                                                          {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 70}, {"compute", 0.6}}}}}}}},
                          0.1)},
  };
  return value;
}

base::Record<base::Array<std::string>> PROBE_AUGMENTS() {
  static thread_local const base::Record<base::Array<std::string>> value = {
      {"mobility-2", {"mobility", "mobility"}},
      {"mobility-4", {"mobility", "mobility", "mobility", "mobility"}},
      {"plating-3", {"plating", "plating", "plating"}},
      {"plating-6", {"plating", "plating", "plating", "plating", "plating", "plating"}},
      {"firewall-3", {"firewall", "firewall", "firewall"}},
      {"integrity-3", {"integrity", "integrity", "integrity"}},
      {"weapon-3", {"weapon", "weapon", "weapon"}},
      {"firerate-3", {"fireRate", "fireRate", "fireRate"}},
      {"compute-3", {"compute", "compute", "compute"}},
      {"bandwidth-3", {"bandwidth", "bandwidth", "bandwidth"}},
  };
  return value;
}

static base::Ref<bots::BuildSpec> build(std::string name, base::Array<bots::Step> opening, base::Array<std::string> plan) {
  return base::make<bots::BuildSpec>(
      {.name = name, .idea = "probe", .opening = opening, .kit = {}, .plans = {plan}, .dodge = true, .uplink = base::none});
}

/** Every probe and every twin as a build, by name: "<twin>" and "<twin>+<probe>". */
base::Record<base::Ref<bots::BuildSpec>> probeBook(base::Array<std::string> twins) {
  const base::Record<base::Ref<bots::BuildSpec>> book{};
  for (const auto& twin : twins) {
    const auto plan = PROBE_PLANS()[twin];
    if (twin == "scaled") {
      // Twin and probes own an Uplink and two levels of Compute, as the builds they are taken from do.
      const base::Array<bots::Step> start{base::make<bots::StepProgram>({.program = bots::UPLINK()}),
                                          base::make<bots::StepAugment>({.augment = "compute"})};
      const auto withUplink = [&](std::string name, base::Array<bots::Step> opening) {
        const auto copy = base::make<bots::BuildSpec>(*build(name, opening, plan));
        copy->uplink = "uplink";
        return copy;
      };
      book.set(twin, withUplink(twin, start.concat({base::make<bots::StepAugment>({.augment = "compute"})})));
      for (const auto& probe : SCALED_PROGRAMS().keys()) {
        book.set(base::cat(twin, "+", probe),
                 withUplink(base::cat(twin, "+", probe), start.concat({base::make<bots::StepProgram>({.program = SCALED_PROGRAMS()[probe]}),
                                                                       base::make<bots::StepAugment>({.augment = "compute"})})));
      }
      continue;
    }
    book.set(twin, build(twin, {}, plan));
    for (const auto& probe : PROBE_PROGRAMS().keys()) {
      book.set(base::cat(twin, "+", probe),
               build(base::cat(twin, "+", probe), {base::make<bots::StepProgram>({.program = PROBE_PROGRAMS()[probe]})}, plan));
    }
    for (const auto& probe : PROBE_AUGMENTS().keys()) {
      // A bot continues its Augment order at the place its number of levels points to. The probe's order is
      // turned by the levels it bought first, so that after them it buys exactly what its twin buys, in the
      // same order: the first exploratory run without this compared two different orders, and a probe of 44
      // Credits lost two matches in three.
      const auto levels = PROBE_AUGMENTS()[probe];
      const auto turned = plan.map(
          [&](std::string /*_*/, double i) { return plan[base::mod(base::mod(i - levels.length(), plan.length()) + plan.length(), plan.length())]; });
      book.set(base::cat(twin, "+", probe),
               build(base::cat(twin, "+", probe),
                     levels.map([&](std::string augment) -> bots::Step { return base::make<bots::StepAugment>({.augment = augment}); }), turned));
    }
  }
  return book;
}

/** The twin of a probe: the part of its name before the "+". */
std::string twinOf(std::string name) {
  return base::split(name, "+")[0];
}

}  // namespace cl::league
