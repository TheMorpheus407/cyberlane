// What a script on the other side can learn about illusions and disguises from the handles in its views and from the
// reasons for refused casts: nothing that the looks do not show (invariant (g)).
#include <string>

#include "base/test.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/systems/objectives.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"
#include "tests/sim/programs.h"

namespace cl::sim {

namespace {

base::Json decoy(double secs = 8) {
  return base::JsonObject{{"block", "wld.decoy"}, {"distance", 2}, {"seconds", secs}, {"integrity", 200}};
}
base::Json clone(double secs = 8) {
  return base::JsonObject{{"block", "wld.clone"}, {"damageShare", 0.4}, {"damageTakenMul", 2}, {"integrity", 300}, {"seconds", secs}};
}
/** What an unseen caster may do as well: it shows nowhere. */
base::Json shield() {
  return base::JsonObject{{"block", "def.shield"}, {"amount", 50}, {"seconds", 1}};
}

base::Ref<Entity> illusionOf(base::Ref<Scene> s) {
  return *s->world->entities.find([](base::Ref<Entity> e) { return e->alive && !e->removed && (e->subtype == "decoy" || e->subtype == "clone"); });
}

base::Array<base::Ref<EntityView>> bodies(base::Ref<Scene> s, double seat, double of) {
  return view(s, seat)->entities.filter([&](base::Ref<EntityView> e) { return e->kind == EntityViewKind::operative && e->seat == of; });
}

/** The handle the enemies' roster names for a player: PlayerInfo.entityId. */
double rosterHandle(base::Ref<Scene> s, double seat, double of) {
  return view(s, seat)->players[of]->entityId;
}

std::string viewText(base::Ref<Scene> s, double seat) {
  return base::stringify(view(s, seat));
}

/** A duel in which team B's Operative casts `effect` (or, `instead`, a shield) in its own base, where team A sees nothing. */
base::Ref<Scene> castUnseen(base::Json effect, double seed = 1, bool instead = false) {
  const auto s = duel(5);
  s->world->seed = seed;
  place(s, operative(s, A), 20, 20);
  place(s, operative(s, B), 70, 20);
  equip(s, B, {active("trick", {effect}), active("shield", {shield()})});
  cast(s, B, instead ? "shield" : "trick", base::make<CastOptions>({.x = 60, .y = 20}), 1);
  test::equal(bodies(s, A, B).length(), 0, "team A sees neither");
  return s;
}

/** Of `rounds` casts, how often the real body is the one whose handle is not the roster's. */
double rightGuesses(base::Fn<base::Ref<Scene>(double round)> play, double rounds) {
  double right = 0;
  for (double i = 0; i < rounds; i++) {
    const auto s = play(i);
    const auto seen = bodies(s, A, B);
    test::equal(seen.length(), 2, "both bodies in sight");
    const auto roster = rosterHandle(s, A, B);
    test::equal(seen.filter([&](base::Ref<EntityView> e) { return e->id == roster; }).length(), 1, "one of them has the roster's handle");
    if (operative(s, B)->alias[0] != roster) right++;
  }
  return right;
}

/** A coin's share of 200 throws: 5 standard deviations wide, and the seeds are fixed. */
void fair(double right, std::string what) {
  test::ok(right > 64 && right < 136, base::cat(what, ": right ", right, " of 200 times"));
}

}  // namespace

CL_TEST("illusions: no rule about handles finds the real body, cast unseen or in sight") {
  for (const auto& [name, effect] : base::Array<std::tuple<std::string, base::Json>>{{"decoy", decoy()}, {"clone", clone()}}) {
    // Both come into sight at the same moment.
    fair(rightGuesses(
             [&](double i) {
               const auto s = castUnseen(effect, 1000 + i * 7);
               const auto ill = illusionOf(s);
               ill->x = 43;
               ill->y = 20;
               place(s, operative(s, B), 45, 20);
               place(s, operative(s, A), 40, 20);
               return s;
             },
             200),
         base::cat(name, " cast unseen"));
    fair(rightGuesses(
             [&](double i) {
               const auto s = duel(5);
               s->world->seed = 1000 + i * 7;
               place(s, operative(s, A), 40, 20);
               place(s, operative(s, B), 45, 20);
               equip(s, B, {active("trick", {effect})});
               cast(s, B, "trick", base::make<CastOptions>({.x = 40, .y = 20}), 1);
               return s;
             },
             200),
         base::cat(name, " cast in sight"));
  }
}

CL_TEST("illusions: of several that appear together with their owner every body has each handle equally often") {
  const auto illusions = [](base::Ref<Scene> s) {
    return s->world->entities.filter([](base::Ref<Entity> e) { return e->alive && !e->removed && (e->subtype == "decoy" || e->subtype == "clone"); });
  };
  for (const auto& [name, second] : base::Array<std::tuple<std::string, base::Json>>{{"two decoys", decoy()}, {"a decoy and a clone", clone()}}) {
    for (const bool inSight : {false, true}) {
      const double rounds = 600;
      // How often the owner, the first and the second illusion had the roster's handle, the next one and the newest.
      double had[3][3] = {};
      for (double i = 0; i < rounds; i++) {
        const auto s = duel(5);
        s->world->seed = 1000 + i * 7;
        place(s, operative(s, A), inSight ? 40 : 20, 20);
        place(s, operative(s, B), inSight ? 45 : 70, 20);
        equip(s, B, {active("trick", {decoy(), second})});
        cast(s, B, "trick", base::make<CastOptions>({.x = inSight ? 40.0 : 60.0, .y = 20}), 1);
        const auto fakes = illusions(s);
        test::equal(fakes.length(), 2);
        if (!inSight) {
          test::equal(bodies(s, A, B).length(), 0, "cast unseen");
          for (double k = 0; k < 2; k++) {
            fakes[k]->x = 42 + k;
            fakes[k]->y = 20;
          }
          operative(s, B)->x = 45;
          place(s, operative(s, A), 40, 20);
        }
        const auto handles = bodies(s, A, B).map([](base::Ref<EntityView> e) { return e->id; });
        handles.sort([](double a, double b) { return a - b; });
        test::equal(handles.length(), 3, "all three in sight");
        test::equal(handles[0], rosterHandle(s, A, B), "the roster's handle is one of them");
        const base::Array<base::Ref<Entity>> order{operative(s, B), fakes[0], fakes[1]};
        for (double k = 0; k < 3; k++) {
          const double place = handles.indexOf(order[k]->alias[0]);
          test::ok(place >= 0, "every body is shown under its own handle");
          had[static_cast<int>(k)][static_cast<int>(place)]++;
        }
      }
      // A third of 600 is 200, and 5 standard deviations are 58; the seeds are fixed.
      for (int k = 0; k < 3; k++)
        for (int place = 0; place < 3; place++)
          test::ok(had[k][place] > 142 && had[k][place] < 258, base::cat(name, inSight ? " cast in sight" : " cast unseen", ": body ", k,
                                                                         " had handle ", place, " ", had[k][place], " of 600 times"));
    }
  }
}

CL_TEST("illusions: the coins of one match do not follow from the first of them") {
  // As the old rule had it, bit by bit the same share of the seed: one seen coin gave all others of the match.
  const auto coinsOf = [](double seed) {
    base::Array<bool> coins;
    for (double i = 0; i < 24; i++) {
      const auto s = duel(5);
      s->world->seed = seed;
      s->world->tick += i * 3;
      place(s, operative(s, A), 40, 20);
      place(s, operative(s, B), 45, 20);
      equip(s, B, {active("trick", {decoy()})});
      cast(s, B, "trick", base::make<CastOptions>({.x = 40, .y = 20}), 1);
      coins.push(operative(s, B)->alias[0] == rosterHandle(s, A, B));
    }
    return coins;
  };
  const auto a = coinsOf(12345);
  const auto b = coinsOf(98765);
  double same = 0;
  for (double i = 0; i < a.length(); i++)
    if (a[i] == b[i]) same++;
  test::ok(same > 0 && same < a.length(), base::cat("two seeds agree in ", same, " of ", a.length(), " coins: neither always nor never"));
}

CL_TEST("illusions: whoever comes into sight alone has the handle the owner would have, and a body in sight keeps its own") {
  // The illusion first, the owner later.
  const auto s = castUnseen(decoy());
  const double roster = rosterHandle(s, A, B);
  const auto ill = illusionOf(s);
  place(s, operative(s, A), 40, 20);
  place(s, ill, 43, 20);
  test::equal(bodies(s, A, B).length(), 1);
  test::equal(bodies(s, A, B)[0]->id, roster, "a lone illusion looks like the Operative the roster names");
  place(s, operative(s, B), 45, 20);
  test::equal(ill->alias[0], roster, "it keeps the handle when the owner joins it");
  test::equal(bodies(s, A, B).length(), 2);

  // The owner first, the illusion later.
  const auto t = castUnseen(decoy());
  const auto late = illusionOf(t);
  place(t, operative(t, A), 40, 20);
  place(t, operative(t, B), 45, 20);
  test::equal(bodies(t, A, B)[0]->id, roster);
  place(t, late, 43, 20);
  test::equal(operative(t, B)->alias[0], roster, "the owner keeps its handle when the illusion joins it");
  test::equal(bodies(t, A, B).length(), 2);
}

CL_TEST("illusions: an owner in sight as a Drone does not give a lone illusion away") {
  for (double seed = 1; seed <= 20; seed++) {
    const auto s = duel(5);
    s->world->seed = seed;
    place(s, operative(s, A), 40, 20);
    place(s, operative(s, B), 45, 20);
    equip(s, B, {active("guise", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 6}}, decoy()})});
    const double roster = rosterHandle(s, A, B);
    cast(s, B, "guise", base::make<CastOptions>({.x = 40, .y = 20}), 1);
    const auto seen = bodies(s, A, B);
    test::equal(seen.length(), 1, "the decoy only");
    test::equal(seen[0]->id, roster, base::cat("seed ", seed));
  }
}

