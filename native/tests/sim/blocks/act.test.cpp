// Activation blocks and runtime costs: act.active, act.passive, act.channel, act.toggle, act.charges,
// act.recast, act.stage, res.cost. One resolver test and one price test per block, named by block id.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/scaling.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static base::Json TIME_10() {
  static thread_local const base::Json value =
      base::JsonObject{{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}};
  return value;
}

CL_TEST("act.active resolver: a cast spends a charge, and its children run after the wind-up, not before") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A, {targeted("zap", {HIT_50()}, 10, {{"castTime", 0.5}})});
  const auto c = cast(s, A, "zap", base::make<CastOptions>({.target = b}));
  test::equal(c->reason, base::none);
  test::equal(programState(s, A, "zap")->charges, 0, "the charge is spent when the wind-up starts");
  test::equal(totalDamage(c->log, b), 0, "nothing lands during the wind-up");
  const auto a = operative(s, A);
  test::ok(a->busyUntil > s->world->tick, "the Operative is busy");
  send(s, A, base::make<CommandMove>({.x = 30, .y = 17}));
  const double x0 = a->x;
  const auto log = runLog(s, 9);
  test::equal(a->x, x0, "it does not walk during the wind-up");
  test::equal(totalDamage(log, b), 0, "9 ticks in: still winding up (0.5 s = 15 ticks)");
  test::equal(totalDamage(runLog(s, 8), b), 50, "the effect lands when the wind-up ends");
  test::ok(a->x < x0, "and the stored move order takes over");
}

CL_TEST("act.active resolver: a stun interrupts the wind-up; charge and cost stay spent") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {targeted("zap", {HIT_50()}, 10, base::JsonObject{{"castTime", 1}, {"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 40}}}})});
  equip(s, B, {targeted("stun", {base::JsonObject{{"block", "cc.stun"}, {"seconds", 1}}})});
  cast(s, A, "zap", base::make<CastOptions>({.target = b}));
  const auto c = cast(s, B, "stun", base::make<CastOptions>({.target = a}), 45);
  test::equal(c->reason, base::none);
  test::equal(totalDamage(c->log, b), 0, "the interrupted cast never lands");
  test::equal(s->world->players[A]->casting, base::none);
  test::ok(a->bw < a->bwMax - 30, base::cat("no refund of the 40 Bandwidth: ", a->bw));
}

CL_TEST("act.active price: a wind-up makes a targeted Program cheaper") {
  const double instant = total({base::toJson(targeted("zap", {HIT_50()}))});
  const double slow = total({base::toJson(targeted("zap", {HIT_50()}, 10, {{"castTime", 1}}))});
  test::ok(slow < instant * 0.75, base::cat(slow, " against ", instant));
  test::ok(slow > instant * 0.4, "but it is not given away");
}

CL_TEST("act.passive resolver: an always-on buff is there while the owner lives, and gone when the Program is") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto aura = base::make<ProgramDef>(
      {.id = "edge",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}}}}}});
  equip(s, A, {aura});
  run(s, 1);
  test::equal(a->atkDamage, 80, "applied in the tick after the purchase, without an end");
  run(s, 30 * 20);
  test::equal(a->atkDamage, 80, "20 s later it is still there");
  hit(s, a, 9999, operative(s, B));
  run(s, 1);
  test::equal(a->alive, false);
  test::equal(a->atkDamage, 50, "death ends it");
  run(s, 30 * 9);
  test::equal(a->alive, true);
  run(s, 2);
  test::equal(a->atkDamage, 80, "it returns with the owner");
  equip(s, A, {});
  run(s, 1);
  test::equal(a->atkDamage, 50, "selling the Program ends it at once");
}

CL_TEST("act.passive resolver: only blocks that can last without an end may stand in the always-on part") {
  const base::Json bad = base::JsonObject{
      {"id", "x"},
      {"root", base::JsonObject{{"block", "act.passive"}, {"standing", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 10}}}}}}};
  test::match(errorsOf(bad).join("\n"), R"(def\.heal cannot be always on)");
  test::match(errorsOf(base::JsonObject{{"id", "x"}, {"root", base::JsonObject{{"block", "act.passive"}}}}).join("\n"),
              R"(needs a "trigger" or something "standing")");
}

CL_TEST("act.passive price: an always-on stat bonus costs exactly what the Augment for it costs") {
  const base::Json passive = base::JsonObject{
      {"id", "edge"},
      {"root", base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}}}}}}};
  // 30 Weapon Power is two weapon Augments. The Program floor is the only thing on top.
  const double viaProgram = total({passive});
  const double viaAugment = total({}, {{"weapon", 2}});
  test::ok(viaProgram >= viaAugment, "a passive is never the cheaper way to a stat");
  test::ok(viaProgram - viaAugment <= 26, base::cat("only the minimum price of a Program apart: ", viaProgram, " against ", viaAugment));
  // And it compounds with purchased stats exactly as the Augment does.
  test::equal(total({passive}, {{"fireRate", 5}}) - total({}, {{"fireRate", 5}, {"weapon", 2}}), viaProgram - viaAugment);
}

