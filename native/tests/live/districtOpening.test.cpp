// The District 4v4 opening on the server with seed 7 and the human seat 0 idle, once for each bot style: a room as
// the menu makes it, the human seated and loaded and then doing nothing, three minutes of match advanced tick by
// tick. Every bot leaves its base within 15 s, reaches its lane (or a camp of its jungle) within 45 s, and never
// stands on one spot for more than 10 s without a reason the game gives it: attacking in range, crowd control or a
// cast, healing in base, holding a lane position it reached, holding outside enemy tower fire, or waiting for its
// Drones to advance.
#include <string>

#include "base/inexact.h"
#include "base/test.h"
#include "bots/geometry.h"
#include "server/catalog.h"
#include "server/match.h"
#include "server/room.h"
#include "server/session.h"
#include "sim/context.h"
#include "sim/systems/respawn.h"
#include "sim/systems/targeting.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::server {

namespace {

constexpr double LANE_RADIUS = 6.2;  // District's lane corridors.

/** A clock nobody moves: the match is advanced by hand, tick by tick. */
class StillClock : public MatchClock {
 public:
  double now() override { return 0; }
  base::Ref<net::Timer> setTimeout(base::Fn<void()> /*fn*/, double /*ms*/) override { return nullptr; }
  void clearTimeout(base::Ref<net::Timer> /*handle*/) override {}
};

struct OpeningBot {
  double seat;
  std::string label;
  base::Ref<sim::Entity> entity;
  base::Ref<bots::LaneLine> line;
  double laneIndex;
  base::Array<base::Ref<sim::MapCamp>> camps;
  double exitAt;
  double arrivedAt;
  double lastX;
  double lastY;
  double lastTick;
  bool reported;
};
CL_FIELDS(OpeningBot, seat, label, entity, line, laneIndex, camps, exitAt, arrivedAt, lastX, lastY, lastTick, reported);

/** Why a bot that has not moved may stand where it stands, or null if nothing explains it. */
base::Null<std::string> stationaryReason(const base::Ref<LiveMatch>& match, const base::Ref<sim::Entity>& e, const base::Ref<OpeningBot>& b) {
  const auto& world = match->world;
  const base::Opt<base::Ref<sim::Entity>> target = e->order == sim::ORDER_ATTACK ? sim::getEntity(world, e->targetId) : base::none;
  if (target && sim::attackBlockReason(e, *target, e->allowOwn) == base::none && sim::inAttackRange(e, *target)) return "attacking in range";
  if (e->cc != 0 || e->busyUntil > world->tick) return "crowd control or casting";
  if (sim::inOwnBase(match->ctx, e)) return e->hp < e->maxHp * 0.9 ? base::Null<std::string>("healing in base") : base::none;
  // A hold can be within moveTo's stop tolerance even if the last move had a different goal.
  if (e->order != sim::ORDER_NONE || bots::distanceToLane(b->line, e->x, e->y) > LANE_RADIUS ||
      world->entities.some(
          [&](const base::Ref<sim::Entity>& t) { return sim::inAttackRange(e, t) && sim::attackBlockReason(e, t, false) == base::none; }))
    return base::none;
  if (base::inexact::hypot(e->x - e->goalX, e->y - e->goalY) < 0.7) return "holding a reached lane position";
  if (world->structures.some([&](const base::Ref<sim::Entity>& t) {
        return t->alive && t->team != e->team && t->lane == b->laneIndex && base::inexact::hypot(t->x - e->x, t->y - e->y) <= t->atkRange + 3;
      }))
    return "holding outside enemy tower fire";
  const double here = bots::progressOf(b->line, e->x, e->y);
  const auto wave = world->entities.filter([&](const base::Ref<sim::Entity>& d) {
    return d->kind == sim::EntityKind::drone && d->alive && d->team == e->team && d->lane == b->laneIndex;
  });
  if (wave.length() > 0 && wave.every([&](const base::Ref<sim::Entity>& d) { return bots::progressOf(b->line, d->x, d->y) - here <= 5; }))
    return "waiting for allied Drones to advance";
  return base::none;
}

void playOpening(protocol::BotStyle style, double seed, double humanSeat) {
  base::Array<std::string> errors{};
  const auto room = base::create<Room>("TEST",
                                       base::make<RoomServices>({
                                           .catalog = base::create<ContentCatalog>(),
                                           .speed = 1,
                                           .clock = base::Ref<MatchClock>(base::create<StillClock>()),
                                           .loading = base::make<LoadingTimes>({.stallMs = 60000, .capMs = 600000, .countdownMs = 0}),
                                           .logDir = base::none,
                                           .nextSeed = [seed] { return seed; },
                                           .log =
                                               [&errors](std::string line) {
                                                 if (base::includes(line, "failed") || base::includes(line, "internal error")) errors.push(line);
                                               },
                                           .maxMembers = 8,
                                       }),
                                       "4v4", "district");
  const auto human = base::create<Session>("human", "Human");
  room->add(human);
  test::equal(room->takeSeat(human, humanSeat), base::none);
  test::equal(room->configure(human, "4v4", "district", style), base::none);
  test::equal(room->start(human), base::none);
  test::equal(room->loaded(human, base::none), base::none);
  test::ok(room->match.has(), "the match started");
  const base::Ref<LiveMatch> match = *room->match;
  const auto& ctx = match->ctx;
  const auto& world = match->world;
  const double hz = ctx->rules->tickRate;

  base::Array<base::Ref<OpeningBot>> lineup{};
  for (double seat = 0; seat < match->seats.length(); seat++) {
    if (!match->seats[seat].is<SeatPlanBot>()) continue;
    const auto plan = match->seats[seat].as<SeatPlanBot>();
    const auto p = world->players[seat];
    const auto entity = sim::getEntity(world, p->entityId);
    test::ok(entity && (*entity)->alive && sim::inOwnBase(ctx, *entity), base::cat("seat ", seat, " starts in base"));
    const sim::TeamName team = sim::teamName(p->team);
    const std::string laneId = plan->lane;
    lineup.push(base::make<OpeningBot>({
        .seat = seat,
        .label = base::cat("seat ", seat, " ", plan->bot, "/", laneId),
        .entity = *entity,
        .line = bots::laneLine(ctx->map, laneId, team),
        .laneIndex = ctx->map->lanes.findIndex([&](const auto& l) { return l->id == laneId; }),
        .camps =
            plan->bot == "jungler" ? ctx->map->camps.filter([&](const auto& c) { return c->side == team; }) : base::Array<base::Ref<sim::MapCamp>>{},
        .exitAt = base::Infinity,
        .arrivedAt = base::Infinity,
        .lastX = (*entity)->x,
        .lastY = (*entity)->y,
        .lastTick = 0,
        .reported = false,
    }));
  }
  test::equal(lineup.length(), 7);
  const auto humanEntity = sim::getEntity(world, world->players[humanSeat]->entityId);
  test::ok(humanEntity.has(), "the human has an Operative");
  bool humanLeft = false;

  try {
    for (double i = 0; i < 180 * hz && match->running; i++) {
      match->advance(1);
      if ((*humanEntity)->alive && !sim::inOwnBase(ctx, *humanEntity)) humanLeft = true;
      const double tick = world->tick;
      for (const auto& b : lineup) {
        const auto& e = b->entity;
        if (e->alive && !sim::inOwnBase(ctx, e)) {
          if (b->exitAt == base::Infinity) b->exitAt = tick / hz;
          if (b->arrivedAt == base::Infinity &&
              (bots::distanceToLane(b->line, e->x, e->y) <= LANE_RADIUS ||
               b->camps.some([&](const base::Ref<sim::MapCamp>& c) { return base::inexact::hypot(e->x - c->x, e->y - c->y) <= e->atkRange + 6; })))
            b->arrivedAt = tick / hz;
        }
        if (!e->alive || base::inexact::hypot(e->x - b->lastX, e->y - b->lastY) >= 0.5 || stationaryReason(match, e, b) != base::none) {
          b->lastX = e->x;
          b->lastY = e->y;
          b->lastTick = tick;
        } else if (tick - b->lastTick > 10 * hz && !b->reported) {
          b->reported = true;
          errors.push(base::cat(b->label, " still from ", b->lastTick / hz, "s at (", base::toFixed(e->x, 2), ", ", base::toFixed(e->y, 2),
                                ") (order ", e->order, ", goal ", e->goalX, ", ", e->goalY, ")"));
        }
      }
    }
  } catch (...) {
    room->close();
    throw;
  }
  // Closing the room stops the match, which completes the current window: the ticks played are read before. It also
  // parts the room from its session; the two hold each other until then.
  const double played = world->tick;
  room->close();

  test::equal(humanLeft, false, "the idle human stayed in base");
  for (const auto& b : lineup) {
    if (b->exitAt > 15)
      errors.push(base::cat(b->label, " first exit: ", b->exitAt == base::Infinity ? std::string("never") : base::cat(b->exitAt, "s")));
    if (b->arrivedAt > 45) errors.push(base::cat(b->label, " did not reach its lane or jungle within 45s"));
  }
  test::equal(played, 180 * hz, "played all three minutes");
  test::deepEqual(errors, base::Array<std::string>{});
}

}  // namespace

CL_TEST("District 4v4 opening: default, seed 7, human seat 0 idle") {
  playOpening(protocol::BotStyle::default_, 7, 0);
}

CL_TEST("District 4v4 opening: programs, seed 7, human seat 0 idle") {
  playOpening(protocol::BotStyle::programs, 7, 0);
}

}  // namespace cl::server
