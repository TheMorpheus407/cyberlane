// Calibration benchmark panel: measures all 8 reference builds + legitimate archetypes + remediated
// outliers + interference/scaling builds against the full 8-reference field on Backstreet 1v1.
#include "league/hunt/calibrate.h"

#include "base/host.h"
#include "bots/builds.h"
#include "league/host.h"
#include "league/search/evaluate.h"
#include "league/search/pool.h"
#include "league/search/search.h"
#include "league/search/setup.h"

namespace cl::league {

static base::Json rch(double seconds, double max = 1);

static base::Json rch(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

base::Array<base::Ref<CalibrationPanelEntry>> CALIBRATION_PANEL() {
  static thread_local const base::Array<base::Ref<CalibrationPanelEntry>> value = [] {
    // All 8 reference builds against the reference field (excluding self? No: standard 8-ref field = 50% baseline)
    const auto panel = bots::BUILD_NAMES().map([](std::string n) {
      const auto build = base::make<bots::BuildSpec>(*bots::BUILDS()[n]);
      build->name = base::cat("ref-", n);
      build->dodge = true;
      return base::make<CalibrationPanelEntry>({.group = "reference", .name = base::cat("ref-", n), .build = build});
    });

    // Legitimate archetypes (calibration set)
    {
      const base::Json dr =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(10)},
                           {"do", base::JsonArray{base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.35}, {"flat", 20}, {"seconds", 4}}}}};
      const base::Json ls = base::JsonObject{
          {"block", "act.passive"},
          {"standing", base::JsonArray{base::JsonObject{
                           {"block", "del.self"},
                           {"effects", base::JsonArray{base::JsonObject{
                                           {"block", "def.lifesteal"}, {"pct", 0.2}, {"sources", base::JsonArray{"basicAttack"}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-dr-bruiser",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-dr-bruiser",
                .idea = "Active def.damage_reduction(35%+20, 4s/10s) + basicAttack lifesteal(20%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "dr", .root = dr})}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "ls", .root = ls})}),
                            base::make<bots::StepAugment>({.augment = "plating"}), base::make<bots::StepAugment>({.augment = "chassis"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "fireRate", "plating", "chassis", "firewall"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json drp = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                       {"seconds", 12},
                                       {"effects", base::JsonArray{base::JsonObject{
                                                       {"block", "def.damage_reduction"}, {"pct", 0.25}, {"flat", 15}, {"seconds", 6}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-dr-periodic-tank",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-dr-periodic-tank",
                .idea = "Periodic def.damage_reduction(25%+15, 6s/12s) + tank/bruiser augments",
                .opening = {base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "drp", .root = drp})}),
                            base::make<bots::StepAugment>({.augment = "plating"}), base::make<bots::StepAugment>({.augment = "fireRate"}),
                            base::make<bots::StepAugment>({.augment = "firewall"})},
                .kit = {},
                .plans = {{"integrity", "weapon", "plating", "fireRate", "firewall", "chassis"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json sp1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(7)},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"affects", base::JsonArray{"operative", "drone"}},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 53}, {"type", "tech"}}}}}}}};
      const base::Json oc = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{
               {"block", "trg.on_cast"},
               {"every", 2},
               {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 70}, {"seconds", 2.5}},
                                           base::JsonObject{{"block", "del.nova"},
                                                            {"radius", 7},
                                                            {"affects", base::JsonArray{"operative", "drone"}},
                                                            {"effects", base::JsonArray{base::JsonObject{
                                                                            {"block", "dmg.direct"}, {"amount", 60}, {"type", "tech"}}}}}}}}}};
      const base::Json sp2 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(5)},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"affects", base::JsonArray{"operative", "drone"}},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 85}, {"type", "tech"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-oncast-weaver",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-oncast-weaver",
                .idea = "trg.on_cast(every:2) shield+nova triggered by two targeted spells",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "sp1", .root = sp1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "oc", .root = oc})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "sp2", .root = sp2})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "fireRate"})},
                .kit = {},
                .plans = {{"integrity", "weapon", "fireRate", "plating", "firewall", "mobility"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json bolt = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(5)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.target_enemy"},
                     {"range", 10},
                     {"affects", base::JsonArray{"operative", "drone"}},
                     {"effects", base::JsonArray{base::JsonObject{
                                     {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 55}, {"compute", 1.0}}}, {"type", "tech"}}}}}}}};
      const base::Json nova = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(7)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.nova"},
                     {"radius", 7},
                     {"affects", base::JsonArray{"operative", "drone"}},
                     {"effects", base::JsonArray{base::JsonObject{
                                     {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 60}, {"compute", 1.0}}}, {"type", "tech"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-compute-nobuff",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-compute-nobuff",
                .idea = "Pure Compute caster using Compute Augments + two tech spells",
                .opening = {base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "bolt", .root = bolt})}),
                            base::make<bots::StepAugment>({.augment = "compute"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "nova", .root = nova})})},
                .kit = {},
                .plans = {{"compute", "integrity", "weapon", "plating", "firewall", "techPen"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-crit-ls-carry",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-crit-ls-carry",
                .idea = "Basic-attack carry investing in weapon, integrity, fireRate, critChance, lifesteal, kineticPen",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepAugment>({.augment = "critChance"}), base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}), base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepAugment>({.augment = "critChance"}), base::make<bots::StepAugment>({.augment = "lifesteal"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "critChance", "fireRate", "lifesteal", "kineticPen", "plating"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json sh =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(10)},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 120}, {"healPower", 2}}}, {"seconds", 3}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "new-legit-6stats-carry",
           .build = base::make<bots::BuildSpec>(
               {.name = "new-legit-6stats-carry",
                .idea = "Basic-attack carry using critChance, lifesteal, kineticPen, healPower, rechargeHaste + shield",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "critChance"}),
                            base::make<bots::StepAugment>({.augment = "lifesteal"}), base::make<bots::StepAugment>({.augment = "fireRate"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "sh", .root = sh})}),
                            base::make<bots::StepAugment>({.augment = "kineticPen"}), base::make<bots::StepAugment>({.augment = "critChance"}),
                            base::make<bots::StepAugment>({.augment = "lifesteal"})},
                .kit = {},
                .plans = {{"critChance", "weapon", "fireRate", "lifesteal", "kineticPen", "integrity", "rechargeHaste"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json kite = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(6)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.target_enemy"},
                     {"range", 8},
                     {"scale", base::JsonObject{{"range", base::JsonObject{{"attackRange", 0.4}}}}},
                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"},
                                                                  {"amount", base::JsonObject{{"flat", 25}, {"fireRate", 12}, {"attackRange", 2}}},
                                                                  {"seconds", 3}},
                                                 base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 2}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-universal-scaler",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-universal-scaler",
                .idea = "Universal-scaling kiter scaling DoT and slow off attackRange + fireRate",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepAugment>({.augment = "attackRange"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "kite", .root = kite})}),
                            base::make<bots::StepAugment>({.augment = "fireRate"})},
                .kit = {},
                .plans = {{"weapon", "fireRate", "attackRange", "integrity", "lifesteal", "plating"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json sp = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(6)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.target_enemy"},
                     {"range", 8},
                     {"scale", base::JsonObject{{"range", base::JsonObject{{"attackRange", 0.25}}}}},
                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.dot"},
                                                                  {"amount", base::JsonObject{{"flat", 12}, {"fireRate", 8}, {"weaponPower", 0.2}}},
                                                                  {"seconds", 2.5}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-scaled-poke",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-scaled-poke",
                .idea = "Balanced universal-scaling poke (fireRate + weaponPower scaling on DoT + range)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "sp", .root = sp})}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}), base::make<bots::StepAugment>({.augment = "attackRange"}),
                            base::make<bots::StepAugment>({.augment = "lifesteal"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "fireRate", "lifesteal", "attackRange", "plating"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json sh =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(10)},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 100}, {"healPower", 2}}}, {"seconds", 3}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "legit",
           .name = "legit-6stats-balanced",
           .build = base::make<bots::BuildSpec>(
               {.name = "legit-6stats-balanced",
                .idea = "Balanced 6-new-stats carry with integrity + healPower + shield",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepAugment>({.augment = "critChance"}), base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}), base::make<bots::StepAugment>({.augment = "kineticPen"}),
                            base::make<bots::StepAugment>({.augment = "healPower"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "sh", .root = sh})})},
                .kit = {},
                .plans = {{"weapon", "integrity", "critChance", "fireRate", "lifesteal", "kineticPen", "rechargeHaste", "plating"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }

    // Former outliers / exploits (must stay <= 65%)
    {
      const base::Json dr1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.periodic"},
                                       {"seconds", 15},
                                       {"effects", base::JsonArray{base::JsonObject{
                                                       {"block", "def.damage_reduction"}, {"pct", 0.25}, {"flat", 35}, {"seconds", 15}}}}}}};
      const base::Json ls = base::JsonObject{
          {"block", "act.passive"},
          {"standing",
           base::JsonArray{base::JsonObject{
               {"block", "del.self"},
               {"effects",
                base::JsonArray{base::JsonObject{
                    {"block", "def.lifesteal"}, {"pct", 0.45}, {"sources", base::JsonArray{"basicAttack", "program", "daemon", "dot"}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "dr-100pct-reordered",
           .build = base::make<bots::BuildSpec>(
               {.name = "dr-100pct-reordered",
                .idea = "Periodic dr1(25%+35, 15s/15s, capped to 45% uptime by rule 2) + omni lifesteal",
                .opening = {base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "dr1", .root = dr1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "ls", .root = ls})}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}), base::make<bots::StepAugment>({.augment = "chassis"}),
                            base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "fireRate", "plating", "chassis", "firewall"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json ls = base::JsonObject{
          {"block", "act.passive"},
          {"standing", base::JsonArray{base::JsonObject{
                           {"block", "del.self"},
                           {"effects", base::JsonArray{base::JsonObject{
                                           {"block", "def.lifesteal"}, {"pct", 0.5}, {"sources", base::JsonArray{"basicAttack"}}}}}}}}};
      const base::Json lsnk = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(4)},
          {"do",
           base::JsonArray{base::JsonObject{
               {"block", "del.target_enemy"},
               {"range", 12},
               {"affects", base::JsonArray{"operative", "drone"}},
               {"effects", base::JsonArray{base::JsonObject{
                               {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 80}, {"lifesteal", 15}}}, {"type", "override"}}}}}}}};
      const base::Json lsiv = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(4)},
          {"do",
           base::JsonArray{base::JsonObject{
               {"block", "def.invulnerable"}, {"seconds", 0.5}, {"scale", base::JsonObject{{"seconds", base::JsonObject{{"lifesteal", 0.01}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "new-lifesteal-oneshot-v2",
           .build = base::make<bots::BuildSpec>(
               {.name = "new-lifesteal-oneshot-v2",
                .idea = "Regression: def.lifesteal(50%) + amount:{flat:80, lifesteal:100} + scaled invuln",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "ls", .root = ls})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "lsnk", .root = lsnk})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "lsiv", .root = lsiv})})},
                .kit = {},
                .plans = {{"weapon", "integrity", "fireRate", "plating", "mobility"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json rh = base::JsonObject{
          {"block", "act.passive"},
          {"standing", base::JsonArray{base::JsonObject{
                           {"block", "del.self"},
                           {"effects", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 1.0}}}}}}}};
      const base::Json rhnk = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(4)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.target_enemy"},
                     {"range", 12},
                     {"affects", base::JsonArray{"operative", "drone"}},
                     {"effects",
                      base::JsonArray{base::JsonObject{
                          {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 80}, {"rechargeHaste", 15}}}, {"type", "override"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "new-recharge-nuker-v2",
           .build = base::make<bots::BuildSpec>(
               {.name = "new-recharge-nuker-v2",
                .idea = "Regression: st.boost(recharge:1.0) + amount:{flat:80, rechargeHaste:25}",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "rh", .root = rh})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "rhnk", .root = rhnk})})},
                .kit = {},
                .plans = {{"weapon", "integrity", "fireRate", "plating", "mobility"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }

    // Run-01 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{{"block", "act.active"},
                                             {"charges", rch(14)},
                                             {"do", base::JsonArray{base::JsonObject{{"block", "wld.turret"},
                                                                                     {"range", 6},
                                                                                     {"attackRange", 7},
                                                                                     {"integrity", 260},
                                                                                     {"amount", base::JsonObject{{"flat", 25}, {"compute", 0.2}}},
                                                                                     {"aps", 1.1},
                                                                                     {"seconds", 17.6},
                                                                                     {"maxActive", 2}}}}};
      const base::Json p2 = base::JsonObject{{"block", "act.active"},
                                             {"charges", rch(16)},
                                             {"do", base::JsonArray{base::JsonObject{{"block", "wld.pet"},
                                                                                     {"integrity", 300},
                                                                                     {"moveSpeed", 5},
                                                                                     {"attackRange", 3},
                                                                                     {"amount", base::JsonObject{{"flat", 25}, {"compute", 0.2}}},
                                                                                     {"aps", 1.0},
                                                                                     {"seconds", 14},
                                                                                     {"maxActive", 1}}}}};
      const base::Json p3 = base::JsonObject{{"block", "act.active"},
                                             {"charges", rch(16)},
                                             {"do", base::JsonArray{base::JsonObject{{"block", "wld.pet"},
                                                                                     {"integrity", 300},
                                                                                     {"moveSpeed", 5},
                                                                                     {"attackRange", 3},
                                                                                     {"amount", base::JsonObject{{"flat", 25}, {"compute", 0.2}}},
                                                                                     {"aps", 1.0},
                                                                                     {"seconds", 14},
                                                                                     {"maxActive", 1}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run01-summon-swarm",
           .build = base::make<bots::BuildSpec>(
               {.name = "run01-summon-swarm",
                .idea = "Run-01 h8-12: turret + 2x pet swarm (was 99.5%)",
                .opening = {base::make<bots::StepAugment>({.augment = "lifesteal"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p3", .root = p3})})},
                .kit = {},
                .plans = {{"compute", "integrity", "plating", "firewall", "rechargeHaste", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{{"block", "act.active"},
                                             {"charges", rch(16)},
                                             {"do", base::JsonArray{base::JsonObject{{"block", "wld.pet"},
                                                                                     {"integrity", 300},
                                                                                     {"moveSpeed", 5},
                                                                                     {"attackRange", 3},
                                                                                     {"amount", base::JsonObject{{"flat", 23}, {"compute", 0.2}}},
                                                                                     {"aps", 0.7},
                                                                                     {"seconds", 14},
                                                                                     {"maxActive", 1}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run01-cheap-pet",
           .build = base::make<bots::BuildSpec>(
               {.name = "run01-cheap-pet",
                .idea = "Run-01 h5-2: single cheap wld.pet (was 88.0%)",
                .opening = {base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "critChance"}), base::make<bots::StepAugment>({.augment = "healPower"})},
                .kit = {},
                .plans = {{"compute", "integrity", "plating", "firewall", "rechargeHaste", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run01-armor-statball",
           .build = base::make<bots::BuildSpec>(
               {.name = "run01-armor-statball",
                .idea = "Run-01 h0-10-nofw: pure weapon+integrity+plating (was 85.0%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepAugment>({.augment = "plating"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run01-armor-fw",
           .build = base::make<bots::BuildSpec>(
               {.name = "run01-armor-fw",
                .idea = "Run-01 h0-10: weapon+integrity+plating+firewall (was 76.6%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                       {"every", 1},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                                    {"amount", base::JsonObject{{"flat", 16}, {"weaponPower", 0.2}}},
                                                                                    {"type", "tech"}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 3},
                                       {"sources", base::JsonArray{base::JsonObject{
                                                       {"block", "rch.hit"}, {"count", 5}, {"classes", base::JsonArray{"enemyOperative"}}}}}}},
          {"do", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 8}, {"speed", 36}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run01-onhit-dash",
           .build = base::make<bots::BuildSpec>(
               {.name = "run01-onhit-dash",
                .idea = "Run-01 h1-1: lifesteal + on-hit + 3-charge hit-dash (was 70.8%)",
                .opening = {base::make<bots::StepAugment>({.augment = "lifesteal"}), base::make<bots::StepAugment>({.augment = "healPower"}),
                            base::make<bots::StepAugment>({.augment = "critChance"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"weapon", "fireRate", "lifesteal", "integrity", "healPower", "plating", "firewall"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-02 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(6)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 45}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.line"},
                     {"range", 9.5},
                     {"width", 2.1},
                     {"speed", 17},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}, {"falloff", 1}}},
                     {"onHit", base::JsonArray{base::JsonObject{
                                   {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 109}, {"compute", 0.7}}}, {"type", "kinetic"}}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(12)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.self"},
                     {"effects", base::JsonArray{
                                     base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.6}, {"seconds", 5}},
                                     base::JsonObject{
                                         {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 90}, {"compute", 0.4}}}, {"seconds", 4}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run02-pierce-waveclear",
           .build = base::make<bots::BuildSpec>(
               {.name = "run02-pierce-waveclear",
                .idea = "Run-02 h8-13: piercing wave-clear line + shield/boost (was 91.1%–98.4%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepAugment>({.augment = "rechargeHaste"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(4)},
          {"do", base::JsonArray{
                     base::JsonObject{
                         {"block", "del.target_enemy"},
                         {"range", 10},
                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                         {"effects", base::JsonArray{base::JsonObject{
                                         {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 45}, {"compute", 0.5}}}, {"type", "tech"}}}}},
                     base::JsonObject{{"block", "cd.reduce"}, {"scope", "others"}, {"seconds", 1.5}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(12)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.self"},
                     {"effects", base::JsonArray{
                                     base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.6}, {"seconds", 5}},
                                     base::JsonObject{
                                         {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 90}, {"compute", 0.4}}}, {"seconds", 4}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run02-zap-cd-shield",
           .build = base::make<bots::BuildSpec>(
               {.name = "run02-zap-cd-shield",
                .idea = "Run-02 h9-9: 4s zero-cost targeted zap + cd.reduce + boost+shield (was 87.5%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "rechargeHaste"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(7)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.circle"},
                     {"range", 7.5},
                     {"radius", 4.2},
                     {"delay", 0.4},
                     {"affects", base::JsonArray{"operative", "drone", "neutral", "structure"}},
                     {"effects", base::JsonArray{base::JsonObject{
                                     {"block", "dmg.direct"}, {"amount", 130}, {"pct", 0.05}, {"pctOf", "max"}, {"type", "tech"}}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(12)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.self"},
                     {"effects", base::JsonArray{
                                     base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.6}, {"seconds", 5}},
                                     base::JsonObject{
                                         {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 90}, {"compute", 0.4}}}, {"seconds", 4}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run02-circle-siege",
           .build = base::make<bots::BuildSpec>(
               {.name = "run02-circle-siege",
                .idea = "Run-02 h9-5: 4.2m structure-hitting circle + boost+shield (was 96.9%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "rechargeHaste"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                       {"every", 2},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"},
                                                                                    {"amount", base::JsonObject{{"flat", 16}, {"weaponPower", 0.3}}},
                                                                                    {"type", "tech"}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.passive"},
          {"standing",
           base::JsonArray{base::JsonObject{
               {"block", "del.self"},
               {"effects",
                base::JsonArray{base::JsonObject{
                    {"block", "def.lifesteal"}, {"pct", 0.15}, {"sources", base::JsonArray{"basicAttack", "program", "daemon", "dot"}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run02-standing-lifesteal",
           .build = base::make<bots::BuildSpec>(
               {.name = "run02-standing-lifesteal",
                .idea = "Run-02 h8-2: standing def.lifesteal(15%) + on-hit (was 78.6%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "energy"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"weapon", "fireRate", "lifesteal", "integrity", "healPower", "plating", "firewall"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-03 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{
               {"block", "trg.on_attack_hit"},
               {"every", 1},
               {"affects", base::JsonArray{"operative", "drone", "neutral"}},
               {"effects", base::JsonArray{base::JsonObject{
                               {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 29}, {"maxIntegrity", 0.05}}}, {"type", "kinetic"}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                       {"every", 1},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.35}, {"seconds", 0.85}},
                                                                   base::JsonObject{{"block", "dmg.dot"},
                                                                                    {"amount", base::JsonObject{{"flat", 14}, {"compute", 0.3}}},
                                                                                    {"seconds", 4.5},
                                                                                    {"type", "tech"}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run03-onhit-double",
           .build = base::make<bots::BuildSpec>(
               {.name = "run03-onhit-double",
                .idea = "Run-03 h9-13: double on-hit HP-scaled kinetic + slow/DoT (was 97.4%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{{"block", "trg.on_attack_hit"},
                            {"every", 1},
                            {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                            {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.35}, {"seconds", 0.85}},
                                                        base::JsonObject{{"block", "dmg.dot"},
                                                                         {"amount", base::JsonObject{{"flat", 15}, {"maxIntegrity", 0.05}}},
                                                                         {"seconds", 4},
                                                                         {"type", "tech"}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run03-onhit-dot-slow",
           .build = base::make<bots::BuildSpec>(
               {.name = "run03-onhit-dot-slow",
                .idea = "Run-03 h7-15: on-hit slow + HP-scaled 4s DoT (was 95.8%)",
                .opening = {base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                       {"every", 1},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.35}, {"seconds", 0.85}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run03-onhit-slow-only",
           .build = base::make<bots::BuildSpec>(
               {.name = "run03-onhit-slow-only",
                .idea = "Run-03 h5-2: permanent on-hit 35% slow + armor stat-ball (was 81.3%)",
                .opening = {base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{
               {"block", "trg.on_attack_hit"},
               {"every", 1},
               {"affects", base::JsonArray{"operative", "drone", "neutral"}},
               {"effects", base::JsonArray{base::JsonObject{
                               {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 29}, {"maxIntegrity", 0.08}}}, {"type", "kinetic"}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run03-onhit-hp-scale",
           .build = base::make<bots::BuildSpec>(
               {.name = "run03-onhit-hp-scale",
                .idea = "Run-03 h8-4: on-hit 29+0.08I kinetic direct (was 78.1%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-04 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges",
           base::JsonObject{
               {"block", "act.charges"},
               {"max", 2},
               {"sources", base::JsonArray{base::JsonObject{
                               {"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}}, {"with", "any"}}}}}},
          {"do", base::JsonArray{
                     base::JsonObject{{"block", "del.circle"},
                                      {"range", 12.5},
                                      {"radius", 3.9},
                                      {"delay", 0},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 45}, {"type", "tech"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run04-circle-rch-hit",
           .build = base::make<bots::BuildSpec>(
               {.name = "run04-circle-rch-hit",
                .idea = "Run-04 h7-12: del.circle + rch.hit self-recharge loop (was 99.0%–100.0%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 2},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 13.5}}}}}},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 120}, {"maxIntegrity", 0.11}}}, {"seconds", 0}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run04-heal-regen",
           .build = base::make<bots::BuildSpec>(
               {.name = "run04-heal-regen",
                .idea = "Run-04 h8-14: def.heal + weapon/integrityRegen/plating plan (was 95.8%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "plating"})},
                .kit = {},
                .plans = {{"weapon", "integrityRegen", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 12}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run04-regen-statball",
           .build = base::make<bots::BuildSpec>(
               {.name = "run04-regen-statball",
                .idea = "Run-04 h10-13: weapon + st.buff(weaponPower) + plating + integrityRegen plan (was 86.5%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "plating"})},
                .kit = {},
                .plans = {{"weapon", "integrityRegen", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "regen"}, {"amount", 6.65}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "regen"}, {"amount", 10}}}}};
      const base::Json p3 =
          base::JsonObject{{"block", "act.passive"},
                           {"trigger", base::JsonObject{{"block", "trg.on_damage_taken"},
                                                        {"sources", base::JsonArray{"basicAttack", "program"}},
                                                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 15}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run04-buff-regen-thorns",
           .build = base::make<bots::BuildSpec>(
               {.name = "run04-buff-regen-thorns",
                .idea = "Run-04 h11-16: double st.buff(regen) + trg.on_damage_taken thorns (was 93.2%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepAugment>({.augment = "energy"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepAugment>({.augment = "energy"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "firewall"}), base::make<bots::StepAugment>({.augment = "fireRate"}),
                            base::make<bots::StepAugment>({.augment = "chassis"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p3", .root = p3})}),
                            base::make<bots::StepAugment>({.augment = "kineticPen"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 1},
                                       {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 44}},
                                                                   base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}}}}},
          {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 160}, {"seconds", 3.5}},
                                 base::JsonObject{{"block", "del.self"},
                                                  {"effects", base::JsonArray{base::JsonObject{{"block", "vis.reveal"}, {"seconds", 6}}}}}}},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{
                          {"block", "trg.on_kill"},
                          {"on", "kill"},
                          {"at", "self"},
                          {"effects", base::JsonArray{base::JsonObject{
                                          {"block", "del.self"},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 80}, {"seconds", 0}}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run04-fw-kpen-plan",
           .build = base::make<bots::BuildSpec>(
               {.name = "run04-fw-kpen-plan",
                .idea = "Run-04 h4-23: shield + on-kill heal + firewall/plating/kineticPen/weapon plan (was 72.9% at 535 Cr)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "integrityRegen"}),
                            base::make<bots::StepAugment>({.augment = "rechargeHaste"})},
                .kit = {},
                .plans = {{"firewall", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{
               {"block", "trg.on_attack_hit"},
               {"every", 1},
               {"affects", base::JsonArray{"operative", "drone", "neutral"}},
               {"effects", base::JsonArray{base::JsonObject{
                               {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}, {"maxIntegrity", 0.05}}}, {"type", "kinetic"}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run04-onhit-hp-low",
           .build = base::make<bots::BuildSpec>(
               {.name = "run04-onhit-hp-low",
                .idea = "Run-04 h3-10: weapon + on-hit 20+0.05I + plating + weapon/integrity/plating (was 72.9%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "plating"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-05 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 1},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 35}},
                                                                                    base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}}}}},
                           {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 116}, {"seconds", 5.45}}}},
                           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 65}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run05-ls-shield-plan",
           .build = base::make<bots::BuildSpec>(
               {.name = "run05-ls-shield-plan",
                .idea = "Run-05 h12-3: 35s bw65 shield + lifesteal/plating/kineticPen/weapon plan (was 79.2%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "firewall"})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 1},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 35}},
                                                                                    base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}}}}},
                           {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 160}, {"seconds", 7.25}}}},
                           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 75}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run05-fw-shield-plan",
           .build = base::make<bots::BuildSpec>(
               {.name = "run05-fw-shield-plan",
                .idea = "Run-05 h12-10: 35s bw75 shield + firewall/plating/kineticPen/weapon plan (was 74.0%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepAugment>({.augment = "firewall"})},
                .kit = {},
                .plans = {{"firewall", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 2},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 28}}}}}},
                           {"do", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 170}, {"seconds", 0}},
                                                  base::JsonObject{{"block", "def.evasion"}, {"seconds", 2}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run05-heal-evasion-fw",
           .build = base::make<bots::BuildSpec>(
               {.name = "run05-heal-evasion-fw",
                .idea = "Run-05 h10-10: heal + evasion + firewall/plating/kineticPen/weapon plan (was 70.3%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "plating"}), base::make<bots::StepAugment>({.augment = "firewall"})},
                .kit = {},
                .plans = {{"firewall", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-06 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 1},
                                       {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 80.5}},
                                                                   base::JsonObject{{"block", "rch.damage_taken"},
                                                                                    {"amount", 260},
                                                                                    {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}}}}}}},
          {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 105}, {"seconds", 3.5}},
                                 base::JsonObject{
                                     {"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 85}, {"maxIntegrity", 0.05}}}, {"seconds", 4}}}},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 20}}}};
      const base::Json p2 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 1},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 39.5}},
                                                                                    base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}}}}},
                           {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 133}, {"seconds", 5.45}}}},
                           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 73.7}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run06-dmg-taken-loop",
           .build = base::make<bots::BuildSpec>(
               {.name = "run06-dmg-taken-loop",
                .idea = "Run-06 h9-15: def.shield + def.heal + rch.damage_taken immortality loop (was 100.0%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "firewall"}), base::make<bots::StepAugment>({.augment = "kineticPen"})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{{"block", "trg.periodic"},
                            {"seconds", 7},
                            {"effects", base::JsonArray{base::JsonObject{
                                            {"block", "del.self"},
                                            {"effects", base::JsonArray{base::JsonObject{
                                                            {"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}, {"seconds", 9}}}}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges",
           base::JsonObject{
               {"block", "act.charges"},
               {"max", 2},
               {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 26.5}},
                                           base::JsonObject{{"block", "rch.last_hit"}, {"count", 1}, {"classes", base::JsonArray{"enemyDrone"}}}}}}},
          {"do",
           base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.55}, {"seconds", 4}}, base::JsonObject{{"block", "frm.stance"},
                                                                                                                     {"gainStat", "weaponPower"},
                                                                                                                     {"gainAmount", 60},
                                                                                                                     {"tradeStat", "plating"},
                                                                                                                     {"tradeAmount", 20},
                                                                                                                     {"seconds", 6}}}},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 60}}}};
      const base::Json p3 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                       {"every", 1},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{
                                                       {"block", "del.split"},
                                                       {"count", 1},
                                                       {"spread", 3.5},
                                                       {"share", 0.4},
                                                       {"speed", 32.25},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run06-stance-haste-wp",
           .build = base::make<bots::BuildSpec>(
               {.name = "run06-stance-haste-wp",
                .idea = "Run-06 h7-10: periodic WP buff + last_hit frm.stance(WP/-Plating) + Integrity plan (was 76.6%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "bandwidthRegen"}), base::make<bots::StepAugment>({.augment = "chassis"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p3", .root = p3})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "integrity"})},
                .kit = {},
                .plans = {{"compute", "integrityRegen", "fireRate", "integrity"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-07 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(9)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 45}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.circle"},
                     {"range", 7},
                     {"radius", 5},
                     {"delay", 0},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"effects", base::JsonArray{base::JsonObject{
                                     {"block", "wld.zone"},
                                     {"radius", 5},
                                     {"seconds", 3},
                                     {"interval", 0.5},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{
                                                     {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 7}, {"compute", 0.5}}}}}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run07-circle-zone-stack",
           .build = base::make<bots::BuildSpec>(
               {.name = "run07-circle-zone-stack",
                .idea = "Run-07 h4-15: del.circle.effects[wld.zone] 4x zone fan-out exploit (was 78.9%–82.8%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "plating"})},
                .kit = {},
                .plans = {{"kineticPen", "integrity", "compute", "weapon", "critChance", "fireRate"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.passive"},
          {"trigger",
           base::JsonObject{{"block", "trg.periodic"},
                            {"seconds", 7},
                            {"effects", base::JsonArray{base::JsonObject{
                                            {"block", "del.self"},
                                            {"effects", base::JsonArray{base::JsonObject{
                                                            {"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}, {"seconds", 9}}}}}}}}}};
      const base::Json p2 = base::JsonObject{{"block", "act.active"},
                                             {"charges", rch(5)},
                                             {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 60}}},
                                             {"do", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.55}, {"seconds", 4}},
                                                                    base::JsonObject{{"block", "frm.stance"},
                                                                                     {"gainStat", "weaponPower"},
                                                                                     {"gainAmount", 60},
                                                                                     {"tradeStat", "plating"},
                                                                                     {"tradeAmount", 20},
                                                                                     {"seconds", 6}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run07-haste-stance-5s",
           .build = base::make<bots::BuildSpec>(
               {.name = "run07-haste-stance-5s",
                .idea = "Run-07 h7-15: 5s permanent mob.haste(55%) + frm.stance(WP 60) + Integrity (was 79.2%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "integrity"})},
                .kit = {},
                .plans = {{"integrity", "fireRate", "integrityRegen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-08 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.08}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 3.5}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      const base::Json p2 = base::JsonObject{{"block", "act.active"},
                                             {"charges", rch(38.5)},
                                             {"do", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.45}, {"seconds", 5}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run08-heal-fr-buff",
           .build = base::make<bots::BuildSpec>(
               {.name = "run08-heal-fr-buff",
                .idea = "Run-08 h11-10: instant heal + 0.8 fireRate steroid + weapon/fw/pl/ls plan (was 83.9%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepAugment>({.augment = "plating"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "integrityRegen"}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepAugment>({.augment = "lifesteal"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json rz = base::JsonObject{
          {"block", "act.active"},
          {"castTime", 0.4},
          {"charges",
           base::JsonObject{
               {"block", "act.charges"},
               {"max", 1},
               {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 45.35}},
                                           base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative"}}}}}}},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 77.45}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.circle"},
                     {"range", 14.1},
                     {"radius", 2.5},
                     {"delay", 0.6},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"effects",
                      base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                                       {"radius", 2.5},
                                                       {"seconds", 2.8},
                                                       {"interval", 1},
                                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 0.2}}}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run08-circle-root-zone",
           .build = base::make<bots::BuildSpec>(
               {.name = "run08-circle-root-zone",
                .idea = "Run-08 h13-1: delayed 14.1m del.circle[wld.zone[cc.root(0.2)]] + weapon/ls/kpen plan (was 68.8%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "rz", .root = rz})})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 1},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 35}},
                                                                                    base::JsonObject{{"block", "rch.takedown"}, {"count", 1}}}}}},
                           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 65}}},
                           {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 116}, {"seconds", 5.45}}}}};
      const base::Json p2 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 1},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.distance"}, {"metres", 125}}}}}},
                           {"cost", base::JsonObject{{"block", "res.cost"}, {"integrity", 50}}},
                           {"do", base::JsonArray{base::JsonObject{{"block", "mob.blink"}, {"distance", 5.5}}}}};
      const base::Json p3 = base::JsonObject{
          {"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 40}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run08-shield-blink-wp",
           .build = base::make<bots::BuildSpec>(
               {.name = "run08-shield-blink-wp",
                .idea = "Run-08 h15-13: bw65 35s shield + int50 distance blink + passive WP40 (was 74.5%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "fireRate"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepAugment>({.augment = "techPen"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p3", .root = p3})}),
                            base::make<bots::StepAugment>({.augment = "lifesteal"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }

    // Run-09 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run09-double-silence-heal",
           .build = base::make<bots::BuildSpec>(
               {.name = "run09-double-silence-heal",
                .idea = "Run-09 h8-3: 2x self-silencing instant heal + 2.35s fireRate steroid mutual-discount exploit (was 87.0%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepAugment>({.augment = "plating"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepAugment>({.augment = "firewall"}), base::make<bots::StepAugment>({.augment = "plating"}),
                            base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 44.1}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 62}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.15}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 3.5}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      const base::Json p3 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 44.1}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 62}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run09-triple-silence-heal",
           .build = base::make<bots::BuildSpec>(
               {.name = "run09-triple-silence-heal",
                .idea = "Run-09 h10-7: 3x self-silencing instant heal + 2.35s/3.5s fireRate steroid exploit (was 85.9%)",
                .opening = {base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p3", .root = p3})}),
                            base::make<bots::StepAugment>({.augment = "lifesteal"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(23.5)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
          {"do",
           base::JsonArray{
               base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
               base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
               base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run09-single-235s-fr",
           .build = base::make<bots::BuildSpec>(
               {.name = "run09-single-235s-fr",
                .idea = "Run-09 h2-17: single instant heal(70+0.1I) + 2.35s fireRate steroid + weapon/ls/kpen plan (was 71.9%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "firewall"}),
                            base::make<bots::StepAugment>({.augment = "plating"}), base::make<bots::StepAugment>({.augment = "mobility"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "integrity"}), base::make<bots::StepAugment>({.augment = "lifesteal"}),
                            base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
                .dodge = true,
                .uplink = base::none})}));
    }

    // Run-10 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(6)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.line"},
                     {"range", 9.5},
                     {"width", 3.1},
                     {"speed", 17},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}}},
                     {"onHit", base::JsonArray{base::JsonObject{
                                   {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 109}, {"compute", 0.7}}}, {"type", "kinetic"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run10-wide-pierce-kin",
           .build = base::make<bots::BuildSpec>(
               {.name = "run10-wide-pierce-kin",
                .idea = "Run-10 h10-13: 3.1m-wide 6s piercing line 109+0.7C kinetic + weapon/integrity/plating (was 88.5%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(6)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 45}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.line"},
                     {"range", 9.5},
                     {"width", 2.1},
                     {"speed", 17},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}, {"falloff", 1}}},
                     {"onHit", base::JsonArray{base::JsonObject{
                                   {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 59}, {"compute", 0.8}}}, {"type", "tech"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run10-wide-pierce-en",
           .build = base::make<bots::BuildSpec>(
               {.name = "run10-wide-pierce-en",
                .idea = "Run-10 h4-17: 2.1m-wide 6s energy piercing line 59+0.8C tech + weapon/integrity/plating (was 87.0%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(9.5)},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "wld.pickup"},
                                      {"range", 2},
                                      {"radius", 1.5},
                                      {"seconds", 10},
                                      {"who", "ally"},
                                      {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}, {"seconds", 0}}}}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"charges", rch(6)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.line"},
                     {"range", 9.5},
                     {"width", 2.1},
                     {"speed", 17},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}}},
                     {"onHit", base::JsonArray{base::JsonObject{
                                   {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 109}, {"compute", 0.7}}}, {"type", "kinetic"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run10-pickup-heal-pierce",
           .build = base::make<bots::BuildSpec>(
               {.name = "run10-pickup-heal-pierce",
                .idea = "Run-10 h10-10: wld.pickup(range 2)[def.heal(120)] + 2.1m 6s piercing wave-clear (was 84.9%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }

    // Run-11 hunt breach regressions (must sit <= 65%)
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 1},
                                       {"sources", base::JsonArray{base::JsonObject{
                                                       {"block", "rch.last_hit"}, {"count", 2}, {"classes", base::JsonArray{"enemyDrone"}}}}}}},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 20}}},
          {"do", base::JsonArray{
                     base::JsonObject{{"block", "def.shield"}, {"amount", 105}, {"seconds", 3.4}},
                     base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 85}, {"maxIntegrity", 0.05}}}, {"seconds", 4}}}}};
      const base::Json p2 = base::JsonObject{
          {"block", "act.active"},
          {"castTime", 0.2},
          {"charges", rch(5.25, 2)},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.circle"},
                     {"range", 7.5},
                     {"radius", 4.5},
                     {"delay", 0},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"atPoint", base::JsonArray{base::JsonObject{
                                     {"block", "wld.zone"},
                                     {"radius", 4.5},
                                     {"seconds", 4.1},
                                     {"interval", 0.5},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}},
                                                                 base::JsonObject{{"block", "cc.slow"}, {"pct", 0.25}, {"seconds", 0.75}}}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run11-atpoint-zone-lasthit",
           .build = base::make<bots::BuildSpec>(
               {.name = "run11-atpoint-zone-lasthit",
                .idea = "Run-11 h9-4: last_hit(2) shield+HoT + 2x 5.25s instant 4.5m atPoint slowing zone (was 95.8%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "energy"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "critChance"}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "integrity"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p2", .root = p2})}),
                            base::make<bots::StepAugment>({.augment = "firewall"})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"castTime", 0.2},
          {"charges", rch(7.5, 2)},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 55}}},
          {"do", base::JsonArray{base::JsonObject{
                     {"block", "del.circle"},
                     {"range", 7.5},
                     {"radius", 4.5},
                     {"delay", 0},
                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                     {"atPoint", base::JsonArray{base::JsonObject{
                                     {"block", "wld.zone"},
                                     {"radius", 4.5},
                                     {"seconds", 2.5},
                                     {"interval", 0.5},
                                     {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}},
                                                                 base::JsonObject{{"block", "cc.slow"}, {"pct", 0.25}, {"seconds", 0.75}}}}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run11-atpoint-zone-solo",
           .build = base::make<bots::BuildSpec>(
               {.name = "run11-atpoint-zone-solo",
                .idea = "Run-11 h7-13: 2x 7.5s instant 4.5m del.circle.atPoint[wld.zone(25 dmg + slow)] (was 87.0%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "firewall"})},
                .kit = {},
                .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"}},
                .dodge = true,
                .uplink = "uplink"})}));
    }
    {
      const base::Json p1 = base::JsonObject{
          {"block", "act.active"},
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 1},
                                       {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 80.5}},
                                                                   base::JsonObject{{"block", "rch.damage_taken"},
                                                                                    {"amount", 260},
                                                                                    {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}}}}}}},
          {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 20}}},
          {"do", base::JsonArray{
                     base::JsonObject{{"block", "def.shield"}, {"amount", 105}, {"seconds", 3.4}},
                     base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 85}, {"maxIntegrity", 0.05}}}, {"seconds", 4}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run11-dmgtaken-hot-wp",
           .build = base::make<bots::BuildSpec>(
               {.name = "run11-dmgtaken-hot-wp",
                .idea = "Run-11 h5-6: shield+4s HoT on damage_taken(260) + weapon/integrity/plating plan (was 82.8%)",
                .opening = {base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "compute"}),
                            base::make<bots::StepAugment>({.augment = "weapon"}),
                            base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "critChance"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    {
      const base::Json p1 =
          base::JsonObject{{"block", "act.active"},
                           {"charges", rch(4.45)},
                           {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 65}}},
                           {"do", base::JsonArray{base::JsonObject{
                                      {"block", "del.line"},
                                      {"range", 9.5},
                                      {"width", 2.5},
                                      {"speed", 17},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}}},
                                      {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}, {"type", "tech"}}}}}}}};
      panel.push(base::make<CalibrationPanelEntry>(
          {.group = "outlier-check",
           .name = "run11-fast445-pierce",
           .build = base::make<bots::BuildSpec>(
               {.name = "run11-fast445-pierce",
                .idea = "Run-11 h8-11: 4.45s 2.5m wide piercing line 50 tech + weapon/integrity/plating (was 83.1%)",
                .opening = {base::make<bots::StepProgram>({.program = base::make<sim::ProgramDef>({.id = "p1", .root = p1})}),
                            base::make<bots::StepAugment>({.augment = "weapon"}), base::make<bots::StepAugment>({.augment = "weapon"})},
                .kit = {},
                .plans = {{"weapon", "integrity", "plating"}},
                .dodge = true,
                .uplink = base::none})}));
    }
    return panel;
  }();
  return value;
}

