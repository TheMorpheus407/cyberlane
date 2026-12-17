// Wave 8 Expensive Signature Block tests: def.revive, def.rewind, cc.time_stop, cc.banish, frm.stance,
// st.steal, cd.reset — including spec v3 section 7 revive rules and cd.reset anti-loop checks.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("def.revive resolver: prevents death (no bounty, no death count, no trg.on_death), enters stasis, restores hpPct") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto rev = active("rev", {base::JsonObject{{"block", "def.revive"}, {"seconds", 5}, {"delay", 1.5}, {"hpPct", 0.5}}});
  const auto martyr = base::make<ProgramDef>(
      {.id = "martyr",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.on_death"},
                                        {"effects", base::JsonArray{base::JsonObject{
                                                        {"block", "del.nova"},
                                                        {"radius", 6},
                                                        {"effects", base::JsonArray{base::JsonObject{
                                                                        {"block", "dmg.direct"}, {"amount", 200}, {"type", "override"}}}}}}}}}}});
  equip(s, A, {rev, martyr});
  place(s, a, 38, 20);
  place(s, b, 41, 20);
  const double bCredits0 = s->world->players[B]->credits;
  const double bHp0 = b->hp;
  cast(s, A, "rev");
  run(s, 3);
  // Deal lethal damage to A!
  hit(s, a, 9999, b, DamageType::override_);
  run(s, 5);
  test::equal(a->alive, true, "revive prevented death");
  test::equal(s->world->players[A]->deaths, 0, "no death counted");
  test::equal(s->world->players[B]->kills, 0, "no kill credited");
  test::equal(s->world->players[B]->credits - bCredits0 < 50, true, "no kill bounty paid");
  test::ok(bHp0 - b->hp < 5, "trg.on_death did NOT fire on prevented death");
  test::ok(s->world->statuses.some([&](base::Ref<Status> st) { return st->targetId == a->id && st->kind == StatusKind::reviving; }),
           "in reviving stasis");
  // Wait out the 1.5 s stasis delay -> Integrity restored to 50% maxHp!
  run(s, 50);
  test::ok(a->hp >= a->maxHp * 0.48, base::cat("restored ~50% Integrity on revival: hp=", base::toFixed(a->hp, 1), "/", a->maxHp));
}

CL_TEST("def.revive price: very expensive and scales with hpPct and window duration") {
  const auto base_ = active("r0", {base::JsonObject{{"block", "def.revive"}, {"seconds", 2}, {"delay", 3}, {"hpPct", 0.3}}});
  const auto moreHp = active("r1", {base::JsonObject{{"block", "def.revive"}, {"seconds", 2}, {"delay", 3}, {"hpPct", 0.7}}});
  const auto longerWin = active("r2", {base::JsonObject{{"block", "def.revive"}, {"seconds", 8}, {"delay", 3}, {"hpPct", 0.3}}});
  const auto fasterDelay = active("r3", {base::JsonObject{{"block", "def.revive"}, {"seconds", 2}, {"delay", 1.5}, {"hpPct", 0.3}}});
  test::ok(total({base::toJson(base_)}) > 300, "base revive is expensive");
  test::ok(total({base::toJson(moreHp)}) > total({base::toJson(base_)}), "higher hpPct costs more");
  test::ok(total({base::toJson(longerWin)}) > total({base::toJson(base_)}), "longer window costs more");
  test::ok(total({base::toJson(fasterDelay)}) > total({base::toJson(base_)}), "shorter stasis delay costs more");
}

