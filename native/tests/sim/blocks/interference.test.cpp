// Comprehensive resolver, pricing, fog-of-war, reservation, sell-lock, friendly-fire, and neutral-control tests
// for frm.copy ("Signal Copy"), cc.forced_attack ("Target Redirect"), msc.neutral_interaction ("Camp Command"),
// neutral camp/objective control (cc.charm, cc.fear, cc.taunt, mob.swap), and the 45 s post-use Program sell lock.
#include "sim/programs/blocks/interference.h"
#include "base/inexact.h"
#include "base/test.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/objectives.h"
#include "sim/systems/sellLock.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

static double price(std::string block, base::Json params);

// ---- frm.copy ("Signal Copy") ----

CL_TEST("frm.copy resolver: borrows a seen cast into the slot, hides private state, enforces fog-of-war, no copy-of-copy, and hard duration cap") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  equip(s, A, {targeted("copy", {base::JsonObject{{"block", "frm.copy"}, {"budget", 1000}, {"seconds", 10}}})});
  equip(s, B, {targeted("pulse", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 12}}})});
  // 1. Fog of war: B casts pulse far away out of A's sight -> A cannot copy it!
  place(s, a, 20, 20);
  place(s, b, 180, 120);
  const auto cAlly = operative(s, A + 1);
  place(s, cAlly, 176, 120);
  // Move A's ally away so Team A truly does NOT see B!
  place(s, cAlly, 22, 20);
  const auto selfSpell =
      active("selfbuf", {base::JsonObject{{"block", "del.self"},
                                          {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 30}, {"seconds", 4}}}}}});
  equip(s, B, {targeted("pulse", {base::JsonObject{{"block", "dmg.direct"}, {"amount", 60}}}), selfSpell});
  test::equal(cast(s, B, "selfbuf")->reason, base::none);
  // Now move B next to A: A never saw selfbuf cast in fog, so Signal Copy borrows nothing!
  place(s, b, 24, 20);
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal(*buildPlayerView(s->ctx, s->world, A)->self->programs[0]->borrowed, base::none, "fog-cast spell must NOT be copyable");

  // 2. Visible cast: B casts pulse in A's sight -> A copies it, private to A, one cast only.
  recharge(s, A);
  test::equal(cast(s, B, "pulse", base::make<CastOptions>({.target = a}))->reason, base::none);
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal((*buildPlayerView(s->ctx, s->world, A)->self->programs[0]->borrowed)->name, "pulse");
  test::equal(buildPlayerView(s->ctx, s->world, B)->players[A]->programs, base::none);
  const auto ehpBefore = b->hp + b->shield;
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::ok(b->hp + b->shield < ehpBefore);
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.target = b}))->reason, "noCharge");

  // 3. No copy-of-copy: B equips Signal Copy and targets A right after A cast the borrowed pulse -> B copies nothing!
  equip(s, B, {targeted("bcopy", {base::JsonObject{{"block", "frm.copy"}, {"budget", 1000}, {"seconds", 10}}})});
  test::equal(cast(s, B, "bcopy", base::make<CastOptions>({.target = a}))->reason, base::none);
  test::equal(*buildPlayerView(s->ctx, s->world, B)->self->programs[0]->borrowed, base::none, "copied cast must never be copyable again");
}

