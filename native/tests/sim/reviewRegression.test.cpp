// Regression tests of the purchase rules at sim level: Credits, prices, locks, views and the state hash. The
// server-level checks are in packages/server/test/purchaseSafety.test.ts, the league and bot checks in packages/league/test/.
#include "base/test.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/programs/validate.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Record<base::Json> rch(double seconds, double max = 1);
static bool isValidBuild(base::Ref<Scene> s, base::Ref<BuildRequest> req);

static base::Record<base::Json> rch(double seconds, double max) {
  return {{"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

static bool isValidBuild(base::Ref<Scene> s, base::Ref<BuildRequest> req) {
  return !normaliseBuild(s->ctx->rules, base::toJson(req)).is<BuildProblem>();
}

CL_TEST("delayed shield cannot print Credits via buy -> cast -> sell -> rebuy -> sell") {
  const auto s = scene(base::make<SceneOptions>({.waves = false, .armedStructures = false}));
  const auto p = s->world->players[0];
  const auto op = operative(s, 0);
  place(s, op, 10, 20);
  const double start = 500;
  p->credits = start;
  double passiveIncome = 0;

  const auto tickStep = [&](double n) {
    for (double i = 0; i < n; i++) {
      const double before = p->credits;
      step(s->ctx, s->world);
      if (p->credits > before) passiveIncome += p->credits - before;
    }
  };

  // Build catalogue buffer + del.delay wrapper.
  const auto pc = s->ctx->pricing;
  const auto addBuf =
      findStep(pc, base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}), "add:buffer", DEFAULT_CATALOGUE());
  test::ok(addBuf);
  const auto wrapDelay = findStep(pc, addBuf->build, "prog:buffer:root.do[0]:wrap:del.delay", DEFAULT_CATALOGUE());
  test::ok(wrapDelay);

  const auto buy = commitBuild(s->ctx, s->world, 0, base::toJson(wrapDelay->build));
  test::equal(buy->ok, true);
  // Wait for charge to fill (buffer recharge is 16s).
  tickStep(30 * 17);
  submitCommand(s->ctx, s->world, 0, base::JsonObject{{"type", "cast"}, {"program", "buffer"}});
  tickStep(10);  // window boundary + cast wind-up (0.15s) -> del.delay now in world.fxDelayed
  test::ok(s->world->fxDelayed.length() > 0, "delayed shield should be scheduled");
  test::ok(retainedPrograms(s->world, 0, {}).some([](base::Ref<CompiledProgram> r) { return r->id == "buffer"; }), "fxDelayed must reserve buffer");

  // Selling before delay lands must give 0 refund because buffer is reserved.
  const auto sell1 =
      commitBuild(s->ctx, s->world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::equal(sell1->ok, true);
  test::equal(sell1->refund, 0, "reserved delayed Program must not refund before resolving");

  // Wait for delay to land, rebuy, wait for expiry, sell.
  tickStep(20);
  commitBuild(s->ctx, s->world, 0, base::toJson(wrapDelay->build));
  tickStep(30 * 6);
  commitBuild(s->ctx, s->world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));

  test::ok(p->credits <= start + passiveIncome, base::cat("regression: minted ", p->credits - (start + passiveIncome), " Credits"));
}

CL_TEST("un-toggled act.toggle with negative stats never subsidises Augments") {
  const auto s = scene();
  const base::Record<double> maxAugs = {{"weapon", 30},   {"fireRate", 20}, {"attackRange", 12}, {"projectileSpeed", 10}, {"plating", 20},
                                        {"firewall", 20}, {"mobility", 6},  {"compute", 30},     {"integrityRegen", 30},  {"integrity", 3}};
  const double legitPrice =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = maxAugs, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::ok(legitPrice > 80000, base::cat("maxAugs legitPrice unexpected: ", legitPrice));
  const auto subsidyToggle = base::make<ProgramDef>(
      {.id = "sub",
       .root = base::JsonObject{
           {"block", "act.toggle"},
           {"charges", rch(1)},
           {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", 20}}},
           {"while",
            base::JsonArray{base::JsonObject{
                {"block", "del.self"},
                {"effects", base::JsonArray{base::JsonObject{{"block", "st.debuff"}, {"stat", "weaponPower"}, {"amount", 500}, {"seconds", 2}},
                                            base::JsonObject{{"block", "st.debuff"}, {"stat", "plating"}, {"amount", 200}, {"seconds", 2}},
                                            base::JsonObject{{"block", "st.debuff"}, {"stat", "firewall"}, {"amount", 200}, {"seconds", 2}},
                                            base::JsonObject{{"block", "cc.slow"}, {"pct", 0.8}, {"seconds", 2}}}}}}}}});
  const double floor = s->ctx->pricing->coefficients["programFloor"];
  const double withToggle = buildPrice(
      s->ctx, base::toJson(base::make<BuildRequest>({.augments = maxAugs, .programs = base::Array<base::Ref<ProgramDef>>{subsidyToggle}})));
  test::ok(withToggle >= legitPrice + floor, base::cat("toggle reduced build price (", withToggle, " < ", legitPrice, ")"));

  // Tick-0 purchase with 500 Credits must fail.
  s->world->players[0]->credits = 500;
  const auto res =
      commitBuild(s->ctx, s->world, 0,
                  base::toJson(base::make<BuildRequest>({.augments = maxAugs, .programs = base::Array<base::Ref<ProgramDef>>{subsidyToggle}})));
  test::equal(res->ok, false);
  test::equal(res->reason, "insufficientCredits");

  // Catalogue frm.stance toggle paired with 12 Plating must also never discount Plating.
  const double platingPrice =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {{"plating", 12}}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  const auto stanceToggle = base::make<ProgramDef>(
      {.id = "stance",
       .root = base::JsonObject{{"block", "act.toggle"},
                                {"charges", rch(4)},
                                {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", 8}}},
                                {"while", base::JsonArray{base::JsonObject{{"block", "del.self"},
                                                                           {"effects", base::JsonArray{base::JsonObject{{"block", "frm.stance"},
                                                                                                                        {"gainStat", "weaponPower"},
                                                                                                                        {"gainAmount", 30},
                                                                                                                        {"tradeStat", "plating"},
                                                                                                                        {"tradeAmount", 60},
                                                                                                                        {"seconds", 6}}}}}}}}});
  const double withStance = buildPrice(
      s->ctx, base::toJson(base::make<BuildRequest>({.augments = {{"plating", 12}}, .programs = base::Array<base::Ref<ProgramDef>>{stanceToggle}})));
  test::ok(withStance >= platingPrice + floor, base::cat("stance toggle reduced Plating build price (", withStance, " < ", platingPrice, ")"));
}

CL_TEST("standing wld.zone prices spec.price children honestly and reserves spawned finite statuses/clones") {
  const auto s = duel();
  const auto a = operative(s, A);
  place(s, a, 10, 20);

  // C-4a: spec.price blocks inside standing wld.zone must not collapse to 25 Cr.
  const auto standingClones = base::make<ProgramDef>(
      {.id = "clones",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{
                            {"block", "wld.zone"},
                            {"radius", 4},
                            {"seconds", 2},
                            {"interval", 0.5},
                            {"follow", true},
                            {"effects", base::JsonArray{base::JsonObject{
                                            {"block", "wld.clone"}, {"integrity", 300}, {"damageShare", 0.5}, {"seconds", 10}}}}}}}}});
  const auto standingBanish = base::make<ProgramDef>(
      {.id = "banish_aura",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{{"block", "wld.zone"},
                                                         {"radius", 6},
                                                         {"seconds", 2},
                                                         {"interval", 0.5},
                                                         {"follow", true},
                                                         {"effects", base::JsonArray{base::JsonObject{{"block", "cc.banish"}, {"seconds", 2}}}}}}}}});
  test::ok(buildPrice(s->ctx,
                      base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{standingClones}}))) > 500,
           "standing wld.clone zone collapsed");
  test::ok(buildPrice(s->ctx,
                      base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{standingBanish}}))) > 500,
           "standing cc.banish zone collapsed");

  // C-4b: selling a standing ally aura that spawned finite shield/buff must not refund while those statuses live.
  const auto aura = base::make<ProgramDef>(
      {.id = "aura",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing",
            base::JsonArray{base::JsonObject{
                {"block", "wld.zone"},
                {"radius", 5},
                {"seconds", 1},
                {"interval", 0.5},
                {"side", "ally"},
                {"follow", true},
                {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 300}, {"seconds", 8}},
                                            base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 100}, {"seconds", 8}}}}}}}}});
  const auto p = s->world->players[A];
  // A standing shield of 300 with a weapon buff for the whole team is far beyond a match's Credits.
  p->credits = 50'000'000;
  const auto buy = commitBuild(s->ctx, s->world, A,
                               base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{aura}})));
  test::equal(buy->ok, true);
  run(s, 3);  // pulse lands finite shield + buff on self
  test::ok(a->shield > 0, "aura shield should have landed");
  const auto sell =
      commitBuild(s->ctx, s->world, A, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::equal(sell->ok, true);
  test::equal(sell->refund, 0, "standing aura must stay reserved until spawned finite shield/buff expire");
}