CL_TEST("illusions: one cast, and ended, out of sight leaves no trace in the other team's views") {
  for (const auto& effect : base::Array<base::Json>{decoy(2), clone(3)}) {
    const auto with = castUnseen(effect);
    const auto without = castUnseen(effect, 1, true);
    const auto same = [&](std::string when) {
      test::ok(viewText(with, A) == viewText(without, A), base::cat(when, ": the views are the same"));
    };
    same("after the cast");
    // The next unit team A sees has the next handle in both worlds.
    base::Array<base::Ref<Entity>> drones;
    for (const auto& s : {with, without}) {
      drones.push(createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 26, 20));
      run(s, 2);
    }
    same("the next Drone in sight");
    // Out of the way: when a Drone thinks depends on its place in the world's list, which no view shows.
    for (const auto& drone : drones) {
      drone->alive = false;
      drone->removed = true;
    }
    for (const auto& s : {with, without}) run(s, 120);
    test::ok(!with->world->entities.some([](base::Ref<Entity> e) { return e->subtype == "decoy" || e->subtype == "clone"; }), "the illusion is gone");
    same("after its end");
    for (const auto& s : {with, without}) {
      place(s, operative(s, A), 40, 20);
      place(s, operative(s, B), 45, 20);
    }
    same("when the caster comes into sight");
  }
}

