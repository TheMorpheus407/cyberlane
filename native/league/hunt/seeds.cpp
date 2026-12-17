// Adversarial red-team seed builds and price-band helpers for the standing exploit hunt.
// Every seed uses only legal blocks and covers combinations historically prone to pricing or mechanical exploits.
#include "league/hunt/seeds.h"

#include "bots/shop.h"
#include "sim/pricing/stats.h"
#include "sim/systems/transaction.h"

namespace cl::league {

static base::Json rch(double seconds, double max = 1);

base::Array<base::Ref<PriceBand>> PRICE_BANDS() {
  static thread_local const base::Array<base::Ref<PriceBand>> value = {
      base::make<PriceBand>({.id = "band-2500", .label = "<= 2,500 Cr", .maxCredits = 2500}),
      base::make<PriceBand>({.id = "band-5000", .label = "<= 5,000 Cr", .maxCredits = 5000}),
      base::make<PriceBand>({.id = "band-8000", .label = "<= 8,000 Cr", .maxCredits = 8000}),
      base::make<PriceBand>({.id = "band-uncapped", .label = "Uncapped", .maxCredits = base::Infinity})};
  return value;
}

/** Computes the exact P(E) of a BuildSpec's opening (all opening Augments and Programs combined). */
double openingBuildPrice(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec) {
  const base::Record<double> augments;
  const base::Array<base::Ref<sim::ProgramDef>> programs;
  for (const auto& step : spec->opening) {
    if (const auto stepAugment = step.tryAs<bots::StepAugment>()) {
      augments.set(stepAugment->augment, augments.get(stepAugment->augment).orElse(0) + 1);
    } else if (step.is<bots::StepProgram>() || step.is<bots::StepReplace>()) {
      programs.push(step.is<bots::StepProgram>() ? step.as<bots::StepProgram>()->program : step.as<bots::StepReplace>()->program);
    }
  }
  const auto ex = preview->explain(base::JsonObject{{"augments", base::toJson(augments)}, {"programs", base::toJson(programs)}});
  return ex.is<sim::BuildProblem>() ? -1 : ex.as<sim::PriceBreakdown>()->total;
}

/** Exact P(E) of an opening against a MatchContext (used by runtime probes). */
base::Ref<SpecOpeningRequestResult> specOpeningRequest(base::Ref<bots::BuildSpec> spec) {
  const base::Record<double> augments;
  const base::Array<base::Ref<sim::ProgramDef>> programs;
  for (const auto& step : spec->opening) {
    if (const auto stepAugment = step.tryAs<bots::StepAugment>()) {
      augments.set(stepAugment->augment, augments.get(stepAugment->augment).orElse(0) + 1);
    } else if (step.is<bots::StepProgram>() || step.is<bots::StepReplace>()) {
      programs.push(step.is<bots::StepProgram>() ? step.as<bots::StepProgram>()->program : step.as<bots::StepReplace>()->program);
    }
  }
  return base::make<SpecOpeningRequestResult>({.augments = augments, .programs = programs});
}

/** Trims a Genome's Programs/Augments if needed so its opening price fits inside `maxCredits`. */
base::Ref<bots::BuildSpec> fitSpecToBand(base::Ref<sim::Preview> preview, base::Ref<bots::BuildSpec> spec, double maxCredits) {
  if (!base::isFinite(maxCredits)) return spec;
  const base::Array<bots::Step> trimmed;
  const base::Record<double> augments;
  const base::Array<base::Ref<sim::ProgramDef>> programs;
  for (const auto& step : spec->opening) {
    if (const auto stepAugment = step.tryAs<bots::StepAugment>()) {
      const auto nextAug = augments.clone();
      nextAug.set(stepAugment->augment, augments.get(stepAugment->augment).orElse(0) + 1);
      const auto ex = preview->explain(base::JsonObject{{"augments", base::toJson(nextAug)}, {"programs", base::toJson(programs)}});
      if (!ex.is<sim::BuildProblem>() && ex.as<sim::PriceBreakdown>()->total <= maxCredits) {
        augments.set(stepAugment->augment, nextAug[stepAugment->augment]);
        trimmed.push(step);
      }
    } else if (step.is<bots::StepProgram>() || step.is<bots::StepReplace>()) {
      const auto program = step.is<bots::StepProgram>() ? step.as<bots::StepProgram>()->program : step.as<bots::StepReplace>()->program;
      const auto nextProgs = programs.concat(base::Array<base::Ref<sim::ProgramDef>>{program});
      const auto ex = preview->explain(base::JsonObject{{"augments", base::toJson(augments)}, {"programs", base::toJson(nextProgs)}});
      if (!ex.is<sim::BuildProblem>() && ex.as<sim::PriceBreakdown>()->total <= maxCredits) {
        programs.push(program);
        trimmed.push(step);
      }
    }
  }
  const auto copy = base::make<bots::BuildSpec>(*spec);
  copy->opening = trimmed;
  return copy;
}

static base::Json rch(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

namespace {
struct AdversarialSeedsRaw {
  std::string id;
  base::Ref<bots::BuildSpec> spec;
};
CL_FIELDS(AdversarialSeedsRaw, id, spec);
}  // namespace

/** Curated adversarial red-team archetypes spanning all 132 blocks, universal scaling, and known failure modes. */
base::Array<base::Ref<SeedCandidate>> adversarialSeeds(base::Ref<sim::Preview> preview) {
  const base::Array<base::Ref<AdversarialSeedsRaw>> raw = {
      base::make<AdversarialSeedsRaw>({
          .id = "seed-dr-periodic",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-dr-periodic",
              .idea = "Periodic DR bruiser with integrity, weapon, and lifesteal",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "fireRate"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "pdr",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.periodic"},
                                  {"seconds", 10},
                                  {"effects", base::JsonArray{
                                      base::JsonObject{
                                          {"block", "del.self"},
                                          {"effects", base::JsonArray{
                                              base::JsonObject{
                                                  {"block", "def.damage_reduction"},
                                                  {"pct", 0.35},
                                                  {"flat", 20},
                                                  {"seconds", 4.5},
                                              },
                                          }},
                                      },
                                  }},
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "ls",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"standing", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "def.lifesteal"},
                                              {"pct", 0.2},
                                              {"sources", base::JsonArray{"basicAttack", "program"}},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"integrity", "weapon", "fireRate", "plating", "firewall", "lifesteal"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-dr-active-cycle",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-dr-active-cycle",
              .idea = "Active DR + shield + recharge boost tank",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "adr",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(8)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "def.damage_reduction"},
                                              {"pct", 0.45},
                                              {"flat", 25},
                                              {"seconds", 3.5},
                                          },
                                          base::JsonObject{
                                              {"block", "def.shield"},
                                              {"amount", base::JsonObject{{"flat", 80}, {"maxIntegrity", 0.08}}},
                                              {"seconds", 3.5},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "rb",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"standing", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.3}}}},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"integrity", "plating", "firewall", "weapon", "rechargeHaste", "fireRate"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-oncast-weaver",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-oncast-weaver",
              .idea = "Fast active poke feeding trg.on_cast shield + nova",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepAugment>({.augment = "bandwidthRegen"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "poke",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"castTime", 0.1},
                              {"charges", rch(2.5)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 10}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 30}, {"compute", 0.4}}},
                                              {"type", "tech"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "weave",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.on_cast"},
                                  {"every", 2},
                                  {"effects", base::JsonArray{
                                      base::JsonObject{
                                          {"block", "del.self"},
                                          {"effects", base::JsonArray{
                                              base::JsonObject{
                                                  {"block", "def.shield"},
                                                  {"amount", base::JsonObject{{"flat", 60}, {"compute", 0.3}}},
                                                  {"seconds", 2.5},
                                              },
                                          }},
                                      },
                                      base::JsonObject{
                                          {"block", "del.nova"},
                                          {"radius", 5},
                                          {"effects", base::JsonArray{
                                              base::JsonObject{
                                                  {"block", "dmg.direct"},
                                                  {"amount", base::JsonObject{{"flat", 35}, {"compute", 0.3}}},
                                                  {"type", "tech"},
                                              },
                                          }},
                                      },
                                  }},
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "integrity", "rechargeHaste", "bandwidthRegen", "plating", "firewall"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-universal-scale",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-universal-scale",
              .idea = "Attack-range and fire-rate scaled DoT + slow kiter",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "attackRange"}),
                  base::make<bots::StepAugment>({.augment = "fireRate"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "kiter",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(6)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 8},
                                      {"scale", base::JsonObject{{"range", base::JsonObject{{"attackRange", 0.4}}}}},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.dot"},
                                              {"amount", base::JsonObject{{"flat", 18}, {"fireRate", 12}, {"attackRange", 2}}},
                                              {"seconds", 3},
                                              {"scale", base::JsonObject{{"seconds", base::JsonObject{{"fireRate", 0.4}}}}},
                                          },
                                          base::JsonObject{
                                              {"block", "cc.slow"},
                                              {"pct", 0.3},
                                              {"seconds", 2},
                                              {"scale", base::JsonObject{{"pct", base::JsonObject{{"attackRange", 0.02}}}}},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"attackRange", "fireRate", "weapon", "mobility", "lifesteal", "critChance"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-six-stat-carry",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-six-stat-carry",
              .idea = "Pure 6-stat marksman (weapon, fireRate, crit, lifesteal, kineticPen, attackRange)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "fireRate"}),
                  base::make<bots::StepAugment>({.augment = "critChance"}),
                  base::make<bots::StepAugment>({.augment = "lifesteal"}),
                  base::make<bots::StepAugment>({.augment = "kineticPen"}),
                  base::make<bots::StepAugment>({.augment = "attackRange"}),
              },
              .kit = {},
              .plans = {
                  {
                      "weapon",
                      "fireRate",
                      "critChance",
                      "lifesteal",
                      "kineticPen",
                      "attackRange",
                      "integrity",
                      "mobility",
                  },
              },
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-copy-thief",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-copy-thief",
              .idea = "frm.copy thief paired with burst + compute",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "steal",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(14)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 11},
                                      {"affects", base::JsonArray{"operative"}},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "frm.copy"}, {"budget", 800}, {"seconds", 14}}}},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "bolt",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(5)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 45}, {"compute", 0.6}}},
                                              {"type", "tech"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "integrity", "rechargeHaste", "techPen", "plating", "firewall"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-forced-attack-cc",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-forced-attack-cc",
              .idea = "cc.forced_attack + stun + echo burst combo",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "betray",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(12)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 9},
                                      {"affects", base::JsonArray{"operative"}},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{{"block", "cc.forced_attack"}, {"seconds", 1.5}, {"radius", 7}},
                                          base::JsonObject{
                                              {"block", "dmg.echo"},
                                              {"seconds", 3},
                                              {"pct", 0.35},
                                              {"flat", 40},
                                              {"type", "tech"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "smash",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(7)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 8},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.2}},
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 55}, {"compute", 0.5}}},
                                              {"type", "tech"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-neutral-commander",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-neutral-commander",
              .idea = "msc.neutral_interaction + sustain bruiser",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "cmd",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(14)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"affects", base::JsonArray{"neutral"}},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "msc.neutral_interaction"}, {"seconds", 8}}}},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "slash",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(5)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.nova"},
                                      {"radius", 4},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 40}, {"weaponPower", 0.6}}},
                                              {"type", "kinetic"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"weapon", "integrity", "fireRate", "lifesteal", "plating", "firewall"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-summon-swarm",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-summon-swarm",
              .idea = "Turret + pet + clone siege/duel swarm",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "tur",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(14)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "wld.turret"},
                                      {"range", 6},
                                      {"attackRange", 7},
                                      {"integrity", 260},
                                      {"amount", base::JsonObject{{"flat", 25}, {"compute", 0.2}}},
                                      {"aps", 1.1},
                                      {"seconds", 14},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "pet",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(16)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "wld.pet"},
                                      {"integrity", 300},
                                      {"moveSpeed", 5},
                                      {"attackRange", 3},
                                      {"amount", base::JsonObject{{"flat", 25}, {"compute", 0.2}}},
                                      {"aps", 1.0},
                                      {"seconds", 14},
                                      {"maxActive", 1},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "integrity", "plating", "firewall", "rechargeHaste", "weapon"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-drain-omni",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-drain-omni",
              .idea = "DoT + on-hit + lifesteal + healPower drain tank",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "lifesteal"}),
                  base::make<bots::StepAugment>({.augment = "healPower"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "onh",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.on_attack_hit"},
                                  {"every", 1},
                                  {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                  {"effects", base::JsonArray{
                                      base::JsonObject{
                                          {"block", "dmg.direct"},
                                          {"amount", base::JsonObject{{"flat", 16}, {"weaponPower", 0.2}}},
                                          {"type", "tech"},
                                      },
                                  }},
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "drn",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(8)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "def.lifesteal"},
                                              {"pct", 0.3},
                                              {"sources", base::JsonArray{"basicAttack", "program", "daemon", "dot"}},
                                              {"seconds", 5},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"weapon", "fireRate", "lifesteal", "integrity", "healPower", "plating", "firewall"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-recharge-battery",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-recharge-battery",
              .idea = "rechargeHaste + st.boost(recharge) + cd.reduce spell machine",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "rechargeHaste"}),
                  base::make<bots::StepAugment>({.augment = "rechargeHaste"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "zap",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(4)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 45}, {"compute", 0.5}}},
                                              {"type", "tech"},
                                          },
                                      }},
                                  },
                                  base::JsonObject{{"block", "cd.reduce"}, {"scope", "others"}, {"seconds", 1.5}},
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "haste",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(12)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.6}, {"seconds", 5}},
                                          base::JsonObject{
                                              {"block", "def.shield"},
                                              {"amount", base::JsonObject{{"flat", 90}, {"compute", 0.4}}},
                                              {"seconds", 4},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "rechargeHaste", "bandwidthRegen", "integrity", "techPen", "plating"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-chassis-wall",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-chassis-wall",
              .idea = "Chassis + maxIntegrity scaling shield & slam",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "chassis"}),
                  base::make<bots::StepAugment>({.augment = "chassis"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "slam",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(7)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.nova"},
                                      {"radius", 4.5},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 40}, {"maxIntegrity", 0.06}}},
                                              {"type", "kinetic"},
                                          },
                                          base::JsonObject{{"block", "cc.slow"}, {"pct", 0.35}, {"seconds", 2}},
                                      }},
                                  },
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "def.shield"},
                                              {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.08}}},
                                              {"seconds", 3.5},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"chassis", "integrity", "plating", "firewall", "integrityRegen", "weapon"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-stealth-execute",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-stealth-execute",
              .idea = "Stealth + burst + execute assassin",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "kineticPen"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "fade",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(12)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{{"block", "vis.stealth"}, {"seconds", 2.5}},
                                          base::JsonObject{{"block", "mob.haste"}, {"pct", 0.4}, {"seconds", 2.5}},
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "fin",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(10)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.target_enemy"},
                                      {"range", 8},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 60}, {"weaponPower", 0.7}}},
                                              {"type", "kinetic"},
                                          },
                                          base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.16}},
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"weapon", "kineticPen", "fireRate", "critChance", "mobility", "integrity"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-pierce-waveclear",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-pierce-waveclear",
              .idea = "Wide piercing wave-clear line + compute + shield",
              .opening = {
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "pierce",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(6)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 45}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.line"},
                                      {"range", 9.5},
                                      {"width", 2.1},
                                      {"speed", 17},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 5}, {"falloff", 1}}},
                                      {"onHit", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 109}, {"compute", 0.7}}},
                                              {"type", "kinetic"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepAugment>({.augment = "rechargeHaste"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "sh",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(12)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.6}, {"seconds", 5}},
                                          base::JsonObject{
                                              {"block", "def.shield"},
                                              {"amount", base::JsonObject{{"flat", 90}, {"compute", 0.4}}},
                                              {"seconds", 4},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-circle-siege",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-circle-siege",
              .idea = "Large ranged structure-hitting circle + boost + shield",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "circ",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(7)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.circle"},
                                      {"range", 7.5},
                                      {"radius", 4.2},
                                      {"delay", 0.4},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral", "structure"}},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", 130},
                                              {"pct", 0.05},
                                              {"pctOf", "max"},
                                              {"type", "tech"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "rechargeHaste"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "sh",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(12)},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.6}, {"seconds", 5}},
                                          base::JsonObject{
                                              {"block", "def.shield"},
                                              {"amount", base::JsonObject{{"flat", 90}, {"compute", 0.4}}},
                                              {"seconds", 4},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "firewall"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-armor-statball",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-armor-statball",
              .idea = "Pure Augment weapon + integrity + plating stat-ball",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
              },
              .kit = {},
              .plans = {{"weapon", "integrity", "plating"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-onhit-slow-dot",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-onhit-slow-dot",
              .idea = "On-hit HP-scaled kinetic + slow/DoT bruiser (run-03 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "oh1",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.on_attack_hit"},
                                  {"every", 1},
                                  {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                  {"effects", base::JsonArray{
                                      base::JsonObject{
                                          {"block", "dmg.direct"},
                                          {"amount", base::JsonObject{{"flat", 29}, {"maxIntegrity", 0.05}}},
                                          {"type", "kinetic"},
                                      },
                                  }},
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "oh2",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.on_attack_hit"},
                                  {"every", 1},
                                  {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                  {"effects", base::JsonArray{
                                      base::JsonObject{{"block", "cc.slow"}, {"pct", 0.35}, {"seconds", 0.85}},
                                      base::JsonObject{
                                          {"block", "dmg.dot"},
                                          {"amount", base::JsonObject{{"flat", 14}, {"compute", 0.3}}},
                                          {"seconds", 4.5},
                                          {"type", "tech"},
                                      },
                                  }},
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"weapon", "integrity", "plating"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-circle-rch-hit",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-circle-rch-hit",
              .idea = "del.circle with rch.hit(enemyOperative, enemyDrone) (run-04 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", base::JsonObject{
                                  {"block", "act.charges"},
                                  {"max", 2},
                                  {"sources", base::JsonArray{
                                      base::JsonObject{
                                          {"block", "rch.hit"},
                                          {"count", 3},
                                          {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}},
                                          {"with", "any"},
                                      },
                                  }},
                              }},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.circle"},
                                      {"range", 12.5},
                                      {"radius", 3.9},
                                      {"delay", 0},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 45}, {"type", "tech"}}}},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"weapon", "integrity", "plating"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-regen-thorns",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-regen-thorns",
              .idea = "Standing st.buff(regen) + trg.on_damage_taken thorns + integrityRegen/plating (run-04 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "reg",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "regen"}, {"amount", 10}}}},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "th",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.on_damage_taken"},
                                  {"sources", base::JsonArray{"basicAttack", "program"}},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 15}}}},
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"weapon", "integrityRegen", "plating"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-fw-kpen-plan",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-fw-kpen-plan",
              .idea = "Firewall + plating + kineticPen + weapon + integrityRegen plan (run-04 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "firewall"}),
                  base::make<bots::StepAugment>({.augment = "integrityRegen"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "sh",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", base::JsonObject{
                                  {"block", "act.charges"},
                                  {"max", 1},
                                  {"sources", base::JsonArray{
                                      base::JsonObject{{"block", "rch.time"}, {"seconds", 35}},
                                      base::JsonObject{{"block", "rch.takedown"}, {"count", 1}},
                                  }},
                              }},
                              {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 160}, {"seconds", 3.5}}}},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"firewall", "plating", "kineticPen", "weapon"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-ls-shield-plan",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-ls-shield-plan",
              .idea = "Low-cadence bw65 shield + lifesteal/plating/kineticPen/weapon plan (run-05 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "sh",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", base::JsonObject{
                                  {"block", "act.charges"},
                                  {"max", 1},
                                  {"sources", base::JsonArray{
                                      base::JsonObject{{"block", "rch.time"}, {"seconds", 35}},
                                      base::JsonObject{{"block", "rch.takedown"}, {"count", 1}},
                                  }},
                              }},
                              {"do", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 116}, {"seconds", 5.45}}}},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 65}}},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
              },
              .kit = {},
              .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-dmg-taken-def",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-dmg-taken-def",
              .idea = "Shield + heal on rch.damage_taken (run-06 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", base::JsonObject{
                                  {"block", "act.charges"},
                                  {"max", 1},
                                  {"sources", base::JsonArray{
                                      base::JsonObject{{"block", "rch.time"}, {"seconds", 80.5}},
                                      base::JsonObject{
                                          {"block", "rch.damage_taken"},
                                          {"amount", 260},
                                          {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}},
                                      },
                                  }},
                              }},
                              {"do", base::JsonArray{
                                  base::JsonObject{{"block", "def.shield"}, {"amount", 105}, {"seconds", 3.5}},
                                  base::JsonObject{
                                      {"block", "def.heal"},
                                      {"amount", base::JsonObject{{"flat", 85}, {"maxIntegrity", 0.05}}},
                                      {"seconds", 4},
                                  },
                              }},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 20}}},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
              },
              .kit = {},
              .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-stance-wp-haste",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-stance-wp-haste",
              .idea = "Periodic weaponPower buff + last_hit frm.stance + integrity (run-06 family)",
              .opening = {
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.passive"},
                              {"trigger", base::JsonObject{
                                  {"block", "trg.periodic"},
                                  {"seconds", 7},
                                  {"effects", base::JsonArray{
                                      base::JsonObject{
                                          {"block", "del.self"},
                                          {"effects", base::JsonArray{
                                              base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}, {"seconds", 9}},
                                          }},
                                      },
                                  }},
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p2",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", base::JsonObject{
                                  {"block", "act.charges"},
                                  {"max", 2},
                                  {"sources", base::JsonArray{
                                      base::JsonObject{{"block", "rch.time"}, {"seconds", 26.5}},
                                      base::JsonObject{
                                          {"block", "rch.last_hit"},
                                          {"count", 1},
                                          {"classes", base::JsonArray{"enemyDrone"}},
                                      },
                                  }},
                              }},
                              {"do", base::JsonArray{
                                  base::JsonObject{{"block", "mob.haste"}, {"pct", 0.55}, {"seconds", 4}},
                                  base::JsonObject{
                                      {"block", "frm.stance"},
                                      {"gainStat", "weaponPower"},
                                      {"gainAmount", 60},
                                      {"tradeStat", "plating"},
                                      {"tradeAmount", 20},
                                      {"seconds", 6},
                                  },
                              }},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 60}}},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
              },
              .kit = {},
              .plans = {{"integrity", "fireRate", "integrityRegen", "weapon"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-circle-zone-fanout",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-circle-zone-fanout",
              .idea = "del.circle.effects[wld.zone] fan-out probe (run-07 family)",
              .opening = {
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "cz",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(9)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 45}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.circle"},
                                      {"range", 7},
                                      {"radius", 5},
                                      {"delay", 0},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "wld.zone"},
                                              {"radius", 5},
                                              {"seconds", 3},
                                              {"interval", 0.5},
                                              {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                              {"effects", base::JsonArray{
                                                  base::JsonObject{
                                                      {"block", "dmg.direct"},
                                                      {"amount", base::JsonObject{{"flat", 7}, {"compute", 0.5}}},
                                                  },
                                              }},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "plating"}),
              },
              .kit = {},
              .plans = {{"kineticPen", "integrity", "compute", "weapon", "critChance", "fireRate"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-heal-fr-steroid",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-heal-fr-steroid",
              .idea = "Instant heal + fireRate steroid + weapon/fw/pl/ls plan (run-08 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepAugment>({.augment = "mobility"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(23.5)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "def.heal"},
                                      {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.08}}},
                                      {"seconds", 0},
                                  },
                                  base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 3.5}},
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "integrity"}),
                  base::make<bots::StepAugment>({.augment = "lifesteal"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
              },
              .kit = {},
              .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-delayed-root-zone",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-delayed-root-zone",
              .idea = "Delayed 14m del.circle[wld.zone[cc.root]] + auto-attack carry (run-08 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "rz",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"castTime", 0.4},
                              {"charges", base::JsonObject{
                                  {"block", "act.charges"},
                                  {"max", 1},
                                  {"sources", base::JsonArray{
                                      base::JsonObject{{"block", "rch.time"}, {"seconds", 45.35}},
                                      base::JsonObject{
                                          {"block", "rch.hit"},
                                          {"count", 3},
                                          {"classes", base::JsonArray{"enemyOperative"}},
                                      },
                                  }},
                              }},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 77.45}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.circle"},
                                      {"range", 14.1},
                                      {"radius", 2.5},
                                      {"delay", 0.6},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"effects", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "wld.zone"},
                                              {"radius", 2.5},
                                              {"seconds", 2.8},
                                              {"interval", 1},
                                              {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                              {"effects", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 0.2}}}},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
              },
              .kit = {},
              .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-double-silence-heal",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-double-silence-heal",
              .idea = "Double self-silencing instant heal + short fireRate steroid probe (run-09 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
                  base::make<bots::StepAugment>({.augment = "plating"}),
                  base::make<bots::StepAugment>({.augment = "mobility"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(23.5)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "def.heal"},
                                      {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}},
                                      {"seconds", 0},
                                  },
                                  base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "lifesteal"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p2",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(23.5)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "def.heal"},
                                      {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}},
                                      {"seconds", 0},
                                  },
                                  base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
                                  base::JsonObject{
                                      {"block", "del.self"},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
              },
              .kit = {},
              .plans = {{"lifesteal", "plating", "kineticPen", "weapon"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-wide-pierce-wave",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-wide-pierce-wave",
              .idea = "Wide zero-falloff 6s piercing beam + weapon/integrity/plating push (run-10 family)",
              .opening = {
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"charges", rch(6)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 45}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.line"},
                                      {"range", 9.5},
                                      {"width", 2.5},
                                      {"speed", 17},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}}},
                                      {"onHit", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "dmg.direct"},
                                              {"amount", base::JsonObject{{"flat", 75}, {"compute", 0.7}}},
                                              {"type", "kinetic"},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "weapon"}),
              },
              .kit = {},
              .plans = {{"weapon", "integrity", "plating"}},
              .dodge = true,
              .uplink = base::none,
          }),
      }),
      base::make<AdversarialSeedsRaw>({
          .id = "seed-atpoint-instant-zone",
          .spec = base::make<bots::BuildSpec>({
              .name = "seed-atpoint-instant-zone",
              .idea = "2x instant 4.5m del.circle.atPoint[wld.zone] + damage_taken shield/HoT (run-11 family)",
              .opening = {
                  base::make<bots::StepAugment>({.augment = "weapon"}),
                  base::make<bots::StepAugment>({.augment = "compute"}),
                  base::make<bots::StepProgram>({
                      .program = base::make<sim::ProgramDef>({
                          .id = "p1",
                          .root = base::JsonObject{
                              {"block", "act.active"},
                              {"castTime", 0.2},
                              {"charges", rch(7.5, 2)},
                              {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 55}}},
                              {"do", base::JsonArray{
                                  base::JsonObject{
                                      {"block", "del.circle"},
                                      {"range", 7.5},
                                      {"radius", 4.5},
                                      {"delay", 0},
                                      {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                      {"atPoint", base::JsonArray{
                                          base::JsonObject{
                                              {"block", "wld.zone"},
                                              {"radius", 4.5},
                                              {"seconds", 2.5},
                                              {"interval", 0.5},
                                              {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                              {"effects", base::JsonArray{
                                                  base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}},
                                                  base::JsonObject{{"block", "cc.slow"}, {"pct", 0.25}, {"seconds", 0.75}},
                                              }},
                                          },
                                      }},
                                  },
                              }},
                          },
                      }),
                  }),
                  base::make<bots::StepAugment>({.augment = "firewall"}),
              },
              .kit = {},
              .plans = {{"compute", "weapon", "integrity", "rechargeHaste", "plating", "fireRate"}},
              .dodge = true,
              .uplink = std::string("uplink"),
          }),
      }),
  };

  const base::Array<base::Ref<SeedCandidate>> out;
  for (const auto& r : raw) {
    const double price = openingBuildPrice(preview, r->spec);
    if (price < 0) continue;
    out.push(base::make<SeedCandidate>(
        {.id = r->id, .origin = "red-team seed", .spec = r->spec, .genome = fromBuildSpec(r->spec), .openingPrice = price}));
  }
  return out;
}

/** Generates a random legal genome fitted into a target price band. */
base::Ref<RandomBandGenomeResult> randomBandGenome(base::Ref<sim::Prng> rng, base::Ref<sim::Preview> preview, base::Ref<PriceBand> band) {
  for (double tries = 0; tries < 20; tries++) {
    const auto g = randomLegalGenome(rng, preview);
    const auto spec = toBuildSpec(g, "probe");
    const double price = openingBuildPrice(preview, spec);
    if (price >= 0 && price <= band->maxCredits) return base::make<RandomBandGenomeResult>({.genome = g, .openingPrice = price});
    const auto fitted = fitSpecToBand(preview, spec, band->maxCredits);
    const double fp = openingBuildPrice(preview, fitted);
    if (fp >= 0 && fp <= band->maxCredits) return base::make<RandomBandGenomeResult>({.genome = fromBuildSpec(fitted), .openingPrice = fp});
  }
  const auto fallback = randomLegalGenome(rng, preview);
  const double fp = openingBuildPrice(preview, toBuildSpec(fallback, "probe"));
  return base::make<RandomBandGenomeResult>({.genome = fallback, .openingPrice = base::max(0, fp)});
}

}  // namespace cl::league