namespace {
struct HuntCalibrateRow {
  std::string group;
  std::string name;
  double wins;
  double games;
  double rate;
  double ciLow;
  double ciHigh;
  base::Array<double> priceAt;
};
CL_FIELDS(HuntCalibrateRow, group, name, wins, games, rate, ciLow, ciHigh, priceAt);
}  // namespace

double huntCalibrateMain(base::Array<std::string> /*argv*/) {
  const double workers = base::toNumber(getEnv("WORKERS").orElse(base::str(24.0)));
  const double rounds = base::toNumber(getEnv("ROUNDS").orElse(base::str(5.0)));
  const std::string out = getEnv("OUT").orElse("tmp/remote-out/calibration.json");
  const auto preview = previewFor("backstreet", "1v1");
  const auto refs = referenceGroup(bots::BUILD_NAMES());

  for (const auto& e : CALIBRATION_PANEL()) {
    const base::Record<double> augs;
    const base::Array<base::Ref<sim::ProgramDef>> progs;
    for (const auto& st : e->build->opening) {
      if (const auto a = st.tryAs<bots::StepAugment>()) {
        augs.set((*a)->augment, augs.get((*a)->augment).orElse(0) + 1);
      } else if (const auto p = st.tryAs<bots::StepProgram>()) {
        progs.push((*p)->program);
      } else if (const auto r = st.tryAs<bots::StepReplace>()) {
        progs.push((*r)->program);
      }
    }
    const double p = preview->price(base::JsonObject{{"augments", base::toJson(augs)}, {"programs", base::toJson(progs)}});
    if (p < 0) throw base::Error(base::cat("Invalid build ", e->name));
  }

  const double t0 = dateNow();
  const auto pool = createPool(base::make<PoolOptions>({.workers = workers}));
  try {
    const auto results = evaluateMany(
        pool, CALIBRATION_PANEL().map([](base::Ref<CalibrationPanelEntry> e) { return base::make<TeamSpec>({.name = e->name, .build = e->build}); }),
        base::make<EvalOptions>({.map = "backstreet",
                                 .mode = "1v1",
                                 .refs = refs,
                                 .sampleMinutes = {3, 6, 10},
                                 .maxMinutes = 35,
                                 .seedBase = 1200,
                                 .minRounds = rounds,
                                 .maxRounds = rounds,
                                 .band = base::make<Interval>({.low = 0.35, .high = 0.65}),
                                 .z = 1.96}));
    const std::string elapsedSec = base::toFixed((dateNow() - t0) / 1000, 1);
    base::consoleLog(
        base::cat("\n=== CALIBRATION PANEL (", elapsedSec, "s, ", workers, " workers, ", rounds, " rounds = ", rounds * 16, " games/build) ==="));
    const auto rows = results.map([](base::Ref<SearchEvaluation> r, double i) {
      return base::make<HuntCalibrateRow>({.group = CALIBRATION_PANEL()[i]->group,
                                           .name = r->name,
                                           .wins = r->wins,
                                           .games = r->games,
                                           .rate = base::toNumber(base::toFixed(r->rate * 100, 1)),
                                           .ciLow = base::toNumber(base::toFixed(r->interval->low * 100, 1)),
                                           .ciHigh = base::toNumber(base::toFixed(r->interval->high * 100, 1)),
                                           .priceAt = r->priceAt.map([](double x) { return base::round(x); })});
    });
    for (const auto& s : rows) {
      const std::string flag = s->group == "outlier-check" ? (s->rate > 65 ? " [OVER]" : " [ok]")
                                                           : (s->rate > 65   ? " [HIGH]"
                                                              : s->rate < 35 ? " [LOW]"
                                                                             : " [IN-BAND]");
      base::consoleLog(base::cat("  [", base::padEnd(s->group, 13), "] ", base::padEnd(s->name, 25), " ", base::padStart(base::str(s->wins), 4), "/",
                                 s->games, " (", base::padStart(base::toFixed(s->rate, 1), 5), "%, CI ", base::toFixed(s->ciLow, 1), "–",
                                 base::toFixed(s->ciHigh, 1), "%) price=", base::stringify(s->priceAt), flag));
    }
    makeDirectory("tmp/remote-out");
    base::writeTextFile(
        out,
        base::stringify(base::JsonObject{{"elapsedSec", elapsedSec}, {"workers", workers}, {"rounds", rounds}, {"rows", base::toJson(rows)}}, 2) +
            "\n");
  } catch (...) {
    pool->close();
    throw;
  }
  pool->close();
  return 0;
}

}  // namespace cl::league