CL_TEST("illusions: the next unit in sight has the same handle whether a lone body was the owner or its illusion") {
  const auto nextHandle = [](base::Ref<Scene> s) {
    const auto drone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 41, 20);
    run(s, 1);
    return aliasFor(s, A, drone);
  };
  const auto lone = castUnseen(decoy());
  const auto real = castUnseen(decoy());
  place(lone, operative(lone, A), 40, 20);
  place(real, operative(real, A), 40, 20);
  place(lone, illusionOf(lone), 43, 20);
  place(real, operative(real, B), 43, 20);
  test::equal(bodies(lone, A, B)[0]->id, bodies(real, A, B)[0]->id);
  test::equal(nextHandle(lone), nextHandle(real), "no handle is missing between the illusion and the next Drone");
  // The other body, later: from here on both worlds show two bodies.
  place(lone, operative(lone, B), 45, 20);
  place(real, illusionOf(real), 45, 20);
  test::equal(displayAlias(operative(lone, B), 0), displayAlias(illusionOf(real), 0), "whoever comes second");

  // The same if the owner is in sight as a Drone: the views count on without a gap, and the Drone's end shows no other.
  const auto s = duel(5);
  place(s, operative(s, A), 40, 20);
  place(s, operative(s, B), 45, 20);
  equip(s, B,
        {active("guise", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 6}}, decoy()}), active("shield", {shield()})});
  const double before = s->world->teams[0]->nextAlias;
  cast(s, B, "guise", base::make<CastOptions>({.x = 40, .y = 20}), 1);
  test::equal(displayAlias(operative(s, B), 0), before, "the Drone it seems to be is the next in sight");
  test::equal(nextHandle(s), before + 1);
  cast(s, B, "shield", base::make<CastOptions>({}), 1);
  test::equal(bodies(s, A, B).length(), 2, "undisguised, both bodies are Operatives");
  test::ok(bodies(s, A, B).every([](base::Ref<EntityView> e) { return e->id > 0; }), "and each has a handle");
}

