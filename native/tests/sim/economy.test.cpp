#include <string>
#include <tuple>

#include "base/test.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/drones.h"
#include "sim/systems/economy.h"
#include "sim/systems/respawn.h"
#include "sim/systems/transaction.h"
#include "sim/view/view.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

CL_TEST("economy: start Credits and passive income of exactly 3 per second") {
  const auto s = scene();
  test::deepEqual(s->world->players.map([&](base::Ref<Player> p) { return p->credits; }), base::Array<double>{1100, 1100, 1100, 1100});
  run(s, 60 * 30);
  test::deepEqual(s->world->players.map([&](base::Ref<Player> p) { return p->credits; }), base::Array<double>{1280, 1280, 1280, 1280});
  double total = 0;
  for (double t = 0; t < 30 * 7; t++) total += passiveCreditsAt(t, 3, 30);
  test::equal(total, 21, "whole Credits, exact over time, also for rates that do not divide the tick rate");
}

CL_TEST("economy: last hits pay by Drone type; kills by Drones pay nobody") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto p = s->world->players[0];
  const base::Array<std::tuple<std::string, double>> rewards{{"melee", 20}, {"ranged", 16}, {"siege", 45}};
  for (const auto& [type, reward] : rewards) {
    const auto d = createDrone(s->ctx, s->world, 1, 0, *base::enumFrom<DroneType>(type), 44, 24);
    const auto before = p->credits;
    hit(s, d, 9999, a);
    run(s, 1);
    test::ok(p->credits - before >= reward && p->credits - before <= reward + 1, base::cat(type, ": ", p->credits - before));
  }
  test::equal(p->lastHits, 3);

  const auto victim = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 44, 24);
  const auto killer = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 43, 24);
  const auto before = s->world->players.map([&](base::Ref<Player> x) { return x->credits; });
  hit(s, victim, 9999, killer);
  run(s, 1);
  test::ok(s->world->players.every([&](base::Ref<Player> x, double i) { return x->credits - before[i] <= 1; }), "only passive income");
  test::equal(p->lastHits, 3);
}

CL_TEST("economy: a denied Drone pays the nearest enemy Operative 40 %, and nobody if none is near") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto enemyNear = operative(s, 2);
  const auto enemyFar = operative(s, 3);
  place(s, a, 36, 20);
  place(s, enemyNear, 46, 20);
  const auto own = createDrone(s->ctx, s->world, 0, 0, DroneType::melee, 38, 22);
  own->speed = 0;
  own->hp = 30;
  place(s, own, 38, 22);
  const auto before = s->world->players.map([&](base::Ref<Player> p) { return p->credits; });
  orderAttack(s, 0, own, true);
  run(s, 20);
  test::equal(own->alive, false);
  test::equal(s->world->players[0]->denies, 1);
  test::equal(s->world->players[0]->lastHits, 0);
  const auto gained = s->world->players.map([&](base::Ref<Player> p, double i) { return p->credits - before[i]; });
  test::ok(gained[2] >= 8 && gained[2] <= 10, base::cat("the near enemy gets 8 of 20, got ", gained[2]));
  test::ok(gained[0] <= 2 && gained[3] <= 2, "nobody else is paid");
  test::ok(enemyFar->alive);

  // No enemy within the reward range: the Credits are simply gone.
  const auto t = scene();
  const auto b = operative(t, 0);
  place(t, b, 36, 20);
  const auto lone = createDrone(t->ctx, t->world, 0, 0, DroneType::ranged, 38, 22);
  lone->speed = 0;
  lone->hp = 30;
  place(t, lone, 38, 22);
  const auto start = t->world->players.map([&](base::Ref<Player> p) { return p->credits; });
  orderAttack(t, 0, lone, true);
  run(t, 20);
  test::equal(t->world->players[0]->denies, 1);
  test::ok(t->world->players.every([&](base::Ref<Player> p, double i) { return p->credits - start[i] <= 2; }));
}

CL_TEST("economy: kill 300 to the killer, 150 shared among those who helped in the last 10 s") {
  const auto s = scene();
  const auto victim = operative(s, 2);
  const auto before = s->world->players.map([&](base::Ref<Player> p) { return p->credits; });
  hit(s, victim, 100, operative(s, 0));
  run(s, 5 * 30);
  hit(s, victim, 9999, operative(s, 1));
  run(s, 1);
  const auto gained = s->world->players.map([&](base::Ref<Player> p, double i) { return p->credits - before[i]; });
  const auto passive = gained[3];
  test::equal(gained[1] - passive, 300);
  test::equal(gained[0] - passive, 150);
  test::deepEqual(base::Array<double>{s->world->players[1]->kills, s->world->players[0]->assists, s->world->players[2]->deaths},
                  base::Array<double>{1, 1, 1});
  const auto kill = s->world->events.find([&](SimEvent e) { return CL_GET(e, type) == SimEventTag::kill; });
  test::ok(kill && kill->is<SimEventKill>());
  const auto killEvent = kill->as<SimEventKill>();
  test::deepEqual(base::JsonArray{killEvent->killerSeat, killEvent->victimSeat, base::toJson(killEvent->assistSeats)},
                  base::JsonArray{1, 2, base::JsonArray{0}});
}

