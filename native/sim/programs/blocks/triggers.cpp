// Wave 4 Trigger blocks: trg.on_kill, trg.on_death, trg.on_cast, trg.on_program_hit, trg.low_health, trg.chance.
// Triggers are fired by programs/runtime.ts; every trigger is strictly deterministic (no randomness).
#include "sim/programs/blocks/triggers.h"
#include "sim/content/rules.h"
#include "sim/programs/blocks/common.h"

namespace cl::sim {

static base::Ref<SlotSpec> AIMLESS_SLOT();

static base::Ref<SlotSpec> AIMLESS_SLOT() {
  static thread_local const auto value = base::make<SlotSpec>({
      .accepts = {Category::delivery, Category::action, Category::effect, Category::condition},
      .many = true,
      .required = true,
      .target = SlotSpecTarget::none,
      .doc = "what runs when the trigger fires (aimless deliveries, effects, actions or conditions)",
  });
  return value;
}

void checkAimless(base::Ref<CheckAimlessN> n, base::Array<base::Ref<CheckAimlessNodes>> nodes, base::Fn<void(std::string)> err) {
  base::Fn<void(double)> visit;
  visit = [&](double idx) {
    const auto node = nodes[idx];
    const auto a = node->spec->aim.orElse("none");
    if (a != "none") {
      err(base::cat(node->block, " needs an aim, which this trigger does not have"));
      return;
    }
    for (const auto& slot : node->kids.keys()) {
      for (const auto k : node->kids[slot]) visit(k);
    }
  };
  for (const auto k : n->kids["effects"]) visit(k);
}

base::Ref<BlockSpec> trgOnKill() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "trg.on_kill",
      .axis = "trg",
      .tier = 2,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Fires when the owner scores a kill, a takedown (kill or assist), or a last hit on a matching enemy unit.",
      .note = "Counterplay: deny takedowns or disengage before lethal; `at: victim` runs area effects where the slain unit died (corpse burst), "
              "while `at: self` runs at the owner.",
      .params =
          {
              {"on", base::make<ParamSpecEnum>({
                         .kind = ParamSpecTag::enum_,
                         .values = {"kill", "takedown", "last_hit"},
                         .def = "takedown",
                         .doc = "Event that fires the Daemon.",
                     })},
              {"at", base::make<ParamSpecEnum>({
                         .kind = ParamSpecTag::enum_,
                         .values = {"self", "victim"},
                         .def = "self",
                         .doc = "Origin of area effects (owner or slain unit).",
                     })},
              {"affects", base::make<ParamSpecSet>({
                              .kind = ParamSpecTag::set,
                              .values = {"operative", "drone", "neutral"},
                              .def = base::Array<std::string>{"operative", "drone", "neutral"},
                              .doc = "Unit classes counted for `on: last_hit`.",
                          })},
          },
      .slots = {{"effects", AIMLESS_SLOT()}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            checkAimless(base::make<CheckAimlessN>({.kids = n->kids}), nodes.map([&](base::Ref<CNode> node) {
              return base::make<CheckAimlessNodes>({
                  .block = node->block,
                  .kids = node->kids,
                  .spec = base::make<CheckAimlessNodesSpec>({
                      .aim = node->spec->aim.has() ? base::Opt<std::string>(base::str(*node->spec->aim)) : base::none,
                  }),
              });
            }),
                         err);
          },
      .price = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return pr->slot(n, "effects", env); },
  });
  return value;
}

base::Ref<BlockSpec> trgOnDeath() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "trg.on_death",
      .axis = "trg",
      .tier = 2,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Fires at the owner's death location when the owner is slain.",
      .note = "Counterplay: step clear of the dying Operative or use shields/stasis; does not fire when death is prevented by a revive effect.",
      .params = {},
      .slots = {{"effects", AIMLESS_SLOT()}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            checkAimless(base::make<CheckAimlessN>({.kids = n->kids}), nodes.map([&](base::Ref<CNode> node) {
              return base::make<CheckAimlessNodes>({
                  .block = node->block,
                  .kids = node->kids,
                  .spec = base::make<CheckAimlessNodesSpec>({
                      .aim = node->spec->aim.has() ? base::Opt<std::string>(base::str(*node->spec->aim)) : base::none,
                  }),
              });
            }),
                         err);
          },
      .price = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return pr->slot(n, "effects", env); },
  });
  return value;
}

