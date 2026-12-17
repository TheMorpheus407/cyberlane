#include "base/test.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/pricing/preview.h"
#include "sim/programs/registry.h"
#include "sim/programs/types.h"
#include "sim/shop/index.h"
#include "sim/shop/scaling.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

static base::Ref<Preview> preview();
static base::Ref<Scene> liveMatch(double credits = 50000);

static base::Ref<BalanceData> BAL() {
  static thread_local const auto balance = base::readJsonFile(base::contentPath("balance.json"));
  static thread_local const auto value = base::fromJson<base::Ref<BalanceData>>(balance);
  return value;
}

static base::Ref<PricingData> PRC() {
  static thread_local const auto pricing = base::readJsonFile(base::contentPath("pricing.json"));
  static thread_local const auto value = base::fromJson<base::Ref<PricingData>>(pricing);
  return value;
}

static base::Ref<Preview> preview() {
  return createPreview(BAL(), PRC(), 6, 1);
}

static base::Ref<Scene> liveMatch(double credits) {
  const auto s = scene(base::make<SceneOptions>({.teamSize = 1, .windowTicks = 6}));
  s->world->players[0]->credits = credits;
  return s;
}

namespace {

struct QueueEntry {
  base::Ref<BuildRequest> build;
  std::string progId;
  double depth;
};
CL_FIELDS(QueueEntry, build, progId, depth);

struct Sequence {
  std::string name;
  base::Array<std::string> up;
  base::Array<std::string> down;
};
CL_FIELDS(Sequence, name, up, down);

struct PreviewEntry {
  std::string label;
  base::Ref<Preview> pv;
};
CL_FIELDS(PreviewEntry, label, pv);

struct SampleBuild {
  std::string name;
  base::Array<std::string> steps;
};
CL_FIELDS(SampleBuild, name, steps);

}  // namespace

CL_TEST("all 23 body stats have up/down steps, hit their caps, and refund cleanly") {
  const auto pv = preview();
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  const auto stats = pv->statEntries(empty);
  test::equal(stats.length(), 23, "all 23 body Augments are listed");
  for (const auto& s : stats) {
    test::equal(s->level, 0);
    test::ok(s->up, base::cat(s->id, " has an up step at level 0"));
    test::equal(s->down, base::none, base::cat(s->id, " has no down step at level 0"));
    test::ok(s->up->cost > 0, base::cat(s->id, " up step costs credits"));
    test::equal(s->up->refund, 0);
    const auto after = *pv->statEntries(s->up->build).find([&](base::Ref<StatEntry> e) { return e->id == s->id; });
    test::equal(after->level, 1);
    test::ok(after->down, base::cat(s->id, " has a down step at level 1"));
    test::equal(after->down->cost, 0);
    test::equal(after->down->refund, s->up->cost, base::cat(s->id, " sells back for the full cost at sellRefund=1"));
    test::equal(after->down->price, 0);

    const auto maxed = base::make<BuildRequest>({.augments = {{s->id, s->maxLevel}}, .programs = base::Array<base::Ref<ProgramDef>>{}});
    const auto atCap = *pv->statEntries(maxed).find([&](base::Ref<StatEntry> e) { return e->id == s->id; });
    // Levels have no cap: only a stat that sits on its limit at the reference level offers no further step.
    const bool onLimit = s->id == "critChance" || s->id == "chassis";
    test::equal(atCap->up == base::none, onLimit, base::cat(s->id, " goes on beyond its reference level ", s->maxLevel));
    test::ok(atCap->down, base::cat(s->id, " can step down from its reference level"));
  }
}

CL_TEST("every starter active and every attack passive compiles, prices > 0, levels up/down, and removes cleanly") {
  const auto pv = preview();
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  const auto offers = pv->additionSteps(empty);
  test::equal(offers.length(), DEFAULT_CATALOGUE()->programs.length());
  const auto actives = offers.filter([&](base::Ref<CatalogueStep> o) { return o->entryKind == CatalogueStepEntryKind::active; });
  const auto passives = offers.filter([&](base::Ref<CatalogueStep> o) { return o->entryKind == CatalogueStepEntryKind::passive; });
  test::ok(actives.length() >= 12, base::cat("at least 12 active starters (got ", actives.length(), ")"));
  test::ok(passives.length() >= 13, base::cat("at least 13 passives (got ", passives.length(), ")"));

  const base::Array<std::string> expectedPassives = {"splitfire", "chargedarc", "blastcore", "siphon", "sharpshot",
                                                     "cryo",      "overdrive",  "breach",    "reaper", "barbedplate"};
  for (const auto& id : expectedPassives) {
    test::ok(passives.some([&](base::Ref<CatalogueStep> o) { return o->targetId == id; }), base::cat("passive ", id, " is offered"));
  }

  for (const auto& offer : offers) {
    test::ok(offer->cost > 0, base::cat(offer->id, " costs > 0 CR (got ", offer->cost, ")"));
    test::equal(offer->refund, 0);
    test::ok(offer->program, base::cat(offer->id, " exposes its ProgramDef"));
    const auto pc = pv->programCatalogue(offer->build, offer->program->id);
    test::ok(pc, base::cat(offer->id, " produces a ProgramCatalogue once installed"));
    test::ok(pc->steps.some([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::param || s->kind == StepKind::scaling; }),
             base::cat(offer->id, " has levellable steps"));
    test::ok(pc->remove, base::cat(offer->id, " can be removed"));
    test::equal(pc->remove->cost, 0);
    test::equal(pc->remove->refund, offer->cost, base::cat("removing ", offer->id, " refunds its full price"));
    test::equal(pc->remove->price, 0);
  }
}

CL_TEST("scaling readout matches '20 + 50% Weapon power = 45' and updates with Augments") {
  const auto pv = preview();
  const auto baseStanding = pv->standing(base::Record<double>{});
  test::equal(baseStanding->weaponPower, 50);
  const auto bd = describeAmount(base::Record<base::Json>{{"flat", 20}, {"weaponPower", 0.5}}, baseStanding);
  test::equal(bd->flat, 20);
  test::equal(bd->total, 45);
  test::equal(bd->text, "20 + 50% Weapon power = 45");

  const auto boosted = pv->describeAmount(base::Record<base::Json>{{"flat", 20}, {"weaponPower", 0.5}}, base::Record<double>{{"weapon", 2}});
  test::equal(boosted->total, 60);
  test::equal(boosted->text, "20 + 50% Weapon power = 60");

  // Starter Programs ship with live scaling from the start.
  const auto contactOffer =
      *pv->findStep(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}), "add:contact");
  const auto contactCat = *pv->programCatalogue(contactOffer->build, "contact");
  test::equal(contactCat->amounts.length(), 1);
  test::equal(contactCat->amounts[0]->breakdown->text, "20 + 30% Weapon power = 35");

  // Stepping weaponPower scaling up by 10% raises it to 40% = 40.
  const auto scaleUp =
      contactCat->steps.find([&](base::Ref<CatalogueStep> s) { return s->field == "amount.weaponPower" && s->direction == StepDirection::up; });
  test::ok(scaleUp, "contact offers weaponPower scaling step up");
  test::equal(scaleUp->kind, StepKind::scaling);
  test::equal(scaleUp->before, "30%");
  test::equal(scaleUp->after, "40%");
  test::equal(scaleUp->resolvedBefore, "20 + 30% Weapon power = 35");
  test::equal(scaleUp->resolvedAfter, "20 + 40% Weapon power = 40");
}