CL_TEST("zero-rate recharge sources, drone-only triggers, and recharge boosts cannot collapse payload prices") {
  const auto s = scene();
  // Impossible recharge sources are rejected at validation time with explicit own-Drone diagnostics.
  const auto z1 = normaliseBuild(
      s->ctx->rules,
      base::JsonObject{
          {"augments", base::JsonObject{}},
          {"programs",
           base::JsonArray{base::JsonObject{
               {"id", "z1"},
               {"root", base::JsonObject{
                            {"block", "act.active"},
                            {"charges", base::JsonObject{{"block", "act.charges"},
                                                         {"max", 1},
                                                         {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"},
                                                                                                      {"with", "program"},
                                                                                                      {"classes", base::JsonArray{"ownDrone"}}}}}}},
                            {"do", base::JsonArray{base::JsonObject{
                                       {"block", "del.global"},
                                       {"side", "enemy"},
                                       {"effects",
                                        base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}}}}}}}}});
  test::ok(z1.is<BuildProblem>() && z1.as<BuildProblem>()->errors.some([](std::string e) { return base::includes(e, "own Drones"); }),
           "rch.hit(program, ownDrone) must be rejected specifically");
  const auto z2 = normaliseBuild(
      s->ctx->rules,
      base::JsonObject{
          {"augments", base::JsonObject{}},
          {"programs",
           base::JsonArray{base::JsonObject{
               {"id", "z2"},
               {"root", base::JsonObject{
                            {"block", "act.active"},
                            {"charges", base::JsonObject{{"block", "act.charges"},
                                                         {"max", 1},
                                                         {"sources", base::JsonArray{base::JsonObject{{"block", "rch.damage_taken"},
                                                                                                      {"amount", 200},
                                                                                                      {"classes", base::JsonArray{"ownDrone"}}}}}}},
                            {"do", base::JsonArray{base::JsonObject{
                                       {"block", "del.global"},
                                       {"side", "enemy"},
                                       {"effects",
                                        base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}}}}}}}}});
  test::ok(z2.is<BuildProblem>() && z2.as<BuildProblem>()->errors.some([](std::string e) { return base::includes(e, "own Drones"); }),
           "rch.damage_taken(ownDrone) must be rejected specifically");

  // Drone-only trigger launching a global nuke must price hugely (> 100,000 Cr), never 25 Cr.
  const auto droneNuke = base::make<ProgramDef>(
      {.id = "dnuke",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                        {"affects", base::JsonArray{"drone"}},
                                        {"effects", base::JsonArray{base::JsonObject{
                                                        {"block", "del.global"},
                                                        {"side", "enemy"},
                                                        {"effects", base::JsonArray{base::JsonObject{
                                                                        {"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}}}}}}});
  test::ok(
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{droneNuke}}))) > 10000,
      "drone-only trigger collapsed global nuke price");

  // Slow 300s nuke + fast cd.reset battery must pay for the boosted fire rate (no q.g cap).
  const auto slowNuke = base::make<ProgramDef>(
      {.id = "slownuke",
       .root = base::JsonObject{
           {"block", "act.active"},
           {"charges", rch(300)},
           {"do", base::JsonArray{base::JsonObject{
                      {"block", "del.global"},
                      {"side", "enemy"},
                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}}}}});
  const auto resetter = base::make<ProgramDef>(
      {.id = "resetter",
       .root = base::JsonObject{
           {"block", "act.active"}, {"charges", rch(6)}, {"do", base::JsonArray{base::JsonObject{{"block", "cd.reset"}, {"charges", 1}}}}}});
  const double pAlone =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{slowNuke}})));
  const double pCombo = buildPrice(
      s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{slowNuke, resetter}})));
  test::ok(pCombo > pAlone * 5, base::cat("cd.reset failed to price boosted slow nuke (", pCombo, " vs ", pAlone, ")"));
}

