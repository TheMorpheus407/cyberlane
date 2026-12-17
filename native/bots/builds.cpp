// The builds of the league's first comparison: six ways to spend Credits on Programs, one build without
// Programs that dodges, and one without Programs that does not. Each build is a list of purchases in order,
// the tactics for its Programs, and the Augments it keeps buying afterwards.
//
// These builds exist to test the price function, not to be good: each leans on one idea so that a wrong price
// for that idea shows up as a win rate out of line with the build's price.
#include "bots/builds.h"

#include "bots/kit.h"
#include "bots/shop.h"
#include "sim/programs/types.h"

namespace cl::bots {

static base::Json time(double seconds, double max = 1);
static base::Ref<sim::ProgramDef> NEEDLE();
static base::Ref<sim::ProgramDef> LANCE();
static base::Ref<sim::ProgramDef> LOCK();
static base::Ref<sim::ProgramDef> SPIKE();
static base::Ref<sim::ProgramDef> STING();
static base::Ref<sim::ProgramDef> THIRD();
static base::Ref<sim::ProgramDef> QUICKEN();
static base::Ref<sim::ProgramDef> BULWARK();
static base::Ref<sim::ProgramDef> PATCH();
static base::Ref<sim::ProgramDef> LUNGE();
static base::Ref<sim::ProgramDef> FINISH();
static base::Ref<sim::ProgramDef> SLIP();
static base::Ref<sim::ProgramDef> MIRE();
static base::Ref<sim::ProgramDef> PULSE();
static base::Array<base::Array<std::string>> M1_PLANS();

static base::Json time(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

base::Ref<sim::ProgramDef> UPLINK() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "uplink",
       .name = "Uplink",
       .root = base::JsonObject{{"block", "act.channel"},
                                {"seconds", 4},
                                {"breaksOnDamage", true},
                                {"charges", time(40)},
                                {"onComplete", base::JsonArray{base::JsonObject{{"block", "mob.teleport"}, {"to", "base"}}}}}});
  return value;
}

// ---- 1. skillshot poke ------------------------------------------------------------------------------------------

static base::Ref<sim::ProgramDef> NEEDLE() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "needle",
       .name = "Needle",
       .root =
           base::JsonObject{{"block", "act.active"},
                            {"castTime", 0.1},
                            {"charges", time(6)},
                            {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 25}}},
                            {"do", base::JsonArray{base::JsonObject{
                                       {"block", "del.line"},
                                       {"range", 13},
                                       {"width", 1.2},
                                       {"speed", 26},
                                       {"onHit", base::JsonArray{base::JsonObject{
                                                     {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 60}, {"compute", 0.6}}}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> LANCE() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "lance",
       .name = "Lance",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"castTime", 0.2},
           {"charges", time(9)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 45}}},
           {"do",
            base::JsonArray{base::JsonObject{
                {"block", "del.line"},
                {"range", 14},
                {"width", 1.6},
                {"speed", 22},
                {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 0.85}}},
                {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 60}, {"compute", 0.5}}}},
                                          base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 1.5}}}}}}}}});
  return value;
}

// ---- 2. targeted burst with a stun ------------------------------------------------------------------------------

static base::Ref<sim::ProgramDef> LOCK() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "lock",
       .name = "Lock",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(30)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 90}}},
           {"do", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 8},
                                                   {"affects", base::JsonArray{"operative"}},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 0.8}},
                                                                               base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> SPIKE() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "spike",
       .name = "Spike",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(8)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 45}}},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.target_enemy"},
                      {"range", 8},
                      {"affects", base::JsonArray{"operative"}},
                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                   {"amount", base::JsonObject{{"flat", 115}, {"compute", 0.8}}}}}}}}}}});
  return value;
}

// ---- 3. on-hit carrier ------------------------------------------------------------------------------------------

static base::Ref<sim::ProgramDef> STING() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "sting",
       .name = "Sting",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.on_attack_hit"},
                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                          {"amount", base::JsonObject{{"flat", 12}, {"weaponPower", 0.12}}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> THIRD() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "third",
       .name = "Third Strike",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                        {"every", 3},
                                        {"affects", base::JsonArray{"operative", "neutral"}},
                                        {"effects", base::JsonArray{base::JsonObject{
                                                        {"block", "dmg.direct"}, {"type", "override"}, {"pctOf", "max"}, {"pct", 0.05}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> QUICKEN() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "quicken",
       .name = "Quicken",
       .root =
           base::JsonObject{{"block", "act.active"},
                            {"charges", time(14)},
                            {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 40}}},
                            {"do", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.6}, {"seconds", 4}}}}}});
  return value;
}

// ---- 4. tank with shield and heal -------------------------------------------------------------------------------