CL_TEST("attack passives expose their defining levellable axes") {
  const auto pv = preview();
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});

  const auto split = *pv->findStep(empty, "add:splitfire");
  const auto splitFields = base::Set<std::string>::from(pv->programCatalogue(split->build, "splitfire")->steps.map([&](base::Ref<CatalogueStep> s) {
    return base::cat(s->block, ":", s->field, ":", base::str(s->direction));
  }));
  for (const auto& key : base::Array<std::string>{"del.split:count:up", "del.split:count:down", "del.split:spread:up", "del.split:spread:down",
                                                  "del.split:share:up", "del.split:share:down", ":proc:up", ":proc:down"}) {
    test::ok(splitFields.has(key), base::cat("splitfire exposes ", key));
  }

  const auto arc = *pv->findStep(empty, "add:chargedarc");
  const auto arcFields = base::Set<std::string>::from(pv->programCatalogue(arc->build, "chargedarc")->steps.map([&](base::Ref<CatalogueStep> s) {
    return base::cat(s->block, ":", s->field, ":", base::str(s->direction));
  }));
  for (const auto& key : base::Array<std::string>{"del.chain:jumps:up", "del.chain:jumps:down", "del.chain:jumpRange:up", "del.chain:jumpRange:down",
                                                  "rch.hit:count:up", "rch.distance:metres:up", "dmg.direct:amount.flat:up",
                                                  "dmg.direct:amount.weaponPower:up", "dmg.direct:amount.compute:up"}) {
    test::ok(arcFields.has(key), base::cat("chargedarc exposes ", key));
  }
}

CL_TEST("block additions and removals respect validity, friendliness, and full refunds") {
  const auto pv = preview();
  const auto needleBuild =
      pv->findStep(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}), "add:needle")->build;
  const auto cat = *pv->programCatalogue(needleBuild, "needle");

  const auto addSlow = cat->steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockAdd && s->field == "cc.slow"; });
  test::ok(addSlow, "Needle can add Slow");
  test::ok(addSlow->cost > 0);
  const auto afterSlow = *pv->programCatalogue(addSlow->build, "needle");
  const auto remSlow = afterSlow->steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockRemove && s->field == "cc.slow"; });
  test::ok(remSlow, "Slow can be removed back out of Needle");
  test::equal(remSlow->refund, addSlow->cost);
  test::equal(remSlow->price, pv->price(base::toJson(needleBuild)));

  // Sole required damage payload cannot be removed on its own, only via programRemove.
  const auto remSoleDmg = cat->steps.find([&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockRemove && s->field == "dmg.direct"; });
  test::equal(remSoleDmg, base::none, "removing sole required payload is not offered");

  // Innate Uplink cannot be inspected or removed as a purchased Program.
  test::equal(pv->programCatalogue(needleBuild, "uplink"), base::none);
  test::equal(pv->findStep(needleBuild, "remove:uplink"), base::none);

  // Overdrive's self-targeted stk.stack must not offer hostile additions on itself.
  const auto overdriveBuild =
      pv->findStep(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}), "add:overdrive")->build;
  const auto overdriveCat = *pv->programCatalogue(overdriveBuild, "overdrive");
  const auto badHostile = overdriveCat->steps.find(
      [&](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockAdd && base::includes(s->path, "stk.stack") && s->field == "cc.slow"; });
  test::equal(badHostile, base::none);
}

CL_TEST("shields and heals where they land: on-hit Daemons, Mode switches both ways, shapes in a trigger, conditions, channels") {
  const auto pv = preview();
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  const auto sold = [&](std::string id) {
    return pv->findStep(empty, base::cat("add:", id))->build;
  };
  const auto stepOf = [&](base::Ref<BuildRequest> build, std::string id, std::string stepId) {
    return (*pv->programCatalogue(build, id))->steps.find([&](base::Ref<CatalogueStep> s) { return s->id == stepId; });
  };
  const auto blocksOf = [](base::Json list) {
    return list.asArray().map([](base::Json e) { return e["block"].asString(); });
  };
  const auto rootOf = [](base::Ref<BuildRequest> build) {
    return (*build->programs)[0]->root;
  };

  // An on-hit Daemon is offered Shield and Heal in its trigger: there they are the owner's.
  for (const auto& block : base::Array<std::string>{"def.shield", "def.heal"}) {
    const auto add = stepOf(sold("cryo"), "cryo", base::cat("prog:cryo:root.trigger:effects:add:", block));
    test::ok(add && add->cost > 0, base::cat("Cryo is offered ", block, " on hit"));
  }

  // Buffer as an on-hit passive keeps its shield in the trigger; back as a cast, the shield is not handed to an enemy.
  const auto onHit = *stepOf(sold("buffer"), "buffer", "prog:buffer:root:act:trg.on_attack_hit");
  test::deepEqual(blocksOf(rootOf(onHit->build)["trigger"]["effects"]), base::Array<std::string>{"def.shield"});
  const auto back = *stepOf(onHit->build, "buffer", "prog:buffer:root:act:act.active");
  test::deepEqual(blocksOf(rootOf(back->build)["do"]), base::Array<std::string>{"def.shield"});
  // A Daemon that slows the unit hit and shields its owner splits the same way as a cast.
  const auto slowAndShield = *stepOf(sold("cryo"), "cryo", "prog:cryo:root.trigger:effects:add:def.shield");
  const auto cast = *stepOf(slowAndShield->build, "cryo", "prog:cryo:root:act:act.active");
  test::deepEqual(blocksOf(rootOf(cast->build)["do"]), base::Array<std::string>{"del.target_enemy", "def.shield"});

  // Mend's ally heal is the owner's in a trigger; Rescue, which may not pick its owner, gets no on-hit form.
  const auto mend = *stepOf(sold("mend"), "mend", "prog:mend:root:act:trg.on_attack_hit");
  test::deepEqual(blocksOf(rootOf(mend->build)["trigger"]["effects"]), base::Array<std::string>{"def.heal"});
  test::equal(stepOf(sold("rescue"), "rescue", "prog:rescue:root:act:trg.on_attack_hit"), base::none);

  // Below a trigger, no shape is offered that needs a unit to aim at.
  const auto aimed = (*pv->programCatalogue(sold("chargedarc"), "chargedarc"))->steps.filter([](base::Ref<CatalogueStep> s) {
    return s->kind == StepKind::shape && (s->field == "del.target_enemy" || s->field == "del.target_ally");
  });
  test::deepEqual(aimed.map([](base::Ref<CatalogueStep> s) { return s->id; }), base::Array<std::string>{});

  // In a condition below an enemy delivery a heal would land on the enemy: not offered there.
  const auto cond = base::make<ProgramDef>(
      {.id = "needle",
       .name = "Needle",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"castTime", 0.15},
           {"charges",
            base::JsonObject{
                {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 16}}}}}},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.line"},
                      {"range", 8},
                      {"width", 0.6},
                      {"speed", 24},
                      {"onHit",
                       base::JsonArray{base::JsonObject{{"block", "cnd.hp"},
                                                        {"who", "target"},
                                                        {"below", 0.5},
                                                        {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}}}}}}}});
  const auto condSteps =
      (*pv->programCatalogue(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{cond}}), "needle"))->steps;
  test::equal(condSteps.find([](base::Ref<CatalogueStep> s) {
    return s->kind == StepKind::blockAdd && s->field == "def.heal" && base::includes(s->path, "cnd.hp");
  }),
              base::none);
  test::ok(condSteps.find([](base::Ref<CatalogueStep> s) { return s->kind == StepKind::blockAdd && s->field == "def.heal" && s->path == "root"; }),
           "the cast itself still takes a heal");

  // A channel takes Life drain and Haste at its start, as a cast takes them in its `do`.
  const auto channel = *stepOf(sold("needle"), "needle", "prog:needle:root:act:act.channel");
  const auto channelSteps = (*pv->programCatalogue(channel->build, "needle"))->steps;
  for (const auto& block : base::Array<std::string>{"def.lifesteal", "mob.haste"}) {
    const auto id = base::cat("prog:needle:root:onStart:add:", block);
    test::ok(channelSteps.find([&](base::Ref<CatalogueStep> s) { return s->id == id; }), base::cat("a channel is offered ", block));
  }
}

