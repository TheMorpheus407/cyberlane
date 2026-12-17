// Initial world state for a match.
#include "sim/world/world.h"

#include "sim/context.h"
#include "sim/programs/casting.h"
#include "sim/systems/structures.h"
#include "sim/systems/transaction.h"
#include "sim/systems/vision.h"
#include "sim/types.h"
#include "sim/world/entity.h"
#include "sim/world/pathfind.h"
#include "sim/world/spatial.h"

namespace cl::sim {

static base::Array<base::Array<double>> CAMP_OFFSETS();

/** Offsets of camp members around the camp centre, by member count. */
static base::Array<base::Array<double>> CAMP_OFFSETS() {
  static thread_local const base::Array<base::Array<double>> value = {
      {}, {0, 0}, {-1.2, 0, 1.2, 0}, {-1.2, 0.8, 1.2, 0.8, 0, -1}, {-1.2, 0.9, 1.2, 0.9, -1.2, -0.9, 1.2, -0.9},
  };
  return value;
}

base::Ref<World> createWorld(base::Ref<MatchContext> ctx, double seed) {
  const auto world = base::make<World>({
      .tick = 0,
      .seed = base::ushr(seed, 0),
      .nextId = 1,
      .entities = {},
      .byId = {},
      .structures = {},
      .players = {},
      .teams =
          {
              base::make<TeamState>({.nextAlias = 1, .entityOfAlias = {}}),
              base::make<TeamState>({.nextAlias = 1, .entityOfAlias = {}}),
          },
      .lanes = ctx->laneIds.map([](std::string) { return base::make<LaneState>({.wavesSpawned = 0}); }),
      .camps = {},
      .relay = base::make<RelayState>({.entityId = 0, .owner = -1, .lockedUntil = 0, .capTeam = -1, .capTicks = 0}),
      .wrecker = base::make<WreckerState>({.entityId = 0,
                                           .respawnTick = -1,
                                           .takenBy = -1,
                                           .lane = -1,
                                           .joinTick = -1,
                                           .hitAt = base::Array<double>::filled(ctx->seats, -1),
                                           .retargetTick = 0}),
      .winner = WINNER_NONE,
      .endTick = -1,
      .commandBuffer = {},
      .damageQueue = {},
      .dying = {},
      .nextExecId = 1,
      .nextStatusId = 1,
      .fxQueue = {},
      .fxDelayed = {},
      .fxSeq = 0,
      .statuses = {},
      .statusDirty = {},
      .events = {},
      .teamEvents = {{}, {}},
      .seatEvents = {},
      .spatial = createSpatialIndex(ctx->map->width, ctx->map->height),
      .pathScratch = createPathScratch(ctx->grid),
      .queryScratch = {},
      .barriers = {},
      .tempWalls = {},
      .smokes = {},
      .brushes = {},
      .seatFxQueued = base::Array<double>::filled(ctx->seats, 0),
  });
  const auto rules = ctx->rules;

  // Structures first, in map order, so that their ids are the same in every match on this map.
  for (const auto& s : ctx->map->structures) {
    const auto e = addEntity(world, EntityKind::structure, base::str(s->kind), teamIndex(s->team), s->x, s->y, true);
    applyUnitRules(e, rules->structures[s->kind]);
    e->tier = TIER()[s->kind];
    e->lane = s->lane == base::none ? -1 : ctx->laneIds.indexOf(*s->lane);
    world->structures.push(e);
  }

  for (double seat = 0; seat < ctx->seats; seat++) {
    const double team = seat < ctx->teamSize ? 0 : 1;
    const double slot = base::mod(seat, ctx->teamSize);
    const auto spawn = ctx->bases[team]->spawns[slot];
    const auto e = addEntity(world, EntityKind::operative, "operative", team, spawn->x, spawn->y, true);
    applyUnitRules(e, rules->operative);
    e->seat = seat;
    e->baseCompute = rules->operativeCompute;
    e->compute = rules->operativeCompute;
    e->bwMax = rules->bandwidth->max;
    e->bw = e->bwMax;
    e->bwRegen = rules->bandwidth->regen;
    e->enMax = rules->energy->max;
    e->en = e->enMax;
    e->enRegen = rules->energy->regen;
    const base::Record<double> augments = {};
    for (const auto& id : rules->augmentIds) augments.set(id, 0);
    const auto player = base::make<Player>({
        .seat = seat,
        .team = team,
        .slot = slot,
        .entityId = e->id,
        .credits = rules->credits->start,
        .earned = rules->credits->start,
        .spent = 0,
        .build = base::make<Build>({.augments = augments, .programs = {}}),
        .kills = 0,
        .deaths = 0,
        .assists = 0,
        .lastHits = 0,
        .denies = 0,
        .campKills = 0,
        .relayCredits = 0,
        .damagedAt = base::Array<double>::filled(ctx->seats, -1),
        .nextSeq = 0,
        .programs = {},
        .revision = 0,
        .price = 0,
        .casting = base::none,
        .channel = base::none,
        .usedLocks = {},
        .lastSeenCast = {base::none, base::none},
        .rosterAlias = {e->alias[0], e->alias[1]},
        .dmgRchHist = {},
        .buffs = {},
        .granted = {},
    });
    world->players.push(player);
    world->seatEvents.push({});
  }

  // Camp members exist from the start and wait, dead, for the first spawn.
  for (double i = 0; i < ctx->map->camps.length(); i++) {
    const auto camp = ctx->map->camps[i];
    const auto type = rules->camps->types.get(camp->type);
    if (!type) throw base::Error(base::cat("balance has no camp type ", camp->type));
    const auto offsets = CAMP_OFFSETS()[base::min((*type)->count, CAMP_OFFSETS().length() - 1)];
    const base::Array<double> members = {};
    for (double m = 0; m < (*type)->count; m++) {
      // Mirrored on the right half of the map, so that both halves are exact mirror images member by member.
      const double ox = offsets[base::mod(m * 2, offsets.length())] * (camp->x > ctx->map->width / 2 ? -1 : 1);
      const double oy = offsets[base::mod(m * 2 + 1, offsets.length())];
      const auto e = addEntity(world, EntityKind::neutral, camp->type, TEAM_NEUTRAL, camp->x + ox, camp->y + oy, true);
      applyUnitRules(e, *type);
      e->campId = i;
      e->reward = (*type)->credits;
      e->alive = false;
      e->hp = 0;
      members.push(e->id);
    }
    world->camps.push(base::make<CampState>({.def = i, .members = members, .respawnTick = rules->camps->firstSpawn}));
  }

  // Relay and Wrecker (M5, systems/objectives.ts). The Relay is a mast that is held, never fought: it stays
  // inert. The Wrecker waits, dead, for its first spawn like a camp. Switched off in the data, either one stands
  // on the map as an inert entity without rules.
  for (const auto& o : ctx->map->objectives) {
    const auto e = addEntity(world, EntityKind::neutral, o->type, TEAM_NEUTRAL, o->x, o->y, true);
    e->radius = 1.5;
    e->maxHp = 1;
    e->hp = 1;
    e->inert = true;
    if (o->type == "relay" && world->relay->entityId == 0) {
      e->radius = ctx->balance->objectives->relay->radius;
      world->relay->entityId = e->id;
    } else if (o->type == "wrecker" && world->wrecker->entityId == 0) {
      applyUnitRules(e, rules->wrecker->neutral);
      world->wrecker->entityId = e->id;
      if (rules->wrecker->on) {
        e->inert = false;
        e->alive = false;
        e->hp = 0;
        world->wrecker->respawnTick = rules->wrecker->firstSpawn;
      }
    }
  }

  // What every Operative holds without a purchase (the Uplink, if its switch is on) is there from the first tick,
  // without a charge, like a Program that was just bought. It is held, not bought: the build stays empty.
  const auto innate = innatePrograms(ctx->rules);
  if (innate.length() > 0) {
    for (const auto& player : world->players) equipPrograms(base::make<Rt>({.ctx = ctx, .world = world}), player, innate);
  }

  // Everything created so far is public knowledge (the map and the roster): both teams have handles for it.

  updateStructureState(ctx, world);
  rebuildSpatialIndex(world->spatial, world->entities);
  updateVision(ctx, world);
  return world;
}

}  // namespace cl::sim