static base::Ref<sim::ProgramDef> BULWARK() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "bulwark",
       .name = "Bulwark",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(12)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 60}, {"maxIntegrity", 0.08}}}, {"seconds", 4}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> PATCH() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "patch",
       .name = "Patch",
       .root =
           base::JsonObject{{"block", "act.active"},
                            {"charges", time(14)},
                            {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 50}}},
                            {"do", base::JsonArray{base::JsonObject{
                                       {"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 60}, {"maxIntegrity", 0.1}}}, {"seconds", 3}}}}}});
  return value;
}

// ---- 5. dash assassin -------------------------------------------------------------------------------------------

static base::Ref<sim::ProgramDef> LUNGE() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "lunge",
       .name = "Lunge",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(13)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.target_enemy"},
                      {"range", 7},
                      {"affects", base::JsonArray{"operative"}},
                      {"effects", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 7}, {"speed", 40}, {"toward", "target"}},
                                                  base::JsonObject{{"block", "dmg.direct"},
                                                                   {"type", "kinetic"},
                                                                   {"amount", base::JsonObject{{"flat", 15}, {"weaponPower", 0.6}}}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> FINISH() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "finish",
       .name = "Finish",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(10)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 30}}},
           {"do",
            base::JsonArray{base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 6},
                {"affects", base::JsonArray{"operative"}},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "cnd.hp"},
                                {"below", 0.4},
                                {"then",
                                 base::JsonArray{base::JsonObject{
                                     {"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", base::JsonObject{{"flat", 140}, {"weaponPower", 1}}}}}},
                                {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", 40}}}}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> SLIP() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "slip",
       .name = "Slip",
       .root = base::JsonObject{{"block", "act.active"},
                                {"charges", time(14)},
                                {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 40}}},
                                {"do", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 7}, {"speed", 35}}}}}});
  return value;
}

// ---- 6. zone control --------------------------------------------------------------------------------------------

static base::Ref<sim::ProgramDef> MIRE() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "mire",
       .name = "Mire",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(10)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 50}}},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.circle"},
                      {"range", 11},
                      {"radius", 2.6},
                      {"delay", 0.4},
                      {"atPoint", base::JsonArray{base::JsonObject{
                                      {"block", "wld.zone"},
                                      {"radius", 2.6},
                                      {"seconds", 3},
                                      {"interval", 0.5},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                                   {"amount", base::JsonObject{{"flat", 8}, {"compute", 0.1}}}},
                                                                  base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 0.75}}}}}}}}}}}});
  return value;
}

static base::Ref<sim::ProgramDef> PULSE() {
  static thread_local const base::Ref<sim::ProgramDef> value = base::make<sim::ProgramDef>(
      {.id = "pulse",
       .name = "Pulse",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", time(15)},
           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}},
           {"do",
            base::JsonArray{base::JsonObject{
                {"block", "del.nova"},
                {"radius", 3.5},
                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 40}, {"compute", 0.4}}}},
                                            base::JsonObject{{"block", "cc.knockback"}, {"distance", 2}}}}}}}}});
  return value;
}

static base::Array<base::Array<std::string>> M1_PLANS() {
  static thread_local const base::Array<base::Array<std::string>> value = {{"weapon", "integrity", "weapon", "fireRate", "plating"},
                                                                           {"weapon", "weapon", "fireRate", "integrity", "plating"},
                                                                           {"integrity", "weapon", "plating", "weapon", "fireRate", "mobility"}};
  return value;
}