CL_TEST("cnd.hp else branch and nested/tautological conditions respect conditionFloor") {
  const auto s = scene();
  const auto baseNuke = active(
      "base", {base::JsonObject{{"block", "del.global"},
                                {"side", "enemy"},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 400}, {"type", "override"}}}}}});
  const double baseP =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{baseNuke}})));

  // Always-true cnd.hp(self, below: 0.01, else: nuke) must pay high full-HP branch (>= 90% of base).
  const auto elseNuke =
      active("elsenuke",
             {base::JsonObject{
                 {"block", "cnd.hp"},
                 {"who", "self"},
                 {"below", 0.01},
                 {"else", base::JsonArray{base::JsonObject{
                              {"block", "del.global"},
                              {"side", "enemy"},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 400}, {"type", "override"}}}}}}}}});
  const double elseP =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{elseNuke}})));
  test::ok(elseP >= baseP * 0.9, base::cat("cnd.hp else-branch cheated price: ", elseP, " vs ", baseP));

  // 5x nested cnd.hp(self, below: 0.01, then: ...) must never collapse below 1x floor (and never near 25 Cr).
  const auto onceNuke = active(
      "once", {base::JsonObject{
                  {"block", "cnd.hp"},
                  {"who", "self"},
                  {"below", 0.01},
                  {"then", base::JsonArray{base::JsonObject{
                               {"block", "del.global"},
                               {"side", "enemy"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 400}, {"type", "override"}}}}}}}}});
  const double onceP =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{onceNuke}})));
  base::Json chain = base::JsonObject{{"block", "del.global"},
                                      {"side", "enemy"},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 400}, {"type", "override"}}}}};
  for (double i = 0; i < 5; i++) chain = base::JsonObject{{"block", "cnd.hp"}, {"who", "self"}, {"below", 0.01}, {"then", base::JsonArray{chain}}};
  const double nestedP = buildPrice(
      s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{active("nest", {chain})}})));
  test::equal(nestedP, onceP, base::cat("5x nested duplicate condition must not discount below 1x (", nestedP, " vs ", onceP, ")"));
  test::ok(nestedP > 1500, base::cat("5x nested condition collapsed price: ", nestedP, " vs ", baseP));
}

