// Regression and searching tests for the six structural rules (Feedback, Uptime, Scaling, Target Classes,
// Unified Sell Lock, Full-Build Copy).
#include "base/test.h"
#include "sim/programs/registry.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "sim/programs/types.h"
#include "sim/programs/uptime.h"
#include "sim/programs/validate.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/drones.h"
#include "sim/systems/hashState.h"
#include "sim/systems/sellLock.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json rch(double seconds, double max = 1);

static base::Json rch(double seconds, double max) {
  return base::JsonObject{
      {"block", "act.charges"}, {"max", max}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}};
}

// ---- Structural Rule 1: Feedback (base-stat-only scaling & Augment-only Compute) ----

CL_TEST("rule 1 (Feedback): Compute is Augment-only and scaling never reads buffs or debuffs") {
  const auto s = duel();
  for (const auto& [label, def] : base::Array<std::tuple<std::string, base::Ref<ProgramDef>>>{
           {"st.buff compute",
            active("bc",
                   base::JsonArray{base::JsonObject{
                       {"block", "del.self"},
                       {"effects", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "compute"}, {"amount", 50}, {"seconds", 5}}}}}})},
           {"st.debuff compute", active("dc", base::JsonArray{base::JsonObject{
                                                  {"block", "del.target_enemy"},
                                                  {"range", 8},
                                                  {"effects", base::JsonArray{base::JsonObject{
                                                                  {"block", "st.debuff"}, {"stat", "compute"}, {"amount", 50}, {"seconds", 5}}}}}})},
           {"st.steal compute",
            active("sc", base::JsonArray{base::JsonObject{
                             {"block", "del.target_enemy"},
                             {"range", 8},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "st.steal"}, {"stat", "compute"}, {"pct", 0.2}, {"flat", 20}, {"seconds", 5}}}}}})},
           {"frm.stance compute", active("fc", base::JsonArray{base::JsonObject{{"block", "del.self"},
                                                                                {"effects", base::JsonArray{base::JsonObject{{"block", "frm.stance"},
                                                                                                                             {"gainStat", "compute"},
                                                                                                                             {"gainAmount", 50},
                                                                                                                             {"tradeStat", "plating"},
                                                                                                                             {"tradeAmount", 20},
                                                                                                                             {"seconds", 5}}}}}})}}) {
    const auto r = compileProgram(base::toJson(def), BLOCKS(), s->ctx->rules->programs);
    test::equal(r->ok, false, base::cat(label, " must be rejected"));
  }
  // Self-scaling periodic weaponPower buff must NOT compound across ticks (reads purchased base WP only).
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const auto baseWp = a->baseAtkDamage;
  const auto selfBuf = base::make<ProgramDef>(
      {.id = "wp_loop",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{
                           {"block", "trg.periodic"},
                           {"seconds", 1},
                           {"effects", base::JsonArray{base::JsonObject{
                                           {"block", "del.self"},
                                           {"effects", base::JsonArray{base::JsonObject{
                                                           {"block", "st.buff"},
                                                           {"stat", "weaponPower"},
                                                           {"amount", 20},
                                                           {"seconds", 4},
                                                           {"scale", base::JsonObject{{"amount", base::JsonObject{{"weaponPower", 0.5}}}}}}}}}}}}}}});
  const auto scaledNuke =
      active("wp_nuke",
             base::JsonArray{base::JsonObject{
                 {"block", "del.target_enemy"},
                 {"range", 10},
                 {"effects", base::JsonArray{base::JsonObject{
                                 {"block", "dmg.direct"}, {"type", "override"}, {"amount", base::JsonObject{{"flat", 10}, {"weaponPower", 1}}}}}}}});
  equip(s, A, {selfBuf, scaledNuke});
  run(s, 30 * 10);
  // Maximum buff from baseWp: 20 + min(20*1.5, 0.5*baseWp) -> never compounds to +1000!
  test::ok(a->atkDamage < baseWp + 120, base::cat("weaponPower buff must not compound: got ", a->atkDamage, " (base ", baseWp, ")"));
  // Timed buff must NOT inflate scaled nuke damage (nuke reads baseAttackDamage only).
  const auto hpBefore = b->hp;
  cast(s, A, "wp_nuke", base::make<CastOptions>({.target = b}), 1);
  run(s, 10);
  const auto dealt = hpBefore - b->hp;
  test::ok(base::abs(dealt - (10 + baseWp)) < 1.5, base::cat("scaled nuke must read purchased base WP (", 10 + baseWp, "), dealt ", dealt));
}

CL_TEST("rule 1 (Feedback / run-04): rch.hit cannot self-recharge, ping-pong, or multi-fill from one AoE cast") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  for (double i = 0; i < 4; i++) createDrone(s->ctx, s->world, TEAM_B, 0, DroneType::melee, 42 + i * 0.4, 20);
  const auto aoeSelfLoop = active(
      "aoe_a",
      base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                       {"range", 10},
                                       {"radius", 4},
                                       {"delay", 0},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}},
      base::JsonObject{
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 2},
                                       {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"},
                                                                                    {"count", 2},
                                                                                    {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}},
                                                                                    {"with", "any"}}}}}}});
  const auto aoePingPong = active(
      "aoe_b",
      base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                       {"range", 10},
                                       {"radius", 4},
                                       {"delay", 0},
                                       {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}},
      base::JsonObject{
          {"charges", base::JsonObject{{"block", "act.charges"},
                                       {"max", 2},
                                       {"sources", base::JsonArray{base::JsonObject{{"block", "rch.hit"},
                                                                                    {"count", 2},
                                                                                    {"classes", base::JsonArray{"enemyOperative", "enemyDrone"}},
                                                                                    {"with", "program"}}}}}}});
  const auto timedAoe =
      active("timed_aoe",
             base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                              {"range", 10},
                                              {"radius", 4},
                                              {"delay", 0},
                                              {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}},
             base::JsonObject{{"charges", rch(10)}});
  equip(s, A, {aoeSelfLoop, aoePingPong, timedAoe});
  const auto psA = *s->world->players[A]->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == "aoe_a"; });
  const auto psB = *s->world->players[A]->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == "aoe_b"; });
  psA->charges = 1;
  psA->fill = 0;
  psB->charges = 0;
  psB->fill = 0;
  // Casting aoe_a into 5 targets must give 0 fill to both aoe_a (self) and aoe_b (ping-pong).
  cast(s, A, "aoe_a", base::make<CastOptions>({.x = 42, .y = 20}), 5);
  test::equal(psA->charges + psA->fill, 0, "aoe_a must not self-recharge on its own AoE hits");
  test::equal(psB->charges + psB->fill, 0, "aoe_a must not ping-pong-recharge aoe_b");
  // Casting timed_aoe (no rch.hit) into 5 targets gives AT MOST 1 hit (= 0.5 charge) to each rch.hit Program.
  cast(s, A, "timed_aoe", base::make<CastOptions>({.x = 42, .y = 20}), 5);
  test::ok(base::abs(psA->charges + psA->fill - 0.5) < 1e-6,
           base::cat("timed_aoe AoE gives 1 hit (0.5 charge) to aoe_a, got ", psA->charges + psA->fill));
  test::ok(base::abs(psB->charges + psB->fill - 0.5) < 1e-6,
           base::cat("timed_aoe AoE gives 1 hit (0.5 charge) to aoe_b, got ", psB->charges + psB->fill));
}

