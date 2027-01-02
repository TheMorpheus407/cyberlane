// The only way out of the rules core for bots and clients: the snapshot and the events a team or a player may
// perceive. Everything here is freshly built plain data; entity ids are the viewing team's aliases, so that no
// number in a view depends on something the team has not seen.
#include "sim/view/view.h"

#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/systems/respawn.h"
#include "sim/systems/sellLock.h"
#include "sim/systems/transaction.h"
#include "sim/systems/vision.h"
#include "sim/view/entityView.h"
#include "sim/world/entity.h"

namespace cl::sim {

static ViewEvent copyEvent(ViewEvent ev);
static base::Ref<BuildView> buildView(base::Ref<Player> p);
static base::Array<base::Ref<ProgramStateView>> programStates(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> p,
                                                              bool own = false);
static base::Array<base::Ref<ObjectiveView>> objectiveViews(base::Ref<MatchContext> ctx, base::Ref<World> world, double team);
static base::Ref<StructureView> structureView(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, base::Ref<Entity> s, double index);

static ViewEvent copyEvent(ViewEvent ev) {
  if (const auto evKill = ev.tryAs<ViewEventKill>()) {
    const auto copy = base::make<ViewEventKill>(**evKill);
    copy->assistSeats = evKill->assistSeats.slice();
    return copy;
  }
  if (const auto evQuote = ev.tryAs<ViewEventQuote>()) {
    const auto copy = base::make<ViewEventQuote>(**evQuote);
    copy->errors = evQuote->errors.slice();
    return copy;
  }
  if (const auto evRejected = ev.tryAs<ViewEventRejected>(); evRejected && evRejected->errors) {
    const auto copy = base::make<ViewEventRejected>(**evRejected);
    copy->errors = evRejected->errors->slice();
    return copy;
  }
  if (const auto evAttack = ev.tryAs<ViewEventAttack>(); evAttack && evAttack->extraTargets) {
    const auto copy = base::make<ViewEventAttack>(**evAttack);
    copy->extraTargets = evAttack->extraTargets->slice();
    return copy;
  }
  if (const auto evAttackArc = ev.tryAs<ViewEventAttackArc>()) {
    const auto copy = base::make<ViewEventAttackArc>(**evAttackArc);
    copy->targets = evAttackArc->targets.slice();
    return copy;
  }
  return ev.visit([]<class T>(base::Ref<T> alternative) -> ViewEvent { return base::make<T>(*alternative); });
}

static base::Ref<BuildView> buildView(base::Ref<Player> p) {
  // Definitions are frozen when they are compiled; the list is new for every view.
  return base::make<BuildView>({.augments = p->build->augments.clone(), .programs = p->build->programs.slice()});
}

static base::Array<base::Ref<ProgramStateView>> programStates(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> p, bool own) {
  const auto copy = own && p->copy && world->tick < p->copy->until ? base::Opt<base::Ref<ProgramState>>(p->copy->state) : base::none;
  const auto casting = own && p->casting   ? base::Opt<base::Ref<ProgramState>>(p->casting->ps)
                       : own && p->channel ? base::Opt<base::Ref<ProgramState>>(p->channel->ps)
                                           : base::none;
  const auto locks = own && ctx->rules->credits->usedProgramLockTicks > 0
                         ? base::Null<base::Map<std::string, double>>(programSellLockUntil(world, p->seat))
                         : base::none;
  return p->programs.map([&](base::Ref<ProgramState> equipped) {
    const auto borrowed = copy && copy->prog->id == equipped->prog->id                                           ? copy
                          : casting && casting->granted.orElse(false) && casting->prog->id == equipped->prog->id ? casting
                                                                                                                 : base::none;
    const auto ps = borrowed.orElse(equipped);
    const bool pending = ps->stage > 0 && world->tick < ps->recastUntil;
    const auto result = base::make<ProgramStateView>({
        .id = ps->prog->id,
        .charges = ps->charges,
        .maxCharges = ps->prog->maxCharges,
        .fill = ps->fill,
        .stage = pending ? ps->stage : 0,
        .stageTicksLeft = pending ? ps->recastUntil - world->tick : 0,
        .on = ps->prog->kind == ProgramKind::toggle && ps->live != base::none,
    });
    if (own) {
      result->borrowed = borrowed ? base::Null<base::Ref<ProgramDef>>(borrowed->prog->def) : base::none;
      result->sellLockedUntil = locks ? locks->get(equipped->prog->id).orElse(0) : 0;
    }
    return result;
  });
}

static base::Array<base::Ref<ObjectiveView>> objectiveViews(base::Ref<MatchContext> ctx, base::Ref<World> world, double team) {
  const base::Array<base::Ref<ObjectiveView>> out;
  for (const auto& o : ctx->map->objectives) {
    const auto relay = o->type == "relay";
    const auto id = relay ? world->relay->entityId : o->type == "wrecker" ? world->wrecker->entityId : 0;
    const auto e = getEntity(world, id);
    if (!e) continue;
    const auto visible = seenByTeam(*e, team);
    if (relay) {
      const auto s = world->relay;
      const auto rules = ctx->rules->relay;
      const auto capturing = visible && s->capTeam >= 0;
      out.push(base::make<ObjectiveView>({
          .id = o->id,
          .type = ObjectiveViewType::relay,
          .x = e->x,
          .y = e->y,
          .radius = e->radius,
          .entityId = e->alias[team],
          .visible = visible,
          .up = rules->on && world->tick >= rules->first,
          .owner = s->owner < 0 ? base::Null<TeamName>{} : teamName(s->owner),
          .lockedUntilTick = world->tick < s->lockedUntil ? s->lockedUntil : base::Null<double>{},
          .captureRadius = rules->captureRadius,
          .capturingTeam = capturing ? teamName(s->capTeam) : base::Null<TeamName>{},
          .captureProgress = capturing ? s->capTicks / rules->captureTicks
                             : visible ? 0
                                       : base::Null<double>{},
          .respawnTick = base::Null<double>{},
          .lane = base::Null<std::string>{},
      }));
    } else {
      const auto s = world->wrecker;
      out.push(base::make<ObjectiveView>({
          .id = o->id,
          .type = ObjectiveViewType::wrecker,
          .x = e->homeX,
          .y = e->homeY,
          .radius = e->radius,
          .entityId = e->alias[team],
          .visible = visible,
          .up = ctx->rules->wrecker->on && s->respawnTick < 0,
          .owner = s->takenBy < 0 ? base::Null<TeamName>{} : teamName(s->takenBy),
          .lockedUntilTick = base::Null<double>{},
          .captureRadius = 0,
          .capturingTeam = base::Null<TeamName>{},
          .captureProgress = base::Null<double>{},
          .respawnTick = s->respawnTick >= 0 ? s->respawnTick : base::Null<double>{},
          .lane = s->lane >= 0 ? ctx->laneIds[s->lane] : base::Null<std::string>{},
      }));
    }
  }
  return out;
}

static base::Ref<StructureView> structureView(base::Ref<MatchContext> ctx, base::Ref<World> world, double team, base::Ref<Entity> s, double index) {
  const auto def = ctx->map->structures[index];
  const auto visible = seenByTeam(s, team);
  return base::make<StructureView>({
      .id = s->alias[team],
      .mapId = def->id,
      .team = teamName(s->team),
      .kind = s->subtype,
      .lane = def->lane,
      .x = s->x,
      .y = s->y,
      .radius = s->radius,
      .attackRange = s->atkRange,
      .status = s->alive              ? StructureViewStatus::up
                : s->restoreTick >= 0 ? StructureViewStatus::down
                                      : StructureViewStatus::destroyed,
      .vulnerable = s->vulnerable,
      .backOnlineTick = !s->alive && s->restoreTick >= 0 ? s->restoreTick : base::Null<double>{},
      .visible = visible,
      .integrity = visible ? s->hp : base::Null<double>{},
      .maxIntegrity = s->maxHp,
      .targetId = visible && s->targetId != 0 ? visibleAlias(world, team, s->targetId) : base::none,
      .vision = s->team == team ? visionOf(s) : 0,
  });
}

/** The filtered snapshot and events for one team. */
base::Ref<TeamView> buildTeamView(base::Ref<MatchContext> ctx, base::Ref<World> world, double team) {
  const base::Array<base::Ref<EntityView>> entities;
  const base::Array<base::Ref<ZoneView>> zones;
  for (const auto& e : world->entities) {
    if (e->kind == EntityKind::structure || !e->alive || e->removed || !seenByTeam(e, team)) continue;
    if (e->kind == EntityKind::zone) {
      const auto z = zoneView(world, team, e);
      if (z) zones.push(*z);
      continue;
    }
    entities.push(entityView(ctx, world, team, e));
  }
  const auto players = world->players.map([&](base::Ref<Player> p) {
    const auto ally = p->team == team;
    const bool open = ally || world->winner != WINNER_NONE;
    const auto e = *getEntity(world, p->entityId);
    return base::make<PlayerInfo>({
        .seat = p->seat,
        .team = teamName(p->team),
        .entityId = ally ? e->alias[team] : p->rosterAlias[team],
        .kills = p->kills,
        .deaths = p->deaths,
        .assists = p->assists,
        .build = buildView(p),
        .credits = open ? p->credits : base::Null<double>{},
        .lastHits = open ? p->lastHits : base::Null<double>{},
        .alive = ally ? e->alive : base::Null<bool>{},
        .respawnTick = ally && !e->alive ? e->respawnTick : base::Null<double>{},
        .buildPrice = p->price,
        .programs = ally ? programStates(ctx, world, p) : base::Null<base::Array<base::Ref<ProgramStateView>>>{},
    });
  });
  return base::make<TeamView>({
      .tick = world->tick,
      .window = base::floor(world->tick / ctx->windowTicks),
      .timeSeconds = world->tick / ctx->rules->tickRate,
      .team = teamName(team),
      .winner = world->winner == WINNER_NONE   ? base::Null<TeamViewWinner>{}
                : world->winner == WINNER_DRAW ? TeamViewWinner::draw
                                               : *base::enumFrom<TeamViewWinner>(base::str(teamName(world->winner))),
      .players = players,
      .entities = entities,
      .structures = world->structures.map([&](base::Ref<Entity> s, double i) { return structureView(ctx, world, team, s, i); }),
      .events = world->teamEvents[team].map(copyEvent),
      .zones = zones,
      .objectives = objectiveViews(ctx, world, team),
  });
}

/** What a player knows about the own Operative. */
base::Ref<SelfView> buildSelfView(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat) {
  const auto player = world->players.get(seat);
  if (!player) throw base::Error(base::cat("no seat ", seat));
  const auto team = player->team;
  const auto e = *getEntity(world, player->entityId);
  return base::make<SelfView>({
      .id = e->alias[team],
      .seat = seat,
      .team = teamName(team),
      .x = e->x,
      .y = e->y,
      .radius = e->radius,
      .alive = e->alive,
      .integrity = e->hp,
      .maxIntegrity = e->maxHp,
      .credits = player->credits,
      .build = buildView(*player),
      .attackDamage = e->atkDamage,
      .attackRange = e->atkRange,
      .attackCooldown = e->atkCooldown,
      .attackReadyIn = base::max(0, e->atkReadyTick - world->tick),
      .moveSpeed = e->speed * ctx->rules->tickRate,
      .visionRange = e->vision,
      .plating = e->plating,
      .firewall = e->firewall,
      .inBase = e->alive && inOwnBase(ctx, e),
      .inCover = e->alive && e->coverId != -1,
      .hidden = hiddenFromEnemies(world, e),
      .canShop = canShop(ctx, world, *player),
      .respawnIn = e->alive ? 0 : base::max(0, e->respawnTick - world->tick),
      .order = e->order == ORDER_ATTACK ? SelfViewOrder::attack
               : e->order == ORDER_MOVE ? SelfViewOrder::move
                                        : SelfViewOrder::none,
      .targetId = e->targetId == 0 ? base::none : visibleAlias(world, team, e->targetId),
      .moving = e->pathIdx < e->path.length(),
      .bandwidth = e->bw,
      .maxBandwidth = e->bwMax,
      .energy = e->en,
      .maxEnergy = e->enMax,
      .compute = e->compute,
      .shield = e->shield,
      .effects = effectsOf(world, e, team),
      .disabled = isDisabled(e),
      .rooted = base::bitAnd(e->cc, CC_ROOT) != 0,
      .casting = castingOf(world, e),
      .programs = programStates(ctx, world, *player, true),
      .revision = player->revision,
      .buildPrice = player->price,
      .route = e->alive ? e->path.slice(e->pathIdx) : base::Array<double>{},
      .attackMove =
          e->alive && e->amActive ? base::make<SelfViewAttackMove>({.x = e->amX, .y = e->amY}) : base::Null<base::Ref<SelfViewAttackMove>>{},
      .buffs = buffsOf(world, e),
      .regen = e->regen * ctx->rules->tickRate,
      .bandwidthRegen = e->bwRegen * (1 + e->resBoost) * ctx->rules->tickRate,
      .energyRegen = e->enRegen * (1 + e->resBoost) * ctx->rules->tickRate,
      .projectileSpeed = e->projSpeed * ctx->rules->tickRate,
      .resilience = e->resilience,
      .critChance = e->critChance * 100,
      .lifesteal = base::max(e->baseLifesteal, e->lifestealAtk) * 100,
      .kineticPen = e->kineticPen * 100,
      .techPen = e->techPen * 100,
      .healPower = e->healPower * 100,
      .rechargeHaste = e->rechargeBoost * 100,
  });
}

/** The team's events and the seat's own, in the order of their ticks. */
base::Array<ViewEvent> seatEventsOf(base::Ref<World> world, base::Ref<TeamView> view, double seat) {
  const auto events = view->events.concat(world->seatEvents[seat].map(copyEvent));
  // Team events and private events are each in tick order; a stable sort merges them.
  events.sort([&](ViewEvent a, ViewEvent b) { return CL_GET(a, tick) - CL_GET(b, tick); });
  return events;
}

/** The filtered snapshot and events for one player: the team view plus the own Operative in full. */
base::Ref<PlayerView> buildPlayerView(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat) {
  const auto player = world->players.get(seat);
  if (!player) throw base::Error(base::cat("no seat ", seat));
  const auto view = buildTeamView(ctx, world, player->team);
  const auto result = base::make<PlayerView>({*view, seat, buildSelfView(ctx, world, seat)});
  result->events = seatEventsOf(world, view, seat);
  return result;
}

}  // namespace cl::sim