CL_TEST("economy: help older than the assist window does not count") {
  const auto s = scene();
  const auto victim = operative(s, 2);
  hit(s, victim, 100, operative(s, 0));
  run(s, 11 * 30);
  hit(s, victim, 9999, operative(s, 1));
  run(s, 1);
  test::equal(s->world->players[0]->assists, 0);
  test::equal(s->world->players[1]->kills, 1);
}

CL_TEST("economy: a kill by a tower or Drone goes to the player who last damaged the victim") {
  const auto s = scene();
  const auto victim = operative(s, 2);
  hit(s, victim, 100, operative(s, 0));
  run(s, 30);
  hit(s, victim, 9999, structure(s, "A.mid.outer"));
  run(s, 1);
  test::equal(s->world->players[0]->kills, 1);
  test::equal(s->world->players[0]->assists, 0);

  const auto t = scene();
  hit(t, operative(t, 2), 9999, structure(t, "A.mid.outer"));
  run(t, 1);
  test::deepEqual(t->world->players.map([&](base::Ref<Player> p) { return p->kills; }), base::Array<double>{0, 0, 0, 0},
                  "nobody helped: no kill is credited");
  test::equal(t->world->players[2]->deaths, 1);
}

CL_TEST("shop: the price is P(E) over the whole build and a transaction costs the difference") {
  const auto s = scene();
  const auto price = [&](base::Record<double> augments) {
    return buildPrice(s->ctx, base::JsonObject{{"augments", base::toJson(augments)}});
  };
  test::equal(price({}), 0, "the regulation Operative is free");
  const auto weapon = price({{"weapon", 1}});
  const auto integrity = price({{"integrity", 1}});
  const auto weaponStep = findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = {}}), "stat:weapon:up", DEFAULT_CATALOGUE());
  test::equal(weapon, weaponStep ? base::Opt<double>(weaponStep->cost) : base::none);
  const auto integrityStep = findStep(s->ctx->pricing, base::make<BuildRequest>({.augments = {}}), "stat:integrity:up", DEFAULT_CATALOGUE());
  test::equal(integrity, integrityStep ? base::Opt<double>(integrityStep->cost) : base::none);
  test::ok(weapon > 0 && integrity > 0, "power has a positive price");
  test::ok(base::abs(price({{"compute", 1}, {"vision", 1}}) - (price({{"compute", 1}}) + price({{"vision", 1}}))) <= 1,
           "stats that do not interact add up");
  // Attack and Integrity price each other only through the exchange term, which ships switched off (balance round 3).
  test::ok(base::abs(price({{"weapon", 4}, {"integrity", 4}}) - (price({{"weapon", 4}}) + price({{"integrity", 4}}))) <= 1,
           "attack and Integrity add up");
  const auto exchange = [&](base::Record<double> augments) {
    return total({}, augments, base::make<PriceOptions>({.coefficients = base::Record<double>{{"exchangeShare", 0.75}}}));
  };
  test::ok(exchange({{"weapon", 4}, {"integrity", 4}}) > exchange({{"weapon", 4}}) + exchange({{"integrity", 4}}) + 100,
           "with the exchange term they cost more together than apart");
  // Stats that multiply each other price each other: damage per attack times attacks per second.
  test::ok(price({{"weapon", 5}, {"fireRate", 5}}) > price({{"weapon", 5}}) + price({{"fireRate", 5}}) + 100,
           "weapon and fire rate together cost more than apart");
  test::ok(price({{"integrity", 5}, {"plating", 5}}) > price({{"integrity", 5}}) + price({{"plating", 5}}), "Integrity and Plating likewise");
  const auto q = quoteBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}});
  test::deepEqual(q,
                  base::make<Quote>({.ok = true, .cost = weapon, .refund = 0, .reason = base::none, .price = weapon, .revision = 0, .errors = {}}));
}