CL_TEST("rule 1 (Feedback / run-06): rch.damage_taken excludes shields and caps rolling 60 s credit; frm.stance never subsidises Integrity") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const auto loopProg = active(
      "loop_def",
      base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 250}, {"seconds", 5}},
                      base::JsonObject{{"block", "def.heal"}, {"amount", 250}, {"seconds", 0}}},
      base::JsonObject{
          {"charges",
           base::JsonObject{{"block", "act.charges"},
                            {"max", 1},
                            {"sources", base::JsonArray{base::JsonObject{
                                            {"block", "rch.damage_taken"}, {"amount", 200}, {"classes", base::JsonArray{"enemyOperative"}}}}}}}});
  const auto pokeB = active("poke_b",
                            base::JsonArray{base::JsonObject{
                                {"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "override"}, {"amount", 200}}}}}},
                            base::JsonObject{{"charges", rch(0.5, 10)}});
  equip(s, A, {loopProg});
  equip(s, B, {pokeB});
  const auto psA = *s->world->players[A]->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == "loop_def"; });
  psA->charges = 1;
  psA->fill = 0;
  // Cast shield, then take 200 override damage fully absorbed by the shield -> 0 fill.
  cast(s, A, "loop_def", base::make<CastOptions>({}), 2);
  test::equal(psA->charges + psA->fill, 0);
  cast(s, B, "poke_b", base::make<CastOptions>({.target = a}), 2);
  test::equal(psA->charges + psA->fill, 0, "shield-absorbed damage must never recharge rch.damage_taken");
  // Expire shield, then simulate repeated 200-dmg hits with heals back to full: rolling 60 s credit caps at 1.25 * maxHp (750 HP -> 3.75 charges max).
  run(s, 30 * 6);
  double totalCharges = 0;
  for (double i = 0; i < 8; i++) {
    a->hp = a->maxHp;
    s->world->players[B]->programs[0]->charges = 5;
    cast(s, B, "poke_b", base::make<CastOptions>({.target = a}), 2);
    if (psA->charges >= 1) {
      totalCharges += psA->charges;
      psA->charges = 0;
    }
  }
  const auto totalFill = totalCharges + psA->fill;
  test::ok(totalFill <= (a->maxHp * 0.35) / 200 + 1e-6,
           base::cat("damage_taken burst credit must cap at 0.35 * maxHp / 15s (", (a->maxHp * 0.35) / 200, " charges), got ", totalFill));
  // frm.stance trading Plating must not become cheaper when Integrity Augments are bought.
  const auto stance = active(
      "st",
      base::JsonArray{base::JsonObject{
          {"block", "frm.stance"}, {"gainStat", "weaponPower"}, {"gainAmount", 60}, {"tradeStat", "plating"}, {"tradeAmount", 20}, {"seconds", 6}}});
  const auto p0 = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(stance)}}});
  const auto p4 =
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"integrity", 4}}}, {"programs", base::JsonArray{base::toJson(stance)}}}) -
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"integrity", 4}}}, {"programs", base::JsonArray{}}});
  // p4 is the difference of two whole-Credit totals, so rounding alone can take one Credit off it.
  test::ok(p4 >= p0 - 1, base::cat("buying Integrity must not subsidise frm.stance (", p4, " vs ", p0, ")"));
}

CL_TEST("rule 1 (Feedback / run-07): multi-target deliveries never fan out stacked zones or repeated nested nova hits; timed haste scales with EHP") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  for (double i = 0; i < 4; i++) createDrone(s->ctx, s->world, TEAM_B, 0, DroneType::melee, 42 + i * 0.3, 20);
  const auto circleZone = active(
      "cz", base::JsonArray{base::JsonObject{
                {"block", "del.circle"},
                {"range", 8},
                {"radius", 5},
                {"delay", 0},
                {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "wld.zone"},
                                {"radius", 5},
                                {"seconds", 3},
                                {"interval", 0.5},
                                {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "override"}, {"amount", 10}}}}}}}}});
  const auto circleNova = active(
      "cn", base::JsonArray{base::JsonObject{
                {"block", "del.circle"},
                {"range", 8},
                {"radius", 5},
                {"delay", 0},
                {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "del.nova"},
                                {"radius", 5},
                                {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"type", "override"}, {"amount", 25}}}}}}}}});
  equip(s, A, {circleZone, circleNova});
  cast(s, A, "cz", base::make<CastOptions>({.x = 42, .y = 20}), 2);
  const auto liveZones =
      s->world->entities.filter([&](base::Ref<Entity> e) { return e->kind == EntityKind::zone && !e->removed && e->subtype == "zone"; });
  test::equal(liveZones.length(), 1, base::cat("del.circle[wld.zone] must spawn at most 1 zone per activation, got ", liveZones.length()));
  const auto hpBefore = b->hp;
  cast(s, A, "cn", base::make<CastOptions>({.x = 42, .y = 20}), 2);
  const auto dealt = hpBefore - b->hp;
  test::ok(base::abs(dealt - 25) < 1.5, base::cat("del.circle[del.nova] must hit target once (25 dmg), dealt ", dealt));
  // High-uptime timed mob.haste must scale up with Integrity/EHP (not stay flat at 500 Cr).
  const auto fastHaste =
      active("fh", base::JsonArray{base::JsonObject{{"block", "mob.haste"}, {"pct", 0.55}, {"seconds", 4}}}, base::JsonObject{{"charges", rch(5)}});
  const auto hBase = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(fastHaste)}}});
  const auto hTank =
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"integrity", 4}}}, {"programs", base::JsonArray{base::toJson(fastHaste)}}}) -
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"integrity", 4}}}, {"programs", base::JsonArray{}}});
  test::ok(hBase > 1200 && hTank > hBase * 1.6, base::cat("high-uptime mob.haste must scale with EHP (", hBase, " -> ", hTank, ")"));
}

