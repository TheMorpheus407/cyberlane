#include <string>

#include "base/inexact.h"
#include "base/test.h"
#include "bots/api.h"
#include "bots/geometry.h"
#include "bots/index.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/drones.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"

namespace cl::bots {

static base::Ref<Bot> bot(base::Ref<sim::Scene> s, std::string type, double seat, std::string lane = "mid", double seed = 7);
static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double windows,
                 base::Opt<base::Fn<void(double, sim::Command)>> onCommand = base::none);

static base::Ref<Bot> bot(base::Ref<sim::Scene> s, std::string type, double seat, std::string lane, double seed) {
  const auto p = s->world->players[seat];
  return createBot(type, base::make<BotInit>({
                             .seat = seat,
                             .team = sim::teamName(p->team),
                             .slot = p->slot,
                             .teamSize = s->ctx->teamSize,
                             .seed = seed,
                             .tickRate = s->ctx->rules->tickRate,
                             .windowTicks = s->ctx->windowTicks,
                             .map = s->ctx->map,
                             .balance = s->ctx->balance,
                             .mode = s->ctx->mode,
                             .lane = lane,
                         }));
}

/** Runs windows the way the match runner does: view in, commands out, nothing else. */
static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double windows,
                 base::Opt<base::Fn<void(double, sim::Command)>> onCommand) {
  for (double w = 0; w < windows && s->world->winner == -1; w++) {
    for (double seat = 0; seat < bots.length(); seat++) {
      const auto b = bots[seat];
      if (!b) continue;
      for (const auto& cmd : b->onWindow(sim::buildPlayerView(s->ctx, s->world, seat))) {
        test::ok(sim::isWellFormed(base::toJson(cmd)), base::cat("seat ", seat, " sent a malformed command: ", base::stringify(cmd)));
        test::ok(sim::submitCommand(s->ctx, s->world, seat, base::toJson(cmd)), "accepted into the buffer");
        if (onCommand) (*onCommand)(seat, cmd);
      }
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
}

CL_TEST("geometry: a lane line runs from the own base to the enemy base") {
  const auto map = sim::tinyMap();
  const auto a = laneLine(map, "mid", sim::TeamName::A);
  const auto b = laneLine(map, "mid", sim::TeamName::B);
  test::equal(a->length, 60);
  test::equal(b->length, 60);
  test::deepEqual(pointAt(a, 0), base::make<sim::Point>({.x = 10, .y = 20}));
  test::deepEqual(pointAt(a, 30), base::make<sim::Point>({.x = 40, .y = 20}));
  test::deepEqual(pointAt(b, 10), base::make<sim::Point>({.x = 60, .y = 20}));
  test::deepEqual(pointAt(a, 999), base::make<sim::Point>({.x = 70, .y = 20}), "clamped to the line");
  test::equal(progressOf(a, 25, 23), 15, "projection onto the line");
  test::equal(progressOf(b, 25, 23), 45);
}

CL_TEST("bots: the registry knows the three default bots and rejects others") {
  test::deepEqual(BOT_TYPES().keys().sort(), base::Array<std::string>{"denier", "jungler", "laner"});
  const auto s = sim::scene();
  test::throws([&] { bot(s, "wizard", 0); }, "unknown bot type");
}

CL_TEST("bots: a bot is a pure function of its views (same views, same commands)") {
  const auto record = [&]() -> base::Array<std::string> {
    const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = true, .armedStructures = true}));
    const base::Array<base::Null<base::Ref<Bot>>> bots = {bot(s, "laner", 0), bot(s, "denier", 1), bot(s, "laner", 2), bot(s, "jungler", 3)};
    const base::Array<std::string> out;
    play(s, bots, 900, [&](double seat, sim::Command cmd) { out.push(base::cat(s->world->tick, ":", seat, ":", base::stringify(cmd))); });
    return out;
  };
  const auto first = record();
  test::ok(first.length() > 50, "the bots did issue commands");
  test::deepEqual(record(), first);
}

