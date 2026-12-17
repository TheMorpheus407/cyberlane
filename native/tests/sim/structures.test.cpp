#include "base/test.h"
#include "sim/systems/drones.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

CL_TEST("structures: starting values") {
  const auto s = scene(base::make<SceneOptions>({.armedStructures = true}));
  const auto outer = structure(s, "A.mid.outer");
  const auto gate = structure(s, "A.mid.gate");
  const auto core = structure(s, "A.core");
  test::deepEqual(base::Array<double>{outer->maxHp, outer->atkDamage, outer->atkRange, outer->atkCooldown}, base::Array<double>{2500, 140, 9, 33});
  test::deepEqual(base::Array<double>{gate->maxHp, gate->atkDamage, gate->atkRange}, base::Array<double>{3500, 200, 9.5});
  test::deepEqual(base::Array<double>{core->maxHp, core->atkDamage, core->atkRange}, base::Array<double>{5000, 220, 10});
}

CL_TEST("structures: they become vulnerable in order: outer Node, Gate, Core") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto outer = structure(s, "B.mid.outer");
  const auto gate = structure(s, "B.mid.gate");
  const auto core = structure(s, "B.core");
  test::deepEqual(base::Array<bool>{outer->vulnerable, gate->vulnerable, core->vulnerable}, base::Array<bool>{true, false, false});

  // Attacks on protected structures are refused and do nothing, whatever the damage type.
  place(s, a, 56, 24);
  send(s, 0, base::make<CommandAttack>({.target = aliasFor(s, 0, gate)}));
  runUntilApplied(s);
  test::equal(privateEvents(s, 0, "rejected")[0]["reason"], "invulnerable");
  hit(s, gate, 9999, a, DamageType::override_);
  hit(s, core, 9999, a, DamageType::override_);
  run(s, 1);
  test::equal(gate->hp, gate->maxHp);
  test::equal(core->hp, core->maxHp);

  hit(s, outer, 9999, a);
  run(s, 2);
  test::deepEqual(base::Array<bool>{outer->alive, gate->vulnerable, core->vulnerable}, base::Array<bool>{false, true, false});

  hit(s, gate, 9999, a);
  run(s, 2);
  test::deepEqual(base::Array<bool>{gate->alive, core->vulnerable}, base::Array<bool>{false, true});
}

CL_TEST("structures: Backstreet has the middle Node between outer Node and Gate") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("backstreet"), .teamSize = 1, .armedStructures = true}));
  const auto a = operative(s, 0);
  const auto outer = structure(s, "B.mid.outer");
  const auto middle = structure(s, "B.mid.middle");
  const auto gate = structure(s, "B.mid.gate");
  test::deepEqual(base::Array<double>{middle->maxHp, middle->atkDamage}, base::Array<double>{3000, 170});
  test::deepEqual(base::Array<bool>{outer->vulnerable, middle->vulnerable, gate->vulnerable}, base::Array<bool>{true, false, false});
  hit(s, outer, 9999, a);
  run(s, 2);
  test::deepEqual(base::Array<bool>{middle->vulnerable, gate->vulnerable}, base::Array<bool>{true, false});
  hit(s, middle, 9999, a);
  run(s, 2);
  test::equal(gate->vulnerable, true);
}

CL_TEST("structures: a Gate goes down, reinforces the enemy's waves, and returns with half Integrity") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto gate = structure(s, "B.mid.gate");
  const auto core = structure(s, "B.core");
  hit(s, structure(s, "B.mid.outer"), 9999, a);
  run(s, 2);
  hit(s, gate, 9999, a);
  run(s, 2);
  const auto downAt = s->world->tick - 2;
  test::equal(gate->alive, false);
  test::equal(gate->restoreTick, downAt + 240 * 30);
  test::equal(core->vulnerable, true);
  run(s, 240 * 30 - 10);
  test::equal(gate->alive, false, "still down just before the time is up");
  run(s, 12);
  test::equal(gate->alive, true);
  test::equal(gate->hp, 1750);
  test::equal(gate->vulnerable, true, "it can be taken down again");
  test::equal(core->vulnerable, false, "the Core is protected again once every Gate is back");
}

CL_TEST("structures: District's Core is open while at least one Gate is down and fires slower with both down") {
  const auto s = scene(base::make<SceneOptions>({.map = loadMap("district"), .teamSize = 4, .armedStructures = true}));
  const auto a = operative(s, 0);
  const auto core = structure(s, "B.core");
  const auto normal = core->atkCooldown;
  test::equal(core->vulnerable, false);
  for (const auto& lane : base::Array<std::string>{"top", "bottom"}) {
    hit(s, structure(s, base::cat("B.", lane, ".outer")), 9999, a);
    run(s, 2);
  }
  hit(s, structure(s, "B.top.gate"), 9999, a);
  run(s, 2);
  test::equal(core->vulnerable, true);
  test::equal(core->atkCooldown, normal, "one Gate down: normal rate");
  hit(s, structure(s, "B.bottom.gate"), 9999, a);
  run(s, 2);
  test::equal(core->atkCooldown, normal * 2, "both Gates down: half the rate");
  run(s, 240 * 30);
  test::equal(core->vulnerable, false);
  test::equal(core->atkCooldown, normal);
}

