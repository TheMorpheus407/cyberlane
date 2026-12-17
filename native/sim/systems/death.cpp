// Deaths of a tick, in id order: state changes, rewards, and the end of the match.
#include "sim/systems/death.h"
#include "sim/content/data.h"
#include "sim/context.h"
#include "sim/programs/api.h"
#include "sim/programs/charges.h"
#include "sim/programs/runtime.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/triggers.h"
#include "sim/systems/economy.h"
#include "sim/systems/events.h"
#include "sim/systems/jungle.h"
#include "sim/systems/objectives.h"
#include "sim/systems/orders.h"
#include "sim/systems/respawn.h"
#include "sim/types.h"
#include "sim/world/entity.h"

namespace cl::sim {

static void emitLastHit(base::Ref<World> world, double seat, base::Ref<Entity> e, bool denied, double amount);
static void droneDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer);
static void operativeDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer);
static void structureDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer);
static void neutralDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer);
static void checkWinner(base::Ref<World> world);

void resolveDeaths(base::Ref<MatchContext> ctx, base::Ref<World> world) {
  const auto dying = world->dying;
  if (dying.length() == 0) return;
  dying.sort([](base::Ref<Entity> a, base::Ref<Entity> b) { return a->id - b->id; });
  for (double i = 0; i < dying.length(); i++) {
    const auto e = dying[i];
    const auto killer = *e->killer;
    emitSeen(world, EmitSeenType::death, e);
    if (e->kind == EntityKind::drone)
      droneDied(ctx, world, e, killer);
    else if (e->kind == EntityKind::operative)
      operativeDied(ctx, world, e, killer);
    else if (e->kind == EntityKind::structure)
      structureDied(ctx, world, e, killer);
    else if (e->kind == EntityKind::neutral)
      neutralDied(ctx, world, e, killer);
    else if (e->kind == EntityKind::sensor || e->kind == EntityKind::zone) {
      // A Sensor, ward, or destructible wall/trap that was broken is gone; it pays nothing.
      e->alive = false;
      e->removed = true;
    }
  }
  dying.setLength(0);
  checkWinner(world);
}

/**
 * Private feedback for the player who dealt the killing blow on a Drone or neutral (added in the M2/M3 merge):
 * which unit, whether it was a deny, and the Credits it paid that player. The unit's handle is given only if the
 * player's team sees it as it dies, like the death event itself.
 */
static void emitLastHit(base::Ref<World> world, double seat, base::Ref<Entity> e, bool denied, double amount) {
  const auto credits = base::floor(amount);
  const auto team = world->players[seat]->team;
  emitPrivate(world, seat,
              base::make<ViewEventLastHit>({
                  .type = ViewEventTag::lastHit,
                  .tick = world->tick,
                  .target = seenByTeam(e, team) ? base::Null<double>(e->alias[team]) : base::none,
                  .kind = e->kind == EntityKind::neutral ? ViewEventLastHitKind::neutral : ViewEventLastHitKind::drone,
                  .subtype = e->subtype,
                  .denied = denied,
                  .credits = credits,
              }));
}