CL_TEST("every registered block's non-inert numeric and amount parameters are offered by the catalogue") {
  const auto pv = preview();
  const auto rules = compileRules(BAL());

  // Build valid Programs covering all 64 blocks in BLOCKS, including optional/conditional parameters.
  const base::Array<base::Ref<ProgramDef>> programs = {
      base::make<ProgramDef>({
          .id = "p_line",
          .name = "LineKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"castTime", 0.2},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 2},
              {"sources", base::JsonArray{
                base::JsonObject{{"block", "rch.time"}, {"seconds", 10}},
                base::JsonObject{{"block", "rch.hit"}, {"count", 3}, {"classes", base::JsonArray{"enemyOperative"}}},
                base::JsonObject{{"block", "rch.last_hit"}, {"count", 2}},
                base::JsonObject{{"block", "rch.takedown"}, {"count", 1}},
                base::JsonObject{{"block", "rch.damage_taken"}, {"amount", 200}},
                base::JsonObject{{"block", "rch.distance"}, {"metres", 30}},
                base::JsonObject{{"block", "rch.still"}, {"seconds", 4}},
                base::JsonObject{{"block", "rch.cover"}, {"seconds", 4}},
              }},
            }},
            {"cost", base::JsonObject{{"block", "res.cost"}, {"integrity", 20}, {"bandwidth", 15}, {"energy", 10}, {"credits", 10}}},
            {"recast", base::JsonObject{
              {"block", "act.recast"},
              {"window", 4},
              {"stages", base::JsonArray{
                base::JsonObject{
                  {"block", "act.stage"},
                  {"do", base::JsonArray{
                    base::JsonObject{
                      {"block", "del.line_area"},
                      {"range", 7},
                      {"width", 1.5},
                      {"effects", base::JsonArray{
                        base::JsonObject{{"block", "cc.root"}, {"seconds", 0.75}},
                        base::JsonObject{{"block", "cc.silence"}, {"seconds", 1}},
                      }},
                    },
                  }},
                },
              }},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.line"},
                {"range", 9},
                {"width", 0.8},
                {"speed", 20},
                {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 3}, {"falloff", 0.8}}},
                {"onHit", base::JsonArray{
                  base::JsonObject{
                    {"block", "dmg.direct"},
                    {"amount", base::JsonObject{{"flat", 30}, {"weaponPower", 0.2}, {"perMetre", 2}}},
                    {"pctOf", "max"},
                    {"pct", 0.04},
                    {"pctCap", 100},
                  },
                  base::JsonObject{{"block", "cc.stun"}, {"seconds", 0.5}, {"perMetre", 0.05}, {"maxSeconds", 1.5}},
                  base::JsonObject{{"block", "cc.knockback"}, {"distance", 2}, {"speed", 12}},
                  base::JsonObject{{"block", "vis.reveal"}, {"seconds", 3}},
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_ret",
          .name = "ReturnKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"castTime", 0.1},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{
                base::JsonObject{{"block", "rch.time"}, {"seconds", 10}},
                base::JsonObject{{"block", "rch.catch"}, {"count", 1}},
              }},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.line"},
                {"range", 8},
                {"width", 0.6},
                {"speed", 20},
                {"hit", base::JsonObject{{"block", "hit.return"}, {"max", 3}, {"factor", 0.6}}},
                {"onHit", base::JsonArray{
                  base::JsonObject{
                    {"block", "dmg.dot"},
                    {"amount", base::JsonObject{{"flat", 15}, {"compute", 0.2}, {"perMetre", 1}}},
                    {"seconds", 3},
                    {"interval", 0.5},
                    {"pctOf", "current"},
                    {"pct", 0.02},
                    {"pctCap", 50},
                  },
                  base::JsonObject{{"block", "cc.pull"}, {"distance", 2}, {"speed", 12}, {"gap", 1}},
                  base::JsonObject{{"block", "cc.airborne"}, {"seconds", 0.5}},
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_deliv",
          .name = "DelivKit",
          .root = base::JsonObject{
            {"block", "act.channel"},
            {"seconds", 2},
            {"interval", 0.5},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 12}}}},
            }},
            {"onStart", base::JsonArray{
              base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 6},
                {"speed", 20},
                {"effects", base::JsonArray{
                  base::JsonObject{{"block", "st.vulnerable"}, {"pct", 0.15}, {"seconds", 3}},
                  base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.1}},
                }},
              },
            }},
            {"onTick", base::JsonArray{
              base::JsonObject{
                {"block", "del.cone"},
                {"range", 5},
                {"angle", 60},
                {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.25}, {"seconds", 1.5}}}},
              },
              base::JsonObject{
                {"block", "del.nova"},
                {"radius", 3},
                {"effects", base::JsonArray{base::JsonObject{{"block", "cd.reduce"}, {"scope", "self"}, {"seconds", 1}, {"fill", 0.1}}}},
              },
            }},
            {"onComplete", base::JsonArray{
              base::JsonObject{
                {"block", "del.circle"},
                {"range", 6},
                {"radius", 2},
                {"delay", 0.5},
                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}},
              },
              base::JsonObject{
                {"block", "del.global"},
                {"side", "enemy"},
                {"effects", base::JsonArray{base::JsonObject{{"block", "vis.reveal"}, {"seconds", 2}}}},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_ally",
          .name = "AllyKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"castTime", 0.1},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.target_ally"},
                {"range", 6},
                {"effects", base::JsonArray{
                  base::JsonObject{
                    {"block", "def.heal"},
                    {"amount", base::JsonObject{{"flat", 30}, {"compute", 0.3}}},
                    {"seconds", 1},
                  },
                  base::JsonObject{
                    {"block", "def.shield"},
                    {"amount", base::JsonObject{{"flat", 30}, {"maxIntegrity", 0.05}}},
                    {"seconds", 2},
                  },
                }},
              },
              base::JsonObject{
                {"block", "del.line"},
                {"side", "ally"},
                {"range", 8},
                {"width", 0.8},
                {"speed", 20},
                {"onHit", base::JsonArray{
                  base::JsonObject{
                    {"block", "stk.stack"},
                    {"key", "ally_mark"},
                    {"on", "target"},
                    {"op", "add"},
                    {"add", 1},
                    {"max", 4},
                    {"seconds", 4},
                    {"onAdd", base::JsonArray{
                      base::JsonObject{
                        {"block", "def.heal"},
                        {"amount", base::JsonObject{{"flat", 10}, {"perMetre", 1}, {"perStack", 5}}},
                      },
                      base::JsonObject{
                        {"block", "def.shield"},
                        {"amount", base::JsonObject{{"flat", 10}, {"perMetre", 1}, {"perStack", 5}}},
                        {"seconds", 2},
                      },
                    }},
                  },
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_mob",
          .name = "MobKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"castTime", 0.1},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 12}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{{"block", "mob.dash"}, {"distance", 3}, {"speed", 16}},
              base::JsonObject{{"block", "mob.blink"}, {"distance", 3}},
              base::JsonObject{{"block", "mob.leap"}, {"distance", 3}, {"speed", 14}},
              base::JsonObject{{"block", "mob.haste"}, {"pct", 0.25}, {"seconds", 2}},
              base::JsonObject{
                {"block", "del.self"},
                {"effects", base::JsonArray{
                  base::JsonObject{
                    {"block", "def.lifesteal"},
                    {"pct", 0.15},
                    {"seconds", 4},
                    {"sources", base::JsonArray{"basicAttack"}},
                  },
                }},
              },
              base::JsonObject{
                {"block", "del.attack"},
                {"count", 2},
                {"window", 4},
                {"onHit", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
              },
              base::JsonObject{
                {"block", "del.delay"},
                {"seconds", 0.5},
                {"repeat", 2},
                {"interval", 0.5},
                {"then", base::JsonArray{
                  base::JsonObject{
                    {"block", "wld.zone"},
                    {"radius", 2.5},
                    {"seconds", 3},
                    {"interval", 0.5},
                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 15}}}},
                  },
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trap",
          .name = "TrapKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"castTime", 0.1},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 2},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 12}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "wld.trap"},
                {"range", 5},
                {"radius", 1.5},
                {"arm", 0.6},
                {"seconds", 30},
                {"revealRange", 3},
                {"maxActive", 3},
                {"onTrigger", base::JsonArray{
                  base::JsonObject{
                    {"block", "cnd.hp"},
                    {"below", 0.5},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.hp"},
                    {"above", 0.5},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}},
                  },
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_stacks",
          .name = "StackKit",
          .proc = 0.5,
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.on_attack_hit"},
              {"every", 2},
              {"chain", 1},
              {"effects", base::JsonArray{
                base::JsonObject{
                  {"block", "del.split"},
                  {"count", 2},
                  {"spread", 4},
                  {"share", 0.4},
                  {"speed", 25},
                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"weaponPower", 1}}}}}},
                },
                base::JsonObject{
                  {"block", "del.chain"},
                  {"jumps", 3},
                  {"jumpRange", 5},
                  {"falloff", 0.8},
                  {"delay", 0.2},
                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                },
                base::JsonObject{
                  {"block", "stk.stack"},
                  {"key", "mark"},
                  {"on", "target"},
                  {"op", "add"},
                  {"add", 1},
                  {"max", 5},
                  {"seconds", 4},
                  {"threshold", 3},
                  {"onAdd", base::JsonArray{
                    base::JsonObject{
                      {"block", "del.self"},
                      {"effects", base::JsonArray{
                        base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 10}, {"perStack", 5}, {"seconds", 4}},
                      }},
                    },
                    base::JsonObject{{"block", "st.debuff"}, {"stat", "plating"}, {"amount", 5}, {"perStack", 5}, {"seconds", 4}},
                  }},
                  {"onThreshold", base::JsonArray{
                    base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 20}, {"perStack", 10}}}},
                    base::JsonObject{
                      {"block", "dmg.dot"},
                      {"amount", base::JsonObject{{"flat", 10}, {"perStack", 5}}},
                      {"seconds", 3},
                      {"interval", 0.5},
                    },
                  }},
                },
              }},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_periodic",
          .name = "PeriodicKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.periodic"},
              {"seconds", 3},
              {"effects", base::JsonArray{
                base::JsonObject{
                  {"block", "cnd.time_in_state"},
                  {"state", "undamaged"},
                  {"seconds", 3},
                  {"then", base::JsonArray{
                    base::JsonObject{
                      {"block", "del.self"},
                      {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 25}, {"seconds", 2}}}},
                    },
                  }},
                },
              }},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_thorns_toggle",
          .name = "ThornsKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.on_damage_taken"},
              {"sources", base::JsonArray{"basicAttack"}},
              {"effects", base::JsonArray{
                base::JsonObject{
                  {"block", "stk.stack"},
                  {"key", "mark"},
                  {"on", "target"},
                  {"op", "consume"},
                  {"max", 5},
                  {"onConsume", base::JsonArray{
                    base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 10}, {"perStack", 15}}}},
                  }},
                },
              }},
            }},
          },
      }),
  };

  // Also test act.toggle and mob.teleport separately (since maxProgramsPerBuild is 8).
  const base::Array<base::Ref<ProgramDef>> extraPrograms = {
      base::make<ProgramDef>({
          .id = "p_toggle",
          .name = "ToggleKit",
          .root = base::JsonObject{
            {"block", "act.toggle"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 4}}}},
            }},
            {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", 10}}},
            {"while", base::JsonArray{
              base::JsonObject{
                {"block", "del.self"},
                {"effects", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "plating"}, {"amount", 15}}}},
              },
              base::JsonObject{
                {"block", "wld.sensor"},
                {"count", 2},
                {"vision", 10},
                {"distance", 4},
                {"integrity", 150},
                {"speed", 10},
                {"orbitSeconds", 6},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_boost",
          .name = "BoostKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"castTime", 0.1},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}},
            }},
            {"do", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.3}, {"seconds", 4}}}},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_tp",
          .name = "TeleportKit",
          .root = base::JsonObject{
            {"block", "act.channel"},
            {"seconds", 3},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 30}}}},
            }},
            {"onComplete", base::JsonArray{base::JsonObject{{"block", "mob.teleport"}, {"to", "base"}}}},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_prot",
          .name = "ProtKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 30}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 3}},
              base::JsonObject{{"block", "def.cleanse"}, {"scope", "all"}, {"immuneSeconds", 1}},
              base::JsonObject{{"block", "def.stasis"}, {"seconds", 2}},
              base::JsonObject{{"block", "def.invulnerable"}, {"seconds", 1.5}},
              base::JsonObject{{"block", "def.untargetable"}, {"seconds", 1}},
              base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.3}, {"flat", 15}, {"seconds", 3}},
              base::JsonObject{{"block", "def.health_floor"}, {"minPct", 0.1}, {"seconds", 3}},
              base::JsonObject{{"block", "def.evasion"}, {"seconds", 2.5}, {"hits", 2}},
              base::JsonObject{
                {"block", "def.projectile_block"},
                {"range", 3},
                {"radius", 2.5},
                {"seconds", 2.5},
                {"integrity", 300},
                {"follow", false},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_ctrl",
          .name = "CtrlKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 8},
                {"effects", base::JsonArray{
                  base::JsonObject{{"block", "cc.taunt"}, {"seconds", 1.5}},
                  base::JsonObject{{"block", "cc.fear"}, {"seconds", 1.5}, {"slowPct", 0.3}},
                  base::JsonObject{{"block", "cc.charm"}, {"seconds", 1.5}, {"slowPct", 0.35}},
                  base::JsonObject{{"block", "cc.blind"}, {"seconds", 2}},
                  base::JsonObject{{"block", "cc.disarm"}, {"seconds", 2}},
                  base::JsonObject{{"block", "cc.sleep"}, {"seconds", 2.5}},
                  base::JsonObject{{"block", "cc.suppress"}, {"seconds", 1}},
                  base::JsonObject{{"block", "cc.ground"}, {"seconds", 2.5}},
                  base::JsonObject{
                    {"block", "cc.tether"},
                    {"to", "caster"},
                    {"seconds", 1.5},
                    {"breakRange", 6},
                    {"onHold", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 1}}}},
                  },
                  base::JsonObject{{"block", "cc.polymorph"}, {"seconds", 1.5}, {"slowPct", 0.4}},
                  base::JsonObject{{"block", "cc.break"}, {"seconds", 3}},
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_dmg",
          .name = "DmgKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 18}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.line"},
                {"range", 9},
                {"width", 0.8},
                {"speed", 24},
                {"hit", base::JsonObject{{"block", "hit.bounce"}, {"bounces", 2}, {"bounceRange", 5}, {"falloff", 0.85}}},
                {"onHit", base::JsonArray{
                  base::JsonObject{
                    {"block", "dmg.echo"},
                    {"seconds", 3},
                    {"pct", 0.25},
                    {"flat", 25},
                    {"type", "tech"},
                    {"from", "owner"},
                  },
                  base::JsonObject{{"block", "st.heal_reduction"}, {"pct", 0.4}, {"seconds", 4}},
                }},
              },
              base::JsonObject{
                {"block", "del.line"},
                {"range", 9},
                {"width", 0.8},
                {"speed", 24},
                {"hit", base::JsonObject{{"block", "hit.stick"}, {"delay", 2}}},
                {"onEnd", base::JsonArray{
                  base::JsonObject{
                    {"block", "del.nova"},
                    {"radius", 2.5},
                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}, {"type", "tech"}}}},
                  },
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_cnd",
          .name = "CndKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 16}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 9},
                {"effects", base::JsonArray{
                  base::JsonObject{
                    {"block", "cnd.target_status"},
                    {"status", "cc"},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.facing"},
                    {"relation", "behind"},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.isolation"},
                    {"radius", 5},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.line_of_sight"},
                    {"from", "caster"},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.distance"},
                    {"from", "caster"},
                    {"below", 5},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.distance"},
                    {"from", "caster"},
                    {"above", 6},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                  base::JsonObject{
                    {"block", "cnd.terrain"},
                    {"who", "target"},
                    {"near", "wall"},
                    {"radius", 1.5},
                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
                  },
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trg_death",
          .name = "DeathKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.on_death"},
              {"effects", base::JsonArray{
                base::JsonObject{
                  {"block", "del.nova"},
                  {"radius", 4},
                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}},
                },
              }},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trg_chance",
          .name = "ChanceKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.chance"},
              {"on", "attack"},
              {"pct", 0.3},
              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trg_kill",
          .name = "KillKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.on_kill"},
              {"on", "takedown"},
              {"at", "self"},
              {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 50}}}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trg_cast",
          .name = "CastKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.on_cast"},
              {"every", 1},
              {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 50}, {"seconds", 3}}}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trg_phit",
          .name = "ProgHitKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"trigger", base::JsonObject{
              {"block", "trg.on_program_hit"},
              {"every", 1},
              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}}}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_trg_low",
          .name = "LowHpKit",
          .root = base::JsonObject{
            {"block", "act.passive"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 60}}}},
            }},
            {"trigger", base::JsonObject{
              {"block", "trg.low_health"},
              {"below", 0.3},
              {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 120}, {"seconds", 4}}}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_vis",
          .name = "VisKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{{"block", "vis.stealth"}, {"seconds", 2}},
              base::JsonObject{{"block", "vis.camouflage"}, {"seconds", 8}, {"detectRadius", 6}},
              base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 5}},
              base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 10}},
              base::JsonObject{
                {"block", "vis.remote_view"},
                {"range", 12},
                {"vision", 10},
                {"seconds", 20},
                {"integrity", 120},
                {"maxActive", 2},
              },
              base::JsonObject{{"block", "wld.decoy"}, {"distance", 8}, {"seconds", 4}, {"integrity", 200}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_mob",
          .name = "MobKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "mob.grapple"},
                {"range", 10},
                {"width", 0.6},
                {"speed", 32},
                {"pullSpeed", 30},
                {"terrain", true},
              },
              base::JsonObject{{"block", "mob.return"}, {"seconds", 4}, {"auto", true}},
              base::JsonObject{{"block", "mob.terrain_pass"}, {"seconds", 3}},
              base::JsonObject{
                {"block", "mob.portal"},
                {"range", 12},
                {"radius", 1.2},
                {"seconds", 8},
                {"twoWay", true},
                {"bothTeams", false},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_mob_unit",
          .name = "MobUnitKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.target_ally"},
                {"range", 10},
                {"includeSelf", false},
                {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}, base::JsonObject{{"block", "mob.carry_ally"}, {"speed", 32}}}},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_wld",
          .name = "WldKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "wld.turret"},
                {"range", 6},
                {"attackRange", 7},
                {"integrity", 260},
                {"amount", 25},
                {"aps", 1},
                {"seconds", 20},
                {"maxActive", 2},
              },
              base::JsonObject{
                {"block", "wld.pet"},
                {"integrity", 350},
                {"moveSpeed", 5},
                {"attackRange", 2},
                {"amount", 28},
                {"aps", 1},
                {"seconds", 20},
                {"maxActive", 1},
              },
              base::JsonObject{
                {"block", "wld.clone"},
                {"damageShare", 0.35},
                {"damageTakenMul", 2},
                {"integrity", 400},
                {"seconds", 10},
              },
              base::JsonObject{{"block", "wld.wall"}, {"range", 9}, {"width", 4}, {"seconds", 4}, {"integrity", 200}},
              base::JsonObject{{"block", "wld.enclosure"}, {"range", 8}, {"radius", 3.5}, {"seconds", 3.5}, {"integrity", 200}},
              base::JsonObject{
                {"block", "wld.pickup"},
                {"range", 6},
                {"radius", 1.2},
                {"seconds", 10},
                {"who", "ally"},
                {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 50}}}},
              },
              base::JsonObject{{"block", "wld.smoke"}, {"range", 8}, {"radius", 3.5}, {"seconds", 4}},
              base::JsonObject{{"block", "ter.brush"}, {"range", 8}, {"radius", 2.5}, {"seconds", 25}, {"maxActive", 2}},
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_wld_scale",
          .name = "WldScaleKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 20}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{
                {"block", "del.line"},
                {"range", 9},
                {"width", 0.8},
                {"speed", 24},
                {"onHit", base::JsonArray{
                  base::JsonObject{
                    {"block", "stk.stack"},
                    {"key", "ws"},
                    {"on", "target"},
                    {"op", "add"},
                    {"add", 1},
                    {"max", 3},
                    {"seconds", 5},
                    {"threshold", 3},
                    {"onThreshold", base::JsonArray{
                      base::JsonObject{
                        {"block", "wld.turret"},
                        {"range", 6},
                        {"attackRange", 7},
                        {"integrity", 260},
                        {"amount", 25},
                        {"aps", 1},
                        {"seconds", 20},
                        {"maxActive", 2},
                      },
                      base::JsonObject{
                        {"block", "wld.pet"},
                        {"integrity", 350},
                        {"moveSpeed", 5},
                        {"attackRange", 2},
                        {"amount", 28},
                        {"aps", 1},
                        {"seconds", 20},
                        {"maxActive", 1},
                      },
                    }},
                  },
                }},
              },
            }},
          },
      }),
      base::make<ProgramDef>({
          .id = "p_sig",
          .name = "SigKit",
          .root = base::JsonObject{
            {"block", "act.active"},
            {"charges", base::JsonObject{
              {"block", "act.charges"},
              {"max", 1},
              {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 60}}}},
            }},
            {"do", base::JsonArray{
              base::JsonObject{{"block", "def.revive"}, {"seconds", 4}, {"delay", 2}, {"hpPct", 0.5}},
              base::JsonObject{{"block", "def.rewind"}, {"seconds", 3}, {"keepHigherHp", true}},
              base::JsonObject{{"block", "cc.time_stop"}, {"range", 8}, {"radius", 3.5}, {"seconds", 2.5}, {"alliesFrozen", true}},
              base::JsonObject{
                {"block", "frm.stance"},
                {"gainStat", "weaponPower"},
                {"gainAmount", 30},
                {"tradeStat", "plating"},
                {"tradeAmount", 20},
                {"seconds", 6},
              },
              base::JsonObject{{"block", "cd.reset"}, {"charges", 1}},
              base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 8},
                {"effects", base::JsonArray{
                  base::JsonObject{{"block", "cc.banish"}, {"seconds", 2}},
                  base::JsonObject{{"block", "st.steal"}, {"stat", "weaponPower"}, {"pct", 0.15}, {"flat", 10}, {"seconds", 5}},
                }},
              },
            }},
          },
      }),
  };

  for (const auto& def : DEFAULT_CATALOGUE()
                             ->programs
                             .filter([&](base::Ref<CatalogueProgramEntry> entry) {
                               return base::Array<std::string>{"signalcopy", "targetredirect", "campcommand"}.includes(entry->id);
                             })
                             .map([&](base::Ref<CatalogueProgramEntry> entry) { return entry->def; })) {
    extraPrograms.push(def);
  }
  const base::Set<std::string> coveredParams;
  const base::Set<std::string> coveredBlocks;

  for (const auto& list : base::Array<base::Array<base::Ref<ProgramDef>>>{programs, extraPrograms}) {
    for (const auto& def : list) {
      const auto compiled = pv->validate(base::toJson(def));
      test::equal(compiled->ok, true, base::cat(def->id, " compiles: ", compiled->errors.join("; ")));
      for (const auto& node : compiled->program->nodes) coveredBlocks.add(node->block);
    }
    const auto req = base::make<BuildRequest>({.augments = {}, .programs = list});
    const auto ex = pv->explain(base::toJson(req));
    test::equal(ex.is<BuildProblem>(), false, base::cat("fixture build valid: ", ex.is<BuildProblem>() ? ex.as<BuildProblem>()->reason : ""));
    for (const auto& def : list) {
      const auto pc = pv->programCatalogue(req, def->id);
      test::ok(pc, base::cat(def->id, " produces a catalogue"));
      for (const auto& s : pc->steps) {
        if (s->kind == StepKind::param || s->kind == StepKind::scaling) coveredParams.add(base::cat(s->block, ".", s->field));
      }
    }
  }

  // hit.first is the implicit default of del.line when hit is omitted; add it to coveredBlocks check.
  coveredBlocks.add("hit.first");

  test::equal(coveredBlocks.size(), BLOCKS().keys().length(), "test fixture visits all registered blocks");

  for (const auto& [blockId, spec] : BLOCKS().entries()) {
    for (const auto& [paramKey, ps] : spec->params.entries()) {
      if (ps.is<ParamSpecNumber>()) {
        test::ok(coveredParams.has(base::cat(blockId, ".", paramKey)), base::cat("catalogue offers numeric param ", blockId, ".", paramKey));
      } else if (ps.is<ParamSpecAmount>()) {
        for (const auto& part : base::toJson(amountPartsOf(0)).asObject().keys()) {
          test::ok(coveredParams.has(base::cat(blockId, ".", paramKey, ".", part)),
                   base::cat("catalogue offers amount part ", blockId, ".", paramKey, ".", part));
        }
      }
    }
  }
  test::equal(rules->programs->maxProgramsPerBuild, 24);
}