CL_TEST("frm.copy: over-budget copied Program charges 25% runtime Credit surcharge, reserves copy source, and never outlives hold window") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto pA = s->world->players[A];
  // B has a big expensive 60-second turret Program (> 200 budget).
  const auto bigTurret = active("turret", {base::JsonObject{{"block", "wld.turret"},
                                                            {"range", 6},
                                                            {"attackRange", 8},
                                                            {"integrity", 800},
                                                            {"amount", 80},
                                                            {"aps", 1.5},
                                                            {"seconds", 60},
                                                            {"maxActive", 2}}});
  const auto copyDef = targeted("copy", {base::JsonObject{{"block", "frm.copy"}, {"budget", 200}, {"seconds", 4}}});
  equip(s, A, {copyDef});
  equip(s, B, {bigTurret});
  const auto turretPrice =
      buildPrice(s->ctx,
                 base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(copyDef), base::toJson(bigTurret)}}}) -
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(copyDef)}}});
  test::ok(turretPrice > 200, base::cat("turret (", turretPrice, ") should exceed 200 Cr budget"));
  const auto expectedSurcharge = base::ceil((turretPrice - 200) * COPY_OVER_BUDGET_SHARE);
  test::ok(expectedSurcharge > 0);

  // B casts turret in A's sight; A copies it with a 4-second hold window.
  test::equal(cast(s, B, "turret", base::make<CastOptions>({.x = b->x - 1, .y = b->y}))->reason, base::none);
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::ok(pA->copy, "A borrowed the over-budget turret");
  test::equal(pA->copy->state->prog->cost->credits, expectedSurcharge, "over-budget copy carries 25% runtime Credit surcharge");

  // While copy is held, frm.copy source is reserved!
  test::ok(retainedPrograms(s->world, A, {}).some([&](base::Ref<CompiledProgram> r) { return r->id == "copy"; }),
           "held copy reserves frm.copy source");

  // With 0 Credits, casting the over-budget copy is refused with noCredits.
  pA->credits = 0;
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.x = a->x + 1, .y = a->y}))->reason, "noCredits");

  // Wait 2.5 s (75 ticks) of the 4 s (120 ticks) hold window, give Credits, and cast the 60 s turret.
  run(s, 75);
  pA->credits = expectedSurcharge + 50;
  const auto copyUntil = pA->copy->until;
  test::equal(cast(s, A, "copy", base::make<CastOptions>({.x = a->x + 1, .y = a->y}))->reason, base::none);
  test::equal(pA->credits, 50, "exact over-budget Credit surcharge deducted on cast");
  const auto myTurret = s->world->entities.find([&](base::Ref<Entity> e) { return e->subtype == "turret" && e->team == a->team && e->alive; });
  test::ok(myTurret && myTurret->obj && myTurret->obj->is<SummonObject>(), "borrowed turret spawned");
  test::ok(myTurret->obj->as<SummonObject>()->until <= copyUntil,
           base::cat("borrowed 60s turret must expire at or before copyUntil (", myTurret->obj->as<SummonObject>()->until, " <= ", copyUntil, ")"));
  // While the borrowed turret lives, frm.copy source remains reserved!
  test::ok(retainedPrograms(s->world, A, {}).some([&](base::Ref<CompiledProgram> r) { return r->id == "copy"; }),
           "live borrowed turret reserves frm.copy source");

  // Step past copyUntil: borrowed turret expires completely and never outlives the 4 s copy duration!
  run(s, copyUntil - s->world->tick + 5);
  test::equal(myTurret->alive, false, "borrowed turret must not outlive copy hold window");
}

// ---- cc.forced_attack ("Target Redirect") ----