CL_TEST(
    R"(rule 1 (Feedback / run-08): delayed del.circle[wld.zone] keeps persistent ground pricing, timed steroids price fight uptime, low-cadence Integrity cost stays bounded)") {
  const auto s = duel();
  const auto rootZone = base::JsonObject{{"block", "wld.zone"},
                                         {"radius", 2.5},
                                         {"seconds", 2.8},
                                         {"interval", 1},
                                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                         {"effects", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 0.2}}}}};
  const auto delayedCircleZone = active("dcz",
                                        base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                                                         {"range", 14},
                                                                         {"radius", 2.5},
                                                                         {"delay", 0.6},
                                                                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                         {"effects", base::JsonArray{rootZone}}}},
                                        base::JsonObject{{"castTime", 0.4}, {"charges", rch(12)}});
  const auto instantCircleZone = active("icz",
                                        base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                                                         {"range", 14},
                                                                         {"radius", 2.5},
                                                                         {"delay", 0},
                                                                         {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                         {"atPoint", base::JsonArray{rootZone}}}},
                                        base::JsonObject{{"charges", rch(12)}});
  const auto delayedPrice = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 3}}},
                                                                {"programs", base::JsonArray{base::toJson(delayedCircleZone)}}}) -
                            buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 3}}}, {"programs", base::JsonArray{}}});
  const auto instantPrice = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 3}}},
                                                                {"programs", base::JsonArray{base::toJson(instantCircleZone)}}}) -
                            buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 3}}}, {"programs", base::JsonArray{}}});
  test::ok(delayedPrice >= instantPrice * 0.45,
           base::cat("delayed circle[wld.zone] must not collapse under triple discount (", delayedPrice, " vs ", instantPrice, ")"));
  // Timed fireRate steroid on a 23.5s fight cooldown must pay honest fight uptime (>= 20% of standing).
  const auto frBuff = active("frb", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 3.5}}},
                             base::JsonObject{{"charges", rch(23.5)}});
  const auto frStand = base::make<ProgramDef>(
      {.id = "frs",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}}}}}});
  const auto bAugs = base::JsonObject{{"weapon", 2}, {"fireRate", 1}, {"lifesteal", 1}};
  const auto baseAugs = buildPrice(s->ctx, base::JsonObject{{"augments", bAugs}, {"programs", base::JsonArray{}}});
  const auto timedFr = buildPrice(s->ctx, base::JsonObject{{"augments", bAugs}, {"programs", base::JsonArray{base::toJson(frBuff)}}}) - baseAugs;
  const auto standFr = buildPrice(s->ctx, base::JsonObject{{"augments", bAugs}, {"programs", base::JsonArray{base::toJson(frStand)}}}) - baseAugs;
  test::ok(timedFr >= standFr * 0.22, base::cat("3.5s/23.5s fireRate steroid must pay fight share (", timedFr, " vs standing ", standFr, ")"));
  // Low-cadence blink with 50 Integrity cost must not get a 40% discount from free passive regen.
  const auto freeBlink = active(
      "fb", base::JsonArray{base::JsonObject{{"block", "mob.blink"}, {"distance", 5.5}}},
      base::JsonObject{{"charges", base::JsonObject{{"block", "act.charges"},
                                                    {"max", 1},
                                                    {"sources", base::JsonArray{base::JsonObject{{"block", "rch.distance"}, {"metres", 125}}}}}}});
  const auto hpBlink = active(
      "hb", base::JsonArray{base::JsonObject{{"block", "mob.blink"}, {"distance", 5.5}}},
      base::JsonObject{{"charges", base::JsonObject{{"block", "act.charges"},
                                                    {"max", 1},
                                                    {"sources", base::JsonArray{base::JsonObject{{"block", "rch.distance"}, {"metres", 125}}}}}},
                       {"cost", base::JsonObject{{"block", "res.cost"}, {"integrity", 50}}}});
  const auto freeP = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(freeBlink)}}});
  const auto hpP = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(hpBlink)}}});
  test::ok(hpP >= freeP * 0.72, base::cat("low-cadence 50 HP blink cost must not discount >28% (", hpP, " vs ", freeP, ")"));
}

CL_TEST(
    R"(rule 1 (Feedback / run-09): self-silencing Programs never mutually subsidise each other and short combat steroids retain front-loaded fight value)") {
  const auto s = duel();
  const auto mkSil = [&](std::string id) {
    return active(
        id,
        base::JsonArray{
            base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
            base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}},
            base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.silence"}, {"seconds", 4}}}}}},
        base::JsonObject{{"charges", rch(23.5)}, {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}}});
  };
  const auto mkPlain = [&](std::string id) {
    return active(
        id,
        base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", base::JsonObject{{"flat", 70}, {"maxIntegrity", 0.1}}}, {"seconds", 0}},
                        base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}}},
        base::JsonObject{{"charges", rch(23.5)}, {"cost", base::JsonObject{{"block", "res.cost"}, {"energy", 50}}}});
  };
  const auto augs = base::JsonObject{{"weapon", 2}, {"firewall", 1}, {"plating", 1}, {"mobility", 1}, {"integrity", 1}, {"lifesteal", 1}};
  const auto dblSil =
      buildPrice(s->ctx, base::JsonObject{{"augments", augs}, {"programs", base::JsonArray{base::toJson(mkSil("p1")), base::toJson(mkSil("p2"))}}});
  const auto dblPlain = buildPrice(
      s->ctx, base::JsonObject{{"augments", augs}, {"programs", base::JsonArray{base::toJson(mkPlain("p1")), base::toJson(mkPlain("p2"))}}});
  test::equal(dblSil, dblPlain, base::cat("two self-silencing Programs must never mutually subsidise (", dblSil, " vs ", dblPlain, ")"));
  const auto trpSil = buildPrice(
      s->ctx, base::JsonObject{{"augments", augs},
                               {"programs", base::JsonArray{base::toJson(mkSil("p1")), base::toJson(mkSil("p2")), base::toJson(mkSil("p3"))}}});
  const auto trpPlain = buildPrice(
      s->ctx, base::JsonObject{{"augments", augs},
                               {"programs", base::JsonArray{base::toJson(mkPlain("p1")), base::toJson(mkPlain("p2")), base::toJson(mkPlain("p3"))}}});
  test::equal(trpSil, trpPlain, base::cat("three self-silencing Programs must never mutually subsidise (", trpSil, " vs ", trpPlain, ")"));
  // Short 2.35 s fireRate steroid must retain strong front-loaded fight value (>= 22% of standing).
  const auto fr235 =
      active("fr235", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}, {"seconds", 2.35}}},
             base::JsonObject{{"charges", rch(23.5)}});
  const auto frStand = base::make<ProgramDef>(
      {.id = "frs",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "fireRate"}, {"amount", 0.8}}}}}});
  const auto baseA = buildPrice(s->ctx, base::JsonObject{{"augments", augs}, {"programs", base::JsonArray{}}});
  const auto p235 = buildPrice(s->ctx, base::JsonObject{{"augments", augs}, {"programs", base::JsonArray{base::toJson(fr235)}}}) - baseA;
  const auto pStand = buildPrice(s->ctx, base::JsonObject{{"augments", augs}, {"programs", base::JsonArray{base::toJson(frStand)}}}) - baseA;
  test::ok(p235 >= pStand * 0.22, base::cat("2.35s/23.5s fireRate steroid must pay front-loaded fight share (", p235, " vs standing ", pStand, ")"));
}