CL_TEST("findStep resolves every step in buildCatalogue and commits with exact quoted cost/refund") {
  const auto pv = preview();
  const auto liveMatchResult = liveMatch(50000);
  const auto ctx = liveMatchResult->ctx;
  const auto world = liveMatchResult->world;
  auto cur = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});

  // Buy Needle, buy Split Fire, upgrade Weapon, then verify findStep + live commitBuild for up and down steps.
  for (const auto& stepId : base::Array<std::string>{"add:needle", "add:splitfire", "stat:weapon:up"}) {
    const auto step = pv->findStep(cur, stepId);
    test::ok(step, base::cat("findStep locates ", stepId));
    const auto q = quoteBuild(ctx, world, 0, base::toJson(step->build));
    test::equal(q->ok, true);
    test::equal(q->cost, step->cost);
    test::equal(q->refund, step->refund);
    const auto c =
        commitBuild(ctx, world, 0, base::toJson(step->build), base::make<QuoteRef>({.revision = q->revision, .cost = q->cost, .refund = q->refund}));
    test::equal(c->ok, true);
    cur = step->build;
  }

  const auto full = pv->catalogue(cur);
  test::ok(full->steps.length() > 40);
  for (const auto& step : full->steps) {
    const auto found = pv->findStep(cur, step->id);
    test::ok(found, base::cat("findStep resolves ", step->id));
    test::equal(found->cost, step->cost);
    test::equal(found->refund, step->refund);
  }

  // Test selling back down to empty via live commitBuild with exact refund.
  const auto creditsBeforeSell = world->players[0]->credits;
  const auto remSplit = *pv->findStep(cur, "remove:splitfire");
  test::ok(remSplit->refund > 0);
  const auto qSell = quoteBuild(ctx, world, 0, base::toJson(remSplit->build));
  test::equal(qSell->ok, true);
  test::equal(qSell->cost, 0);
  test::equal(qSell->refund, remSplit->refund);
  const auto cSell = commitBuild(ctx, world, 0, base::toJson(remSplit->build),
                                 base::make<QuoteRef>({.revision = qSell->revision, .cost = 0, .refund = qSell->refund}));
  test::equal(cSell->ok, true);
  test::equal(world->players[0]->credits, creditsBeforeSell + remSplit->refund);
}

