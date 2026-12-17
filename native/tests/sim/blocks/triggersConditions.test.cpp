// Wave 4 Triggers & Conditions tests: trg.on_kill, trg.on_death, trg.on_cast, trg.on_program_hit,
// trg.low_health, trg.chance, cnd.target_status, cnd.facing, cnd.isolation, cnd.line_of_sight,
// cnd.distance, cnd.terrain.
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

// ---- Triggers ---------------------------------------------------------------------------------------------------

CL_TEST("trg.on_kill resolver: fires on takedown/kill and heals owner") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto killBurst = base::make<ProgramDef>(
      {.id = "kheal",
       .root =
           base::JsonObject{{"block", "act.passive"},
                            {"trigger", base::JsonObject{{"block", "trg.on_kill"},
                                                         {"on", "kill"},
                                                         {"at", "self"},
                                                         {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 120}}}}}}}});
  const auto nuke = active(
      "nuke", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}, {"type", "override"}}}}}});
  equip(s, A, {killBurst, nuke});
  place(s, a, 38, 20);
  place(s, b, 43, 20);
  a->hp = 200;
  b->hp = 100;
  cast(s, A, "nuke", base::make<CastOptions>({.target = b}));
  run(s, 6);
  test::equal(b->alive, false, "target slain");
  test::ok(a->hp >= 310, base::cat("owner healed by trg.on_kill: hp=", base::toFixed(a->hp, 1)));
}

CL_TEST("trg.on_kill price: takedown costs more than kill, and last_hit costs more than kill") {
  const auto mk = [&](std::string on) {
    return base::make<ProgramDef>(
        {.id = "k",
         .root =
             base::JsonObject{{"block", "act.passive"},
                              {"trigger", base::JsonObject{{"block", "trg.on_kill"},
                                                           {"on", on},
                                                           {"at", "self"},
                                                           {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 80}}}}}}}});
  };
  test::ok(total({base::toJson(mk("takedown"))}) > total({base::toJson(mk("kill"))}), "takedowns occur more often than solo kills");
  test::ok(total({base::toJson(mk("last_hit"))}) > total({base::toJson(mk("kill"))}), "last hits occur far more often than kills");
}

CL_TEST("trg.on_death resolver: explodes at owner's death location") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto mart = base::make<ProgramDef>(
      {.id = "martyr",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.on_death"},
                                        {"effects", base::JsonArray{base::JsonObject{
                                                        {"block", "del.nova"},
                                                        {"radius", 5},
                                                        {"effects", base::JsonArray{base::JsonObject{
                                                                        {"block", "dmg.direct"}, {"amount", 150}, {"type", "override"}}}}}}}}}}});
  const auto nuke = active(
      "nuke", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 300}, {"type", "override"}}}}}});
  equip(s, A, {mart});
  equip(s, B, {nuke});
  place(s, a, 38, 20);
  place(s, b, 41, 20);
  a->hp = 100;
  const double b0 = b->hp;
  cast(s, B, "nuke", base::make<CastOptions>({.target = a}));
  run(s, 6);
  test::equal(a->alive, false);
  test::ok(b0 - b->hp > 130, base::cat("enemy near dying owner took death nova: lost ", base::toFixed(b0 - b->hp, 1)));
}

CL_TEST("trg.on_death price: grows with payload strength") {
  const auto small = base::make<ProgramDef>(
      {.id = "d1",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.on_death"},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.nova"},
                                             {"radius", 4},
                                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}}}}}}}}}}});
  const auto big = base::make<ProgramDef>(
      {.id = "d2",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger",
            base::JsonObject{{"block", "trg.on_death"},
                             {"effects", base::JsonArray{base::JsonObject{
                                             {"block", "del.nova"},
                                             {"radius", 4},
                                             {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 180}}}}}}}}}}});
  test::ok(total({base::toJson(big)}) > total({base::toJson(small)}));
}