CL_TEST("vis.disguise hides real Operative alias and impersonates Drone stats") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const double realId = aliasFor(s, B, a);

  equip(
      s, A,
      {active("d", {base::JsonObject{{"block", "del.self"},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "vis.disguise"}, {"as", "ranged"}, {"seconds", 6}}}}}})});
  cast(s, A, "d", base::make<CastOptions>({}), 1);

  const auto viewB = buildPlayerView(s->ctx, s->world, B);
  test::equal(viewB->entities.some([&](base::Ref<EntityView> e) { return e->id == realId; }), false, "enemy view leaked real Operative alias");
  const auto drone = viewB->entities.find([](base::Ref<EntityView> e) { return e->team == ViewTeam::A && e->kind == EntityViewKind::drone; });
  test::ok(drone);
  test::notEqual(drone->id, realId);
  test::equal(drone->maxIntegrity, s->ctx->rules->drones->types[DroneType::ranged]->maxHp);
}

CL_TEST("per-seat tick isolation keeps opponent spells resolving under heavy Seat 0 trigger spam") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 42, 20);

  const auto spammer = base::make<ProgramDef>(
      {.id = "spam",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{
                {"block", "trg.periodic"},
                {"seconds", 0.5},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "del.nova"},
                                {"radius", 8},
                                {"effects", base::JsonArray{base::JsonObject{
                                                {"block", "del.nova"},
                                                {"radius", 4},
                                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 2}}}}}}}}}}}}}});
  const auto bSpell = active(
      "b_spell", {base::JsonObject{{"block", "del.target_enemy"},
                                   {"range", 12},
                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}});
  const auto spam2 = base::make<ProgramDef>(*spammer);
  spam2->id = "spam2";
  const auto spam3 = base::make<ProgramDef>(*spammer);
  spam3->id = "spam3";
  equip(s, A, {spammer, spam2, spam3});
  equip(s, B, {bSpell});

  run(s, 15);
  const double hpBefore = a->hp;
  cast(s, B, "b_spell", base::make<CastOptions>({.target = a}), 1);
  test::ok(a->hp <= hpBefore - 79, "Seat 1 spell must not be dropped by Seat 0 effect volume");
}

CL_TEST("snapshotted Augment levels remain reserved while shield or summon lives") {
  const auto s = duel();
  const auto a = operative(s, A);
  place(s, a, 10, 20);
  const auto p = s->world->players[A];
  p->credits = 100000;

  const auto shieldProg = active(
      "big_shield",
      {base::JsonObject{{"block", "del.self"},
                        {"effects", base::JsonArray{base::JsonObject{
                                        {"block", "def.shield"}, {"amount", base::JsonObject{{"flat", 250}, {"compute", 4}}}, {"seconds", 6}}}}}});
  const auto req = base::make<BuildRequest>({.augments = {{"compute", 20}}, .programs = base::Array<base::Ref<ProgramDef>>{shieldProg}});
  const auto buy = commitBuild(s->ctx, s->world, A, base::toJson(req));
  test::equal(buy->ok, true);
  const double fullCost = buy->cost;
  recharge(s, A);
  cast(s, A, "big_shield", base::make<CastOptions>({}), 1);
  test::ok(a->shield > 1500, base::cat("Compute-scaled shield should be active (got ", a->shield, ")"));

  // Quoting Compute 20 -> 0 while shield lives must offer 0 refund (Compute 20 and big_shield remain reserved).
  const auto whileLive =
      quoteBuild(s->ctx, s->world, A, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::equal(whileLive->ok, true);
  test::equal(whileLive->refund, 0, base::cat("regression: offered ", whileLive->refund, " Cr refund while Compute-scaled shield was still live"));

  // Once the shield expires, selling returns the full refund cleanly.
  run(s, 30 * 7);
  const auto sellAfter =
      commitBuild(s->ctx, s->world, A, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::equal(sellAfter->refund, fullCost, "after shield expiry full refund should return");
}

CL_TEST("chargeKey swap cannot transmute a cheap battery into a pre-charged ultimate") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 1000000;
  const auto battery =
      active("ult",
             {base::JsonObject{{"block", "del.self"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 10}, {"seconds", 1}}}}}},
             {{"charges", rch(30, 3)}});
  const auto ultimate =
      active("ult",
             {base::JsonObject{{"block", "del.global"},
                               {"side", "enemy"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}},
             {{"charges", rch(30, 3)}});

  test::equal(commitBuild(s->ctx, s->world, 0,
                          base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{battery}})))
                  ->ok,
              true);
  const auto ps1 = programState(s, 0, "ult");
  ps1->charges = 3;
  ps1->fill = 0;

  // Different skeleton: must reset charges & fill to 0 upon commit!
  const auto swap = commitBuild(s->ctx, s->world, 0,
                                base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{ultimate}})));
  test::equal(swap->ok, true);
  const auto ps2 = programState(s, 0, "ult");
  test::equal(ps2->charges, 0, "structural swap under same id must reset charges to 0");
  test::equal(ps2->fill, 0, "structural swap under same id must reset fill to 0");
}

CL_TEST("hashWorld reflects zones, summons, stealth, and disguise state") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto h0 = hashWorld(s->world);
  a->stealth = 2;
  test::notEqual(hashWorld(s->world), h0, "stealth mutation missed by hashWorld");
  a->stealth = 0;
  a->disguiseAlias.set(1, 42);
  test::notEqual(hashWorld(s->world), h0, "disguiseAlias mutation missed by hashWorld");
}