base::Record<base::Ref<BuildSpec>> BUILDS() {
  static thread_local const base::Record<base::Ref<BuildSpec>> value = {
      {"poke", base::make<BuildSpec>(
                   {.name = "poke",
                    .idea = "Skillshots from range: cheap delivery that a dodging opponent can leave.",
                    .opening = {base::make<StepProgram>({.program = NEEDLE()}), base::make<StepProgram>({.program = UPLINK()}),
                                base::make<StepAugment>({.augment = "compute"}), base::make<StepProgram>({.program = LANCE()}),
                                base::make<StepAugment>({.augment = "compute"}), base::make<StepAugment>({.augment = "integrity"})},
                    .kit = {base::make<KitEntry>({.id = "needle", .use = Tactic::shot, .range = 13, .speed = 26, .windup = 0.1, .bandwidth = 25}),
                            base::make<KitEntry>(
                                {.id = "lance", .use = Tactic::shot, .range = 14, .speed = 22, .windup = 0.2, .bandwidth = 45, .farm = true})},
                    .plans = {{"compute", "integrity", "compute", "bandwidth", "weapon", "plating"}},
                    .dodge = false,
                    .uplink = "uplink"})},
      {"burst", base::make<BuildSpec>({.name = "burst",
                                       .idea = "Instant targeted hard control and damage: nothing to dodge, priced as the expensive case.",
                                       .opening = {base::make<StepProgram>({.program = SPIKE()}), base::make<StepProgram>({.program = UPLINK()}),
                                                   base::make<StepAugment>({.augment = "compute"}), base::make<StepProgram>({.program = LOCK()}),
                                                   base::make<StepAugment>({.augment = "integrity"})},
                                       .kit = {base::make<KitEntry>({.id = "lock", .use = Tactic::target, .range = 8, .bandwidth = 90}),
                                               base::make<KitEntry>({.id = "spike", .use = Tactic::target, .range = 8, .bandwidth = 45})},
                                       .plans = {{"compute", "integrity", "compute", "weapon", "plating", "bandwidth"}},
                                       .dodge = false,
                                       .uplink = "uplink"})},
      {"onhit", base::make<BuildSpec>({.name = "onhit",
                                       .idea = "Daemons on basic attacks plus fire rate: value that multiplies with the Augments.",
                                       .opening = {base::make<StepProgram>({.program = STING()}), base::make<StepAugment>({.augment = "integrity"}),
                                                   base::make<StepProgram>({.program = UPLINK()}), base::make<StepAugment>({.augment = "fireRate"}),
                                                   base::make<StepProgram>({.program = THIRD()}), base::make<StepAugment>({.augment = "integrity"}),
                                                   base::make<StepProgram>({.program = QUICKEN()})},
                                       .kit = {base::make<KitEntry>({.id = "quicken", .use = Tactic::buff, .range = 6, .energy = 40})},
                                       .plans = {{"fireRate", "weapon", "integrity", "fireRate", "plating", "weapon"}},
                                       .dodge = false,
                                       .uplink = "uplink"})},
      {"tank",
       base::make<BuildSpec>({.name = "tank",
                              .idea = "Shield and healing on top of Integrity: defences priced as if always in time.",
                              .opening = {base::make<StepProgram>({.program = BULWARK()}), base::make<StepAugment>({.augment = "integrity"}),
                                          base::make<StepProgram>({.program = UPLINK()}), base::make<StepProgram>({.program = PATCH()}),
                                          base::make<StepAugment>({.augment = "plating"})},
                              .kit = {base::make<KitEntry>({.id = "bulwark", .use = Tactic::shield, .range = 0, .bandwidth = 40, .below = 0.85}),
                                      base::make<KitEntry>({.id = "patch", .use = Tactic::heal, .range = 0, .bandwidth = 50, .below = 0.6})},
                              .plans = {{"integrity", "weapon", "plating", "integrity", "firewall", "weapon"}},
                              .dodge = false,
                              .uplink = "uplink"})},
      {"assassin",
       base::make<BuildSpec>({.name = "assassin",
                              .idea = "A targeted dash and a finisher: mobility priced as a defence, used as an attack.",
                              .opening = {base::make<StepProgram>({.program = LUNGE()}), base::make<StepAugment>({.augment = "weapon"}),
                                          base::make<StepProgram>({.program = UPLINK()}), base::make<StepProgram>({.program = FINISH()}),
                                          base::make<StepProgram>({.program = SLIP()})},
                              .kit = {base::make<KitEntry>({.id = "finish", .use = Tactic::target, .range = 6, .energy = 30, .below = 0.4}),
                                      base::make<KitEntry>({.id = "lunge", .use = Tactic::gapclose, .range = 7, .energy = 50}),
                                      base::make<KitEntry>({.id = "slip", .use = Tactic::escape, .range = 0, .energy = 40})},
                              .plans = {{"weapon", "weapon", "integrity", "mobility", "weapon", "fireRate"}},
                              .dodge = false,
                              .uplink = "uplink"})},
      {"zone", base::make<BuildSpec>(
                   {.name = "zone",
                    .idea = "Ground areas and a push: effects that a moving target leaves quickly.",
                    // Pulse first: since balance round 2 (the ground of a zone and a slow cost twice as much) Mire costs about
                    // twice the starting Credits.
                    .opening = {base::make<StepProgram>({.program = PULSE()}), base::make<StepProgram>({.program = UPLINK()}),
                                base::make<StepAugment>({.augment = "compute"}), base::make<StepProgram>({.program = MIRE()}),
                                base::make<StepAugment>({.augment = "integrity"})},
                    .kit = {base::make<KitEntry>({.id = "pulse", .use = Tactic::nova, .range = 3.5, .bandwidth = 40}),
                            base::make<KitEntry>({.id = "mire", .use = Tactic::circle, .range = 11, .delay = 0.4, .bandwidth = 50, .farm = true})},
                    .plans = {{"compute", "integrity", "compute", "bandwidth", "plating", "weapon"}},
                    .dodge = false,
                    .uplink = "uplink"})},
      {"dodger", base::make<BuildSpec>({.name = "dodger",
                                        .idea = "No Programs. Buys Augments and leaves every shot, wind-up and zone that geometry lets it leave.",
                                        .opening = {},
                                        .kit = {},
                                        .plans = M1_PLANS(),
                                        .dodge = true,
                                        .uplink = base::none})},
      {"augments", base::make<BuildSpec>({.name = "augments",
                                          .idea = "No Programs and no dodging: the M1 laner, as the baseline.",
                                          .opening = {},
                                          .kit = {},
                                          .plans = M1_PLANS(),
                                          .dodge = false,
                                          .uplink = base::none})}};
  return value;
}

base::Array<std::string> BUILD_NAMES() {
  static thread_local const base::Array<std::string> value = {"poke", "burst", "onhit", "tank", "assassin", "zone", "dodger", "augments"};
  return value;
}

}  // namespace cl::bots