CL_TEST("shop: purchases only in the own base or while dead") {
  const auto s = scene();
  const auto a = operative(s, 0);
  test::equal(quoteBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}})->ok, true, "at the spawn point");
  place(s, a, 40, 20);
  const auto away = quoteBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}});
  test::deepEqual(base::JsonArray{away->ok, base::toJson(away->reason), away->cost},
                  base::JsonArray{false, "notInBase", buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}})},
                  "the price is still quoted");
  send(s, 0, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "notInBase");
  test::equal(a->atkDamage, 50);
  hit(s, a, 9999, operative(s, 2));
  run(s, 1);
  test::equal(a->alive, false);
  send(s, 0, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  runUntilApplied(s);
  test::equal(s->world->players[0]->build->augments["weapon"], 1, "a dead Operative may shop");
  test::equal(a->atkDamage, 65);
}

CL_TEST("shop: a transaction is checked as a whole and booked as a whole") {
  const auto s = scene();
  const auto p = s->world->players[0];
  const auto a = operative(s, 0);
  const auto snapshot = [&] {
    return base::stringify(
        base::JsonArray{p->credits, p->spent, base::toJson(p->build), a->atkDamage, a->maxHp, a->hp, a->speed, a->atkCooldown, a->plating});
  };
  const auto before = snapshot();
  const base::Array<std::tuple<base::Json, std::string>> refused{
      {base::JsonObject{{"augments", base::JsonObject{{"weapon", 2}, {"integrity", 1}}}}, "insufficientCredits"},
      {base::JsonObject{{"augments", base::JsonObject{{"rocket", 1}}}}, "unknownAugment"},
      {base::JsonObject{{"augments", base::JsonObject{{"weapon", 1.5}}}}, "invalidLevel"},
      {base::JsonObject{{"augments", base::JsonObject{{"weapon", -1}}}}, "invalidLevel"},
      {base::JsonObject{{"augments", base::JsonObject{{"weapon", 1000}}}}, "aboveMaxLevel"},
      {base::JsonObject{{"levels", base::JsonObject{}}}, "malformedBuild"},
      {nullptr, "malformedBuild"},
  };
  for (const auto& [build, reason] : refused) {
    const auto q = commitBuild(s->ctx, s->world, 0, build);
    test::equal(q->ok, false);
    test::equal(q->reason, reason);
    test::equal(snapshot(), before, base::cat("nothing changes when the transaction is refused (", reason, ")"));
  }
  const auto cost = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}, {"integrity", 1}}}});
  p->credits = cost;
  const auto ok = commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}, {"integrity", 1}}}});
  test::deepEqual(base::JsonArray{ok->ok, ok->cost, base::toJson(ok->reason), ok->price, ok->revision}, base::JsonArray{true, cost, nullptr, cost, 1},
                  "the commit answers with the new revision");
  test::equal(p->credits, 0);
  test::equal(p->spent, cost);
  test::equal(p->price, cost, "the standing price of the build is kept for the public view");
  test::equal(a->atkDamage, 65);
  test::equal(a->maxHp, 750);
  test::equal(a->hp, 600, "a higher maximum does not refill: current Integrity keeps its absolute value (v2 section 6)");
  test::deepEqual(p->build->augments,
                  base::Record<double>{
                      {"attackRange", 0},    {"bandwidth", 0},   {"bandwidthRegen", 0}, {"chassis", 0},  {"compute", 0},   {"critChance", 0},
                      {"energy", 0},         {"energyRegen", 0}, {"fireRate", 0},       {"firewall", 0}, {"healPower", 0}, {"integrity", 1},
                      {"integrityRegen", 0}, {"kineticPen", 0},  {"lifesteal", 0},      {"mobility", 0}, {"plating", 0},   {"projectileSpeed", 0},
                      {"rechargeHaste", 0},  {"resilience", 0},  {"techPen", 0},        {"vision", 0},   {"weapon", 1},
                  });
  test::deepEqual(p->build->programs, base::Array<base::Ref<ProgramDef>>{});
}