CL_TEST("def.rewind resolver: restores past position and higher Integrity, cleanses debuffs") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {active("rew", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 2}, {"keepHigherHp", true}}})});
  equip(s, B,
        {active("hex",
                {base::JsonObject{
                    {"block", "del.target_enemy"},
                    {"range", 12},
                    {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.5}, {"seconds", 5}},
                                                base::JsonObject{{"block", "st.debuff"}, {"stat", "plating"}, {"amount", 25}, {"seconds", 5}}}}}})});
  place(s, a, 35, 20);
  place(s, b, 50, 20);
  // Run 60 ticks (2 s) so history records (35, 20, 600).
  run(s, 60);
  // Move A far away, damage A heavily, and apply hostile slow + plating shred debuffs.
  place(s, a, 46, 20);
  a->hp = 120;
  cast(s, B, "hex", base::make<CastOptions>({.target = a}));
  run(s, 3);
  test::ok(a->plating < a->basePlating, "debuff active before rewind");
  cast(s, A, "rew");
  run(s, 3);
  test::ok(base::abs(a->x - 35) < 1.5, base::cat("rewound back to past position: a.x=", base::toFixed(a->x, 2)));
  test::ok(a->hp >= 580, base::cat("rewound back to past Integrity: hp=", base::toFixed(a->hp, 1)));
  test::equal(a->plating, a->basePlating, "def.rewind cleansed hostile debuff");
  test::equal(s->world->statuses.filter([&](base::Ref<Status> st) { return st->targetId == a->id && st->kind == StatusKind::slow; }).length(), 0,
              "def.rewind cleansed slow");
}

CL_TEST("def.rewind price: scales with look-back seconds, keepHigherHp, and Integrity synergy") {
  const auto base_ = active("w0", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 1}, {"keepHigherHp", false}}});
  const auto longer = active("w1", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 4}, {"keepHigherHp", false}}});
  const auto keepHp = active("w2", {base::JsonObject{{"block", "def.rewind"}, {"seconds", 1}, {"keepHigherHp", true}}});
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer look-back costs more");
  test::ok(total({base::toJson(keepHp)}) > total({base::toJson(base_)}), "keepHigherHp costs more");
  const double baseDelta = total({base::toJson(base_)}) - total({});
  const double tankDelta = total({base::toJson(base_)}, {{"integrity", 6}}) - total({}, {{"integrity", 6}});
  test::ok(tankDelta > baseDelta, base::cat("higher Integrity increases def.rewind marginal price (", tankDelta, " > ", baseDelta, ")"));
}

CL_TEST("cc.time_stop resolver: freezes enemies inside dome while caster moves and acts freely") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {active("ts", {base::JsonObject{{"block", "cc.time_stop"}, {"range", 10}, {"radius", 4}, {"seconds", 2.5}, {"alliesFrozen", true}}})});
  place(s, a, 40, 20);
  place(s, b, 42, 20);
  cast(s, A, "ts", base::make<CastOptions>({.x = 41, .y = 20}));
  run(s, 6);
  test::ok(base::bitAnd(b->cc, 1) != 0, "enemy inside time_stop dome is frozen (CC_STUN)");
  test::equal(a->cc, 0, "caster inside own time_stop dome is NOT frozen");
}

CL_TEST("cc.time_stop price: grows with radius, duration, and exempting allies") {
  const auto base_ =
      active("t0", {base::JsonObject{{"block", "cc.time_stop"}, {"range", 6}, {"radius", 2.5}, {"seconds", 1.5}, {"alliesFrozen", true}}});
  const auto wider =
      active("t1", {base::JsonObject{{"block", "cc.time_stop"}, {"range", 6}, {"radius", 5.5}, {"seconds", 1.5}, {"alliesFrozen", true}}});
  const auto longer =
      active("t2", {base::JsonObject{{"block", "cc.time_stop"}, {"range", 6}, {"radius", 2.5}, {"seconds", 4}, {"alliesFrozen", true}}});
  const auto safeAllies =
      active("t3", {base::JsonObject{{"block", "cc.time_stop"}, {"range", 6}, {"radius", 2.5}, {"seconds", 1.5}, {"alliesFrozen", false}}});
  test::ok(total({base::toJson(wider)}) > total({base::toJson(base_)}), "wider radius costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer duration costs more");
  test::ok(total({base::toJson(safeAllies)}) > total({base::toJson(base_)}), "exempting allies costs more");
}