CL_TEST("additionSteps respects maxProgramsPerBuild") {
  const auto pv = preview();
  const auto limit = compileRules(BAL())->programs->maxProgramsPerBuild;
  auto cur = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  for (double i = 0; i < limit; i++) {
    const auto step = pv->findStep(cur, "add:needle");
    test::ok(step, base::cat("add:needle allowed at count ", i));
    cur = step->build;
  }
  test::equal(cur->programs->length(), limit);
  test::deepEqual(pv->additionSteps(cur), base::Array<base::Ref<CatalogueStep>>{});
}

CL_TEST("reachability: every block in BLOCKS is reachable from the empty build using only catalogue steps") {
  const auto pv = preview();
  const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
  const base::Set<std::string> reached;

  const auto recordBlocks = [&](base::Ref<ProgramDef> def) {
    const auto compiled = pv->validate(base::toJson(def));
    test::equal(compiled->ok, true, base::cat(def->id, " reached via catalogue must compile"));
    for (const auto& node : compiled->program->nodes) {
      // Only count hit.first if explicitly present in def JSON (not implicitly defaulted by compiler).
      if (node->block == "hit.first" && !base::includes(base::stringify(def), "\"hit.first\"")) continue;
      reached.add(node->block);
    }
  };

  // BFS over structural catalogue steps (programAdd, blockAdd, shape, activation, hitRule, sourceAdd, conditionWrap).
  const base::Set<std::string> STRUCTURAL = {"blockAdd", "shape", "activation", "hitRule", "sourceAdd", "conditionWrap"};
  const base::Array<base::Ref<QueueEntry>> queue;
  const base::Set<std::string> seenStates;

  for (const auto& add : pv->additionSteps(empty)) {
    if (!add->program) continue;
    recordBlocks(*add->program);
    const auto key = pv->validate(base::toJson(*add->program))->program->key;
    if (!seenStates.has(key)) {
      seenStates.add(key);
      queue.push(base::make<QueueEntry>({.build = add->build, .progId = add->program->id, .depth = 1}));
    }
  }

  while (queue.length() > 0 && reached.size() < BLOCKS().keys().length()) {
    const auto cur = *queue.shift();
    const auto cat = pv->programCatalogue(cur->build, cur->progId);
    if (!cat) continue;
    for (const auto& step : cat->steps) {
      if (!STRUCTURAL.has(base::str(step->kind))) continue;
      const auto nextProg = step->build->programs ? step->build->programs->find([&](base::Ref<ProgramDef> p) { return p->id == cur->progId; })
                                                  : base::Opt<base::Ref<ProgramDef>>{};
      if (!nextProg) continue;
      recordBlocks(*nextProg);
      if (cur->depth < 2) {
        const auto key = pv->validate(base::toJson(*nextProg))->program->key;
        if (!seenStates.has(key)) {
          seenStates.add(key);
          queue.push(base::make<QueueEntry>({.build = step->build, .progId = cur->progId, .depth = cur->depth + 1}));
        }
      }
    }
  }

  const auto missing = BLOCKS().keys().filter([&](std::string id) { return !reached.has(id); }).sort();
  test::deepEqual(missing, base::Array<std::string>{}, base::cat("blocks unreachable from empty build via catalogue: ", missing.join(", ")));
}