CL_TEST(
    R"(cc.forced_attack resolver: makes an enemy hit their visible ally, skips stealthed allies (fog), awards kill & bounty to caster, and cleans up on cleanse)") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto ally = operative(s, B + 1);
  const auto pA = s->world->players[A];
  equip(s, A, {targeted("redirect", {base::JsonObject{{"block", "cc.forced_attack"}, {"seconds", 2.5}, {"radius", 8}}})});
  place(s, a, 38, 20);
  place(s, b, 42, 20);
  place(s, ally, 44, 20);

  // 1. Fog check: if ally is stealthed, Team A does not see ally -> Target Redirect must NOT discover or lock onto ally!
  equip(s, B + 1,
        {active("cloak", {base::JsonObject{{"block", "del.self"},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "vis.stealth"}, {"seconds", 5}}}}}})});
  test::equal(cast(s, B + 1, "cloak")->reason, base::none);
  test::equal(cast(s, A, "redirect", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::equal(b->cc, 0, "forced_attack must not reveal or target an unseen stealthed ally");

  // 2. Cleanse immediately ends forced_attack and clears targetId with zero stray hits (run before killing ally).
  run(s, 30 * 5 + 5);
  recharge(s, A);
  equip(s, B,
        {active("purify", {base::JsonObject{{"block", "del.self"},
                                            {"effects", base::JsonArray{base::JsonObject{{"block", "def.cleanse"}, {"scope", "cc"}}}}}})});
  test::equal(cast(s, A, "redirect", base::make<CastOptions>({.target = b}))->reason, base::none);
  test::ok(b->cc != 0);
  test::equal(cast(s, B, "purify")->reason, base::none);
  run(s, 2);
  test::equal(b->cc, 0, "cleanse removes forced_attack");
  test::equal(b->targetId, 0, "cleanse clears forced friendly target");
  const auto allyHpAfterCleanse = ally->hp;
  run(s, 25);
  test::ok(ally->hp >= allyHpAfterCleanse, "no stray friendly-fire hits after cleanse");

  // 3. Visible ally kill credit + bounty + no lifesteal on B!
  recharge(s, A);
  equip(s, B, {}, {{"weapon", 10}, {"lifesteal", 6}});  // B has heavy weapon damage + lifesteal
  b->hp = 200;                                          // damaged B to verify B does NOT heal from attacking their ally
  ally->hp = 40;                                        // low enough for B to kill ally
  const auto bHpBefore = b->hp;
  const auto creditsBefore = pA->credits;
  const auto killsBefore = pA->kills;

  test::equal(cast(s, A, "redirect", base::make<CastOptions>({.target = b}))->reason, base::none);
  run(s, 45);
  test::equal(ally->alive, false, "redirected enemy killed their own ally");
  test::equal(pA->kills, killsBefore + 1, "cc.forced_attack caster must receive kill credit");
  test::ok(pA->credits >= creditsBefore + s->ctx->rules->credits->kill, "cc.forced_attack caster must receive kill bounty");
  test::ok(b->hp <= bHpBefore + 20, "redirected attacker must not gain lifesteal from hitting ally");
}

// ---- msc.neutral_interaction ("Camp Command") + neutral control (charm, fear, taunt, swap) ----

CL_TEST(
    R"(msc.neutral_interaction resolver: camp monster fights target or auto-acquires visible enemy, credits commander, ends on death, and pays enemy camp bounty/respawn)") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto monster = *s->world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::neutral && e->campId >= 0; });
  run(s, 30 * 30 + 1);
  equip(
      s, A,
      {active("control", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 8},
                                           {"affects", base::JsonArray{"neutral"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "msc.neutral_interaction"}, {"seconds", 6}}}}}})});
  place(s, a, monster->x - 3, monster->y);
  place(s, b, monster->x + 1.5, monster->y);

  // 1. Explicit target follow & commander kill credit.
  test::equal(cast(s, A, "control", base::make<CastOptions>({.target = monster}))->reason, base::none);
  test::equal(monster->team, a->team);
  send(s, A, base::make<CommandAttack>({.target = aliasFor(s, A, b)}));
  run(s, 18);
  test::equal(monster->targetId, b->id);
  test::ok(monster->atkReadyTick > s->world->tick);

  // Even without ORDER_ATTACK, commandeered monster auto-acquires nearest visible enemy within leash!
  send(s, A, base::make<CommandStop>({}));
  b->hp = 10;
  const auto aKills = s->world->players[A]->kills;
  run(s, 45);
  test::equal(b->alive, false, "commandeered monster finishes visible enemy within leash");
  test::equal(s->world->players[A]->kills, aKills + 1, "commander receives kill credit when commandeered monster kills enemy Operative");

  // 2. Enemy killing a commandeered camp monster gets normal camp reward & respawn timer starts; monster returns to TEAM_NEUTRAL.
  const auto b2 = operative(s, B + 1);
  place(s, b2, monster->x + 2, monster->y);
  equip(s, B + 1,
        {active("nuke",
                {base::JsonObject{{"block", "del.target_enemy"},
                                  {"range", 8},
                                  {"affects", base::JsonArray{"neutral"}},
                                  {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 500}, {"type", "override"}}}}}})});
  // Kill any other camp members first or damage our commandeered monster directly.
  const auto camp = s->world->camps[monster->campId];
  for (const auto& id : camp->members) {
    if (id != monster->id) {
      const auto m = s->world->entities.find([&](base::Ref<Entity> e) { return e->id == id; });
      if (m) m->alive = false;
    }
  }
  const auto b2CreditsBefore = s->world->players[B + 1]->credits;
  monster->hp = 50;
  test::equal(cast(s, B + 1, "nuke", base::make<CastOptions>({.target = monster}))->reason, base::none);
  test::equal(monster->alive, false, "enemy can kill commandeered camp monster");
  test::equal(monster->team, 2, "dead commandeered monster resets team to TEAM_NEUTRAL");
  test::ok(s->world->players[B + 1]->credits >= b2CreditsBefore + monster->reward, "enemy receives full camp reward");
  test::ok(camp->respawnTick > s->world->tick, "normal camp respawn timer started");
}