static void droneDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer) {
  e->alive = false;
  e->removed = true;
  const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
  if (const auto summon = e->obj ? e->obj->tryAs<SummonObject>() : base::Opt<base::Ref<SummonObject>>{};
      summon && (summon->role == SummonObjectRole::decoy || summon->role == SummonObjectRole::clone)) {
    const auto node = summon->exec->prog->nodes[summon->node];
    const auto c = childCtx(summon->c);
    c->x = e->x;
    c->y = e->y;
    c->targetId = 0;
    run(rt, summon->exec, node, "onDeath", c);
  }
  unitDied(rt, e);
  if (e->isSummon) {
    if (killer->attackerSeat >= 0 && killer->attackerTeam != e->team) noteLastHit(rt, killer->attackerSeat, "summon");
    return;
  }
  if (killer->attackerSeat < 0) return;
  const auto player = world->players[killer->attackerSeat];
  noteLastHit(base::make<Rt>({.ctx = ctx, .world = world}), player->seat, killer->attackerTeam != e->team ? "enemyDrone" : "ownDrone");
  if (killer->attackerTeam != e->team) {
    fireOnKill(base::make<Rt>({.ctx = ctx, .world = world}), player->seat, FireOnKillEvent::last_hit, e);
    player->lastHits++;
    grantCredits(world, player->seat, e->reward, "lastHit");
    emitLastHit(world, player->seat, e, false, e->reward);
    world->events.push(base::make<SimEventLastHit>({
        .type = SimEventTag::lastHit,
        .tick = world->tick,
        .seat = player->seat,
        .entityId = e->id,
        .subtype = e->subtype,
        .denied = false,
        .credits = e->reward,
    }));
    return;
  }
  // Deny: the Drone's own team finished it. Decision: the reduced share goes to the nearest living enemy
  // Operative within the reward range; if none is there, nobody is paid.
  player->denies++;
  const auto share = base::round(e->reward * ctx->rules->credits->denyShare);
  const auto range2 = ctx->rules->credits->denyRange * ctx->rules->credits->denyRange;
  base::Opt<base::Ref<Entity>> best = base::none;
  double bestD = 0;
  for (const auto& p : world->players) {
    if (p->team == e->team) continue;
    const auto o = *getEntity(world, p->entityId);
    if (!o->alive) continue;
    const auto dx = o->x - e->x;
    const auto dy = o->y - e->y;
    const auto d2 = dx * dx + dy * dy;
    if (d2 > range2) continue;
    if (!best || d2 < bestD) {
      best = o;
      bestD = d2;
    }
  }
  if (best) grantCredits(world, best->seat, share, "deniedDrone");
  // The denier learns that the deny counted, not whether an enemy was near enough to be paid.
  emitLastHit(world, player->seat, e, true, 0);
  world->events.push(base::make<SimEventLastHit>({
      .type = SimEventTag::lastHit,
      .tick = world->tick,
      .seat = player->seat,
      .entityId = e->id,
      .subtype = e->subtype,
      .denied = true,
      .credits = best ? share : 0,
  }));
}

static void operativeDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer) {
  const auto victim = world->players[e->seat];
  const auto window = ctx->rules->credits->assistWindow;
  victim->deaths++;
  // The kill belongs to the player who dealt the killing blow. If a Drone, structure or neutral dealt it, it goes
  // to the enemy player who damaged the victim most recently within the assist window (lowest seat on a tie).
  double killerSeat = killer->attackerSeat >= 0 && killer->attackerTeam != e->team ? killer->attackerSeat : -1;
  if (killerSeat < 0) {
    double latest = -1;
    for (double s = 0; s < victim->damagedAt.length(); s++) {
      const auto at = victim->damagedAt[s];
      if (at >= 0 && world->tick - at <= window && at > latest) {
        latest = at;
        killerSeat = s;
      }
    }
  }
  const base::Array<double> assistSeats{};
  for (double s = 0; s < victim->damagedAt.length(); s++) {
    const auto at = victim->damagedAt[s];
    if (s != killerSeat && at >= 0 && world->tick - at <= window) assistSeats.push(s);
    victim->damagedAt.set(s, -1);
  }
  const auto rt = base::make<Rt>({.ctx = ctx, .world = world});
  if (killerSeat >= 0) {
    world->players[killerSeat]->kills++;
    grantCredits(world, killerSeat, ctx->rules->credits->kill, "kill");
    for (const auto& s : assistSeats) {
      world->players[s]->assists++;
      grantCredits(world, s, ctx->rules->credits->assistShared / assistSeats.length(), "assist");
    }
    // Recharge sources and on-kill Daemons: killing blow is a kill + last hit; kill and assists are takedowns.
    if (killer->attackerSeat == killerSeat) {
      noteLastHit(rt, killerSeat, "enemyOperative");
      fireOnKill(rt, killerSeat, FireOnKillEvent::last_hit, e);
    }
    fireOnKill(rt, killerSeat, FireOnKillEvent::kill, e);
    fireOnKill(rt, killerSeat, FireOnKillEvent::takedown, e);
    noteTakedown(rt, killerSeat);
    for (const auto& s : assistSeats) {
      noteTakedown(rt, s);
      fireOnKill(rt, s, FireOnKillEvent::takedown, e);
    }
  }
  fireOnDeath(rt, victim, e);
  e->alive = false;
  e->hp = 0;
  // Buffs fall where their holder died, before its Programs and statuses end (M5).
  dropBuffs(rt, victim, e);
  ownerDied(rt, victim, e);
  clearOrder(e);
  e->hold = false;
  e->aggroId = 0;
  e->respawnTick = world->tick + respawnDelay(ctx->rules, world->tick);
  world->events.push(base::make<SimEventKill>({
      .type = SimEventTag::kill,
      .tick = world->tick,
      .victimSeat = victim->seat,
      .killerSeat = killerSeat,
      .assistSeats = assistSeats,
      .source = killer->sourceKind,
  }));
  // Decision: the kill feed is public, as on a scoreboard. It names seats, never positions.
  emitPublic(
      world,
      base::make<ViewEventKill>(
          {.type = ViewEventTag::kill, .tick = world->tick, .victimSeat = victim->seat, .killerSeat = killerSeat, .assistSeats = assistSeats}));
}

