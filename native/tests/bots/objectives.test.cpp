// The default bots and the neutral objectives (M5): who takes a pickup, who captures and defends the Relay, and
// when a group goes for the Wrecker or leaves it alone.
#include <string>
#include <tuple>

#include "base/test.h"
#include "bots/api.h"
#include "bots/index.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/objectives.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "tests/sim/helpers.h"

namespace cl::bots {

static base::Ref<sim::Scene> district(base::Record<base::Json> objectives = {});
static base::Ref<Bot> bot(base::Ref<sim::Scene> s, std::string type, double seat, std::string lane);
static base::Array<base::Null<base::Ref<Bot>>> teamA(base::Ref<sim::Scene> s);
static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double seconds,
                 base::Opt<base::Fn<bool()>> until = base::none);
static base::Ref<sim::Entity> wrecker(base::Ref<sim::Scene> s);

static base::Ref<sim::Point> RELAY() {
  static thread_local const auto value = base::make<sim::Point>({.x = 120, .y = 47});
  return value;
}

static base::Ref<sim::Point> PIT() {
  static thread_local const auto value = base::make<sim::Point>({.x = 120, .y = 103});
  return value;
}

/** Team A's roster on District: solo lane, two on the duo lane, the jungler. */
static base::Array<std::tuple<std::string, std::string>> ROSTER() {
  static thread_local const base::Array<std::tuple<std::string, std::string>> value = {
      {"laner", "top"}, {"laner", "bottom"}, {"denier", "bottom"}, {"jungler", "top"}};
  return value;
}

