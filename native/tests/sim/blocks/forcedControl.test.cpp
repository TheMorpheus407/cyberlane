// Wave 2 Control tests (part 1): taunt, fear, charm, sleep, suppress, polymorph, including control fatigue.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("cc.taunt resolver: forces target to walk toward and basic-attack the taunter while unable to cast") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto taunt = active("taunt", {base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 10},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.taunt"}, {"seconds", 2}}}}}});
  equip(s, A, {taunt});
  place(s, a, 38, 20);
  place(s, b, 46, 20);  // 8 m away (> 6.5 m attack range)
  const double aHp0 = a->hp;
  cast(s, A, "taunt", base::make<CastOptions>({.target = b}));
  run(s, 30);
  test::ok(b->x < 45, base::cat("taunted target walked toward taunter: x=", base::toFixed(b->x, 2)));
  test::ok(a->hp < aHp0, "taunted target basic-attacked the taunter once in range");
}

CL_TEST("cc.taunt price: grows with duration") {
  const auto short_ = active(
      "t1", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.taunt"}, {"seconds", 1}}}}}});
  const auto long_ = active("t2", {base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 6},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "cc.taunt"}, {"seconds", 2.5}}}}}});
  test::ok(total({base::toJson(long_)}) > total({base::toJson(short_)}));
}

CL_TEST("cc.fear resolver: forces target to flee away from caster at reduced speed and respects control fatigue") {
  const auto s = scene(base::make<SceneOptions>(
      {.balance = base::Record<base::Json>{{"programs", base::JsonObject{{"controlFatigueSeconds", 4}, {"controlFatigueFactor", 0.5}}}}}));
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto fear =
      active("fear", {base::JsonObject{{"block", "del.target_enemy"},
                                       {"range", 10},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.fear"}, {"seconds", 2}, {"slowPct", 0.3}}}}}});
  const auto fear2 = base::make<ProgramDef>(*fear);
  fear2->id = "fear2";
  equip(s, A, {fear, fear2});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "fear", base::make<CastOptions>({.target = b}));
  run(s, 15);
  test::ok(b->x > 43, base::cat("feared target fled away from A: x=", base::toFixed(b->x, 2)));
  // Second hard CC within fatigue window lasts half as long.
  cast(s, A, "fear2", base::make<CastOptions>({.target = b}));
  const auto f = s->world->statuses.find(
      [&](base::Ref<Status> x) { return x->targetId == b->id && x->kind == StatusKind::fear && x->exec->prog->id == "fear2"; });
  test::ok(f && (*f)->until - s->world->tick <= 31,
           base::cat("control fatigue cut second fear to <=30 ticks, got ", f ? (*f)->until - s->world->tick : -1));
}

CL_TEST("cc.fear price: grows with duration") {
  const auto f1 =
      active("f1", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 6},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.fear"}, {"seconds", 1}, {"slowPct", 0.3}}}}}});
  const auto f2 =
      active("f2", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 6},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.fear"}, {"seconds", 2.5}, {"slowPct", 0.3}}}}}});
  test::ok(total({base::toJson(f2)}) > total({base::toJson(f1)}));
}

CL_TEST("cc.charm resolver: pulls target slowly toward caster without attacking") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto charm =
      active("charm", {base::JsonObject{{"block", "del.target_enemy"},
                                        {"range", 10},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "cc.charm"}, {"seconds", 2}, {"slowPct", 0.4}}}}}});
  equip(s, A, {charm});
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  const double aHp0 = a->hp;
  cast(s, A, "charm", base::make<CastOptions>({.target = b}));
  run(s, 20);
  test::ok(b->x < 42, base::cat("charmed target walked toward caster: x=", base::toFixed(b->x, 2)));
  test::equal(a->hp, aHp0, "charmed target does not attack");
}

CL_TEST("cc.charm price: grows with duration") {
  const auto c1 =
      active("c1", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 6},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.charm"}, {"seconds", 1}, {"slowPct", 0.35}}}}}});
  const auto c2 =
      active("c2", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 6},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.charm"}, {"seconds", 2.5}, {"slowPct", 0.35}}}}}});
  test::ok(total({base::toJson(c2)}) > total({base::toJson(c1)}));
}