CL_TEST("structures: with a single Gate the Core keeps its rate (decision for Backstreet)") {
  const auto s = scene(base::make<SceneOptions>({.armedStructures = true}));
  const auto a = operative(s, 0);
  const auto core = structure(s, "B.core");
  const auto normal = core->atkCooldown;
  hit(s, structure(s, "B.mid.outer"), 9999, a);
  run(s, 2);
  hit(s, structure(s, "B.mid.gate"), 9999, a);
  run(s, 2);
  test::equal(core->vulnerable, true);
  test::equal(core->atkCooldown, normal);
}

CL_TEST("structures: towers prefer Drones to Operatives") {
  const auto s = scene(base::make<SceneOptions>({.armedStructures = true}));
  const auto tower = structure(s, "A.mid.outer");
  const auto enemy = operative(s, 2);
  place(s, enemy, 34, 22);
  const auto drone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 37, 18);
  drone->speed = 0;
  place(s, drone, 37, 18);
  run(s, 3);
  test::equal(tower->targetId, drone->id, "the Drone is the target although the Operative is closer");
  hit(s, drone, 9999, tower);
  run(s, 3);
  test::equal(tower->targetId, enemy->id, "without Drones the Operative is shot");
  run(s, 60);
  test::ok(enemy->hp < 600);
}

CL_TEST("structures: an Operative that damages an allied Operative in range draws the tower's fire") {
  const auto s = scene(base::make<SceneOptions>({.armedStructures = true}));
  const auto tower = structure(s, "A.mid.outer");
  const auto defender = operative(s, 0);
  const auto attacker = operative(s, 2);
  place(s, defender, 31, 23);
  place(s, attacker, 35, 23);
  const auto drone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 37, 18);
  drone->speed = 0;
  drone->atkDamage = 0;
  drone->maxHp = 1000000;
  drone->hp = 1000000;
  place(s, drone, 37, 18);
  run(s, 3);
  test::equal(tower->targetId, drone->id);
  orderAttack(s, 2, defender);
  run(s, 15);
  test::ok(defender->hp < 600, "the attack has landed");
  test::equal(tower->targetId, attacker->id, "the tower switches to the aggressor");
  // The aggressor walks out of range: back to the Drone.
  send(s, 2, base::make<CommandMove>({.x = 44, .y = 23}));
  run(s, 90);
  test::equal(tower->targetId, drone->id);
}

CL_TEST("structures: destroying one pays every member of the other team") {
  const auto s = scene();
  const auto a = operative(s, 0);
  const auto before = s->world->players.map([&](base::Ref<Player> p) { return p->credits; });
  hit(s, structure(s, "B.mid.outer"), 9999, a);
  run(s, 2);
  hit(s, structure(s, "B.mid.gate"), 9999, a);
  run(s, 2);
  const auto gained = s->world->players.map([&](base::Ref<Player> p, double i) { return p->credits - before[i]; });
  test::equal(gained[0], gained[1], "both members of team A");
  test::ok(gained[0] >= 150 + 250 && gained[0] <= 150 + 250 + 1, "Node 150 and Gate 250, plus passive income");
  test::ok(gained[2] <= 1 && gained[3] <= 1, "team B gets nothing for its own losses");
}

CL_TEST("structures: a destroyed Core ends the match; both at once is a draw") {
  const auto s = scene();
  const auto a = operative(s, 0);
  for (const auto& id : base::Array<std::string>{"B.mid.outer", "B.mid.gate"}) {
    hit(s, structure(s, id), 9999, a);
    run(s, 2);
  }
  hit(s, structure(s, "B.core"), 9999, a);
  run(s, 1);
  test::equal(s->world->winner, 0);
  const auto tick = s->world->tick;
  run(s, 30);
  test::equal(s->world->tick, tick, "the world stands still after the end");
  test::equal(send(s, 0, base::make<CommandStop>({})), false, "no commands are accepted any more");

  const auto d = scene();
  const auto b = operative(d, 2);
  for (const auto& team : base::Array<std::string>{"A", "B"}) {
    for (const auto& id : base::Array<std::string>{base::cat(team, ".mid.outer"), base::cat(team, ".mid.gate")}) {
      hit(d, structure(d, id), 9999, team == "A" ? b : operative(d, 0));
      run(d, 2);
    }
  }
  hit(d, structure(d, "A.core"), 9999, b);
  hit(d, structure(d, "B.core"), 9999, operative(d, 0));
  run(d, 1);
  test::equal(d->world->winner, 2, "draw");
}

}  // namespace cl::sim