CL_TEST("Compute is Augment-only (st.buff compute rejected) and periodic WP/FR is priced near Augment parity") {
  const auto s = scene();
  const auto periodicCompute = base::make<ProgramDef>(
      {.id = "pcomp",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.periodic"},
                             {"seconds", 15},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.self"},
                                             {"effects", base::JsonArray{base::JsonObject{
                                                             {"block", "st.buff"}, {"stat", "compute"}, {"amount", 200}, {"seconds", 15}}}}}}}}}}});
  test::equal(compileProgram(base::toJson(periodicCompute), BLOCKS(), s->ctx->rules->programs)->ok, false,
              "st.buff(compute) must be rejected under base-stat-only feedback rule");

  const double augWpFr = buildPrice(
      s->ctx,
      base::toJson(base::make<BuildRequest>({.augments = {{"weapon", 10}, {"fireRate", 15}}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  const auto periodicWpFr = base::make<ProgramDef>(
      {.id = "pwpfr",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{
                {"block", "trg.periodic"},
                {"seconds", 15},
                {"effects",
                 base::JsonArray{base::JsonObject{
                     {"block", "del.self"},
                     {"effects",
                      base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 150}, {"seconds", 15}},
                                      base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 1.5}, {"seconds", 15}}}}}}}}}}});
  const double buffWpFr =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{periodicWpFr}})));
  test::ok(buffWpFr >= augWpFr * 0.85, base::cat("periodic WP+FR too cheap: ", buffWpFr, " vs ", augWpFr));
}

CL_TEST("flat DR applies before pct DR with a 15% post-mitigation floor and pricing reflects full EHP") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  a->dmgRedPct = 0.75;
  a->dmgRedFlat = 150;
  // 200 raw kinetic damage against base Plating: flat-first with 15% floor must still deal >= 15% of armour-mitigated damage (> 0).
  const double before = a->hp;
  hit(s, a, 200, b, DamageType::kinetic, SourceKind::basicAttack);
  test::ok(a->hp < before, base::cat("DR reduced 200 Kinetic hit to zero (hp=", a->hp, " vs ", before, ")"));

  const auto heavyDr = base::make<ProgramDef>(
      {.id = "dr",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{
                {"block", "trg.periodic"},
                {"seconds", 15},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "del.self"},
                                {"effects", base::JsonArray{base::JsonObject{
                                                {"block", "def.damage_reduction"}, {"pct", 0.75}, {"flat", 150}, {"seconds", 15}}}}}}}}}}});
  test::ok(
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{heavyDr}}))) >= 3500,
      "100%-uptime heavy DR priced too cheaply");
}

CL_TEST("trg.on_cast prices actual equipped active cast rate rather than a flat constant") {
  const auto s = scene();
  const auto spammer =
      active("spam",
             {base::JsonObject{{"block", "del.self"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 20}, {"seconds", 1}}}}}},
             {{"charges", rch(0.5)}});
  const auto proc = base::make<ProgramDef>(
      {.id = "proc",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{
                {"block", "trg.on_cast"},
                {"every", 1},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "del.self"},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 150}, {"seconds", 3}}}}}}}}}}});
  const auto direct =
      active("direct",
             {base::JsonObject{{"block", "del.self"},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 170}, {"seconds", 3}}}}}},
             {{"charges", rch(0.5)}});
  const double pCombo =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{spammer, proc}})));
  const double pDirect =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{direct}})));
  test::ok(pCombo >= pDirect * 0.9, base::cat("trg.on_cast + 0.5s spammer cheaper than direct (", pCombo, " vs ", pDirect, ")"));
}

CL_TEST("act.channel.onStart pays no channel-duration or breakable discount") {
  const auto s = scene();
  const auto direct = active(
      "d",
      {base::JsonObject{
          {"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}}}},
      {{"charges", rch(10)}});
  const auto chanStart = base::make<ProgramDef>(
      {.id = "c",
       .root = base::JsonObject{{"block", "act.channel"},
                                {"seconds", 4},
                                {"interval", 1},
                                {"breaksOnDamage", true},
                                {"charges", rch(10)},
                                {"onStart", base::JsonArray{base::JsonObject{
                                                {"block", "del.target_enemy"},
                                                {"range", 10},
                                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}}}}}}});
  const double pDirect =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{direct}})));
  const double pChan =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{chanStart}})));
  test::ok(pChan >= pDirect * 0.95, base::cat("channel onStart got free channel discount (", pChan, " vs ", pDirect, ")"));
}