CL_TEST(
    R"(rule 1 (Feedback / run-10): wide fast-CD piercing wave-clear scales with width, falloff, and lane cadence; wld.pickup never heavily discounts self-heals)") {
  const auto s = duel();
  const auto widePierce =
      active("wp",
             base::JsonArray{base::JsonObject{
                 {"block", "del.line"},
                 {"range", 9.5},
                 {"width", 3.1},
                 {"speed", 17},
                 {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                 {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 1}}},
                 {"onHit", base::JsonArray{base::JsonObject{
                               {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 109}, {"compute", 0.7}}}, {"type", "kinetic"}}}}}},
             base::JsonObject{{"charges", rch(6)}, {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}}});
  const auto narrowFalloff =
      active("nf",
             base::JsonArray{base::JsonObject{
                 {"block", "del.line"},
                 {"range", 9.5},
                 {"width", 1.4},
                 {"speed", 17},
                 {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                 {"hit", base::JsonObject{{"block", "hit.pierce"}, {"max", 6}, {"falloff", 0.8}}},
                 {"onHit", base::JsonArray{base::JsonObject{
                               {"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 109}, {"compute", 0.7}}}, {"type", "kinetic"}}}}}},
             base::JsonObject{{"charges", rch(6)}, {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}}});
  const auto wpPrice =
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(widePierce)}}});
  const auto nfPrice =
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(narrowFalloff)}}});
  test::ok(wpPrice > nfPrice * 1.5,
           base::cat("3.1m zero-falloff piercing beam must cost >1.5x narrow falloff beam (", wpPrice, " vs ", nfPrice, ")"));
  // Dropping a heal pickup at own feet must not slash heal price by 60%.
  const auto directHeal = active("dh", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}, {"seconds", 0}}},
                                 base::JsonObject{{"charges", rch(9.5)}});
  const auto pickupHeal = active(
      "ph",
      base::JsonArray{base::JsonObject{{"block", "wld.pickup"},
                                       {"range", 2},
                                       {"radius", 1.5},
                                       {"seconds", 10},
                                       {"who", "ally"},
                                       {"onPickup", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}, {"seconds", 0}}}}}},
      base::JsonObject{{"charges", rch(9.5)}});
  const auto dhP = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(directHeal)}}});
  const auto phP = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(pickupHeal)}}});
  test::ok(phP >= dhP * 0.9, base::cat("wld.pickup(ally) self-heal must stay >=90% of direct self-heal (", phP, " vs ", dhP, ")"));
}

CL_TEST(
    R"(rule 1 (Feedback / run-11): del.circle.atPoint[wld.zone] matches instant effects pricing even with tiny outer radius, and HoT discount stays bounded)") {
  const auto s = duel();
  const auto z = base::JsonObject{{"block", "wld.zone"},
                                  {"radius", 4.5},
                                  {"seconds", 2.5},
                                  {"interval", 0.5},
                                  {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 25}},
                                                              base::JsonObject{{"block", "cc.slow"}, {"pct", 0.25}, {"seconds", 0.75}}}}};
  const auto inEffects = active("ze",
                                base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                                                 {"range", 7.5},
                                                                 {"radius", 4.5},
                                                                 {"delay", 0},
                                                                 {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                 {"effects", base::JsonArray{z}}}},
                                base::JsonObject{{"castTime", 0.2}, {"charges", rch(7.5, 2)}});
  const auto inAtPoint = active("zp",
                                base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                                                 {"range", 7.5},
                                                                 {"radius", 4.5},
                                                                 {"delay", 0},
                                                                 {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                 {"atPoint", base::JsonArray{z}}}},
                                base::JsonObject{{"castTime", 0.2}, {"charges", rch(7.5, 2)}});
  const auto tinyOuter = active("zt",
                                base::JsonArray{base::JsonObject{{"block", "del.circle"},
                                                                 {"range", 7.5},
                                                                 {"radius", 0.5},
                                                                 {"delay", 0},
                                                                 {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                                                 {"atPoint", base::JsonArray{z}}}},
                                base::JsonObject{{"castTime", 0.2}, {"charges", rch(7.5, 2)}});
  const auto pEff = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(inEffects)}}});
  const auto pPt = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(inAtPoint)}}});
  const auto pTiny = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(tinyOuter)}}});
  // In 1v1 (teamSize=1), atPoint matches effects (both spawn 1 zone); in 4v4, atPoint still prices full 4.5m instant area.
  test::ok(pPt >= 2500 && pEff >= pPt, base::cat("atPoint[wld.zone] must pay full instant 4.5m area (", pPt, " vs effects ", pEff, ")"));
  test::ok(pTiny >= pPt * 0.95, base::cat("shrinking del.circle radius below child wld.zone radius must not discount (", pTiny, " vs ", pPt, ")"));
  // Long HoT duration must never collapse below 80% of instant heal price.
  const auto inst = buildPrice(
      s->ctx, base::JsonObject{{"augments", base::JsonObject{}},
                               {"programs", base::JsonArray{base::toJson(active(
                                                "hi", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}, {"seconds", 0}}}))}}});
  const auto hot6 = buildPrice(
      s->ctx,
      base::JsonObject{{"augments", base::JsonObject{}},
                       {"programs", base::JsonArray{base::toJson(active(
                                        "h6", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}, {"seconds", 6.5}}}))}}});
  test::ok(hot6 >= inst * 0.85, base::cat("6.5s HoT must stay >=85% of instant heal (", hot6, " vs ", inst, ")"));
}