CL_TEST("shop: every Augment changes its stat; a smaller build refunds sellRefund times the drop") {
  const auto s = scene();
  const auto p = s->world->players[0];
  const auto a = operative(s, 0);
  p->credits = 100000;
  const base::Json full = base::JsonObject{{"augments", base::JsonObject{
                                                            {"weapon", 2},
                                                            {"integrity", 2},
                                                            {"integrityRegen", 4},
                                                            {"plating", 3},
                                                            {"firewall", 2},
                                                            {"fireRate", 5},
                                                            {"attackRange", 4},
                                                            {"projectileSpeed", 3},
                                                            {"mobility", 4},
                                                            {"vision", 5},
                                                            {"compute", 3},
                                                            {"bandwidth", 2},
                                                            {"bandwidthRegen", 3},
                                                            {"energy", 2},
                                                            {"energyRegen", 4},
                                                        }}};
  const auto bought = commitBuild(s->ctx, s->world, 0, full);
  test::equal(bought->ok, true);
  test::equal(bought->refund, 0);
  test::equal(a->atkDamage, 80);
  test::equal(a->atkRange, 8);
  test::ok(base::abs(a->projSpeed * 30 - 40) < 1e-9, "projectile speed rises by 5 m/s per level");
  test::equal(a->maxHp, 900);
  test::ok(base::abs(a->regen * 30 - 6) < 1e-9, "Integrity regeneration rises by 1/s per level");
  test::equal(a->plating, 50);
  test::equal(a->firewall, 40);
  test::equal(a->atkCooldown, 20, "1.5 attacks per second");
  test::equal(a->speed, 6.0 / 30);
  test::equal(a->vision, 19);
  test::equal(a->compute, 60);
  test::deepEqual(base::Array<double>{a->bwMax, a->enMax}, base::Array<double>{500, 150});
  test::ok(base::abs(a->bwRegen * 30 - 9) < 1e-9 && base::abs(a->enRegen * 30 - 20) < 1e-9, "resource regeneration has its own Augments");
  test::deepEqual(base::Array<double>{a->bw, a->en}, base::Array<double>{300, 100}, "larger pools are not refilled by the purchase");
  const auto view = buildPlayerView(s->ctx, s->world, 0);
  test::ok(base::abs(view->self->regen - 6) < 1e-9);
  test::ok(base::abs(view->self->bandwidthRegen - 9) < 1e-9);
  test::ok(base::abs(view->self->energyRegen - 20) < 1e-9);
  test::ok(base::abs(view->self->projectileSpeed - 40) < 1e-9);
  test::equal(view->self->visionRange, 19);
  test::equal(view->self->attackRange, 8);

  a->hp = 850;
  const auto credits = p->credits;
  const auto earnedBefore = p->earned;
  const auto beforePrice = buildPrice(s->ctx, full);
  const auto afterPrice = buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}});
  const auto expectedRefund = base::floor(s->ctx->rules->credits->sellRefund * (beforePrice - afterPrice));
  const auto q = commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}});
  test::deepEqual(base::JsonArray{q->ok, q->cost, q->refund, base::toJson(q->reason)}, base::JsonArray{true, 0, expectedRefund, nullptr});
  test::equal(p->credits, credits + expectedRefund, "refund returns sellRefund * (P(old) - P(new))");
  test::equal(p->earned, earnedBefore, "a refund never inflates earned Credits");
  test::equal(a->atkDamage, 65);
  test::equal(a->atkRange, 6);
  test::ok(base::abs(a->projSpeed * 30 - 25) < 1e-9);
  test::equal(a->vision, 14);
  test::equal(a->maxHp, 600);
  test::equal(a->hp, 600, "current Integrity is clamped to the lower maximum");
  test::deepEqual(base::Array<double>{a->bwMax, a->bw}, base::Array<double>{300, 300});
  // Restoring the larger build costs the difference again, and does not hand the Integrity back.
  const auto again = commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}, {"integrity", 2}}}});
  test::equal(again->cost, buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}, {"integrity", 2}}}}) -
                               buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}));
  test::deepEqual(base::Array<double>{a->maxHp, a->hp}, base::Array<double>{900, 600});
}

CL_TEST("shop: upgraded vision reaches beyond the regulation 14 m through the spatial vision search") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto enemy = operative(s, 2);
  s->world->players[0]->credits = 50000;
  place(s, a, 30, 20);
  place(s, enemy, 50, 20);
  run(s, 1);
  test::equal(buildPlayerView(s->ctx, s->world, 0)->entities.some([&](base::Ref<EntityView> e) { return e->seat == 2; }), false,
              "20 m away is hidden at 14 m vision");
  place(s, a, 6, 18);
  test::equal(commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"vision", 8}}}})->ok, true);
  test::equal(a->vision, 22);
  place(s, a, 30, 20);
  run(s, 1);
  test::equal(buildPlayerView(s->ctx, s->world, 0)->entities.some([&](base::Ref<EntityView> e) { return e->seat == 2; }), true,
              "22 m vision spots the enemy 20 m away");
}