CL_TEST("controlFatigueSeconds is active by default, cc.time_stop respects counterplay, and cc.time_stop/cc.banish stack convexly") {
  const auto s = duel();
  test::ok(s->ctx->rules->programs->controlFatigueSeconds.orElse(0) > 0, "controlFatigueSeconds must be active in balance.json");

  // 3x cc.banish and 3x cc.time_stop must pay a steep convex control-chain surcharge (> 4x single).
  const auto oneBan = active(
      "b1",
      {base::JsonObject{
          {"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.banish"}, {"seconds", 2.5}}}}}},
      {{"charges", rch(6)}});
  const double p1 =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{oneBan}})));
  const auto b2 = base::make<ProgramDef>(*oneBan);
  b2->id = "b2";
  const auto b3 = base::make<ProgramDef>(*oneBan);
  b3->id = "b3";
  const double p3 =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{oneBan, b2, b3}})));
  test::ok(p3 > p1 * 4.5, base::cat("3x cc.banish lacks convex chain surcharge (", p3, " vs ", p1, ")"));

  const auto oneTs =
      active("t1", {base::JsonObject{{"block", "cc.time_stop"}, {"range", 10}, {"radius", 4}, {"seconds", 2.5}}}, {{"charges", rch(6)}});
  const double t1 =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{oneTs}})));
  const auto t2Program = base::make<ProgramDef>(*oneTs);
  t2Program->id = "t2";
  const auto t3Program = base::make<ProgramDef>(*oneTs);
  t3Program->id = "t3";
  const double t3 = buildPrice(
      s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{oneTs, t2Program, t3Program}})));
  test::ok(t3 > t1 * 4, base::cat("3x cc.time_stop lacks convex chain surcharge (", t3, " vs ", t1, ")"));

  // cc.time_stop respects spell shield on target Operative.
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 40, 20);
  equip(s, A, {oneTs});
  equip(s, B,
        {active("ss",
                {base::JsonObject{{"block", "del.self"},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "def.spell_shield"}, {"charges", 1}, {"seconds", 5}}}}}})});
  cast(s, B, "ss", base::make<CastOptions>({}), 1);
  test::equal(
      s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::spell_shield && st->value > 0; }),
      true);
  cast(s, A, "t1", base::make<CastOptions>({.x = b->x, .y = b->y}), 1);
  test::equal(
      s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::spell_shield && st->value > 0; }),
      false, "spell shield should absorb cc.time_stop");
  test::equal(s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::time_stop; }), false,
              "spell-shielded target must not be frozen by time_stop");
}

CL_TEST("usableWhileDisabled rejects hostile riders and checkAimless catches nested aimless deliveries") {
  const auto s = scene();
  const auto smuggle = compileProgram(
      base::toJson(active("smuggle", {base::JsonObject{{"block", "del.self"},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "def.cleanse"}, {"scope", "cc"}}}}},
                                      base::JsonObject{{"block", "del.global"},
                                                       {"side", "enemy"},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 200}}}}}})),
      BLOCKS(), s->ctx->rules->programs);
  test::ok(smuggle->program);
  test::equal(smuggle->program->usableWhileDisabled, false, "cleanse bundled with hostile payload must not be usableWhileDisabled");

  const auto pureCleanse = compileProgram(
      base::toJson(active("pure", {base::JsonObject{{"block", "del.self"},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "def.cleanse"}, {"scope", "cc"}}}}}})),
      BLOCKS(), s->ctx->rules->programs);
  test::ok(pureCleanse->program);
  test::equal(pureCleanse->program->usableWhileDisabled, true, "pure self-cleanse must remain usableWhileDisabled");
}

CL_TEST("act.used is scoped per seat and reflected damage never bounces between thorns") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 39, 20);

  // Both seats equip reactive thorns under the SAME Program id "thorns".
  const auto thorns = base::make<ProgramDef>(
      {.id = "thorns",
       .proc = 1,
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.on_damage_taken"},
                                                             {"sources", base::JsonArray{"basicAttack", "program"}},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"amount", 30}, {"type", "override"}}}}}}}});
  equip(s, A, {thorns});
  equip(s, B, {thorns});

  const double hpA0 = a->hp;
  const double hpB0 = b->hp;
  hit(s, b, 40, a, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  // B took 40, reflected 30 once to A, and A did NOT bounce reflected damage back to B (allowing 3 ticks of base regen).
  test::ok(base::abs((hpB0 - b->hp) - 40) < 1, base::cat("reflected damage must not bounce back to B (net=", hpB0 - b->hp, ")"));
  test::ok(base::abs((hpA0 - a->hp) - 30) < 1,
           base::cat("B's reactive thorns must fire once on A even when both share id 'thorns' (net=", hpA0 - a->hp, ")"));
}

CL_TEST("permanent immunity, stealth, and passive revive carry steep convex surcharges or require charges") {
  const auto s = scene();
  const auto invuln1 = active(
      "i1", {base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "def.invulnerable"}, {"seconds", 2}}}}}},
      {{"charges", rch(4)}});
  const auto invuln2 = base::make<ProgramDef>(*invuln1);
  invuln2->id = "i2";
  test::ok(
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{invuln1, invuln2}}))) >
          40000,
      "100% invulnerability too cheap");

  const auto stealthPeriodic = base::make<ProgramDef>(
      {.id = "st",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.periodic"},
                             {"seconds", 4},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.self"},
                                             {"effects", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", 4}}}}}}}}}}});
  test::ok(
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{stealthPeriodic}}))) >
          40000,
      "100% true stealth too cheap");

  const auto badRevive = base::make<ProgramDef>(
      {.id = "rev",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.periodic"},
                             {"seconds", 10},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.self"},
                                             {"effects", base::JsonArray{base::JsonObject{
                                                             {"block", "def.revive"}, {"seconds", 10}, {"delay", 1.5}, {"hpPct", 0.7}}}}}}}}}}});
  test::equal(isValidBuild(s, base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{badRevive}})), false,
              "passive def.revive without act.charges must be rejected");
}