CL_TEST(
    R"(rule 1 (Feedback): an always-on recharge boost still speeds an accelerator, a cast's boost does not, and adding an accelerator beside OVERCLOCK never pays)") {
  const auto s = duel();
  // OVERCLOCK as the catalogue sells it; an accelerator (a recharge boost on its own cast) and a plain heal, both on 10 s.
  const auto overclock = base::make<ProgramDef>(
      {.id = "oc",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.2}}}}}});
  const auto accel =
      active("acc",
             base::JsonArray{base::JsonObject{
                 {"block", "del.self"},
                 {"effects", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.25}, {"seconds", 4}}}}}},
             base::JsonObject{{"charges", rch(10)}});
  const auto plain =
      active("pl", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 50}, {"seconds", 0}}}, base::JsonObject{{"charges", rch(10)}});
  equip(s, A, {accel, plain, overclock});
  const auto acc = *s->world->players[A]->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == "acc"; });
  const auto pl = *s->world->players[A]->programs.find([&](base::Ref<ProgramState> p) { return p->prog->id == "pl"; });
  acc->charges = 0;
  acc->fill = 0;
  pl->charges = 0;
  pl->fill = 0;
  run(s, seconds(s, 5));
  // The always-on +20 % reaches the accelerator as it reaches the plain Program: 1.2 x 5 s / 10 s each.
  test::ok(base::abs(acc->fill - pl->fill) < 1e-9, base::cat("the accelerator fills like the plain Program (", acc->fill, " vs ", pl->fill, ")"));
  test::ok(base::abs(pl->fill - 0.6) < 0.01, base::cat("both fill 1.2 x 5 / 10 (", pl->fill, ")"));
  // The accelerator's own cast boost (+25 % for 4 s) speeds the plain Program and not the accelerator itself.
  acc->charges = 1;
  acc->fill = 0;
  cast(s, A, "acc", base::make<CastOptions>({}), 0);
  pl->charges = 0;
  pl->fill = 0;
  const auto accFrom = acc->fill;
  run(s, seconds(s, 2));
  const auto accGain = acc->fill - accFrom;
  test::ok(base::abs(accGain - 0.24) < 0.01, base::cat("the accelerator: 1.2 x 2 / 10 (", accGain, ")"));
  test::ok(base::abs(pl->fill - 0.29) < 0.015, base::cat("the plain Program: 1.45 x 2 / 10 (", pl->fill, ")"));
  // The shop: Recharge boost or Recharge refund added to Holo Brush beside OVERCLOCK costs Credits (it paid 43 back).
  const auto brush = (*DEFAULT_CATALOGUE()->programs.find([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "brush"; }))->def;
  const auto oc = (*DEFAULT_CATALOGUE()->programs.find([&](base::Ref<CatalogueProgramEntry> p) { return p->id == "overclock"; }))->def;
  for (const auto& add : base::Array<std::string>{"st.boost.recharge", "cd.reduce"}) {
    const auto step = findStep(s->ctx->pricing,
                               base::make<BuildRequest>({.augments = base::Record<double>{{"weapon", 1}, {"fireRate", 1}},
                                                         .programs = base::Array<base::Ref<ProgramDef>>{brush, oc}}),
                               base::cat("prog:brush:root:do:add:", add), DEFAULT_CATALOGUE());
    test::ok(step && step->cost >= 1 && step->refund == 0,
             base::cat("adding ", add, " to Holo Brush beside OVERCLOCK costs (", step ? step->cost : 0, ", refund ", step ? step->refund : 0, ")"));
  }
}

// ---- Structural Rule 2: Uptime (hard rolling-window ceilings across all 6 protected buckets) ----