CL_TEST("round-trip: walking empty -> deep builds -> empty via catalogue steps restores exact Credits") {
  const auto pv = preview();
  const base::Array<base::Ref<Sequence>> sequences = {
      base::make<Sequence>({
          .name = "skillshot + return + catch + recast + airborne + condition + stats",
          .up =
              {
                  "add:needle",
                  "stat:compute:up",
                  "stat:attackRange:up",
                  "prog:needle:root.do[0]:hit:hit.return",
                  "prog:needle:root.charges:sources:add:rch.catch",
                  "prog:needle:root:recast:add:act.recast",
                  "prog:needle:root.do[0]:onHit:add:cc.airborne",
                  "prog:needle:root.do[0].onHit[0]:wrap:cnd.hp.below",
                  "prog:needle:root.do[0].onHit[0].then[0]:amount.compute:up",
              },
          .down =
              {
                  "prog:needle:root.do[0].onHit[0].then[0]:amount.compute:down",
                  "prog:needle:root.do[0].onHit[0]:remove",
                  "prog:needle:root.do[0].onHit[1]:remove",
                  "prog:needle:root.recast:remove",
                  "prog:needle:root.charges.sources[1]:remove",
                  "prog:needle:root.do[0]:hit:hit.first",
                  "remove:needle",
                  "stat:attackRange:down",
                  "stat:compute:down",
              },
      }),
      base::make<Sequence>({
          .name = "shape swap + channel + teleport + sensor toggle + boost",
          .up =
              {
                  "add:buffer",
                  "prog:buffer:root.do[0]:shape:del.target_ally",
                  "prog:buffer:root:act:act.channel",
                  "prog:buffer:root:onComplete:add:mob.teleport",
                  "add:orbit",
                  "prog:orbit:root:act:act.toggle",
                  "add:overclock",
                  "prog:overclock:root.standing[0]:amount:up",
              },
          .down =
              {
                  "prog:overclock:root.standing[0]:amount:down",
                  "remove:overclock",
                  "remove:orbit",
                  "prog:buffer:root.onComplete[1]:remove",
                  "remove:buffer",
              },
      }),
      base::make<Sequence>({
          .name = "attack passives + pull + delay + snare",
          .up =
              {
                  "add:splitfire",
                  "prog:splitfire:root.trigger.effects[0]:count:up",
                  "prog:splitfire:root.trigger.effects[0]:spread:up",
                  "prog:splitfire:root.trigger.effects[0]:effects:add:cc.pull",
                  "add:chargedarc",
                  "prog:chargedarc:root.trigger.effects[0]:jumps:up",
                  "add:snare",
                  "prog:snare:root.do[0]:wrap:del.delay",
              },
          .down =
              {
                  "prog:snare:root.do[0]:remove",
                  "remove:snare",
                  "prog:chargedarc:root.trigger.effects[0]:jumps:down",
                  "remove:chargedarc",
                  "prog:splitfire:root.trigger.effects[0].effects[1]:remove",
                  "prog:splitfire:root.trigger.effects[0]:spread:down",
                  "prog:splitfire:root.trigger.effects[0]:count:down",
                  "remove:splitfire",
              },
      }),
  };

  for (const auto& seq : sequences) {
    const double startCredits = 50000;
    const auto liveMatchResult = liveMatch(startCredits);
    const auto ctx = liveMatchResult->ctx;
    const auto world = liveMatchResult->world;
    auto cur = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
    for (const auto& id : seq->up.concat(seq->down)) {
      const auto step = pv->findStep(cur, id);
      test::ok(step, base::cat(seq->name, ": step \"", id, "\" exists"));
      const auto q = quoteBuild(ctx, world, 0, base::toJson(step->build));
      test::equal(q->ok, true, base::cat(seq->name, ": quote ok for \"", id, "\" (", q->reason.orElse("null"), ": ", q->errors.join("; "), ")"));
      test::equal(q->cost, step->cost, base::cat(seq->name, ": quote cost matches preview for \"", id, "\""));
      test::equal(q->refund, step->refund, base::cat(seq->name, ": quote refund matches preview for \"", id, "\""));
      const auto c = commitBuild(ctx, world, 0, base::toJson(step->build),
                                 base::make<QuoteRef>({.revision = q->revision, .cost = q->cost, .refund = q->refund}));
      test::equal(c->ok, true, base::cat(seq->name, ": commit ok for \"", id, "\""));
      cur = step->build;
    }
    test::equal(world->players[0]->price, 0, base::cat(seq->name, ": final build price returns to 0"));
    test::equal(world->players[0]->build->programs.length(), 0, base::cat(seq->name, ": all Programs removed"));
    test::equal(world->players[0]->credits, startCredits, base::cat(seq->name, ": Credits return to exact start at sellRefund=1"));
  }
}