CL_TEST("act.channel resolver: start, ticks and end run on time; the owner stands still") {
  const auto s = duel();
  const auto b = operative(s, B);
  const auto beam = base::make<ProgramDef>(
      {.id = "beam",
       .root = base::JsonObject{
           {"block", "act.channel"},
           {"seconds", 2},
           {"interval", 0.5},
           {"charges", QUICK()},
           {"onStart", base::JsonArray{base::JsonObject{
                           {"block", "del.target_enemy"},
                           {"range", 10},
                           {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 1}, {"type", "override"}}}}}}},
           {"onTick", base::JsonArray{base::JsonObject{
                          {"block", "del.target_enemy"},
                          {"range", 10},
                          {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}}},
           {"onComplete", base::JsonArray{base::JsonObject{
                              {"block", "del.target_enemy"},
                              {"range", 10},
                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}}}});
  equip(s, A, {beam});
  const auto c = cast(s, A, "beam", base::make<CastOptions>({.target = b}), 70);
  test::equal(c->reason, base::none);
  // 1 at the start, 3 ticks of 10 (at 0.5, 1.0, 1.5 s), 100 at the end (2.0 s).
  test::equal(totalDamage(c->log, b), 131);
  test::equal(s->world->players[A]->channel, base::none);
}

CL_TEST("act.channel resolver: the owner's own move ends it, and damage ends a breakable one; neither completes") {
  for (const auto& how : base::Array<std::string>{"move", "damage"}) {
    const auto s = duel();
    const auto a = operative(s, A);
    const auto b = operative(s, B);
    const auto up = base::make<ProgramDef>({.id = "up",
                                            .root = base::JsonObject{{"block", "act.channel"},
                                                                     {"seconds", 3},
                                                                     {"breaksOnDamage", true},
                                                                     {"charges", QUICK()},
                                                                     {"onComplete", base::JsonArray{base::JsonObject{{"block", "mob.teleport"}}}}}});
    equip(s, A, {up});
    test::equal(cast(s, A, "up")->reason, base::none);
    test::ok(s->world->players[A]->channel != base::none);
    if (how == "move") {
      send(s, A, base::make<CommandMove>({.x = 34, .y = 17}));
      runUntilApplied(s);
    } else {
      hit(s, a, 5, b);
      run(s, 1);
    }
    test::equal(s->world->players[A]->channel, base::none, how);
    run(s, 100);
    test::ok(a->x > 30, base::cat(how, ": it did not teleport home"));
  }
}

CL_TEST("act.channel price: the same effect is cheaper behind a channel, and cheaper still if damage breaks it") {
  const auto nuke = base::JsonArray{base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}};
  const double instant = total({base::toJson(active("n", nuke, {{"charges", TIME_10()}}))});
  const auto channel = [&](bool breaks) {
    return total({base::JsonObject{
        {"id", "n"},
        {"root",
         base::JsonObject{{"block", "act.channel"}, {"seconds", 3}, {"breaksOnDamage", breaks}, {"charges", TIME_10()}, {"onComplete", nuke}}}}});
  };
  test::ok(channel(false) < instant, base::cat(channel(false), " against ", instant));
  test::ok(channel(true) < channel(false));
}