base::Ref<BlockSpec> trgOnCast() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "trg.on_cast",
      .axis = "trg",
      .tier = 2,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Fires on every n-th active, channel or toggle cast completed by the owner.",
      .note = "Counterplay: silence or hard CC prevents casts; passive Daemons never trigger trg.on_cast. Pairs naturally with del.attack (empowered "
              "follow-up) or self shields/haste.",
      .params =
          {
              {"every", base::make<ParamSpecNumber>({
                            .kind = ParamSpecTag::number,
                            .min = 1,
                            .max = 6,
                            .def = 1,
                            .integer = true,
                            .unit = "casts",
                            .doc = "Fires on every n-th cast.",
                        })},
          },
      .slots = {{"effects", AIMLESS_SLOT()}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            checkAimless(base::make<CheckAimlessN>({.kids = n->kids}), nodes.map([&](base::Ref<CNode> node) {
              return base::make<CheckAimlessNodes>({
                  .block = node->block,
                  .kids = node->kids,
                  .spec = base::make<CheckAimlessNodesSpec>({
                      .aim = node->spec->aim.has() ? base::Opt<std::string>(base::str(*node->spec->aim)) : base::none,
                  }),
              });
            }),
                         err);
          },
      .price = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return pr->slot(n, "effects", env); },
  });
  return value;
}

base::Ref<BlockSpec> trgOnProgramHit() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "trg.on_program_hit",
      .axis = "trg",
      .tier = 2,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Fires on the target whenever an active Program of the owner lands a direct hit.",
      .note =
          "Counterplay: dodge or spell-shield the active Program. Only direct active-Program hits count (not DoTs or Daemons), so it cannot loop.",
      .params =
          {
              {"every", base::make<ParamSpecNumber>({
                            .kind = ParamSpecTag::number,
                            .min = 1,
                            .max = 10,
                            .def = 1,
                            .integer = true,
                            .unit = "hits",
                            .doc = "Fires on every n-th direct Program hit.",
                        })},
              {"side", base::make<ParamSpecEnum>({
                           .kind = ParamSpecTag::enum_,
                           .values = {"enemy"},
                           .def = "enemy",
                           .doc = "Hits on enemies.",
                       })},
              {"affects", base::make<ParamSpecSet>({
                              .kind = ParamSpecTag::set,
                              .values = {"operative", "drone", "neutral", "structure"},
                              .def = base::Array<std::string>{"operative", "drone", "neutral"},
                              .doc = "Unit classes whose hits count.",
                          })},
          },
      .slots = {{"effects", unitSlot("what happens to the unit hit by the Program; helpful effects (a shield, a heal) are the owner's", true)}},
      .price =
          [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
            const auto e = deliver(pr, n, env, reach(pr, pr->k("refRange")), 1, 1);
            const auto a = n->p["affects"].asArray();
            e->pve = a.indexOf("drone") >= 0 || a.indexOf("neutral") >= 0 ? pr->k("droneValue") : 0;
            e->siege = a.indexOf("structure") >= 0 ? pr->k("structureValue") * pr->rules->programs->structureDamageFactor : 0;
            return pr->slot(n, "effects", e);
          },
  });
  return value;
}

base::Ref<BlockSpec> trgLowHealth() {
  static thread_local const auto value = base::make<BlockSpec>({
      .id = "trg.low_health",
      .axis = "trg",
      .tier = 2,
      .category = Category::trigger,
      .status = BlockStatus::done,
      .summary = "Low-Integrity trigger: fires on the owner when damage drops Integrity to or below `below` share of maximum.",
      .note = "Counterplay: burst through or execute past the threshold, wait out the long internal cooldown, or apply `cc.break`. Requires "
              "`act.charges` on its `act.passive` root.",
      .params =
          {
              {"below", base::make<ParamSpecNumber>({
                            .kind = ParamSpecTag::number,
                            .min = 0.1,
                            .max = 0.6,
                            .def = 0.3,
                            .unit = "share",
                            .doc = "Integrity fraction at or below which the emergency trigger fires.",
                        })},
          },
      .slots = {{"effects", AIMLESS_SLOT()}},
      .check =
          [=](base::Ref<CNode> n, base::Array<base::Ref<CNode>> nodes, base::Fn<void(std::string)> err) {
            checkAimless(base::make<CheckAimlessN>({.kids = n->kids}), nodes.map([&](base::Ref<CNode> node) {
              return base::make<CheckAimlessNodes>({
                  .block = node->block,
                  .kids = node->kids,
                  .spec = base::make<CheckAimlessNodesSpec>({
                      .aim = node->spec->aim.has() ? base::Opt<std::string>(base::str(*node->spec->aim)) : base::none,
                  }),
              });
            }),
                         err);
          },
      .price = [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) { return pr->slot(n, "effects", env); },
  });
  return value;
}