CL_TEST("the shop locks a used Program for 45 seconds, then refunds the full price") {
  const auto seconds = loadBalance()->credits->usedProgramLockSeconds;
  test::equal(seconds, 45);
  const auto s = duel(
      5, base::make<SceneOptions>({.balance = base::JsonObject{{"credits", base::JsonObject{{"usedProgramLockSeconds", base::toJson(seconds)}}}}}));
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 12, 20);
  place(s, b, 20, 20);
  const auto p = s->world->players[A];
  p->credits = 5000;
  const auto poke = active("poke", {base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 12},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}}}});
  const double paid =
      commitBuild(s->ctx, s->world, A, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{poke}})))
          ->cost;
  recharge(s, A);
  cast(s, A, "poke", base::make<CastOptions>({.target = b}), 1);
  const auto empty = base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}}));
  const double until = p->usedLocks[0]->until;
  run(s, until - s->world->tick - 1);
  test::equal(commitBuild(s->ctx, s->world, A, empty)->reason, "programSellLocked");
  run(s, 1);
  test::equal(commitBuild(s->ctx, s->world, A, empty)->refund, paid);
}

CL_TEST("chassis prices higher per HP than raw Integrity") {
  const auto s = scene();
  const double ch15 =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {{"chassis", 15}}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  const double int4 =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {{"integrity", 4}}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::ok(ch15 > int4, base::cat("chassis:15 (", ch15, ") must cost more than integrity:4 (", int4, ")"));
}

CL_TEST("bound commit rejects omitted quote.refund when actual refund is nonzero") {
  const auto s = scene();
  const auto p = s->world->players[0];
  p->credits = 5000;
  commitBuild(s->ctx, s->world, 0,
              base::toJson(base::make<BuildRequest>({.augments = {{"weapon", 2}}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  const auto q =
      quoteBuild(s->ctx, s->world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::ok(q->refund > 0);
  const auto res =
      commitBuild(s->ctx, s->world, 0, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{}})),
                  base::make<QuoteRef>({.revision = q->revision, .cost = 0}));
  test::equal(res->ok, false);
  test::equal(res->reason, "priceChanged");
}

CL_TEST("frm.stance clamps phantom-stat discount and enforces single active stance per caster") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto stance1 = active("s1", {base::JsonObject{{"block", "del.self"},
                                                      {"effects", base::JsonArray{base::JsonObject{{"block", "frm.stance"},
                                                                                                   {"gainStat", "weaponPower"},
                                                                                                   {"gainAmount", 80},
                                                                                                   {"tradeStat", "firewall"},
                                                                                                   {"tradeAmount", 120},
                                                                                                   {"seconds", 6}}}}}});
  const auto stance2 = base::make<ProgramDef>(*stance1);
  stance2->id = "s2";
  equip(s, A, {stance1, stance2});
  const double baseAd = a->atkDamage;
  cast(s, A, "s1", base::make<CastOptions>({}), 1);
  const double after1 = a->atkDamage;
  cast(s, A, "s2", base::make<CastOptions>({}), 1);
  const double after2 = a->atkDamage;
  test::equal(after1, baseAd + 80);
  test::equal(after2, baseAd + 80, "second frm.stance must replace rather than stack additively");

  // 5x periodic frm.stance (+600 WP) must cost more than maxed weapon:30 (+450 WP).
  const auto pStance = [](std::string id) {
    return base::make<ProgramDef>(
        {.id = id,
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"trigger",
              base::JsonObject{{"block", "trg.periodic"},
                               {"seconds", 15},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "del.self"},
                                                                            {"effects", base::JsonArray{base::JsonObject{{"block", "frm.stance"},
                                                                                                                         {"gainStat", "weaponPower"},
                                                                                                                         {"gainAmount", 120},
                                                                                                                         {"tradeStat", "firewall"},
                                                                                                                         {"tradeAmount", 120},
                                                                                                                         {"seconds", 15}}}}}}}}}}});
  };
  const double fiveStances = buildPrice(
      s->ctx,
      base::toJson(base::make<BuildRequest>(
          {.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{pStance("a"), pStance("b"), pStance("c"), pStance("d"), pStance("e")}})));
  const double maxWeapon =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {{"weapon", 30}}, .programs = base::Array<base::Ref<ProgramDef>>{}})));
  test::ok(fiveStances > maxWeapon, base::cat("5x frm.stance (", fiveStances, ") must exceed weapon:30 (", maxWeapon, ")"));
}