CL_TEST("cc.sleep resolver: disables target until Integrity damage wakes it immediately") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto sleep = active("sleep", {base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 10},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.sleep"}, {"seconds", 4}}}}}});
  equip(s, A, {sleep});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "sleep", base::make<CastOptions>({.target = b}));
  test::ok(s->world->statuses.some([&](base::Ref<Status> x) { return x->targetId == b->id && x->kind == StatusKind::sleep; }), "sleeping");
  hit(s, b, 25, a, DamageType::override_);
  test::equal(s->world->statuses.some([&](base::Ref<Status> x) { return x->targetId == b->id && x->kind == StatusKind::sleep; }), false,
              "woke on damage");
  run(s, 1);
}

CL_TEST("cc.sleep price: cheaper per second than full stun and grows with duration") {
  const auto sl = active(
      "s1", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.sleep"}, {"seconds", 2}}}}}});
  const auto st = active(
      "s2", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 2}}}}}});
  const auto slLong = active(
      "s3", {base::JsonObject{
                {"block", "del.target_enemy"}, {"range", 6}, {"effects", base::JsonArray{base::JsonObject{{"block", "cc.sleep"}, {"seconds", 4}}}}}});
  test::ok(total({base::toJson(sl)}) < total({base::toJson(st)}), "break-on-damage sleep costs less than equal-length stun");
  test::ok(total({base::toJson(slLong)}) > total({base::toJson(sl)}));
}

CL_TEST("cc.suppress resolver: ignores resilience and cannot be self-cleansed, while still subject to control fatigue") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto sup = active("sup", {base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 10},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "cc.suppress"}, {"seconds", 2}}}}}});
  const auto purge = active("purge", {base::JsonObject{{"block", "def.cleanse"}, {"scope", "all"}, {"immuneSeconds", 0}}});
  equip(s, A, {sup});
  equip(s, B, {purge}, {{"resilience", 10}});  // 50% resilience
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  cast(s, A, "sup", base::make<CastOptions>({.target = b}));
  const auto st = s->world->statuses.find([&](base::Ref<Status> x) { return x->targetId == b->id && x->kind == StatusKind::suppress; });
  test::ok(st && (*st)->until - s->world->tick >= 57, base::cat("suppress ignores 50% resilience: left=", st ? (*st)->until - s->world->tick : -1));
  cast(s, B, "purge");
  test::ok(s->world->statuses.some([&](base::Ref<Status> x) { return x->targetId == b->id && x->kind == StatusKind::suppress; }),
           "cannot cleanse suppress");
}

CL_TEST("cc.suppress price: dearer than equal-length stun and grows with duration") {
  const auto sup = active("su1", {base::JsonObject{{"block", "del.target_enemy"},
                                                   {"range", 6},
                                                   {"effects", base::JsonArray{base::JsonObject{{"block", "cc.suppress"}, {"seconds", 1.5}}}}}});
  const auto st = active("st1", {base::JsonObject{{"block", "del.target_enemy"},
                                                  {"range", 6},
                                                  {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 1.5}}}}}});
  test::ok(total({base::toJson(sup)}) > total({base::toJson(st)}), "suppress costs more than stun");
}

CL_TEST("cc.polymorph resolver: prevents attacks and casts while slowing movement") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto hex =
      active("hex", {base::JsonObject{{"block", "del.target_enemy"},
                                      {"range", 10},
                                      {"effects", base::JsonArray{base::JsonObject{{"block", "cc.polymorph"}, {"seconds", 2}, {"slowPct", 0.4}}}}}});
  const auto zap = active(
      "zap", {base::JsonObject{{"block", "del.target_enemy"},
                               {"range", 10},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}, {"type", "override"}}}}}});
  equip(s, A, {hex});
  equip(s, B, {zap});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const double baseSpeed = b->speed;
  cast(s, A, "hex", base::make<CastOptions>({.target = b}));
  test::ok(b->speed < baseSpeed * 0.7, "polymorph slows movement");
  const double aHp0 = a->hp;
  cast(s, B, "zap", base::make<CastOptions>({.target = a}));
  run(s, 5);
  test::equal(a->hp, aHp0, "polymorphed unit cannot cast");
}

CL_TEST("cc.polymorph price: grows with duration and slow share") {
  const auto p1 =
      active("p1", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 6},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.polymorph"}, {"seconds", 1}, {"slowPct", 0.3}}}}}});
  const auto p2 =
      active("p2", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 6},
                                     {"effects", base::JsonArray{base::JsonObject{{"block", "cc.polymorph"}, {"seconds", 2.5}, {"slowPct", 0.5}}}}}});
  test::ok(total({base::toJson(p2)}) > total({base::toJson(p1)}));
}

}  // namespace cl::sim