CL_TEST("cc.banish resolver: places enemy in hostile stasis (invulnerable + unable to act) and runs onEnd on return") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("ban", {base::JsonObject{
                           {"block", "del.target_enemy"},
                           {"range", 10},
                           {"effects", base::JsonArray{base::JsonObject{
                                           {"block", "cc.banish"},
                                           {"seconds", 1},
                                           {"onEnd", base::JsonArray{base::JsonObject{
                                                         {"block", "del.nova"},
                                                         {"radius", 3},
                                                         {"effects", base::JsonArray{base::JsonObject{
                                                                         {"block", "dmg.direct"}, {"amount", 90}, {"type", "override"}}}}}}}}}}}})});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double b0 = b->hp;
  cast(s, A, "ban", base::make<CastOptions>({.target = b}));
  run(s, 3);
  // During banish, target is invulnerable to incoming damage.
  hit(s, b, 200, a, DamageType::override_);
  test::ok(b0 - b->hp < 5, "banished target ignores damage while in stasis");
  // After 1 s banish ends, onEnd explosion hits!
  run(s, 35);
  test::ok(b0 - b->hp > 70, base::cat("onEnd burst resolved when banish ended: lost ", base::toFixed(b0 - b->hp, 1)));
}

CL_TEST("cc.banish price: grows with duration and onEnd payload") {
  const auto short_ = active("b1", {base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 7},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.banish"}, {"seconds", 1}}}}}});
  const auto long_ = active("b2", {base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 7},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "cc.banish"}, {"seconds", 3.5}}}}}});
  const auto withEnd = active(
      "b3", {base::JsonObject{
                {"block", "del.target_enemy"},
                {"range", 7},
                {"effects", base::JsonArray{base::JsonObject{
                                {"block", "cc.banish"},
                                {"seconds", 1},
                                {"onEnd", base::JsonArray{base::JsonObject{
                                              {"block", "del.nova"},
                                              {"radius", 3},
                                              {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}}}}}}}}}}}});
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}), "longer banish costs more");
  test::ok(total({base::toJson(withEnd)}) > total({base::toJson(short_)}), "onEnd payload raises banish price");
}

CL_TEST("frm.stance resolver: raises gainStat while lowering tradeStat simultaneously") {
  const auto s = scene();
  const auto a = operative(s, A);
  equip(s, A,
        {active("st", {base::JsonObject{{"block", "frm.stance"},
                                        {"gainStat", "weaponPower"},
                                        {"gainAmount", 40},
                                        {"tradeStat", "plating"},
                                        {"tradeAmount", 15},
                                        {"seconds", 5}}})});
  place(s, a, 38, 20);
  const double wp0 = a->atkDamage;
  const double pl0 = a->plating;
  cast(s, A, "st");
  run(s, 3);
  test::equal(a->atkDamage, wp0 + 40, "gainStat increased");
  test::equal(a->plating, pl0 - 15, "tradeStat reduced");
}

CL_TEST("frm.stance price: grows with gainAmount and lowers with larger tradeAmount") {
  const auto base_ = active(
      "f0",
      {base::JsonObject{
          {"block", "frm.stance"}, {"gainStat", "weaponPower"}, {"gainAmount", 30}, {"tradeStat", "plating"}, {"tradeAmount", 10}, {"seconds", 6}}});
  const auto moreGain = active(
      "f1",
      {base::JsonObject{
          {"block", "frm.stance"}, {"gainStat", "weaponPower"}, {"gainAmount", 80}, {"tradeStat", "plating"}, {"tradeAmount", 10}, {"seconds", 6}}});
  const auto moreTrade = active(
      "f2",
      {base::JsonObject{
          {"block", "frm.stance"}, {"gainStat", "weaponPower"}, {"gainAmount", 30}, {"tradeStat", "plating"}, {"tradeAmount", 50}, {"seconds", 6}}});
  test::ok(total({base::toJson(moreGain)}) > total({base::toJson(base_)}), "larger gainAmount costs more");
  test::ok(total({base::toJson(moreTrade)}) < total({base::toJson(base_)}), "larger tradeAmount lowers price");
}