CL_TEST("monotonicity: no free steps up and no zero-refund steps down across the whole catalogue") {
  const base::Array<base::Ref<PreviewEntry>> previews = {
      base::make<PreviewEntry>({.label = "human 1v1 (8t)", .pv = createPreview(BAL(), PRC(), 8, 1)}),
      base::make<PreviewEntry>({.label = "scripted 4v4 (3t)", .pv = createPreview(BAL(), PRC(), 3, 4)}),
  };
  const auto isLateralSwitch = [&](std::string id, std::string kind) {
    return kind == "mode" || base::includes(id, ":set:") || kind == "shape" || kind == "activation" || kind == "hitRule";
  };

  for (const auto& entry : previews) {
    const std::string label = entry->label;
    const base::Ref<Preview> pv = entry->pv;
    // 1. All 17 body stats up from empty and back down from level 1.
    const auto empty = base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}});
    for (const auto& st : pv->statEntries(empty)) {
      test::ok(st->up && st->up->cost >= 1,
               base::cat(label, ": stat ", st->id, " up costs >= 1 (got ", st->up ? base::str(st->up->cost) : "undefined", ")"));
      const auto entry = pv->statEntries(st->up->build).find([&](base::Ref<StatEntry> e) { return e->id == st->id; });
      const auto down = entry ? entry->down : base::Null<base::Ref<CatalogueStep>>{};
      test::ok(down && down->refund >= 1,
               base::cat(label, ": stat ", st->id, " down refunds >= 1 (got ", down ? base::str(down->refund) : "undefined", ")"));
    }

    // 2. Every starter active and passive alone: every directional step up costs >= 1, every directional step down refunds >= 1.
    const auto adds = pv->additionSteps(empty);
    const base::Array<std::string> badUps;
    const base::Array<std::string> badDowns;
    for (const auto& add : adds) {
      if (add->cost < 1) badUps.push(base::cat(add->id, " (cost=", add->cost, ")"));
      const auto pc = pv->programCatalogue(add->build, add->program->id);
      test::ok(pc, base::cat(label, ": catalogue exists for ", add->id));
      if (pc->remove && pc->remove->refund < 1) badDowns.push(base::cat(pc->remove->id, " (refund=", pc->remove->refund, ")"));
      for (const auto& s : pc->steps) {
        if (isLateralSwitch(s->id, base::str(s->kind))) continue;
        if (s->direction == StepDirection::up && s->cost < 1) {
          badUps.push(base::cat(s->id, " (", s->before, "->", s->after, ", p=", pc->price, "->", s->price, ")"));
        } else if (s->direction == StepDirection::down && s->refund < 1) {
          badDowns.push(base::cat(s->id, " (", s->before, "->", s->after, ", p=", pc->price, "->", s->price, ")"));
        }
      }
    }
    test::deepEqual(badUps, base::Array<std::string>{}, base::cat(label, ": zero-cost up steps found"));
    test::deepEqual(badDowns, base::Array<std::string>{}, base::cat(label, ": zero-refund down steps found"));

    // 3. Explicit regression check on Needle and Split Fire steps + multi-Program augmented sample builds.
    const base::Array<base::Ref<SampleBuild>> sampleBuilds = {
        base::make<SampleBuild>({
            .name = "mage",
            .steps = {"stat:compute:up", "stat:compute:up", "add:needle", "add:ripple", "add:buffer"},
        }),
        base::make<SampleBuild>({
            .name = "marksman",
            .steps = {"stat:weapon:up", "stat:fireRate:up", "stat:attackRange:up", "add:splitfire", "add:chargedarc"},
        }),
        base::make<SampleBuild>({
            .name = "vanguard",
            .steps = {"stat:integrity:up", "stat:plating:up", "stat:chassis:up", "add:snare", "add:spellward", "add:stance"},
        }),
    };
    for (const auto& sample : sampleBuilds) {
      auto cur = empty;
      for (const auto& sid : sample->steps) {
        const auto st = pv->findStep(cur, sid);
        test::ok(st && st->cost >= 1, base::cat(label, " ", sample->name, ": setup step ", sid, " costs >= 1"));
        cur = st->build;
      }
      const auto cat = pv->catalogue(cur);
      for (const auto& s : cat->steps) {
        if (isLateralSwitch(s->id, base::str(s->kind))) continue;
        if (s->direction == StepDirection::up) {
          test::ok(s->cost >= 1,
                   base::cat(label, " ", sample->name, ": up step ", s->id, " (", s->before, "->", s->after, ") costs >= 1 (got ", s->cost, ")"));
        } else {
          test::ok(s->refund >= 1, base::cat(label, " ", sample->name, ": down step ", s->id, " (", s->before, "->", s->after, ") refunds >= 1 (got ",
                                             s->refund, ")"));
        }
      }
    }
  }
}