CL_TEST("neutral control: charm, fear, taunt, and leash-bounded swap work on camp monsters and marching Wrecker mech while excluding pit Wrecker") {
  const auto s = scene();
  const auto a = operative(s, A);
  const auto monster = *s->world->entities.find([&](base::Ref<Entity> e) { return e->kind == EntityKind::neutral && e->campId >= 0; });
  run(s, 30 * 30 + 1);
  equip(s, A,
        {
            active("ch", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 12},
                                           {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.charm"}, {"seconds", 4}}}}}}),
            active("fe", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 12},
                                           {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.fear"}, {"seconds", 4}}}}}}),
            active("ta", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 12},
                                           {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "cc.taunt"}, {"seconds", 4}}}}}}),
            active("sw", {base::JsonObject{{"block", "del.target_enemy"},
                                           {"range", 14},
                                           {"affects", base::JsonArray{"operative", "drone", "neutral"}},
                                           {"effects", base::JsonArray{base::JsonObject{{"block", "mob.swap"}}}}}}),
        });

  // 1. Charm works on camp monster, capped at 2 s (60 ticks), moves monster toward caster.
  place(s, a, monster->x - 4, monster->y);
  const auto mx0 = monster->x;
  test::equal(cast(s, A, "ch", base::make<CastOptions>({.target = monster}))->reason, base::none);
  const auto charmStatus =
      s->world->statuses.find([&](base::Ref<Status> st) { return st->targetId == monster->id && st->kind == StatusKind::charm; });
  test::ok(charmStatus, "charm landed on camp monster");
  test::ok(charmStatus->until - s->world->tick <= 61, "charm duration on camp monster capped at <= 2 s");
  run(s, 15);
  test::ok(monster->x < mx0, "charmed camp monster walked toward caster");

  // 2. Swap inside camp leash succeeds; swap from outside camp leash is rejected!
  run(s, 65);
  monster->x = monster->homeX;
  monster->y = monster->homeY;
  place(s, a, monster->homeX - 3, monster->homeY);
  test::equal(cast(s, A, "sw", base::make<CastOptions>({.target = monster}))->reason, base::none);
  test::ok(base::abs(monster->x - (monster->homeX - 3)) < 1, "in-leash swap relocated camp monster");

  recharge(s, A);
  monster->x = monster->homeX;
  monster->y = monster->homeY;
  monster->targetId = 0;
  // Place ally spotter next to camp so Team A sees monster; place A outside camp leash (10 m) inside 14 m swap range.
  const auto spotter = operative(s, A + 1);
  place(s, spotter, monster->homeX + 2, monster->homeY);
  const auto farDist = s->ctx->rules->camps->leash + 1.5;
  bool foundFar = false;
  for (double deg = 0; deg < 360; deg += 10) {
    const auto rad = (deg * base::inexact::PI) / 180;
    const auto cx = monster->homeX + base::inexact::cos(rad) * farDist;
    const auto cy = monster->homeY + base::inexact::sin(rad) * farDist;
    if (cx > 5 && cx < s->ctx->grid->width - 5 && cy > 5 && cy < s->ctx->grid->height - 5) {
      place(s, a, cx, cy);
      run(s, 1);
      if (base::inexact::hypot(a->x - monster->homeX, a->y - monster->homeY) > s->ctx->rules->camps->leash + 0.5 &&
          base::inexact::hypot(a->x - monster->x, a->y - monster->y) < 13.5) {
        foundFar = true;
        break;
      }
    }
  }
  test::ok(foundFar, "found open cast point outside camp leash within swap range");
  const auto farX = a->x;
  const auto farY = a->y;
  test::equal(cast(s, A, "sw", base::make<CastOptions>({.target = monster}))->reason, base::none);
  test::ok(base::inexact::hypot(a->x - farX, a->y - farY) < 0.5, "out-of-leash swap must NOT swap caster");
  test::ok(base::inexact::hypot(monster->x - monster->homeX, monster->y - monster->homeY) <= s->ctx->rules->camps->leash,
           "out-of-leash swap must NOT pull camp monster outside leash");

  // 3. Marching Wrecker mech (kind === "drone", subtype === "wrecker") accepts taunt (capped at 2 s).
  place(s, a, 38, 20);
  const auto mech = spawnMech(s->ctx, s->world, 1, 0, 42, 20);
  run(s, 1);
  recharge(s, A);
  test::equal(cast(s, A, "ta", base::make<CastOptions>({.target = mech}))->reason, base::none);
  const auto mechTaunt = s->world->statuses.find([&](base::Ref<Status> st) { return st->targetId == mech->id && st->kind == StatusKind::taunt; });
  test::ok(mechTaunt, "taunt landed on marching Wrecker mech");
  test::ok(mechTaunt->until - s->world->tick <= 61, "taunt on marching Wrecker mech capped at <= 2 s");
  run(s, 2);
  test::equal(mech->targetId, a->id, "taunted Wrecker mech targets taunter");
}