static base::Ref<sim::Scene> district(base::Record<base::Json> objectives) {
  const base::JsonObject merged = {{"relay", base::JsonObject{{"firstSeconds", 1}}}, {"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}}}};
  merged.assign(objectives);
  return sim::scene(
      base::make<sim::SceneOptions>({.map = sim::loadMap("district"), .teamSize = 4, .balance = base::JsonObject{{"objectives", merged}}}));
}

static base::Ref<Bot> bot(base::Ref<sim::Scene> s, std::string type, double seat, std::string lane) {
  const auto p = s->world->players[seat];
  return createBot(type, base::make<BotInit>({.seat = seat,
                                              .team = sim::teamName(p->team),
                                              .slot = p->slot,
                                              .teamSize = s->ctx->teamSize,
                                              .seed = 7,
                                              .tickRate = s->ctx->rules->tickRate,
                                              .windowTicks = s->ctx->windowTicks,
                                              .map = s->ctx->map,
                                              .balance = s->ctx->balance,
                                              .mode = s->ctx->mode,
                                              .lane = lane}));
}

/** Bots for team A's four seats; team B's Operatives stand where a test puts them. */
static base::Array<base::Null<base::Ref<Bot>>> teamA(base::Ref<sim::Scene> s) {
  const auto bots = ROSTER().map([&](std::tuple<std::string, std::string> entry, double seat) -> base::Null<base::Ref<Bot>> {
    const auto [type, lane] = entry;
    return bot(s, type, seat, lane);
  });
  for (double seat = 4; seat < 8; seat++) bots.push(base::none);
  return bots;
}

static void play(base::Ref<sim::Scene> s, base::Array<base::Null<base::Ref<Bot>>> bots, double seconds, base::Opt<base::Fn<bool()>> until) {
  const double windows = base::round((seconds * s->ctx->rules->tickRate) / s->ctx->windowTicks);
  for (double w = 0; w < windows && s->world->winner == -1; w++) {
    if (until.has() && (*until)()) return;
    for (double seat = 0; seat < bots.length(); seat++) {
      const auto b = bots[seat];
      if (!b) continue;
      for (const auto& cmd : b->onWindow(sim::buildPlayerView(s->ctx, s->world, seat))) {
        test::ok(sim::isWellFormed(base::toJson(cmd)), base::cat("seat ", seat, " sent a malformed command: ", base::stringify(cmd)));
        test::ok(sim::submitCommand(s->ctx, s->world, seat, base::toJson(cmd)), "accepted into the buffer");
      }
    }
    for (double i = 0; i < s->ctx->windowTicks; i++) sim::step(s->ctx, s->world);
  }
}

static base::Ref<sim::Entity> wrecker(base::Ref<sim::Scene> s) {
  return *sim::getEntity(s->world, s->world->wrecker->entityId);
}

CL_TEST("objectives: the bot nearest to a pickup takes it, the others stay with their work") {
  const auto s = district();
  const auto bots = teamA(s);
  sim::place(s, sim::operative(s, 0), 112, 25);
  sim::place(s, sim::operative(s, 3), 104, 27);
  sim::dropPickup(s->ctx, s->world, "BITE", 120, 25, 0, -1);
  play(s, bots, 6, [&] { return s->world->players[0]->buffs.length() > 0; });
  test::deepEqual(s->world->players[0]->buffs.map([&](base::Ref<sim::HeldBuff> b) { return b->name; }), base::Array<std::string>{"BITE"},
                  "the nearer bot holds it");
  test::equal(s->world->players[3]->buffs.length(), 0);
  // A pickup under an enemy tower is left alone.
  const auto tower = *s->world->structures.find([&](base::Ref<sim::Entity> t) { return t->team == 1 && t->subtype == "outer" && t->lane == 0; });
  sim::dropPickup(s->ctx, s->world, "ESCORT", tower->x - 4, tower->y, 0, -1);
  play(s, bots, 8);
  test::equal(s->world->players.slice(0, 4).some(
                  [&](base::Ref<sim::Player> p) { return p->buffs.some([&](base::Ref<sim::HeldBuff> b) { return b->name == "ESCORT"; }); }),
              false);
}

CL_TEST("objectives: a bot captures the free Relay, and the team defends it when the mast shows an enemy capture") {
  const auto s = district();
  // Nobody plays team B here and its structures do not shoot: its Core has to outlast the Relay's lock.
  for (const auto& e : s->world->structures) {
    if (e->team == 1 && e->subtype == "core") {
      e->maxHp *= 100;
      e->hp = e->maxHp;
    }
  }
  const auto bots = teamA(s);
  play(s, bots, 150, [&] { return s->world->relay->owner == 0; });
  test::equal(s->world->relay->owner, 0, "captured within the first minutes");
  const double lockedUntil = s->world->relay->lockedUntil;
  play(s, bots, 200, [&] { return s->world->tick >= lockedUntil; });
  test::ok(s->world->tick >= lockedUntil, base::cat("the lock has run out (tick ", s->world->tick, ", locked until ", lockedUntil, ", winner ",
                                                    s->world->winner, ", owner ", s->world->relay->owner, ")"));
  // Start the defense with a laner within response distance regardless of where the opening took it.
  sim::place(s, sim::operative(s, 0), 120, 34);
  // An enemy steps into the circle. It does not fight back, so a defender that comes drives it down.
  const auto enemy = sim::operative(s, 4);
  sim::place(s, enemy, RELAY()->x + 3, RELAY()->y);
  play(s, bots, 30, [&] { return enemy->hp < enemy->maxHp; });
  test::ok(enemy->hp < enemy->maxHp, "a defender came and shot at it");
  test::equal(s->world->relay->owner, 0, "and the Relay was not lost");
}

CL_TEST("objectives: a group takes a Wrecker it can afford and leaves alone one it cannot") {
  // Two enemies have just died (the kill feed tells every bot), so team A outnumbers team B by two.
  const auto stage = [&](base::Ref<sim::Scene> s) {
    const auto bots = teamA(s);
    for (const auto& [seat, x, y] : base::Array<std::tuple<double, double, double>>{{0, 110, 103}, {1, 108, 100}, {3, 108, 106}}) {
      sim::place(s, sim::operative(s, seat), x, y);
    }
    // A whole number of command windows, so that the bots read the kill feed at a window boundary.
    for (double i = 0; i < 33; i++) sim::step(s->ctx, s->world);
    for (const auto& seat : base::Array<double>{4, 5}) sim::hit(s, sim::operative(s, seat), 99999, sim::operative(s, 2));
    return bots;
  };
  // At the start of a match three regulation Operatives need 27 seconds for 4000 Integrity and would lose more
  // than half of theirs: no call, even with the enemy down by two.
  const auto hard = district();
  const auto hardBots = stage(hard);
  play(hard, hardBots, 25);
  test::equal(wrecker(hard)->hp, wrecker(hard)->maxHp, "nobody started the fight");
  test::equal(hard->world->wrecker->takenBy, -1);
  // A Wrecker of 1000 Integrity is down in seven seconds: the three of them gather and take it.
  const auto easy = district({{"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}, {"neutral", base::JsonObject{{"integrity", 1000}}}}}});
  const auto easyBots = stage(easy);
  play(easy, easyBots, 40, [&] { return easy->world->wrecker->takenBy >= 0; });
  test::equal(easy->world->wrecker->takenBy, 0);
  // At even numbers the same group leaves the same Wrecker alone.
  const auto even = district({{"wrecker", base::JsonObject{{"firstSpawnSeconds", 1}, {"neutral", base::JsonObject{{"integrity", 1000}}}}}});
  const auto evenBots = teamA(even);
  for (const auto& [seat, x, y] : base::Array<std::tuple<double, double, double>>{{0, 110, 103}, {1, 108, 100}, {3, 108, 106}}) {
    sim::place(even, sim::operative(even, seat), x, y);
  }
  play(even, evenBots, 25);
  test::equal(wrecker(even)->hp, wrecker(even)->maxHp, "no call without an advantage in numbers");
  test::ok(base::abs(PIT()->x - 120) < 1);
}

CL_TEST("objectives: the jungler values a buff camp above a camp that pays Credits only") {
  // The Relay and the Wrecker are off here, so that the camps are the only thing to decide about.
  const auto s = sim::scene(base::make<sim::SceneOptions>(
      {.map = sim::loadMap("district"),
       .teamSize = 4,
       .balance = base::JsonObject{{"objectives", base::JsonObject{{"relay", base::JsonObject{{"implemented", false}}},
                                                                   {"wrecker", base::JsonObject{{"implemented", false}}}}}}}));
  const auto jungler = bot(s, "jungler", 3, "top");
  // At the junction below the strays camp of the bottom loop: the strays (70 Credits) are 14 m away, the hounds
  // with BITE (80 Credits and the buff) further. Worth per second sends it to the hounds.
  const auto hounds = *s->ctx->map->camps.find([&](base::Ref<sim::MapCamp> c) { return c->side == sim::TeamName::A && c->type == "hounds"; });
  sim::place(s, sim::operative(s, 3), 91.5, 75);
  for (double i = 0; i < 31 * 30; i++) sim::step(s->ctx, s->world);
  const auto moves = jungler->onWindow(sim::buildPlayerView(s->ctx, s->world, 3)).filter([&](sim::Command c) { return c.is<sim::CommandMove>(); });
  test::deepEqual(moves, base::Array<sim::Command>{base::make<sim::CommandMove>({.x = hounds->x, .y = hounds->y})}, "it sets off for the buff camp");
  // With the buffs switched off in the data the same bot takes the nearest camp for its Credits.
  const auto plain = sim::scene(base::make<sim::SceneOptions>(
      {.map = sim::loadMap("district"),
       .teamSize = 4,
       .balance = base::JsonObject{{"buffs", base::JsonObject{{"BITE", base::JsonObject{{"implemented", false}}},
                                                              {"ESCORT", base::JsonObject{{"implemented", false}}},
                                                              {"OVERCLOCK", base::JsonObject{{"implemented", false}}}}},
                                   {"objectives", base::JsonObject{{"relay", base::JsonObject{{"implemented", false}}},
                                                                   {"wrecker", base::JsonObject{{"implemented", false}}}}}}}));
  const auto other = bot(plain, "jungler", 3, "top");
  sim::place(plain, sim::operative(plain, 3), 91.5, 75);
  for (double i = 0; i < 31 * 30; i++) sim::step(plain->ctx, plain->world);
  const auto commands = other->onWindow(sim::buildPlayerView(plain->ctx, plain->world, 3));
  test::ok(commands.length() > 0, "it does something");
  test::ok(!commands.some([&](sim::Command c) {
    const auto move = c.tryAs<sim::CommandMove>();
    return move && move->x == hounds->x && move->y == hounds->y;
  }),
           "without buffs the hounds are not the first choice");
}

}  // namespace cl::bots