CL_TEST("shop metadata: all 23 stats, 66 programs, 82 additions carry core description/counterplay/family, and enum switches emit kind 'mode'") {
  const base::Set<std::string> validFamilies = {"damage", "control", "protection", "mobility", "vision", "summons", "signature", "conditions"};
  const auto stats = DEFAULT_CATALOGUE()->stats.entries();
  test::equal(stats.length(), 23);
  for (const auto& [id, meta] : stats) {
    test::ok(meta->description.has() && base::length(*meta->description) >= 20, base::cat("stat ", id, " has description"));
    test::ok(meta->counterplay.has() && base::length(*meta->counterplay) >= 15, base::cat("stat ", id, " has counterplay"));
  }
  test::ok(DEFAULT_CATALOGUE()->stats["chassis"]->tradeOff.has() && base::length(*DEFAULT_CATALOGUE()->stats["chassis"]->tradeOff) >= 15,
           "chassis has tradeOff");

  test::equal(DEFAULT_CATALOGUE()->programs.length(), 66);
  for (const auto& prog : DEFAULT_CATALOGUE()->programs) {
    test::ok(prog->family.has() && validFamilies.has(base::str(*prog->family)), base::cat("program ", prog->id, " has valid family"));
    test::ok(prog->description.has() && base::length(*prog->description) >= 20, base::cat("program ", prog->id, " has description"));
    test::ok(prog->counterplay.has() && base::length(*prog->counterplay) >= 15, base::cat("program ", prog->id, " has counterplay"));
  }

  test::equal(DEFAULT_CATALOGUE()->additions.length(), 82);
  for (const auto& add : DEFAULT_CATALOGUE()->additions) {
    test::ok(add->family.has() && validFamilies.has(base::str(*add->family)), base::cat("addition ", add->id, " has valid family"));
    test::ok(add->description.has() && base::length(*add->description) >= 20, base::cat("addition ", add->id, " has description"));
    test::ok(add->counterplay.has() && base::length(*add->counterplay) >= 15, base::cat("addition ", add->id, " has counterplay"));
  }

  // Enum/mode switches emitted by modes.ts carry kind === "mode" consistently.
  const auto pv = createPreview(BAL(), PRC(), 3, 4);
  const auto needleAdd = *pv->findStep(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}), "add:needle");
  test::ok(needleAdd->entryFamily == CatalogueFamily::damage && !needleAdd->entryDescription.orElse("").empty() &&
           !needleAdd->entryCounterplay.orElse("").empty());
  const auto needleCat = *pv->programCatalogue(needleAdd->build, needleAdd->program->id);
  const auto setSteps = needleCat->steps.filter([&](base::Ref<CatalogueStep> s) { return base::includes(s->id, ":set:"); });
  test::ok(setSteps.length() >= 4, "needle exposes damage-type and % Integrity mode switches");
  for (const auto& s : setSteps) {
    test::equal(s->kind, StepKind::mode, base::cat("enum switch ", s->id, " must have kind === \"mode\""));
  }
}

}  // namespace cl::sim