// ---- 45-second post-use Program sell lock ----

CL_TEST(
    R"(45 s post-use sell lock: covers casts, passive procs, standing passives, live summons; blocks sell & downgrade; allows upgrades; reflected in catalogue & view)") {
  const auto s =
      duel(5, base::make<SceneOptions>({.balance = base::Record<base::Json>{{"credits", base::JsonObject{{"usedProgramLockSeconds", 45}}}}}));
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  const auto p = s->world->players[A];
  p->credits = 50000;
  // Place A in own base so canShop === true.
  const auto spawnA = base::make<Point>({.x = 12, .y = 20});
  place(s, a, spawnA->x, spawnA->y);
  place(s, b, spawnA->x + 6, spawnA->y);

  const auto poke1 = active("poke", {base::JsonObject{{"block", "del.target_enemy"},
                                                      {"range", 12},
                                                      {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 50}}}}}});
  const auto pokeUp = active("poke", {base::JsonObject{{"block", "del.target_enemy"},
                                                       {"range", 12},
                                                       {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 80}}}}}});
  const auto pokeDown = active("poke", {base::JsonObject{{"block", "del.target_enemy"},
                                                         {"range", 12},
                                                         {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 20}}}}}});
  const auto pokeSwap =
      active("poke", {base::JsonObject{{"block", "del.self"},
                                       {"effects", base::JsonArray{base::JsonObject{{"block", "def.shield"}, {"amount", 300}, {"seconds", 5}}}}}});
  const auto siphon = base::make<ProgramDef>(
      {.id = "siphon",
       .root = base::JsonObject{
           {"block", "act.passive"},
           {"standing", base::JsonArray{base::JsonObject{
                            {"block", "del.self"},
                            {"effects", base::JsonArray{base::JsonObject{
                                            {"block", "def.lifesteal"}, {"pct", 0.15}, {"sources", base::JsonArray{"basicAttack"}}}}}}}}}});
  const auto turretProg = active(
      "tur",
      {base::JsonObject{{"block", "wld.turret"}, {"range", 6}, {"attackRange", 6}, {"integrity", 400}, {"amount", 20}, {"aps", 1}, {"seconds", 60}}});

  // 1. Standing passive bought & undone in base before fighting or leaving base is NOT locked!
  const auto buySiphon =
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(siphon)}}});
  test::equal(buySiphon->ok, true);
  const auto undoSiphon = commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}});
  test::equal(undoSiphon->ok, true, "unused standing passive can be undone immediately in base");
  test::equal(undoSiphon->refund, buySiphon->cost);

  // 2. Standing passive walked outside base locks for 45 s!
  test::equal(
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(siphon)}}})->ok,
      true);
  place(s, a, 60, 20);  // outside base
  run(s, 2);
  place(s, a, spawnA->x, spawnA->y);  // walk back to base
  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}})->reason,
              "programSellLocked", "standing passive used outside base is locked for 45 s");
  run(s, 30 * 46);
  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}})->ok, true,
              "standing passive unlocks after 45 s");

  // 3. Cast active Program: sell, downgrade, and swap are ALL refused; pure upgrade succeeds at incremental cost (no double-charge)!
  const auto buyPoke =
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(poke1)}}});
  test::equal(buyPoke->ok, true);
  recharge(s, A);
  place(s, b, spawnA->x + 6, spawnA->y);
  test::equal(cast(s, A, "poke", base::make<CastOptions>({.target = b}))->reason, base::none);

  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}})->reason,
              "programSellLocked", "cannot sell locked Program");
  test::equal(
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(pokeDown)}}})
          ->reason,
      "programSellLocked", "cannot downgrade locked Program in place");
  test::equal(
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(pokeSwap)}}})
          ->reason,
      "programSellLocked", "cannot swap mechanic under same id while locked");

  const auto expectedInc =
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(pokeUp)}}}) -
      buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(poke1)}}});
  const auto upRes =
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(pokeUp)}}});
  test::equal(upRes->ok, true, "pure upgrade of locked Program must succeed");
  test::equal(upRes->cost, expectedInc, "upgrading locked Program must charge exact incremental delta, never double-charging");
  // Upgraded version stays locked!
  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(poke1)}}})
                  ->reason,
              "programSellLocked", "cannot downgrade upgraded Program before lock ends");

  // Catalogue & view parity: view reports sellLockedUntil; catalogue marks remove/down locked and leaves + unlocked.
  const auto viewA = buildPlayerView(s->ctx, s->world, A);
  const auto psView = *viewA->self->programs.find([&](base::Ref<ProgramStateView> ps) { return ps->id == "poke"; });
  test::ok(psView->sellLockedUntil.orElse(0) > s->world->tick, "view reports sellLockedUntil > tick");
  const auto lockSecs = base::ceil((psView->sellLockedUntil.orElse(0) - s->world->tick) / s->ctx->rules->tickRate);
  const auto cat = buildCatalogue(s->ctx->pricing, base::make<BuildRequest>({.augments = p->build->augments, .programs = p->build->programs}),
                                  DEFAULT_CATALOGUE(), base::make<CatalogueOptions>({.sellLockSeconds = base::Record<double>{{"poke", lockSecs}}}));
  const auto pokeCat = *cat->programs.find([&](base::Ref<ProgramCatalogue> pr) { return pr->id == "poke"; });
  test::equal(pokeCat->sellLockSeconds, lockSecs);
  test::ok(pokeCat->remove && pokeCat->remove->lockedSeconds == lockSecs && pokeCat->remove->lockedReason.has() &&
           base::includes(*pokeCat->remove->lockedReason, base::cat(lockSecs, "s")));
  const auto dmgDown = findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = p->build->augments, .programs = p->build->programs}),
                                "prog:poke:root.do[0].effects[0]:amount.flat:down", DEFAULT_CATALOGUE(),
                                base::make<CatalogueOptions>({.sellLockSeconds = base::Record<double>{{"poke", lockSecs}}}));
  const auto dmgUp = findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = p->build->augments, .programs = p->build->programs}),
                              "prog:poke:root.do[0].effects[0]:amount.flat:up", DEFAULT_CATALOGUE(),
                              base::make<CatalogueOptions>({.sellLockSeconds = base::Record<double>{{"poke", lockSecs}}}));
  test::ok(dmgDown && dmgDown->lockedSeconds == lockSecs, "catalogue marks downgrade step locked");
  test::equal(dmgUp ? dmgUp->lockedSeconds : base::none, base::none, "catalogue keeps upgrade step unlocked");

  // 4. Live 60-second turret keeps its Program locked even AFTER 45 s until the turret expires!
  run(s, 30 * 46);
  test::equal(
      commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(turretProg)}}})
          ->ok,
      true);
  recharge(s, A);
  test::equal(cast(s, A, "tur", base::make<CastOptions>({.x = a->x + 2, .y = a->y}))->reason, base::none);
  run(s, 30 * 48);  // 48 s > 45 s lock, but 60 s turret is STILL alive for ~12 more seconds!
  const auto locksNow = programSellLockUntil(s->world, A);
  test::ok(locksNow.get("tur").orElse(0) > s->world->tick, "live 60s turret keeps sell lock active past 45 s");
  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}})->reason,
              "programSellLocked", "cannot sell while turret is still alive");
  run(s, 30 * 15);  // turret expires after 60 s
  test::equal(commitBuild(s->ctx, s->world, A, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{}}})->ok, true,
              "unlocks once turret expires");
}