CL_TEST("rule 2 (Uptime): rolling-window ceilings cap immunity, stealth, true_sight, damage_reduction, and CC") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const auto hz = s->ctx->rules->tickRate;
  // Standing/toggle damage_reduction is rejected structurally.
  const auto standingDr = base::make<ProgramDef>(
      {.id = "sdr",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{
                            {"block", "del.self"},
                            {"effects", base::JsonArray{base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.3}, {"flat", 10}}}}}}}}});
  test::equal(compileProgram(base::toJson(standingDr), BLOCKS(), s->ctx->rules->programs)->ok, false, "standing damage_reduction must be rejected");
  // Permanent true_sight via del.delay(repeat) or active rch.time <= duration is rejected.
  const auto delayTs =
      active("dts",
             base::JsonArray{base::JsonObject{
                 {"block", "del.delay"},
                 {"seconds", 2},
                 {"repeat", 5},
                 {"then", base::JsonArray{base::JsonObject{
                              {"block", "del.self"},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 2}}}}}}}}},
             base::JsonObject{{"charges", rch(8)}});
  test::equal(compileProgram(base::toJson(delayTs), BLOCKS(), s->ctx->rules->programs)->ok, false,
              "delay-repeated permanent true_sight must be rejected");
  const auto loopTs =
      active("lts",
             base::JsonArray{base::JsonObject{
                 {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 6}}}}}},
             base::JsonObject{{"charges", rch(5)}});
  test::equal(compileProgram(base::toJson(loopTs), BLOCKS(), s->ctx->rules->programs)->ok, false,
              "active true_sight with recharge <= duration must be rejected");
  // Multi-Program rotating sources attempting 100% uptime on immunity, stealth, true_sight, damage_reduction, and CC.
  const base::Array<base::Ref<ProgramDef>> kit = {
      active("imm1",
             base::JsonArray{base::JsonObject{{"block", "del.self"},
                                              {"effects", base::JsonArray{base::JsonObject{{"block", "def.invulnerable"}, {"seconds", 2.5}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("imm2",
             base::JsonArray{
                 base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "def.stasis"}, {"seconds", 2.5}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("stl1",
             base::JsonArray{
                 base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", 3}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("stl2",
             base::JsonArray{
                 base::JsonObject{{"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", 3}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("ts1",
             base::JsonArray{base::JsonObject{
                 {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 4}}}}}},
             base::JsonObject{{"charges", rch(5)}}),
      active("ts2",
             base::JsonArray{base::JsonObject{
                 {"block", "del.self"}, {"effects", base::JsonArray{base::JsonObject{{"block", "vis.true_sight"}, {"radius", 10}, {"seconds", 4}}}}}},
             base::JsonObject{{"charges", rch(5)}}),
      active("dr1",
             base::JsonArray{base::JsonObject{
                 {"block", "del.self"},
                 {"effects", base::JsonArray{base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.4}, {"flat", 20}, {"seconds", 4}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("dr2",
             base::JsonArray{base::JsonObject{
                 {"block", "del.self"},
                 {"effects", base::JsonArray{base::JsonObject{{"block", "def.damage_reduction"}, {"pct", 0.4}, {"flat", 20}, {"seconds", 4}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("cc1",
             base::JsonArray{base::JsonObject{
                 {"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 2}}}}}},
             base::JsonObject{{"charges", rch(1)}}),
      active("cc2",
             base::JsonArray{base::JsonObject{
                 {"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.root"}, {"seconds", 2}}}}}},
             base::JsonObject{{"charges", rch(1)}})};
  s->world->players[A]->credits = 1000000000;
  const auto spawnA = *s->ctx->map->bases.find([&](base::Ref<MapBase> base_) { return base_->team == TeamName::A; });
  place(s, a, spawnA->x, spawnA->y);
  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::toJson(kit)}})->ok, true,
              "10-Program uptime kit commits");
  recharge(s, A);
  place(s, a, 38, 20);
  b->maxHp = 10000;
  b->hp = 10000;
  run(s, 3);
  const base::Array<std::string> names = {"imm1", "imm2", "stl1", "stl2", "ts1", "ts2", "dr1", "dr2", "cc1", "cc2"};
  for (double sec = 0; sec < 25; sec++) {
    for (const auto& id : names) {
      cast(s, A, id, base::startsWith(id, "cc") ? base::make<CastOptions>({.target = b}) : base::make<CastOptions>({}), 0);
      run(s, 3);
    }
    const auto tick = s->world->tick;
    for (const auto& bucket : base::Array<UptimeBucket>{UptimeBucket::immunity, UptimeBucket::stealth, UptimeBucket::true_sight,
                                                        UptimeBucket::damage_reduction, UptimeBucket::cc_dealt}) {
      const auto rule = UPTIME_RULES()[bucket];
      const auto obs = observedUptimeTicks(a, bucket, tick, hz);
      const auto maxTicks = base::round(rule->maxShare * rule->windowSeconds * hz);
      test::ok(obs <= maxTicks + 1, base::cat(base::str(bucket), " exceeded ceiling: ", obs, " > ", maxTicks, " ticks"));
    }
    const auto ccRecvRule = UPTIME_RULES()[UptimeBucket::cc_received];
    const auto ccRecv = observedUptimeTicks(b, UptimeBucket::cc_received, tick, hz);
    const auto maxRecv = base::round(ccRecvRule->maxShare * ccRecvRule->windowSeconds * hz);
    test::ok(ccRecv <= maxRecv + 1, base::cat("cc_received exceeded ceiling: ", ccRecv, " > ", maxRecv, " ticks"));
  }
}

// ---- Structural Rule 3: Scaling relative caps and 3-per-param / 24-per-build budget ----

CL_TEST("rule 3 (Scaling): enforces 3-per-param, 24-per-build scaling budget, and relative parameter caps") {
  const auto s = scene();
  // 4 scaling stats on one Amount rejected.
  const auto fourAmt =
      active("four_amt",
             base::JsonArray{base::JsonObject{
                 {"block", "del.target_enemy"},
                 {"range", 8},
                 {"effects",
                  base::JsonArray{base::JsonObject{
                      {"block", "dmg.direct"},
                      {"amount", base::JsonObject{{"flat", 20}, {"compute", 0.2}, {"weaponPower", 0.2}, {"plating", 0.2}, {"firewall", 0.2}}}}}}}});
  test::equal(compileProgram(base::toJson(fourAmt), BLOCKS(), s->ctx->rules->programs)->ok, false,
              base::cat("Amount with > ", MAX_PARAM_SCALE_PARTS, " stats must be rejected"));
  // 4 scaling stats on one numeric param rejected.
  const auto fourParam = active(
      "four_p",
      base::JsonArray{base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 8},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cc.slow"},
               {"pct", 0.2},
               {"seconds", 2},
               {"scale", base::JsonObject{
                             {"seconds", base::JsonObject{{"compute", 0.01}, {"weaponPower", 0.01}, {"plating", 0.01}, {"firewall", 0.01}}}}}}}}}});
  test::equal(compileProgram(base::toJson(fourParam), BLOCKS(), s->ctx->rules->programs)->ok, false,
              base::cat("param with > ", MAX_PARAM_SCALE_PARTS, " stats must be rejected"));
  // 25+ scaling parts across 9 Programs rejected by checkBuild (limit = 24).
  const base::Array<base::Ref<CompiledProgram>> progs;
  for (double i = 0; i < 9; i++) {
    progs.push(*compileProgram(
                    base::toJson(active(
                        base::cat("p", i),
                        base::JsonArray{base::JsonObject{
                            {"block", "del.target_enemy"},
                            {"range", 8},
                            {"effects",
                             base::JsonArray{base::JsonObject{
                                 {"block", "dmg.direct"},
                                 {"amount", base::JsonObject{{"flat", 20}, {"compute", 0.2}, {"weaponPower", 0.2}, {"maxIntegrity", 0.02}}}}}}}})),
                    BLOCKS(), s->ctx->rules->programs)
                    ->program);
  }
  test::equal(progs.length(), 9);
  test::ok(checkBuild(progs.slice(0, 8), s->ctx->rules->programs).length() == 0, "24 scale parts is legal");
  test::ok(checkBuild(progs, s->ctx->rules->programs).length() > 0, base::cat("27 scale parts (> ", MAX_BUILD_SCALE_PARTS, ") must be rejected"));
}

// ---- Structural Rule 4: Target classes & Objective immunities ----

CL_TEST("rule 4 (Target classes): neutral/drone effects keep full price and Pit/Marching Wreckers resist abuse") {
  const auto s = duel();
  const auto opExec =
      active("oe", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 8},
                                                    {"affects", base::JsonArray{"operative"}},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.25}}}}}});
  const auto neuExec =
      active("ne", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 8},
                                                    {"affects", base::JsonArray{"neutral"}},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.25}}}}}});
  const auto opPrice = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(opExec)}}});
  const auto neuPrice = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(neuExec)}}});
  test::ok(neuPrice >= opPrice, base::cat("neutral execute must not be cheaper than operative execute (", neuPrice, " vs ", opPrice, ")"));
  // Pit Boss Wrecker (campId < 0) immune to execute, stun, pull, banish, swap.
  const auto a = operative(s, A);
  const auto boss = createDrone(s->ctx, s->world, TEAM_B, 0, DroneType::siege, 42, 20);
  boss->subtype = "wrecker";
  boss->team = TEAM_NEUTRAL;
  boss->kind = EntityKind::neutral;
  boss->campId = -1;
  boss->maxHp = 4000;
  boss->hp = 400;  // 10% HP (below 25% execute threshold!)
  boss->baseRegen = 0;
  boss->regen = 0;
  place(s, a, 38, 20);
  equip(
      s, A,
      {active("ex", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 10},
                                                     {"affects", base::JsonArray{"neutral"}},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.execute"}, {"threshold", 0.25}}}}}}),
       active("cc", base::JsonArray{base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 10},
                                                     {"affects", base::JsonArray{"neutral"}},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 2}},
                                                                                 base::JsonObject{{"block", "cc.pull"}, {"distance", 6}},
                                                                                 base::JsonObject{{"block", "cc.banish"}, {"seconds", 2}}}}}})});
  const auto bx0 = boss->x;
  cast(s, A, "ex", base::make<CastOptions>({.target = boss}), 0);
  cast(s, A, "cc", base::make<CastOptions>({.target = boss}), 1);
  run(s, 15);
  test::ok(boss->alive && boss->hp >= 350, base::cat("Pit Boss Wrecker must be immune to execute (alive=", boss->alive, ", hp=", boss->hp, ")"));
  test::equal(base::bitAnd(boss->cc, 1) != 0, false, "Pit Boss Wrecker must be immune to stun/banish");
  test::ok(base::abs(boss->x - bx0) < 0.01, "Pit Boss Wrecker must be immune to pull");
}

