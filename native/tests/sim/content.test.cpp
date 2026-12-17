#include "base/test.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/math/hash.h"
#include "sim/math/prng.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

CL_TEST("rules: seconds and metres per second become ticks and metres per tick") {
  const auto r = compileRules(loadBalance());
  test::equal(r->tickRate, 30);
  test::equal(r->operative->maxHp, 600);
  test::equal(r->operative->speed, 5.0 / 30);
  test::equal(r->operative->attack->cooldown, 30);
  test::equal(r->operative->attack->projSpeed, 25.0 / 30);
  test::equal(r->drones->waveInterval, 900);
  test::equal(r->drones->types[DroneType::siege]->prefersStructures, true);
  test::equal(r->structures[StructureKind::outer]->attack->cooldown, 33, "0.9 attacks per second is 33 whole ticks");
  test::equal(r->gate->downTicks, 240 * 30);
  test::deepEqual(r->drones->wave, base::Array<base::Ref<RulesDronesWave>>{
                                       base::make<RulesDronesWave>({.type = DroneType::melee, .count = 3}),
                                       base::make<RulesDronesWave>({.type = DroneType::ranged, .count = 3}),
                                   });
}

CL_TEST("rules: attack intervals are whole ticks, at least one") {
  test::equal(cooldownTicks(30, 1), 30);
  test::equal(cooldownTicks(30, 1.1), 27);
  test::equal(cooldownTicks(30, 100), 1);
}

CL_TEST("rules: mode overrides patch the balance key by key and reject unknown keys") {
  const auto base_ = loadBalance();
  const auto patched = mergeBalance(base_, base::JsonObject{
                                               {"credits", base::JsonObject{{"passivePerSecond", 9}}},
                                               {"structures", base::JsonObject{{"core", base::JsonObject{{"integrity", 1}}}}},
                                           });
  test::equal(patched->credits->passivePerSecond, 9);
  test::equal(patched->credits->start, base_->credits->start, "untouched siblings stay");
  test::equal(patched->structures->core->integrity, 1);
  test::equal(patched->structures->core->attack->damage, base_->structures->core->attack->damage);
  test::equal(base_->credits->passivePerSecond, 3, "the base object is not changed");
  test::throws([&] { mergeBalance(base_, base::JsonObject{{"credits", base::JsonObject{{"pasive", 1}}}}); }, "unknown value balance.credits.pasive");
}

CL_TEST("content: every mode fits its maps and its bot roster") {
  const auto modes = loadModes();
  const auto balance = loadBalance();
  for (const auto& [id, mode] : modes.entries()) {
    for (const auto& mapId : mode->maps) {
      const auto ctx = createContext(loadMap(mapId), balance, mode);
      test::equal(ctx->seats, mode->teamSize * 2, id);
      test::equal(mode->defaultBots ? base::Opt<double>((*mode->defaultBots).length()) : base::none, base::Opt<double>(mode->teamSize),
                  base::cat(id, ": one default bot per seat of a team"));
      for (const auto& bot : mode->defaultBots.orElse(base::Array<base::Ref<ModeDataDefaultBots>>{})) {
        test::ok(ctx->laneIds.includes(bot->lane), base::cat(id, ": lane ", bot->lane));
      }
    }
  }
  test::equal(modes["4v4"]->windowTicks, 3, "scripted modes use 100 ms windows");
  test::equal(modes["4v4-human"]->windowTicks, 8, "the human mode uses 267 ms windows");
}

CL_TEST("content: a mode refuses a map it is not played on") {
  test::throws([&] { createContext(loadMap("backstreet"), loadBalance(), loadModes()["4v4"]); }, "does not allow map");
}

CL_TEST("content: maps carry what the rules need") {
  const auto district = loadMap("district");
  test::equal(district->lanes.length(), 2);
  test::equal(district->structures.length(), 10);
  test::equal(district->camps.length(), 12);
  test::deepEqual(district->objectives.map([](base::Ref<MapObjective> o) { return o->type; }).sort(), base::Array<std::string>{"relay", "wrecker"});
  const auto backstreet = loadMap("backstreet");
  test::equal(backstreet->lanes.length(), 1);
  test::deepEqual(backstreet->structures.filter([](base::Ref<MapStructure> s) { return s->team == TeamName::A; })
                      .map([](base::Ref<MapStructure> s) { return base::str(s->kind); })
                      .sort(),
                  base::Array<std::string>{"core", "gate", "middle", "outer"});
  for (const auto& map : base::Array<base::Ref<MapData>>{district, backstreet}) {
    for (const auto& s : map->structures) {
      const auto twin =
          map->structures.find([&](base::Ref<MapStructure> o) { return o->team != s->team && o->kind == s->kind && o->lane == s->lane; });
      test::ok(twin, base::cat(s->id, " has a counterpart"));
      test::ok(base::abs((*twin)->x - (map->width - s->x)) < 1e-9 && (*twin)->y == s->y, base::cat(s->id, " is mirrored"));
    }
  }
}

CL_TEST("hash: equal input gives equal digests, any difference a different one") {
  const auto digest = [](base::Array<double> values) -> std::string {
    const auto h = createHasher();
    for (const auto& v : values) h->num(v);
    return h->digest();
  };
  test::equal(digest({1, 2, 3}), digest({1, 2, 3}));
  test::notEqual(digest({1, 2, 3}), digest({1, 2, 3.0000000000000004}));
  test::notEqual(digest({1, 2, 3}), digest({3, 2, 1}));
  test::equal(digest({0}), digest({-0.0}), "negative zero counts as zero");
  test::match(digest({}), "^[0-9a-f]{16}$");
}

CL_TEST("prng: reproducible from the seed and roughly uniform") {
  const auto a = createPrng(42);
  const auto b = createPrng(42);
  const auto c = createPrng(43);
  const base::Array<double> first{a->next(), a->next(), a->next()};
  test::deepEqual(first, base::Array<double>{b->next(), b->next(), b->next()});
  test::notDeepEqual(first, base::Array<double>{c->next(), c->next(), c->next()});
  double sum = 0;
  for (double i = 0; i < 10000; i++) {
    const double v = a->next();
    test::ok(v >= 0 && v < 1);
    sum += v;
  }
  test::ok(base::abs(sum / 10000 - 0.5) < 0.02);
  for (double i = 0; i < 100; i++) test::ok(a->int_(5) < 5);
}

}  // namespace cl::sim