base::Ref<BlockSpec> trgChance() {
  static thread_local const auto
      value =
          base::make<BlockSpec>(
              {
                  .id = "trg.chance",
                  .axis = "trg",
                  .tier = 2,
                  .category = Category::trigger,
                  .status = BlockStatus::done,
                  .summary = "Deterministic rate trigger: adds `pct` on each matching event (`attack`, `program_hit`, or `damage_taken`) and fires "
                             "whenever the carry accumulator reaches 1.",
                  .note = "Zero randomness (spec v3): at `pct: 0.25` it fires on every 4th event; at `pct: 0.35` it fires on a steady 35% rhythm. "
                          "Counterplay matches the underlying event plus `cc.break`.",
                  .params =
                      {
                          {"on", base::make<ParamSpecEnum>({
                                     .kind = ParamSpecTag::enum_,
                                     .values = {"attack", "program_hit", "damage_taken"},
                                     .def = "attack",
                                     .doc = "Event that advances the accumulator.",
                                 })},
                          {"pct", base::make<ParamSpecNumber>(
                                      {
                                          .kind = ParamSpecTag::number,
                                          .min = 0.05,
                                          .max = 0.95,
                                          .def = 0.25,
                                          .unit = "share",
                                          .doc = "Fraction added per event; fires each time the accumulator reaches 1.",
                                      })},
                          {"side", base::make<ParamSpecEnum>(
                                       {
                                           .kind = ParamSpecTag::enum_,
                                           .values = {"enemy"},
                                           .def = "enemy",
                                           .doc = "Enemy targets or attackers.",
                                       })},
                          {"affects", base::make<ParamSpecSet>(
                                          {
                                              .kind = ParamSpecTag::set,
                                              .values = {"operative", "drone", "neutral"},
                                              .def = base::Array<std::string>{"operative", "drone", "neutral"},
                                              .doc = "Unit classes that count.",
                                          })},
                      },
                  .slots = {{"effects", unitSlot("what happens to the target or attacker when the accumulator triggers; helpful effects (a shield, a "
                                                 "heal) are the owner's",
                                                 true)}},
                  .price =
                      [=](base::Ref<Pricer> pr, base::Ref<CNode> n, base::Ref<PriceEnv> env) {
                        const auto on = n->p["on"].asString();
                        const auto deliveryReach = on == "attack" ? reach(pr, pr->stats->attackRange) * pr->k("onHitFactor")
                                                   : on == "damage_taken"
                                                       ? reach(pr, pr->k("refRange")) * pr->k("targetedPremium") * base::max(1, armourFactor(pr))
                                                       : reach(pr, pr->k("refRange"));
                        const auto e = deliver(pr, n, env, deliveryReach, 1, 1);
                        const auto a = n->p["affects"].asArray();
                        const auto hasDrone = a.indexOf("drone") >= 0;
                        const auto hasNeutral = a.indexOf("neutral") >= 0;
                        if (on == "attack") {
                          const auto onHitDrone = pr->k("attackDroneValue") * pr->k("onHitDroneFactor");
                          const auto waveWeight = (hasDrone ? onHitDrone : 0) + (hasNeutral ? onHitDrone * 0.15 : 0);
                          e->pve = waveWeight > 0 ? (waveWeight * pr->k("attackOnDrones")) / pr->k("attackOnOperatives") : 0;
                        } else {
                          e->pve = hasDrone || hasNeutral ? pr->k("droneValue") : 0;
                        }
                        e->siege = 0;
                        return pr->slot(n, "effects", e);
                      },
              });
  return value;
}

}  // namespace cl::sim