CL_TEST("illusions: the end of one that was seen and left does not show, and its owner comes back under the roster's handle") {
  const auto s = castUnseen(decoy(3));
  const double roster = rosterHandle(s, A, B);
  const auto ill = illusionOf(s);
  place(s, operative(s, A), 40, 20);
  place(s, ill, 43, 20);
  place(s, operative(s, B), 45, 20);
  const double other = operative(s, B)->alias[0];
  test::notEqual(other, roster, "the illusion came first and has the roster's handle");
  place(s, ill, 70, 24);
  run(s, 100);
  test::ok(ill->removed, "it ended out of sight");
  test::equal(rosterHandle(s, A, B), roster, "the roster does not tell");
  test::equal(bodies(s, A, B).length(), 1);
  test::equal(bodies(s, A, B)[0]->id, other, "nor does the body in sight");
  place(s, operative(s, B), 70, 20);
  place(s, operative(s, B), 45, 20);
  test::equal(bodies(s, A, B)[0]->id, roster, "out of sight it took its handle back");
  test::ok(!resolveAlias(s->world, 0, other), "the other one names nothing any more");
}

CL_TEST("disguise: a buff picked up is told under the Drone's handle") {
  const auto s = duel(5);
  place(s, operative(s, A), 40, 20);
  place(s, operative(s, B), 45, 20);
  equip(s, B, {active("guise", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 6}}})});
  cast(s, B, "guise", base::make<CastOptions>({}), 1);
  const double drone = displayAlias(operative(s, B), 0);
  test::notEqual(drone, rosterHandle(s, A, B));
  dropPickup(s->ctx, s->world, "BITE", 45, 20, 0, -1);
  run(s, 1);
  const auto told = s->world->teamEvents[0].filter([](ViewEvent e) { return e.is<ViewEventPickup>(); });
  test::equal(told.length(), 1);
  test::equal(told[0].as<ViewEventPickup>()->entity, drone);
}

CL_TEST("casts: a refusal from far away is the same for a body and its illusion, for a Drone and a disguise") {
  const auto s = duel(5);
  const auto a = operative(s, A);
  const auto b = operative(s, B);
  place(s, a, 36, 20);
  place(s, b, 46, 20);
  const auto only = [](std::string id, std::string cls, double range) {
    return active(id, {base::JsonObject{{"block", "del.target_enemy"},
                                        {"range", range},
                                        {"affects", base::JsonArray{cls}},
                                        {"effects", base::JsonArray{base::JsonObject{{"block", "dmg.direct"}, {"amount", 30}}}}}});
  };
  equip(s, A, {only("men", "operative", 2), only("drones", "drone", 2), only("menfar", "operative", 14), only("dronesfar", "drone", 14)});
  equip(s, B, {active("trick", {clone()}), active("guise", {base::JsonObject{{"block", "vis.disguise"}, {"as", "melee"}, {"seconds", 6}}})});
  cast(s, B, "trick", base::make<CastOptions>({.x = 40, .y = 20}), 1);
  const auto ill = illusionOf(s);
  const auto ask = [&](std::string program, base::Ref<Entity> target) {
    // By the handle the views show, as a script has it.
    send(s, A, base::make<CommandCast>({.program = program, .target = displayAlias(target, 0)}));
    runUntilApplied(s);
    const auto refused = privateEvents(s, A, "rejected");
    return refused.length() > 0 ? refused[refused.length() - 1]["reason"].asString() : std::string("accepted");
  };
  for (const auto& program : base::Array<std::string>{"men", "drones"}) {
    test::equal(ask(program, ill), "outOfRange", program + " at the illusion");
    test::equal(ask(program, b), "outOfRange", program + " at the body");
    test::equal(programState(s, A, program)->charges, 1);
  }
  // In range the looks decide: a Drones-only Program is refused at both, an Operatives-only one spends its charge at both.
  test::equal(ask("dronesfar", ill), "wrongClass");
  test::equal(ask("dronesfar", b), "wrongClass");
  const double illHp = ill->hp;
  test::equal(ask("menfar", ill), "accepted");
  test::equal(programState(s, A, "menfar")->charges, 0, "the answer costs the charge");
  test::equal(ill->hp, illHp, "and a Program for Operatives does nothing to an illusion");

  cast(s, B, "guise", base::make<CastOptions>({}), 1);
  const auto drone = createDrone(s->ctx, s->world, 1, 0, DroneType::melee, 46, 21);
  run(s, 1);
  test::equal(ask("drones", drone), "outOfRange", "a real Drone");
  test::equal(ask("drones", b), "outOfRange", "an Operative that looks like one");
  test::equal(ask("men", drone), "outOfRange");
  test::equal(ask("men", b), "outOfRange");
  recharge(s, A);
  test::equal(ask("menfar", drone), "wrongClass");
  test::equal(ask("menfar", b), "wrongClass", "in range it is refused as the Drone it seems to be");
  test::equal(ask("dronesfar", b), "accepted");
  test::equal(programState(s, A, "dronesfar")->charges, 0);
}

}  // namespace cl::sim
