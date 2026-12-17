// Wave 2 Control tests (part 2): blind, disarm, ground, tether, break.
#include "base/test.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("cc.blind resolver: causes target's basic attacks to miss while its Programs still land") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto blind = active("blind", {base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 10},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.blind"}, {"seconds", 3}}}}}});
  equip(s, A, {blind});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "blind", base::make<CastOptions>({.target = b}));
  const double aHp0 = a->hp;
  hit(s, a, 90, b, DamageType::override_, SourceKind::basicAttack);
  test::equal(a->hp, aHp0, "blinded basic attack missed");
  hit(s, a, 50, b, DamageType::override_, SourceKind::program);
  test::equal(a->hp, aHp0 - 50, "Program still hits while blinded");
  run(s, 1);
}

CL_TEST("cc.blind price: grows with duration") {
  const auto b1 = active(
      "b1", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.blind"}, {"seconds", 1}}}}}});
  const auto b2 = active(
      "b2", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.blind"}, {"seconds", 3}}}}}});
  test::ok(total({base::toJson(b2)}) > total({base::toJson(b1)}));
}

CL_TEST("cc.disarm resolver: stops target from firing basic attacks while allowing Programs") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto disarm = active("disarm", {base::JsonObject{{"block", "del.target_enemy"},
                                                         {"range", 10},
                                                         {"effects", base::JsonArray{base::JsonObject{{"block", "cc.disarm"}, {"seconds", 2}}}}}});
  const auto bolt = active(
      "bolt", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 75}, {"type", "override"}}}}}});
  equip(s, A, {disarm});
  equip(s, B, {bolt});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "disarm", base::make<CastOptions>({.target = b}));
  const double aHp0 = a->hp;
  orderAttack(s, B, a);
  run(s, 20);
  test::equal(a->hp, aHp0, "disarmed unit cannot fire basic attacks");
  cast(s, B, "bolt", base::make<CastOptions>({.target = a}));
  run(s, 3);
  test::ok(aHp0 - a->hp >= 70, "disarmed unit can still cast Programs");
}

CL_TEST("cc.disarm price: grows with duration") {
  const auto d1 = active("d1", {base::JsonObject{{"block", "del.target_enemy"},
                                                 {"range", 6},
                                                 {"effects", base::JsonArray{base::JsonObject{{"block", "cc.disarm"}, {"seconds", 1}}}}}});
  const auto d2 = active("d2", {base::JsonObject{{"block", "del.target_enemy"},
                                                 {"range", 6},
                                                 {"effects", base::JsonArray{base::JsonObject{{"block", "cc.disarm"}, {"seconds", 3}}}}}});
  test::ok(total({base::toJson(d2)}) > total({base::toJson(d1)}));
}

CL_TEST("cc.ground resolver: blocks blinks and dashes while permitting non-mobility casts") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto ground = active("ground", {base::JsonObject{{"block", "del.target_enemy"},
                                                         {"range", 10},
                                                         {"effects", base::JsonArray{base::JsonObject{{"block", "cc.ground"}, {"seconds", 3}}}}}});
  const auto blink = active("blink", {base::JsonObject{{"block", "mob.blink"}, {"distance", 5}}});
  const auto shield = active("shield", {base::JsonObject{{"block", "def.shield"}, {"amount", 80}, {"seconds", 2}}});
  equip(s, A, {ground});
  equip(s, B, {blink, shield});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "ground", base::make<CastOptions>({.target = b}));
  const double bx0 = b->x;
  cast(s, B, "blink", base::make<CastOptions>({.x = 47, .y = 20}));
  test::equal(b->x, bx0, "grounded unit cannot blink");
  cast(s, B, "shield");
  test::ok(b->shield >= 80, "non-mobility Program still works while grounded");
}

CL_TEST("cc.ground price: grows with duration") {
  const auto g1 = active("g1", {base::JsonObject{{"block", "del.target_enemy"},
                                                 {"range", 6},
                                                 {"effects", base::JsonArray{base::JsonObject{{"block", "cc.ground"}, {"seconds", 1}}}}}});
  const auto g2 = active("g2", {base::JsonObject{{"block", "del.target_enemy"},
                                                 {"range", 6},
                                                 {"effects", base::JsonArray{base::JsonObject{{"block", "cc.ground"}, {"seconds", 4}}}}}});
  test::ok(total({base::toJson(g2)}) > total({base::toJson(g1)}));
}