// ---- Structural Rule 5: Unified sell lock ----

CL_TEST("rule 5 (Sell lock): locks dependent Augments, blocks enum morphing, locks in-base passives, allows unrelated sales") {
  const auto s = duel(5, base::make<SceneOptions>({.balance = base::JsonObject{{"credits", base::JsonObject{{"usedProgramLockSeconds", 45}}}}}));
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  s->world->players[A]->credits = 500000;
  const auto spawnA = *s->ctx->map->bases.find([&](base::Ref<MapBase> base_) { return base_->team == TeamName::A; });
  place(s, a, spawnA->x, spawnA->y);
  place(s, b, spawnA->x + 4, spawnA->y);
  const auto nuke =
      active("cn", base::JsonArray{base::JsonObject{
                       {"block", "del.target_enemy"},
                       {"range", 10},
                       {"effects", base::JsonArray{base::JsonObject{
                                       {"block", "dmg.direct"}, {"type", "tech"}, {"amount", base::JsonObject{{"flat", 30}, {"compute", 1.5}}}}}}}});
  const auto baseBattery = base::make<ProgramDef>(
      {.id = "bat",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{
                            {"block", "del.self"},
                            {"effects", base::JsonArray{base::JsonObject{{"block", "st.boost"}, {"stat", "recharge"}, {"amount", 0.3}}}}}}}}});
  const auto c0 = commitBuild(s->ctx, s->world, A,
                              base::JsonObject{{"augments", base::JsonObject{{"compute", 10}, {"weapon", 5}}},
                                               {"programs", base::JsonArray{base::toJson(nuke), base::toJson(baseBattery)}}});
  test::equal(c0->ok, true);
  recharge(s, A);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  run(s, 3);
  // Cast `cn` -> locks `cn`, triggers `bat` recharge boost lock when recharging!
  cast(s, A, "cn", base::make<CastOptions>({.target = b}), 1);
  run(s, 10);
  place(s, a, spawnA->x, spawnA->y);
  const auto locks = programSellLockUntil(s->world, A);
  test::ok(locks.get("cn").orElse(0) > s->world->tick, "cast Program must be sell-locked");
  test::ok(locks.get("bat").orElse(0) > s->world->tick, "standing recharge boost acting on recharge must be sell-locked");
  test::ok(reservedAugments(s->world, A, {}).get("compute").orElse(0) >= 10, "dependent Augment compute must be reserved");
  // cannot sell `compute` Augment while `cn` is locked.
  const auto sellDep = commitBuild(s->ctx, s->world, A,
                                   base::JsonObject{{"augments", base::JsonObject{{"compute", 0}, {"weapon", 5}}},
                                                    {"programs", base::JsonArray{base::toJson(nuke), base::toJson(baseBattery)}}});
  test::equal(sellDep->ok, false, "selling dependent Augment during 45s lock must fail");
  // CAN sell unrelated unlocked `weapon` Augment atomically while `cn` is locked!
  const auto sellUnrel = commitBuild(s->ctx, s->world, A,
                                     base::JsonObject{{"augments", base::JsonObject{{"compute", 10}, {"weapon", 0}}},
                                                      {"programs", base::JsonArray{base::toJson(nuke), base::toJson(baseBattery)}}});
  test::equal(sellUnrel->ok, true, "selling unrelated unlocked Augment must succeed atomically");
  // cannot morph `cn` by swapping damage type enum (`tech` -> `kinetic`) while locked.
  const auto morphed = active(
      "cn", base::JsonArray{base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 10},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "dmg.direct"}, {"type", "kinetic"}, {"amount", base::JsonObject{{"flat", 30}, {"compute", 1.5}}}}}}}});
  const auto morphRes = commitBuild(s->ctx, s->world, A,
                                    base::JsonObject{{"augments", base::JsonObject{{"compute", 10}, {"weapon", 0}}},
                                                     {"programs", base::JsonArray{base::toJson(morphed), base::toJson(baseBattery)}}});
  test::equal(morphRes->ok, false, "enum-morphing a locked Program must fail");
  // Monotonic upgrade of `cn` (higher flat damage) IS allowed while locked.
  const auto upgraded =
      active("cn", base::JsonArray{base::JsonObject{
                       {"block", "del.target_enemy"},
                       {"range", 10},
                       {"effects", base::JsonArray{base::JsonObject{
                                       {"block", "dmg.direct"}, {"type", "tech"}, {"amount", base::JsonObject{{"flat", 45}, {"compute", 1.5}}}}}}}});
  const auto upRes = commitBuild(s->ctx, s->world, A,
                                 base::JsonObject{{"augments", base::JsonObject{{"compute", 10}, {"weapon", 0}}},
                                                  {"programs", base::JsonArray{base::toJson(upgraded), base::toJson(baseBattery)}}});
  test::equal(upRes->ok, true, "pure monotonic upgrade of a locked Program must succeed");
  // Catalogue annotates sell-locked dependent Augment step as locked.
  const auto cat =
      buildCatalogue(s->ctx->pricing,
                     base::make<BuildRequest>({.augments = s->world->players[A]->build->augments, .programs = s->world->players[A]->build->programs}),
                     DEFAULT_CATALOGUE(),
                     base::make<CatalogueOptions>(
                         {.sellLockSeconds = base::Record<double>{{"cn", 45}}, .sellLockAugmentSeconds = base::Record<double>{{"compute", 45}}}));
  const auto compEntry = cat->stats.find([&](base::Ref<StatEntry> st) { return st->id == "compute"; });
  test::ok((compEntry && (*compEntry)->down ? (*(*compEntry)->down)->lockedSeconds.orElse(0) : 0) > 0,
           "dependent Augment down step must be marked locked in catalogue");
}