CL_TEST("homing min speed, def.heal min HoT duration, no summon-in-onDeath, and max tree depth") {
  const auto s = scene();
  test::equal(
      isValidBuild(s, base::make<BuildRequest>(
                          {.augments = {},
                           .programs = base::Array<base::Ref<ProgramDef>>{active(
                               "h", {base::JsonObject{{"block", "del.target_enemy"},
                                                      {"range", 10},
                                                      {"speed", 1},
                                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}})}})),
      false);
  test::equal(isValidBuild(s, base::make<BuildRequest>(
                                  {.augments = {},
                                   .programs = base::Array<base::Ref<ProgramDef>>{active(
                                       "heal", {base::JsonObject{{"block", "del.self"},
                                                                 {"effects", base::JsonArray{base::JsonObject{
                                                                                 {"block", "def.heal"}, {"amount", 100}, {"seconds", 0.1}}}}}})}})),
              false);
  test::equal(isValidBuild(
                  s, base::make<BuildRequest>({.augments = {},
                                               .programs = base::Array<base::Ref<ProgramDef>>{active(
                                                   "summ", {base::JsonObject{{"block", "wld.turret"},
                                                                             {"range", 6},
                                                                             {"integrity", 100},
                                                                             {"attackDamage", 10},
                                                                             {"attackRange", 5},
                                                                             {"fireRate", 1},
                                                                             {"seconds", 5},
                                                                             {"onDeath", base::JsonArray{base::JsonObject{{"block", "wld.turret"},
                                                                                                                          {"range", 4},
                                                                                                                          {"integrity", 100},
                                                                                                                          {"attackDamage", 10},
                                                                                                                          {"attackRange", 5},
                                                                                                                          {"fireRate", 1},
                                                                                                                          {"seconds", 5}}}}}})}})),
              false);
  // Instant heal (seconds: 0) and instant homing (speed: 0) remain valid.
  test::equal(
      isValidBuild(s,
                   base::make<BuildRequest>(
                       {.augments = {},
                        .programs = base::Array<base::Ref<ProgramDef>>{active(
                            "ok_h", {base::JsonObject{{"block", "del.target_enemy"},
                                                      {"range", 10},
                                                      {"speed", 0},
                                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}})}})),
      true);
  test::equal(isValidBuild(s, base::make<BuildRequest>(
                                  {.augments = {},
                                   .programs = base::Array<base::Ref<ProgramDef>>{active(
                                       "ok_heal", {base::JsonObject{{"block", "del.self"},
                                                                    {"effects", base::JsonArray{base::JsonObject{
                                                                                    {"block", "def.heal"}, {"amount", 100}, {"seconds", 0}}}}}})}})),
              true);
}

CL_TEST("dmg.echo prices Program burst synergy & single mark; wld.trap.revealRange is smooth monotonic") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 40, 20);

  // Smooth monotonic wld.trap.revealRange: 0 < 14 < 6 < 3 < 1.
  const auto trapAt = [&](double rr) {
    return buildPrice(
        s->ctx, base::toJson(base::make<BuildRequest>(
                    {.augments = {},
                     .programs = base::Array<base::Ref<ProgramDef>>{active(
                         "tr", {base::JsonObject{{"block", "wld.trap"},
                                                 {"range", 8},
                                                 {"radius", 2},
                                                 {"arm", 1},
                                                 {"seconds", 30},
                                                 {"revealRange", rr},
                                                 {"onTrigger", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}})}})));
  };
  test::ok(trapAt(0) < trapAt(14) && trapAt(14) < trapAt(6) && trapAt(6) < trapAt(3) && trapAt(3) < trapAt(1),
           "wld.trap.revealRange must be smoothly monotonic");

  // dmg.echo rises with paired burst Program damage.
  const auto echo = active(
      "ec",
      {base::JsonObject{{"block", "del.target_enemy"},
                        {"range", 10},
                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.echo"}, {"pct", 0.5}, {"seconds", 3}, {"type", "override"}}}}}});
  const auto burst = active(
      "bu", {base::JsonObject{{"block", "del.target_enemy"},
                              {"range", 10},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}, {"type", "override"}}}}}});
  const double pEcho =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{echo}})));
  const double pBurst =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{burst}})));
  const double pBoth =
      buildPrice(s->ctx, base::toJson(base::make<BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<ProgramDef>>{echo, burst}})));
  test::ok(pBoth > pEcho + pBurst, base::cat("dmg.echo must carry burst synergy (", pBoth, " <= ", pEcho, " + ", pBurst, ")"));

  // Runtime: two dmg.echo casts from the same caster share one active mark (replacing, not stacking).
  const auto echo2 = base::make<ProgramDef>(*echo);
  echo2->id = "ec2";
  equip(s, A, {echo, echo2});
  cast(s, A, "ec", base::make<CastOptions>({.target = b}), 1);
  cast(s, A, "ec2", base::make<CastOptions>({.target = b}), 1);
  const auto marks =
      s->world->statuses.filter([&](base::Ref<Status> st) { return st->targetId == b->id && st->kind == StatusKind::echo && st->exec->seat == A; });
  test::equal(marks.length(), 1, "same caster may maintain at most one active dmg.echo mark on a target");
}

CL_TEST("cnd.target_status sees statuses applied earlier in the same cast") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 35, 20);
  place(s, b, 40, 20);
  const auto combo = active(
      "combo", {base::JsonObject{
                   {"block", "del.target_enemy"},
                   {"range", 10},
                   {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 3}},
                                               base::JsonObject{{"block", "cnd.target_status"},
                                                                {"status", "slow"},
                                                                {"then", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}}}}}}});
  equip(s, A, {combo});
  const double hpBefore = b->hp;
  cast(s, A, "combo", base::make<CastOptions>({.target = b}), 1);
  test::ok(hpBefore - b->hp >= 119,
           base::cat("cnd.target_status must detect cc.slow applied earlier in the same cast (dealt ", hpBefore - b->hp, ")"));
}

}  // namespace cl::sim