CL_TEST("cc.tether resolver: triggers onHold if target stays in range, snaps harmlessly if target escapes") {
  const auto tether =
      active("chain",
             {base::JsonObject{
                 {"block", "del.target_enemy"},
                 {"range", 8},
                 {"effects", base::JsonArray{base::JsonObject{
                                 {"block", "cc.tether"},
                                 {"to", "caster"},
                                 {"seconds", 1},
                                 {"breakRange", 5},
                                 {"onHold", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}}}});

  // Case 1: stays within 5 m -> takes 100 damage after 1 s.
  const auto s1 = scene();
  equip(s1, A, {tether});
  place(s1, operative(s1, A), 40, 20);
  place(s1, operative(s1, B), 43, 20);
  const double hp1 = operative(s1, B)->hp;
  cast(s1, A, "chain", base::make<CastOptions>({.target = operative(s1, B)}));
  run(s1, 35);
  test::ok(hp1 - operative(s1, B)->hp > 90, "tether held and fired onHold");

  // Case 2: moves past 5 m before 1 s -> snaps without firing onHold.
  const auto s2 = scene();
  equip(s2, A, {tether});
  place(s2, operative(s2, A), 40, 20);
  place(s2, operative(s2, B), 43, 20);
  const double hp2 = operative(s2, B)->hp;
  cast(s2, A, "chain", base::make<CastOptions>({.target = operative(s2, B)}));
  place(s2, operative(s2, B), 50, 20);
  run(s2, 35);
  test::equal(hp2 - operative(s2, B)->hp, 0, "tether snapped when target left breakRange");
}

CL_TEST("cc.tether price: wider breakRange and shorter fuse cost more") {
  const auto make = [&](double seconds, double breakRange) {
    return active("t", {base::JsonObject{{"block", "del.target_enemy"},
                                         {"range", 8},
                                         {"effects", base::JsonArray{base::JsonObject{
                                                         {"block", "cc.tether"},
                                                         {"to", "caster"},
                                                         {"seconds", seconds},
                                                         {"breakRange", breakRange},
                                                         {"onHold", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}}}}}}});
  };
  test::ok(total({base::toJson(make(1.5, 9))}) > total({base::toJson(make(1.5, 4))}), "wider breakRange harder to escape -> higher price");
  test::ok(total({base::toJson(make(0.75, 6))}) > total({base::toJson(make(3, 6))}), "shorter fuse harder to escape -> higher price");
}

CL_TEST("cc.break resolver: suspends target's passive standing bonuses and on-hit Daemons for duration") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto brk = active("brk", {base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 10},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "cc.break"}, {"seconds", 2}}}}}});
  const auto passivePower = base::make<ProgramDef>(
      {.id = "pow",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"standing", base::JsonArray{base::JsonObject{{"block", "st.buff"}, {"stat", "weaponPower"}, {"amount", 50}}}}}});
  const auto onHit = base::make<ProgramDef>(
      {.id = "spark",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.on_attack_hit"},
                                                             {"affects", base::JsonArray{"operative"}},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}}});
  equip(s, A, {brk});
  equip(s, B, {passivePower, onHit});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  run(s, 2);
  test::equal(b->atkDamage, 100, "standing Daemon active before Break");

  cast(s, A, "brk", base::make<CastOptions>({.target = b}));
  test::equal(b->atkDamage, 50, "standing Daemon weaponPower suspended during Break");
  const double aHp0 = a->hp;
  hit(s, a, 10, b, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  test::ok(aHp0 - a->hp < 20, base::cat("on-hit Daemon suppressed during Break: dmg=", base::toFixed(aHp0 - a->hp, 1)));

  // Once Break expires, standing Daemon returns automatically.
  run(s, 70);
  test::equal(b->atkDamage, 100, "standing Daemon restored after Break expires");
}

CL_TEST("cc.break price: grows with duration") {
  const auto k1 = active(
      "k1", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.break"}, {"seconds", 1}}}}}});
  const auto k2 = active(
      "k2", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.break"}, {"seconds", 4}}}}}});
  test::ok(total({base::toJson(k2)}) > total({base::toJson(k1)}));
}

}  // namespace cl::sim