// ---- Structural Rule 6: Full-build copy repricing, Illusion privacy, Disguise speed, Hash completeness ----

CL_TEST(R"(rule 6 (Copy): copy reprices on commit, illusions hide HP, disguise matches Drone speed, hashWorld covers all fields)") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  s->world->players[A]->credits = 500000;
  s->world->players[B]->credits = 500000;
  const auto spawnA = *s->ctx->map->bases.find([&](base::Ref<MapBase> base_) { return base_->team == TeamName::A; });
  const auto spawnB = *s->ctx->map->bases.find([&](base::Ref<MapBase> base_) { return base_->team == TeamName::B; });
  place(s, a, spawnA->x, spawnA->y);
  place(s, b, spawnB->x, spawnB->y);
  // copy reprices against copier's full build after Augment upgrade.
  const auto copier = active("cp", base::JsonArray{base::JsonObject{
                                       {"block", "del.target_enemy"},
                                       {"range", 10},
                                       {"affects", base::JsonArray{"operative"}},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "frm.copy"}, {"budget", 200}, {"seconds", 15}}}}}});
  const auto targetSpell = active(
      "ts",
      base::JsonArray{base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 10},
          {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", base::JsonObject{{"flat", 40}, {"compute", 2}}}}}}}});
  test::equal(
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(copier)}}})->ok,
      true);
  test::equal(
      commitBuild(s->ctx, s->world, B, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(targetSpell)}}})
          ->ok,
      true);
  recharge(s, A);
  recharge(s, B);
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, B, "ts", base::make<CastOptions>({.target = a}), 1);
  run(s, 6);
  cast(s, A, "cp", base::make<CastOptions>({.target = b}), 1);
  run(s, 6);
  const auto copyCostBefore = s->world->players[A]->copy ? (*s->world->players[A]->copy)->state->prog->cost->credits : 0;
  // Upgrade Compute in base after copying -> copy surcharge must increase immediately on commitBuild!
  place(s, a, spawnA->x, spawnA->y);
  test::equal(commitBuild(s->ctx, s->world, A,
                          base::JsonObject{{"augments", base::JsonObject{{"compute", 15}}}, {"programs", base::JsonArray{base::toJson(copier)}}})
                  ->ok,
              true);
  const auto copyCostAfter = s->world->players[A]->copy ? (*s->world->players[A]->copy)->state->prog->cost->credits : 0;
  test::ok(copyCostAfter > copyCostBefore,
           base::cat("copy surcharge must reprice upward after buying Compute (", copyCostBefore, " -> ", copyCostAfter, ")"));
  // decoy snapshots owner's injured HP rather than exposing healthy 100% HP.
  place(s, a, 38, 20);
  a->hp = base::floor(a->maxHp * 0.5);
  const auto dec = active("dc", base::JsonArray{base::JsonObject{{"block", "wld.decoy"}, {"distance", 4}, {"seconds", 5}, {"integrity", 200}}});
  equip(s, A, {dec});
  cast(s, A, "dc", base::make<CastOptions>({.x = 40, .y = 20}), 1);
  run(s, 6);
  const auto viewB = buildPlayerView(s->ctx, s->world, B);
  const auto enemyOps =
      viewB->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->team == ViewTeam::A; });
  test::equal(enemyOps.length(), 2, "enemy sees both Operative and decoy as operatives");
  test::ok(base::abs(enemyOps[0]->integrity - enemyOps[1]->integrity) <= 20,
           base::cat("decoy HP must mirror injured owner (", enemyOps[0]->integrity, " vs ", enemyOps[1]->integrity, ")"));
  // hashWorld() detects perturbations on all newly covered mutable fields.
  const auto h0 = hashWorld(s->world);
  a->campId = 7;
  test::notEqual(hashWorld(s->world), h0, "entity.campId must affect hashWorld");
  a->campId = -1;
  a->aliveSince = 999;
  test::notEqual(hashWorld(s->world), h0, "entity.aliveSince must affect hashWorld");
  a->aliveSince = 0;
  a->prefersStructures = true;
  test::notEqual(hashWorld(s->world), h0, "entity.prefersStructures must affect hashWorld");
  a->prefersStructures = false;
  a->uptime.set(UptimeBucket::immunity, {1, 10});
  test::notEqual(hashWorld(s->world), h0, "entity.uptime must affect hashWorld");
  a->uptime.del(UptimeBucket::immunity);
  s->world->players[A]->rosterAlias.set(1, 12345);
  test::notEqual(hashWorld(s->world), h0, "player.rosterAlias must affect hashWorld");
}

}  // namespace cl::sim