CL_TEST("shop: attackRange, projectileSpeed, vision and regeneration price monotonically with expected synergies") {
  const auto s = scene();
  const auto p = [&](base::Record<double> augments) {
    return buildPrice(s->ctx, base::JsonObject{{"augments", base::toJson(augments)}});
  };
  // Every new Augment costs strictly more at every level up to its cap.
  for (const auto& id : base::Array<std::string>{"attackRange", "projectileSpeed", "integrityRegen", "bandwidthRegen", "energyRegen", "vision"}) {
    double prev = 0;
    for (double lv = 1; lv <= s->ctx->rules->augments[id]->maxLevel; lv++) {
      const auto now = p({{id, lv}});
      test::ok(now > prev, base::cat(id, " lv ", lv, " (", now, ") > lv ", lv - 1, " (", prev, ")"));
      prev = now;
    }
  }
  // Range and vision are convex: later metres cost more than earlier ones.
  test::ok(p({{"attackRange", 8}}) - p({{"attackRange", 4}}) > p({{"attackRange", 4}}), "attackRange is convex");
  test::ok(p({{"vision", 8}}) - p({{"vision", 4}}) > p({{"vision", 4}}), "vision is convex");
  // Range and projectile speed scale with Weapon Power and Fire Rate.
  test::ok(p({{"weapon", 6}, {"attackRange", 4}}) > p({{"weapon", 6}}) + p({{"attackRange", 4}}) + 100, "attackRange prices Weapon Power");
  test::ok(p({{"weapon", 6}, {"projectileSpeed", 5}}) > p({{"weapon", 6}}) + p({{"projectileSpeed", 5}}) + 20, "projectileSpeed prices Weapon Power");
  test::ok(p({{"attackRange", 6}, {"projectileSpeed", 5}}) > p({{"attackRange", 6}}) + p({{"projectileSpeed", 5}}) + 10,
           "projectileSpeed scales with range");
}

CL_TEST("shop: sending the same transaction twice costs once") {
  const auto s = scene();
  send(s, 0, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  runUntilApplied(s);
  send(s, 0, base::make<CommandCommit>({.build = base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}}));
  runUntilApplied(s);
  test::equal(s->world->players[0]->spent, buildPrice(s->ctx, base::JsonObject{{"augments", base::JsonObject{{"weapon", 1}}}}));
  test::equal(s->world->players[0]->revision, 2, "both commits were booked; the second one cost nothing");
}

CL_TEST("respawn: delay grows with match time up to the cap") {
  const auto r = scene()->ctx->rules;
  test::equal(respawnDelay(r, 0), 8 * 30);
  test::equal(respawnDelay(r, 59 * 30), 8 * 30, "steps per full minute");
  test::equal(respawnDelay(r, 5 * 60 * 30), (8 + 5 * 2) * 30);
  test::equal(respawnDelay(r, 60 * 60 * 30), 40 * 30);
}

CL_TEST("respawn: a dead Operative returns at its spawn point with full Integrity and keeps its purchases") {
  const auto s = scene();
  const auto a = operative(s, 0);
  commitBuild(s->ctx, s->world, 0, base::JsonObject{{"augments", base::JsonObject{{"integrity", 1}}}});
  place(s, a, 40, 20);
  send(s, 0, base::make<CommandMove>({.x = 50, .y = 24}));
  runUntilApplied(s);
  hit(s, a, 9999, operative(s, 2));
  run(s, 1);
  test::equal(a->alive, false);
  test::equal(a->order, 0);
  send(s, 0, base::make<CommandMove>({.x = 50, .y = 24}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "dead");
  run(s, 8 * 30 - 10);
  test::equal(a->alive, false);
  run(s, 12);
  test::equal(a->alive, true);
  test::deepEqual(base::Array<double>{a->x, a->y}, base::Array<double>{6, 18});
  test::equal(a->hp, 750);
  test::equal(s->world->players[0]->build->augments["integrity"], 1);
}

CL_TEST("base: fast regeneration inside the own base, slow outside") {
  const auto s = scene();
  const auto home = operative(s, 0);
  const auto away = operative(s, 1);
  place(s, away, 40, 20);
  home->hp = 300;
  away->hp = 300;
  run(s, 30);
  test::ok(base::abs(home->hp - (300 + 2 + 0.2 * 600)) < 1e-6, base::cat("in the base 20 % of maximum per second plus 2: ", home->hp));
  test::ok(base::abs(away->hp - 302) < 1e-6, base::cat("outside 2 per second: ", away->hp));
  const auto enemy = operative(s, 2);
  place(s, enemy, 8, 20);
  enemy->hp = 300;
  run(s, 30);
  test::ok(base::abs(enemy->hp - 302) < 1e-6, "the enemy base does not heal");
}

}  // namespace cl::sim