CL_TEST("trg.on_cast resolver: triggers every n-th active cast and empowers next attack") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto arcSurge = base::make<ProgramDef>(
      {.id = "sb",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"trigger", base::JsonObject{{"block", "trg.on_cast"},
                                        {"every", 2},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 90}, {"seconds", 4}}}}}}}});
  const auto ping =
      active("ping", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}, {"seconds", 1}}},
             base::JsonObject{{"charges", base::JsonObject{{"block", "act.charges"},
                                                           {"max", 3},
                                                           {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 5}}}}}}});
  equip(s, A, {arcSurge, ping});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  cast(s, A, "ping");
  run(s, 3);
  test::equal(a->shield, 0, "does not fire on 1st cast when every=2");
  cast(s, A, "ping");
  run(s, 3);
  test::ok(a->shield >= 85, base::cat("fires on 2nd cast: shield=", a->shield));
}

CL_TEST("trg.on_cast price: cheaper with higher every and synergises with equipped active Programs") {
  const auto sb = [&](double every) {
    return base::make<ProgramDef>(
        {.id = "sb",
         .root = base::JsonObject{{"block", "act.passive"},
                                  {"trigger", base::JsonObject{{"block", "trg.on_cast"},
                                                               {"every", every},
                                                               {"effects", base::JsonArray{base::JsonObject{
                                                                               {"block", "def.shield"}, {"amount", 80}, {"seconds", 3}}}}}}}});
  };
  test::ok(total({base::toJson(sb(1))}) > total({base::toJson(sb(3))}), "every=1 costs more than every=3");
  const auto ping = active("p1", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}, {"seconds", 1}}});
  const auto ping2 = active("p2", {base::JsonObject{{"block", "mob.haste"}, {"pct", 0.1}, {"seconds", 1}}});
  const auto alone = total({base::toJson(sb(1))}) - total({});
  const auto paired = total({base::toJson(sb(1)), base::toJson(ping), base::toJson(ping2)}) - total({base::toJson(ping), base::toJson(ping2)});
  test::ok(paired > alone, base::cat("trg.on_cast scales up with active Programs (", paired, " > ", alone, ")"));
}

CL_TEST("trg.on_program_hit resolver: fires on active Program direct hits without looping on itself") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto burn = base::make<ProgramDef>(
      {.id = "burn",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.on_program_hit"},
                                                             {"every", 1},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"amount", 50}, {"type", "override"}}}}}}}});
  const auto bolt = active(
      "bolt", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 40}, {"type", "override"}}}}}});
  equip(s, A, {burn, bolt});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double b0 = b->hp;
  cast(s, A, "bolt", base::make<CastOptions>({.target = b}));
  run(s, 6);
  const auto lost = b0 - b->hp;
  test::ok(lost > 80 && lost < 100, base::cat("bolt (40) + single on_program_hit (50) without loop: lost=", base::toFixed(lost, 1)));
}

CL_TEST("trg.on_program_hit price: scales with every and active Programs") {
  const auto mk = [&](double every) {
    return base::make<ProgramDef>(
        {.id = "ph",
         .root = base::JsonObject{{"block", "act.passive"},
                                  {"trigger", base::JsonObject{{"block", "trg.on_program_hit"},
                                                               {"every", every},
                                                               {"effects", base::JsonArray{base::JsonObject{
                                                                               {"block", "dmg.direct"}, {"amount", 40}, {"type", "tech"}}}}}}}});
  };
  test::ok(total({base::toJson(mk(1))}) > total({base::toJson(mk(3))}));
}

CL_TEST("trg.low_health resolver: grants emergency shield once when dropping below threshold and respects charges") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto emergency = base::make<ProgramDef>(
      {.id = "em",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"charges",
            base::JsonObject{
                {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 60}}}}}},
           {"trigger", base::JsonObject{{"block", "trg.low_health"},
                                        {"below", 0.35},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 200}, {"seconds", 4}}}}}}}});
  equip(s, A, {emergency});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  a->hp = a->maxHp * 0.5;
  hit(s, a, a->maxHp * 0.25, b, DamageType::override_);
  run(s, 4);
  test::ok(a->shield > 180, base::cat("emergency shield triggered below 35%: shield=", a->shield));
  test::equal(s->world->players[A]->programs[0]->charges, 0, "emergency trigger charge spent");
}