CL_TEST("st.steal resolver: drains stat from target and adds equal bonus to caster") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A,
        {active("stl",
                {base::JsonObject{{"block", "del.target_enemy"},
                                  {"range", 10},
                                  {"effects", base::JsonArray{base::JsonObject{
                                                  {"block", "st.steal"}, {"stat", "weaponPower"}, {"pct", 0.2}, {"flat", 10}, {"seconds", 5}}}}}})});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double a0 = a->atkDamage;
  const double b0 = b->atkDamage;  // 50 -> steals 10 + 0.2 * 50 = 20
  cast(s, A, "stl", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::equal(a->atkDamage, a0 + 20, "caster gained stolen Weapon Power");
  test::equal(b->atkDamage, b0 - 20, "target lost stolen Weapon Power");
}

CL_TEST("st.steal price: grows with pct, flat and duration") {
  const auto base_ =
      active("s0", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 7},
                                     {"effects", base::JsonArray{base::JsonObject{
                                                     {"block", "st.steal"}, {"stat", "weaponPower"}, {"pct", 0.05}, {"flat", 5}, {"seconds", 2}}}}}});
  const auto morePct =
      active("s1", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 7},
                                     {"effects", base::JsonArray{base::JsonObject{
                                                     {"block", "st.steal"}, {"stat", "weaponPower"}, {"pct", 0.25}, {"flat", 5}, {"seconds", 2}}}}}});
  const auto moreFlat = active(
      "s2", {base::JsonObject{{"block", "del.target_enemy"},
                              {"range", 7},
                              {"effects", base::JsonArray{base::JsonObject{
                                              {"block", "st.steal"}, {"stat", "weaponPower"}, {"pct", 0.05}, {"flat", 40}, {"seconds", 2}}}}}});
  const auto longer =
      active("s3", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 7},
                                     {"effects", base::JsonArray{base::JsonObject{
                                                     {"block", "st.steal"}, {"stat", "weaponPower"}, {"pct", 0.05}, {"flat", 5}, {"seconds", 8}}}}}});
  test::ok(total({base::toJson(morePct)}) > total({base::toJson(base_)}), "higher pct costs more");
  test::ok(total({base::toJson(moreFlat)}) > total({base::toJson(base_)}), "higher flat costs more");
  test::ok(total({base::toJson(longer)}) > total({base::toJson(base_)}), "longer duration costs more");
}

CL_TEST("cd.reset resolver: restores charges on other Programs without resetting itself or another cd.reset") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto nuke = active("nuke", {base::JsonObject{{"block", "del.target_enemy"},
                                                     {"range", 10},
                                                     {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}});
  const auto r1 = active("r1", {base::JsonObject{{"block", "cd.reset"}, {"charges", 1}}});
  const auto r2 = active("r2", {base::JsonObject{{"block", "cd.reset"}, {"charges", 1}}});
  equip(s, A, {nuke, r1, r2});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  cast(s, A, "nuke", base::make<CastOptions>({.target = b}));
  s->world->players[A]->programs[2]->charges = 0;  // r2 spent
  test::equal(s->world->players[A]->programs[0]->charges, 0, "nuke spent");
  cast(s, A, "r1");
  run(s, 3);
  test::equal(s->world->players[A]->programs[0]->charges, 1, "nuke charge restored by cd.reset");
  test::equal(s->world->players[A]->programs[1]->charges, 0, "cd.reset did NOT reset itself");
  test::equal(s->world->players[A]->programs[2]->charges, 0, "cd.reset did NOT reset another cd.reset");
}

CL_TEST("cd.reset price: synergises across the build's other active Programs") {
  const auto reset = active("rst", {base::JsonObject{{"block", "cd.reset"}, {"charges", 1}}},
                            {{"charges", base::JsonObject{{"block", "act.charges"},
                                                          {"max", 1},
                                                          {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 60}}}}}}});
  const auto nuke = active("nk", {base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 8},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 180}}}}}});
  const double alone = total({base::toJson(reset)}) - total({});
  const double paired = total({base::toJson(reset), base::toJson(nuke)}) - total({base::toJson(nuke)});
  test::ok(paired > alone, base::cat("cd.reset costs more alongside expensive active Programs (", paired, " > ", alone, ")"));
}

}  // namespace cl::sim