CL_TEST("laner: walks its lane, last-hits and buys Augments") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.waves = true, .armedStructures = true}));
  const base::Array<base::Null<base::Ref<Bot>>> bots = {bot(s, "laner", 0), bot(s, "laner", 1), bot(s, "laner", 2), bot(s, "laner", 3)};
  play(s, bots, 10 * 60 * 3);
  const auto lastHits = s->world->players.reduce([&](double n, base::Ref<sim::Player> p) { return n + p->lastHits; }, 0.0);
  test::ok(lastHits > 10, base::cat("last hits: ", lastHits));
  const auto spent = s->world->players.filter([&](base::Ref<sim::Player> p) { return p->spent > 0; }).length();
  test::ok(spent >= 2, "bots that came home or died have shopped");
  for (const auto& p : s->world->players) test::ok(p->spent + p->credits == p->earned, "Credits are conserved");
}

CL_TEST("laner: stays out of an undefended enemy tower's range without Drone cover") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.armedStructures = true}));
  const auto a = sim::operative(s, 0);
  sim::place(s, a, 34, 22);
  const auto laner = bot(s, "laner", 0);
  double minDistance = base::Infinity;
  for (double w = 0; w < 300; w++) {
    play(s, {laner}, 1);
    const auto d = base::sqrt(base::inexact::pow(a->x - 50, 2) + base::inexact::pow(a->y - 20, 2));
    if (d < minDistance) minDistance = d;
  }
  test::ok(minDistance > 9.5, base::cat("closest approach to the enemy Node: ", minDistance));
  test::equal(a->hp, 600);
}

CL_TEST("laner: goes home when low on Integrity with an enemy near, and returns healed") {
  const auto s = sim::scene();
  const auto a = sim::operative(s, 0);
  sim::place(s, a, 40, 22);
  sim::place(s, sim::operative(s, 2), 46, 22);
  a->hp = 60;
  const auto laner = bot(s, "laner", 0);
  play(s, {laner}, 100);
  test::ok(a->x < 20, base::cat("walking home, x = ", a->x));
  play(s, {laner}, 400);
  test::ok(a->hp > 500, "healed in the base");
  test::ok(a->x > 16, "and back out on the lane");
}

CL_TEST("denier: finishes its own low Drones with the allowOwn switch; the laner never does") {
  for (const auto& type : base::Array<std::string>{"denier", "laner"}) {
    const auto s = sim::scene();
    const auto a = sim::operative(s, 0);
    sim::place(s, a, 36, 22);
    const auto own = sim::createDrone(s->ctx, s->world, 0, 0, sim::DroneType::melee, 39, 22);
    own->speed = 0;
    own->hp = 40;
    sim::place(s, own, 39, 22);
    const base::Array<sim::Command> seen;
    play(s, {bot(s, type, 0)}, 20, [&](double /*seat*/, sim::Command cmd) { seen.push(cmd); });
    const auto denies = seen.filter([&](sim::Command c) {
      const auto attack = c.tryAs<sim::CommandAttack>();
      return attack && attack->allowOwn.orElse(false) == true;
    });
    if (type == "denier") {
      test::equal(denies.length(), 1);
      test::equal(own->alive, false);
      test::equal(s->world->players[0]->denies, 1);
    } else {
      test::equal(denies.length(), 0);
      test::equal(own->alive, true);
    }
  }
}

CL_TEST("jungler: clears camps of its own half and earns from them") {
  const auto s = sim::scene(base::make<sim::SceneOptions>({.map = sim::loadMap("district"), .teamSize = 4}));
  const base::Array<base::Null<base::Ref<Bot>>> bots = {base::none, base::none, base::none, bot(s, "jungler", 3, "top")};
  play(s, bots, 3 * 60 * 10);
  const auto p = s->world->players[3];
  test::ok(p->campKills >= 2, base::cat("camp kills after three minutes: ", p->campKills));
  const auto e = *sim::getEntity(s->world, p->entityId);
  test::ok(e->alive || p->deaths > 0);
}

CL_TEST("jungler: on a map without camps it plays its lane") {
  const auto map = sim::tinyMap();
  map->camps = {};
  const auto s = sim::scene(base::make<sim::SceneOptions>({.map = map, .waves = true}));
  play(s, {bot(s, "jungler", 0)}, 600);
  test::ok(sim::operative(s, 0)->x > 20, "out on the lane");
}

}  // namespace cl::bots