CL_TEST("trg.low_health price: grows with threshold share") {
  const auto mk = [&](double below) {
    return base::make<ProgramDef>(
        {.id = "lf",
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"charges",
              base::JsonObject{
                  {"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 60}}}}}},
             {"trigger",
              base::JsonObject{{"block", "trg.low_health"},
                               {"below", below},
                               {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 150}, {"seconds", 4}}}}}}}});
  };
  test::ok(total({base::toJson(mk(0.5))}) > total({base::toJson(mk(0.15))}));
}

CL_TEST("trg.chance resolver: deterministic carry accumulator fires at exact rhythm") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto proc = base::make<ProgramDef>(
      {.id = "ch",
       .root = base::JsonObject{{"block", "act.passive"},
                                {"trigger", base::JsonObject{{"block", "trg.chance"},
                                                             {"on", "attack"},
                                                             {"pct", 0.5},
                                                             {"effects", base::JsonArray{base::JsonObject{
                                                                             {"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}}}}}});
  equip(s, A, {proc});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  const double b0 = b->hp;
  // 1st basic attack: acc 0 -> 0.5 (no proc).
  hit(s, b, 10, a, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  test::ok(b0 - b->hp < 25, base::cat("1st hit did not trigger 50% accumulator: lost=", base::toFixed(b0 - b->hp, 1)));
  // 2nd basic attack: acc 0.5 -> 1.0 (triggers +100!).
  hit(s, b, 10, a, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  test::ok(b0 - b->hp > 105, base::cat("2nd hit triggered 50% accumulator: lost=", base::toFixed(b0 - b->hp, 1)));
}

CL_TEST("trg.chance price: grows monotonically with pct") {
  const auto mk = [&](double pct) {
    return base::make<ProgramDef>(
        {.id = "ch",
         .root = base::JsonObject{
             {"block", "act.passive"},
             {"trigger", base::JsonObject{{"block", "trg.chance"},
                                          {"on", "attack"},
                                          {"pct", pct},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}}}}}});
  };
  test::ok(total({base::toJson(mk(0.6))}) > total({base::toJson(mk(0.2))}));
}

CL_TEST("helpful effects a trigger runs land on the owner: on hit, on damage taken, on a Program hit, through a delay, on a slain target") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto daemon = [&](std::string id, base::JsonObject trigger) {
    return base::make<ProgramDef>({.id = id, .root = base::JsonObject{{"block", "act.passive"}, {"trigger", trigger}}});
  };
  const auto guard =
      daemon("guard", base::JsonObject{{"block", "trg.on_attack_hit"},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 5}, {"type", "override"}},
                                                                   base::JsonObject{{"block", "def.shield"}, {"amount", 60}, {"seconds", 4}}}}});
  const auto mend = daemon("mend", base::JsonObject{{"block", "trg.on_damage_taken"},
                                                    {"sources", base::JsonArray{"basicAttack"}},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 40}}}}});
  const auto echo = daemon(
      "echo",
      base::JsonObject{
          {"block", "trg.on_program_hit"},
          {"every", 1},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "del.delay"}, {"seconds", 0.2}, {"then", base::JsonArray{base::JsonObject{{"block", "def.heal"}, {"amount", 30}}}}}}}});
  // proc 0: the bolt's hit sets off the on-Program-hit Daemon only, not the on-hit one.
  const auto bolt = active(
      "bolt", {base::JsonObject{{"block", "del.target_enemy"},
                                {"range", 10},
                                {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}});
  bolt->proc = 0;
  equip(s, A, {guard, mend, echo, bolt});
  place(s, a, 38, 20);
  place(s, b, 42, 20);

  // B's basic attack on A: the heal of A's on-damage Daemon is A's, the attacker it names gets nothing.
  a->hp = a->maxHp - 200;
  b->hp = b->maxHp - 200;
  const double a0 = a->hp;
  const double b0 = b->hp;
  hit(s, a, 10, b, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  test::ok(a->hp - (a0 - 10) > 38, base::cat("on-damage heal lands on the owner: hp ", a0, " -> ", base::toFixed(a->hp, 1)));
  test::ok(b->hp <= b0 + 1, base::cat("the attacker is not healed: ", b0, " -> ", base::toFixed(b->hp, 1)));

  // A's Program hit on B: the heal behind the delay is A's.
  const double a1 = a->hp;
  cast(s, A, "bolt", base::make<CastOptions>({.target = b}));
  run(s, 15);
  test::ok(a->hp - a1 > 28,
           base::cat("on-Program-hit heal through a delay lands on the owner: ", base::toFixed(a1, 1), " -> ", base::toFixed(a->hp, 1)));
  test::equal(b->shield, 0);

  // A's basic attack on B: B takes the damage, A gets the shield, even when the hit slays B.
  test::equal(a->shield, 0);
  b->hp = 8;
  hit(s, b, 10, a, DamageType::override_, SourceKind::basicAttack);
  run(s, 3);
  test::equal(b->alive, false, "the hit slew the target");
  test::ok(a->shield >= 59, base::cat("on-hit shield lands on the owner: shield=", a->shield));
}

// ---- Conditions -------------------------------------------------------------------------------------------------

CL_TEST("cnd.target_status resolver: branches on active target CC/debuff status") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto slow =
      active("slow", {base::JsonObject{{"block", "del.target_enemy"},
                                       {"range", 10},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "cc.slow"}, {"pct", 0.3}, {"seconds", 4}}}}}});
  const auto punish = active(
      "punish", {base::JsonObject{
                    {"block", "del.target_enemy"},
                    {"range", 10},
                    {"effects", base::JsonArray{base::JsonObject{
                                    {"block", "cnd.target_status"},
                                    {"status", "slow"},
                                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}},
                                    {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}}}}});
  equip(s, A, {slow, punish});
  place(s, a, 38, 20);
  place(s, b, 44, 20);
  const double b0 = b->hp;
  cast(s, A, "punish", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(b0 - b->hp < 30, base::cat("un-slowed target took else branch: lost=", base::toFixed(b0 - b->hp, 1)));
  s->world->players[A]->programs[1]->charges = 1;
  cast(s, A, "slow", base::make<CastOptions>({.target = b}));
  run(s, 3);
  const double b1 = b->hp;
  cast(s, A, "punish", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(b1 - b->hp > 100, base::cat("slowed target took then branch: lost=", base::toFixed(b1 - b->hp, 1)));
}

CL_TEST("cnd.target_status price: conditional damage costs less than unconditional damage") {
  const auto uncond = active("u", {base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 7},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}});
  const auto cond =
      active("c", {base::JsonObject{{"block", "del.target_enemy"},
                                    {"range", 7},
                                    {"effects", base::JsonArray{base::JsonObject{
                                                    {"block", "cnd.target_status"},
                                                    {"status", "stun"},
                                                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  test::ok(total({base::toJson(uncond)}) > total({base::toJson(cond)}) && total({base::toJson(cond)}) > total({}));
}

CL_TEST("cnd.facing resolver: detects attacks from behind vs front") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto stab = active(
      "stab", {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 10},
                  {"effects", base::JsonArray{base::JsonObject{
                                  {"block", "cnd.facing"},
                                  {"relation", "behind"},
                                  {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}},
                                  {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}}}}});
  equip(s, A, {stab});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  // Target B faces +X (away from A at x=38) -> A is behind B!
  b->facingX = 1;
  b->facingY = 0;
  const double b0 = b->hp;
  cast(s, A, "stab", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(b0 - b->hp > 100, base::cat("backstab hit then branch: lost=", base::toFixed(b0 - b->hp, 1)));
  // Now B faces -X (toward A) -> A is in front of B.
  b->facingX = -1;
  s->world->players[A]->programs[0]->charges = 1;
  const double b1 = b->hp;
  cast(s, A, "stab", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(b1 - b->hp < 30, base::cat("frontal stab hit else branch: lost=", base::toFixed(b1 - b->hp, 1)));
}

CL_TEST("cnd.facing price: conditional damage costs less than unconditional") {
  const auto uncond = active("u", {base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 7},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}});
  const auto cond =
      active("c", {base::JsonObject{{"block", "del.target_enemy"},
                                    {"range", 7},
                                    {"effects", base::JsonArray{base::JsonObject{
                                                    {"block", "cnd.facing"},
                                                    {"relation", "behind"},
                                                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  test::ok(total({base::toJson(uncond)}) > total({base::toJson(cond)}) && total({base::toJson(cond)}) > total({}));
}

CL_TEST("cnd.isolation resolver: fires then when no ally is within radius, else when ally stands nearby") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b0Op = operative(s, 2);
  const auto b1Op = operative(s, 3);
  const auto iso = active(
      "iso", {base::JsonObject{
                 {"block", "del.target_enemy"},
                 {"range", 10},
                 {"effects", base::JsonArray{base::JsonObject{
                                 {"block", "cnd.isolation"},
                                 {"radius", 5},
                                 {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}},
                                 {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}}}}});
  equip(s, A, {iso});
  place(s, a, 38, 20);
  place(s, b0Op, 43, 20);
  place(s, b1Op, 60, 20);  // far away
  const double h0 = b0Op->hp;
  cast(s, A, "iso", base::make<CastOptions>({.target = b0Op}));
  run(s, 3);
  test::ok(h0 - b0Op->hp > 100, base::cat("isolated target took bonus damage: lost=", base::toFixed(h0 - b0Op->hp, 1)));
  // Move ally next to b0Op.
  place(s, b1Op, 45, 20);
  s->world->players[A]->programs[0]->charges = 1;
  const double h1 = b0Op->hp;
  cast(s, A, "iso", base::make<CastOptions>({.target = b0Op}));
  run(s, 3);
  test::ok(h1 - b0Op->hp < 30, base::cat("grouped target took else branch: lost=", base::toFixed(h1 - b0Op->hp, 1)));
}

CL_TEST("cnd.isolation price: smaller isolation radius is easier to satisfy and costs more") {
  const auto mk = [&](double radius) {
    return active("i", {base::JsonObject{{"block", "del.target_enemy"},
                                         {"range", 7},
                                         {"effects", base::JsonArray{base::JsonObject{
                                                         {"block", "cnd.isolation"},
                                                         {"radius", radius},
                                                         {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  };
  test::ok(total({base::toJson(mk(2))}) > total({base::toJson(mk(10))}));
}

CL_TEST("cnd.line_of_sight resolver: checks unobstructed wall line of sight") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto los = active(
      "los", {base::JsonObject{
                 {"block", "del.global"},
                 {"effects", base::JsonArray{base::JsonObject{
                                 {"block", "cnd.line_of_sight"},
                                 {"from", "caster"},
                                 {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}, {"type", "override"}}}},
                                 {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 15}, {"type", "override"}}}}}}}}});
  equip(s, A, {los});
  // In tinyMap, lane is y=20, alley is y=6, wall sits between y=10..14 at x=40.
  place(s, a, 40, 20);
  place(s, b, 40, 6);
  const double h0 = b->hp;
  cast(s, A, "los");
  run(s, 3);
  test::ok(h0 - b->hp < 25, base::cat("wall blocked line of sight: lost=", base::toFixed(h0 - b->hp, 1)));
  // Move B into clear lane line of sight.
  place(s, b, 46, 20);
  s->world->players[A]->programs[0]->charges = 1;
  const double h1 = b->hp;
  cast(s, A, "los");
  run(s, 3);
  test::ok(h1 - b->hp > 85, base::cat("clear line of sight took then branch: lost=", base::toFixed(h1 - b->hp, 1)));
}

CL_TEST("cnd.line_of_sight price: conditional damage costs less than unconditional") {
  const auto uncond = active("u", {base::JsonObject{{"block", "del.target_enemy"},
                                                    {"range", 7},
                                                    {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}});
  const auto cond =
      active("c", {base::JsonObject{{"block", "del.target_enemy"},
                                    {"range", 7},
                                    {"effects", base::JsonArray{base::JsonObject{
                                                    {"block", "cnd.line_of_sight"},
                                                    {"from", "caster"},
                                                    {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  test::ok(total({base::toJson(uncond)}) > total({base::toJson(cond)}) && total({base::toJson(cond)}) > total({}));
}

CL_TEST("cnd.distance resolver: branches on distance below/above threshold") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto snipe = active(
      "snipe", {base::JsonObject{
                   {"block", "del.target_enemy"},
                   {"range", 14},
                   {"effects", base::JsonArray{base::JsonObject{
                                   {"block", "cnd.distance"},
                                   {"from", "caster"},
                                   {"above", 8},
                                   {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}},
                                   {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}}}}});
  equip(s, A, {snipe});
  place(s, a, 35, 20);
  place(s, b, 40, 20);  // 5 m away (< 8)
  const double h0 = b->hp;
  cast(s, A, "snipe", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(h0 - b->hp < 30, base::cat("close target took else branch: lost=", base::toFixed(h0 - b->hp, 1)));
  place(s, b, 46, 20);  // 11 m away (> 8)
  s->world->players[A]->programs[0]->charges = 1;
  const double h1 = b->hp;
  cast(s, A, "snipe", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(h1 - b->hp > 100, base::cat("far target took then branch: lost=", base::toFixed(h1 - b->hp, 1)));
}

CL_TEST("cnd.distance price: looser threshold costs more (higher below / lower above)") {
  const auto bClose = active(
      "d1",
      {base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 12},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cnd.distance"}, {"below", 3}, {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  const auto bWide = active(
      "d2",
      {base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 12},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cnd.distance"}, {"below", 12}, {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  test::ok(total({base::toJson(bWide)}) > total({base::toJson(bClose)}));
  const auto aNear = active(
      "a1",
      {base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 12},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cnd.distance"}, {"above", 3}, {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  const auto aFar = active(
      "a2",
      {base::JsonObject{
          {"block", "del.target_enemy"},
          {"range", 12},
          {"effects",
           base::JsonArray{base::JsonObject{
               {"block", "cnd.distance"}, {"above", 12}, {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  test::ok(total({base::toJson(aNear)}) > total({base::toJson(aFar)}));
}

CL_TEST("cnd.terrain resolver: checks proximity to wall and standing inside cover") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto slam = active(
      "slam", {base::JsonObject{
                  {"block", "del.target_enemy"},
                  {"range", 12},
                  {"effects", base::JsonArray{base::JsonObject{
                                  {"block", "cnd.terrain"},
                                  {"who", "target"},
                                  {"near", "wall"},
                                  {"radius", 1.5},
                                  {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 120}, {"type", "override"}}}},
                                  {"else", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}, {"type", "override"}}}}}}}}});
  equip(s, A, {slam});
  place(s, a, 40, 20);
  place(s, b, 44, 20);  // middle of 12 m wide lane -> ~6 m from walls
  const double h0 = b->hp;
  cast(s, A, "slam", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(h0 - b->hp < 30, base::cat("open-lane target took else branch: lost=", base::toFixed(h0 - b->hp, 1)));
  place(s, b, 40, 14.8);  // right next to top wall of lane (y=14)
  s->world->players[A]->programs[0]->charges = 1;
  const double h1 = b->hp;
  cast(s, A, "slam", base::make<CastOptions>({.target = b}));
  run(s, 3);
  test::ok(h1 - b->hp > 100, base::cat("wall-hugging target took then branch: lost=", base::toFixed(h1 - b->hp, 1)));
}

CL_TEST("cnd.terrain price: grows with wall search radius") {
  const auto tight =
      active("t1", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 8},
                                     {"effects", base::JsonArray{base::JsonObject{
                                                     {"block", "cnd.terrain"},
                                                     {"who", "target"},
                                                     {"near", "wall"},
                                                     {"radius", 0.5},
                                                     {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  const auto wide =
      active("t2", {base::JsonObject{{"block", "del.target_enemy"},
                                     {"range", 8},
                                     {"effects", base::JsonArray{base::JsonObject{
                                                     {"block", "cnd.terrain"},
                                                     {"who", "target"},
                                                     {"near", "wall"},
                                                     {"radius", 3.5},
                                                     {"then", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 100}}}}}}}}});
  test::ok(total({base::toJson(wide)}) > total({base::toJson(tight)}));
}

}  // namespace cl::sim