CL_TEST("act.toggle resolver: on by a cast, off by a second one, off when the upkeep cannot be paid; groups are exclusive") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto stance = [&](std::string id, std::string stat, double amount) {
    return base::make<ProgramDef>(
        {.id = id,
         .root = base::JsonObject{{"block", "act.toggle"},
                                  {"group", "stance"},
                                  {"charges", QUICK()},
                                  {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", 30}}},
                                  {"while", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", stat}, {"amount", amount}}}}}});
  };
  equip(s, A, {stance("fury", "weaponPower", 40), stance("guard", "plating", 40)});
  test::equal(cast(s, A, "fury", base::make<CastOptions>({}), 1)->reason, base::none);
  test::equal(a->atkDamage, 90);
  const double en = a->en;
  run(s, 30);
  // 30 Energy per second upkeep against 10 per second regeneration.
  test::ok(base::abs(en - a->en - 20) < 0.01, base::cat("a second of upkeep: ", en - a->en));
  recharge(s, A);
  test::equal(cast(s, A, "guard", base::make<CastOptions>({}), 1)->reason, base::none);
  test::deepEqual(base::Array<double>{a->atkDamage, a->plating}, base::Array<double>{50, 60}, "the other stance of the group went off");
  test::equal(cast(s, A, "guard", base::make<CastOptions>({}), 1)->reason, base::none);
  test::equal(a->plating, 20, "a second cast switches it off");
  recharge(s, A);
  cast(s, A, "fury", base::make<CastOptions>({}), 1);
  run(s, 30 * 6);
  test::equal(a->atkDamage, 50, "out of Energy: the toggle switched itself off");
  test::equal(programState(s, A, "fury")->live, base::none);
}

CL_TEST("act.toggle price: what a toggle holds is priced like the stat itself; the upkeep buys a discount") {
  const auto stance = [&](double upkeep) {
    return base::JsonObject{
        {"id", "fury"},
        {"root", base::JsonObject{{"block", "act.toggle"},
                                  {"charges", QUICK()},
                                  {"upkeep", base::JsonObject{{"block", "res.cost"}, {"energy", upkeep}}},
                                  {"while", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 30}}}}}}};
  };
  const double free = total({stance(0)});
  test::ok(free >= total({}, {{"weapon", 2}}), "never cheaper than the Augments for the same stat");
  test::ok(total({stance(40)}) <= free, "upkeep cannot make it dearer");
}

CL_TEST("act.charges resolver: a new Program starts empty, fills up to its maximum and banks nothing beyond") {
  const auto s = duel();
  const auto b = operative(s, B);
  const auto two = active("two", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}},
                          {{"charges", base::JsonObject{{"block", "act.charges"},
                                                        {"max", 2},
                                                        {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 2}}}}}}});
  equip(s, A, {two}, {}, false);
  const auto ps = programState(s, A, "two");
  test::equal(ps->charges, 0, "bought empty");
  test::equal(cast(s, A, "two", base::make<CastOptions>({.target = b}))->reason, "noCharge");
  run(s, 60);
  test::equal(ps->charges, 1, "one charge per 2 s");
  run(s, 300);
  test::deepEqual(base::Array<double>{ps->charges, ps->fill}, base::Array<double>{2, 0}, "full: no progress is banked");
  test::equal(cast(s, A, "two", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal(cast(s, A, "two", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal(cast(s, A, "two", base::make<CastOptions>({.target = b}))->reason, "noCharge");
}

CL_TEST("act.charges price: more stored charges cost more, a faster source costs more") {
  const auto prog = [&](double max, double seconds) {
    return base::toJson(
        active("p", {base::JsonObject{{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{HIT_50()}}}},
               {{"charges", base::JsonObject{{"block", "act.charges"},
                                             {"max", max},
                                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", seconds}}}}}}}));
  };
  test::ok(total({prog(2, 20)}) > total({prog(1, 20)}) * 1.3, "a second charge is a second use per fight");
  test::ok(total({prog(1, 5)}) > total({prog(1, 20)}) * 1.3);
  test::ok(total({prog(1, 5)}) < total({prog(1, 20)}) * 4, "but four times the rate is less than four times the price");
}

static base::Ref<ProgramDef> COMBO() {
  static thread_local const auto value = active(
      "combo",
      {base::JsonObject{{"block", "del.target_enemy"},
                        {"range", 10},
                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}},
      {{"recast",
        base::JsonObject{
            {"block", "act.recast"},
            {"window", 2},
            {"stages",
             base::JsonArray{base::JsonObject{{"block", "act.stage"},
                                              {"do", base::JsonArray{base::JsonObject{
                                                         {"block", "del.target_enemy"},
                                                         {"range", 10},
                                                         {"effects", base::JsonArray{base::JsonObject{
                                                                         {"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}}}},
                             base::JsonObject{{"block", "act.stage"},
                                              {"do", base::JsonArray{base::JsonObject{
                                                         {"block", "del.nova"},
                                                         {"radius", 12},
                                                         {"effects", base::JsonArray{base::JsonObject{
                                                                         {"block", "dmg.direct"}, {"amount", 40}, {"type", "override"}}}}}}}}}}}}});
  return value;
}

CL_TEST("act.recast resolver: further casts inside the window need no charge and run the stages in order") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A, {COMBO()});
  const auto ps = programState(s, A, "combo");
  test::equal(totalDamage(cast(s, A, "combo", base::make<CastOptions>({.target = b}))->log, b), 10);
  test::equal(ps->charges, 0);
  test::equal(totalDamage(cast(s, A, "combo", base::make<CastOptions>({.target = b}))->log, b), 20, "second cast: stage 1, without a charge");
  test::equal(totalDamage(cast(s, A, "combo")->log, b), 40, "third cast: stage 2, which needs no target");
  test::equal(cast(s, A, "combo", base::make<CastOptions>({.target = b}))->reason, "noCharge", "the chain is over");
}

CL_TEST("act.recast price: every further cast adds its value") {
  const auto first = active(
      "combo", {base::JsonObject{{"block", "del.target_enemy"},
                                 {"range", 10},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}});
  test::ok(total({base::toJson(COMBO())}) > total({base::toJson(first)}) * 3, "10 + 20 + 40 against 10");
}

CL_TEST("act.stage resolver: the window closes; after it the next cast starts over and needs a charge") {
  const auto s = duel();
  const auto b = operative(s, B);
  equip(s, A, {COMBO()});
  cast(s, A, "combo", base::make<CastOptions>({.target = b}));
  run(s, 75);
  recharge(s, A);
  test::equal(totalDamage(cast(s, A, "combo", base::make<CastOptions>({.target = b}))->log, b), 10, "stage 0 again, not stage 1");
  test::equal(programState(s, A, "combo")->charges, 0);
}

CL_TEST("act.stage price: a stage is priced like the same children in a cast of their own") {
  const auto stageOnly = COMBO()->root;
  const auto asCast = active("s", stageOnly["recast"]["stages"].asArray()[0]["do"].asArray());
  const auto withOne =
      active("combo",
             {base::JsonObject{{"block", "del.target_enemy"},
                               {"range", 10},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}},
             {{"recast",
               base::JsonObject{{"block", "act.recast"}, {"window", 2}, {"stages", base::JsonArray{stageOnly["recast"]["stages"].asArray()[0]}}}}});
  const auto base_ = active(
      "combo", {base::JsonObject{{"block", "del.target_enemy"},
                                 {"range", 10},
                                 {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 10}, {"type", "override"}}}}}});
  // Compared before the burst term and excluding the per-Program base fee (`programFloor` = 25): a stage inside
  // the same Program shares its base fee rather than paying a second slot fee.
  test::ok(base::abs(withoutBurst({base::toJson(withOne)}) - withoutBurst({base::toJson(base_)}) - (withoutBurst({base::toJson(asCast)}) - 25)) <= 1);
}

CL_TEST("res.cost resolver: a cast pays Bandwidth, Energy and Integrity, and is refused if it cannot") {
  const auto s = duel();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(
      s, A,
      {targeted("zap", {HIT_50()}, 10, {{"cost", base::JsonObject{{"block", "res.cost"}, {"bandwidth", 120}, {"energy", 30}, {"integrity", 100}}}})});
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::ok(base::abs(a->bw - 180) < 1 && base::abs(a->en - 70) < 2 && base::abs(a->hp - 500) < 1, base::cat(a->bw, " ", a->en, " ", a->hp));
  test::equal(a->hurtTick, -1, "Integrity paid as a cost is not damage");
  recharge(s, A);
  cast(s, A, "zap", base::make<CastOptions>({.target = b}));
  recharge(s, A);
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, "noBandwidth");
  a->bw = 300;
  a->hp = 90;
  test::equal(cast(s, A, "zap", base::make<CastOptions>({.target = b}))->reason, "noIntegrity", "a cost cannot kill its owner");
  test::equal(programState(s, A, "zap")->charges, 1, "a refused cast spends nothing");
}

CL_TEST("res.cost price: runtime costs lower the price, but never below half") {
  const auto prog = [&](base::Record<double> cost) {
    const base::JsonObject runtimeCost{{"block", "res.cost"}};
    runtimeCost.assign(base::toJson(cost).asObject());
    return base::toJson(targeted("zap", {HIT_50()}, 10, {{"cost", runtimeCost}}));
  };
  const double free = total({prog({})});
  test::ok(total({prog({{"bandwidth", 30}})}) < free);
  test::ok(total({prog({{"integrity", 30}})}) < total({prog({{"bandwidth", 30}})}), "Integrity is the dearest currency");
  test::ok(total({prog({{"energy", 30}})}) > total({prog({{"bandwidth", 30}})}), "Energy the cheapest");
  // The cap is on what the Program itself is worth. The burst term reads the damage per fight, which no runtime
  // cost changes, and stays as it is.
  // The cap is on the Program's variable value above the base fee (`programFloor` = 25); the smooth knee approaches
  // half asymptotically without flattening into a cliff.
  const auto dear = prog({{"bandwidth", 1000}, {"integrity", 2000}});
  const double baseVar = withoutBurst({prog({})}) - 25;
  const double dearVar = withoutBurst({dear}) - 25;
  test::ok(dearVar >= baseVar * 0.5 - 1 && dearVar <= baseVar * 0.55 + 1,
           base::cat("capped near half the variable price: ", dearVar, " of ", baseVar));
  test::ok(base::abs(termCredits(price({dear}), BURST) - termCredits(price({prog({})}), BURST)) < 1e-9, "the burst term is not discounted");
}

}  // namespace cl::sim