static void structureDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer) {
  const auto kind = *base::enumFrom<StructureKind>(e->subtype);
  e->alive = false;
  e->hp = 0;
  e->vulnerable = false;
  e->targetId = 0;
  e->aggroId = 0;
  e->killer = base::none;
  const auto isGate = e->tier == TIER()[StructureKind::gate];
  if (isGate) e->restoreTick = world->tick + ctx->rules->gate->downTicks;
  // Structure rewards go to every member of the other team, whoever dealt the last hit.
  const auto credits = ctx->rules->structures[kind]->credits;
  for (const auto& p : world->players) {
    if (p->team != e->team) grantCredits(world, p->seat, credits, "structure");
  }
  const auto change = isGate ? StructureChange::down : StructureChange::destroyed;
  world->events.push(base::make<SimEventStructure>({
      .type = SimEventTag::structure,
      .tick = world->tick,
      .structureId = e->id,
      .mapId = ctx->map->structures[world->structures.indexOf(e)]->id,
      .change = change,
      .byTeam = killer->attackerTeam,
  }));
  emitStructureChange(world, e, change);
}

static void neutralDied(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<DamageInstance> killer) {
  e->alive = false;
  e->team = TEAM_NEUTRAL;
  e->hp = 0;
  e->targetId = 0;
  e->killer = base::none;
  e->path = base::Array<double>{};
  e->pathIdx = 0;
  unitDied(base::make<Rt>({.ctx = ctx, .world = world}), e);
  if (e->id == world->wrecker->entityId) {
    // The Wrecker is no camp: its take pays the whole team and sends the mech (objectives.ts).
    if (killer->attackerSeat >= 0) {
      noteLastHit(base::make<Rt>({.ctx = ctx, .world = world}), killer->attackerSeat, "neutral");
      fireOnKill(base::make<Rt>({.ctx = ctx, .world = world}), killer->attackerSeat, FireOnKillEvent::last_hit, e);
    }
    wreckerTaken(ctx, world, e, killer);
    return;
  }
  if (killer->attackerSeat >= 0) {
    world->players[killer->attackerSeat]->campKills++;
    grantCredits(world, killer->attackerSeat, e->reward, "camp");
    emitLastHit(world, killer->attackerSeat, e, false, e->reward);
    noteLastHit(base::make<Rt>({.ctx = ctx, .world = world}), killer->attackerSeat, "neutral");
    fireOnKill(base::make<Rt>({.ctx = ctx, .world = world}), killer->attackerSeat, FireOnKillEvent::last_hit, e);
  }
  noteNeutralDeath(ctx, world, e, killer->attackerSeat);
}

/** A destroyed Core ends the match at once. Both Cores falling in the same tick is a draw. */
static void checkWinner(base::Ref<World> world) {
  if (world->winner != WINNER_NONE) return;
  bool lostA = false;
  bool lostB = false;
  for (const auto& s : world->structures) {
    if (s->tier == TIER()[StructureKind::core] && !s->alive) {
      if (s->team == 0)
        lostA = true;
      else
        lostB = true;
    }
  }
  if (!lostA && !lostB) return;
  world->winner = lostA && lostB ? WINNER_DRAW : lostA ? 1 : 0;
  world->endTick = world->tick;
  world->events.push(base::make<SimEventMatchEnd>({.type = SimEventTag::matchEnd, .tick = world->tick, .winner = world->winner}));
  emitPublic(world, base::make<ViewEventMatchEnd>({
                        .type = ViewEventTag::matchEnd,
                        .tick = world->tick,
                        .winner = world->winner == WINNER_DRAW ? ViewEventMatchEndWinner::draw
                                  : world->winner == 0         ? ViewEventMatchEndWinner::A
                                                               : ViewEventMatchEndWinner::B,
                    }));
}

}  // namespace cl::sim