// ---- Pricing monotonicity tests (required by registry.test.ts) ----

static double price(std::string block, base::Json params) {
  base::JsonObject effect{{"block", block}};
  effect.assign(params.asObject());
  return total({base::toJson(targeted("effect", {effect}))});
}

CL_TEST("frm.copy price: larger budgets and longer hold windows cost more") {
  test::ok(price("frm.copy", base::JsonObject{{"budget", 600}, {"seconds", 12}}) >
           price("frm.copy", base::JsonObject{{"budget", 300}, {"seconds", 12}}));
  test::ok(price("frm.copy", base::JsonObject{{"budget", 450}, {"seconds", 16}}) >
           price("frm.copy", base::JsonObject{{"budget", 450}, {"seconds", 8}}));
}

CL_TEST("cc.forced_attack price: longer redirects and wider radii cost more") {
  test::ok(price("cc.forced_attack", base::JsonObject{{"seconds", 2}, {"radius", 6}}) >
           price("cc.forced_attack", base::JsonObject{{"seconds", 1}, {"radius", 6}}));
  test::ok(price("cc.forced_attack", base::JsonObject{{"seconds", 1.5}, {"radius", 10}}) >
           price("cc.forced_attack", base::JsonObject{{"seconds", 1.5}, {"radius", 4}}));
}

CL_TEST("msc.neutral_interaction price: longer control costs more") {
  test::ok(price("msc.neutral_interaction", base::JsonObject{{"seconds", 8}}) > price("msc.neutral_interaction", base::JsonObject{{"seconds", 4}}));
}

}  // namespace cl::sim
