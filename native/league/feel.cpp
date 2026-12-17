// What a match feels like to the one who plays a seat, counted from the authoritative world: how soon the first
// purchase comes, how Credits flow, how long a kill takes, how long death and the trip home keep a player out of
// the match, and how much of the time nothing happens. A balance table says who wins; these numbers say whether
// the minutes in between are worth playing: what a player feels.
#include "league/feel.h"
#include "sim/systems/damage.h"
#include "sim/systems/events.h"
#include "sim/systems/respawn.h"
#include "sim/world/entity.h"

namespace cl::league {

base::Array<double> PRICE_MINUTES() {
  static thread_local const base::Array<double> value = {2, 4, 6, 8, 10, 12};
  return value;
}

base::Array<double> REFERENCE_MINUTES() {
  static thread_local const base::Array<double> value = {3, 6, 9, 12};
  return value;
}

namespace {
struct SeatStateTrip : Trip {
  double tick;
  double x;
  double y;
  bool arrived;
  double price;
  double leftAction;
};
CL_FIELDS_EXTENDS(SeatStateTrip, Trip, tick, x, y, arrived, price, leftAction);

struct SeatState {
  bool alive;
  bool inBase;
  double lastAction;
  double engStart;
  double engLast;
  double attackHits;
  double programHits;
  base::Null<base::Ref<Death>> openDeath;
  base::Null<base::Ref<SeatStateTrip>> trip;
  double unspentSum;
  double ticks;
  /** Index of the running two-minute slice, what the seat had earned when it began, and what it has earned now. */
  double sliceIndex;
  double sliceBase;
  double earned;
};
CL_FIELDS(SeatState, alive, inBase, lastAction, engStart, engLast, attackHits, programHits, openDeath, trip, unspentSum, ticks, sliceIndex, sliceBase,
          earned);

struct CreateFeelDrones {
  double team;
  double x;
  double y;
};
CL_FIELDS(CreateFeelDrones, team, x, y);

class CreateFeelObject : public FeelCollector {
 private:
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  double rate;
  double sec(double ticks) { return ticks / rate; }
  std::string uplinkId;
  double gap;
  base::Array<base::Ref<SeatFeel>> seats;
  base::Array<base::Ref<SeatState>> state;
  base::Ref<MatchFeel> match;
  base::Array<double> programs;
  double lead;
  base::Map<double, double> seatOf;
  base::Map<double, base::Ref<CreateFeelDrones>> drones;

 public:
  CreateFeelObject(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world) : ctx(ctx), world(world) {
    rate = ctx->rules->tickRate;
    uplinkId = ctx->balance->innateUplink && ctx->balance->innateUplink->enabled ? ctx->balance->innateUplink->definition["id"].asString() : "uplink";
    gap = ENGAGEMENT_GAP_SECONDS * rate;
    seats = world->players.map([](base::Ref<sim::Player> p) {
      return base::make<SeatFeel>({.seat = p->seat,
                                   .team = p->team,
                                   .firstPurchaseSecond = base::none,
                                   .firstPurchaseCredits = 0,
                                   .firstProgramSecond = base::none,
                                   .purchases = 0,
                                   .purchasesWhileDead = 0,
                                   .slices = {},
                                   .priceAt = {},
                                   .unspentShare = 0,
                                   .deaths = {},
                                   .trips = {},
                                   .aliveSeconds = 0,
                                   .deadSeconds = 0,
                                   .baseSeconds = 0,
                                   .idleSeconds = 0,
                                   .lastHits = 0,
                                   .dronesDiedNear = 0,
                                   .laneTaken = base::make<SeatFeelLaneTaken>({.drone = 0, .operative = 0, .structure = 0})});
    });
    state = world->players.map([](base::Ref<sim::Player>) {
      return base::make<SeatState>({.alive = true,
                                    .inBase = true,
                                    .lastAction = 0,
                                    .engStart = -1,
                                    .engLast = -1,
                                    .attackHits = 0,
                                    .programHits = 0,
                                    .openDeath = base::none,
                                    .trip = base::none,
                                    .unspentSum = 0,
                                    .ticks = 0,
                                    .sliceIndex = 0,
                                    .sliceBase = 0,
                                    .earned = 0});
    });
    match = base::make<MatchFeel>({.seconds = 0,
                                   .firstContactSecond = base::none,
                                   .firstBloodSecond = base::none,
                                   .kills = 0,
                                   .structures = {},
                                   .referenceTtk = {},
                                   .lastLeadChangeSecond = 0,
                                   .leaderAt4 = -1,
                                   .seats = seats});
    programs = world->players.map([](base::Ref<sim::Player> p) { return p->build->programs.length(); });
    lead = 0;
    // Units leave the world in the tick they die, so the seat and place of every Operative and Drone is kept by id.
    for (const auto& p : world->players) seatOf.set(p->entityId, p->seat);
  }

 private:
  base::Ref<sim::Entity> body(base::Ref<sim::World> w, double seat) { return *sim::getEntity(w, w->players[seat]->entityId); }
  base::Ref<Slice> slice(double seat, double tick) {
    const auto list = seats[seat]->slices;
    const auto i = base::floor(sec(tick) / SLICE_SECONDS);
    while (list.length() <= i) list.push(base::make<Slice>({.earned = 0, .lastHits = 0, .takedowns = 0, .passive = 0}));
    return list[i];
  }
  void acted(double seat, double tick) {
    const auto s = state[seat];
    if (tick - s->lastAction >= IDLE_SECONDS * rate) seats[seat]->idleSeconds += sec(tick - s->lastAction);
    s->lastAction = tick;
    if (s->trip && s->trip->arrived && !s->inBase) closeTrip(seat, tick, true);
  }
  void closeTrip(double seat, double tick, bool back) {
    const auto s = state[seat];
    const auto t = s->trip;
    if (!t) return;
    s->trip = base::none;
    const auto trip = base::make<Trip>({.second = t->second,
                                        .via = t->via,
                                        .outcome = t->outcome,
                                        .integrityShare = t->integrityShare,
                                        .credits = t->credits,
                                        .shopped = world->players[seat]->price > t->price,
                                        .backSeconds = t->backSeconds,
                                        .awaySeconds = base::none});
    if (back) {
      trip->backSeconds = trip->backSeconds.has() ? *trip->backSeconds : sec(tick - t->tick);
      trip->awaySeconds = sec(tick - t->leftAction);
    }
    seats[seat]->trips.push(trip);
  }
  void openTrip(base::Ref<sim::World> w, double seat, TripVia via) {
    const auto p = w->players[seat];
    const auto e = body(w, seat);
    closeTrip(seat, w->tick, false);
    state[seat]->trip = base::make<SeatStateTrip>({{.second = sec(w->tick),
                                                    .via = via,
                                                    .outcome = via == TripVia::walk ? TripOutcome::completed : TripOutcome::broken,
                                                    .integrityShare = e->maxHp > 0 ? e->hp / e->maxHp : 0,
                                                    .credits = p->credits,
                                                    .shopped = false,
                                                    .backSeconds = base::none,
                                                    .awaySeconds = base::none},
                                                   w->tick,
                                                   e->x,
                                                   e->y,
                                                   via == TripVia::walk,
                                                   p->price,
                                                   state[seat]->lastAction});
  }

 public:
  void tick(base::Ref<sim::World> w) override {
    const base::Array<double> earned = {0, 0};
    for (const auto& p : w->players) {
      const auto e = body(w, p->seat);
      const auto f = seats[p->seat];
      const auto s = state[p->seat];
      earned.set(p->team, earned[p->team] + p->earned);
      s->unspentSum += p->earned > 0 ? p->credits / p->earned : 0;
      s->ticks++;
      const auto index = base::floor(sec(w->tick) / SLICE_SECONDS);
      if (index != s->sliceIndex) {
        s->sliceIndex = index;
        s->sliceBase = s->earned;
      }
      s->earned = p->earned;
      slice(p->seat, w->tick)->earned = p->earned - s->sliceBase;
      if (!e->alive) {
        f->deadSeconds += 1 / rate;
        if (s->alive && s->trip) {
          s->trip->outcome = s->trip->arrived ? s->trip->outcome : TripOutcome::died;
          closeTrip(p->seat, w->tick, false);
        }
        s->alive = false;
        continue;
      }
      if (!s->alive) {
        // Back from the dead: the wait for the lane to come back is not "nothing happens" before the respawn.
        s->alive = true;
        s->lastAction = w->tick;
        s->openDeath = base::none;
        s->inBase = true;
      }
      f->aliveSeconds += 1 / rate;
      const auto home = sim::inOwnBase(ctx, e);
      if (home) f->baseSeconds += 1 / rate;
      const auto t = s->trip;
      if (home && !s->inBase) {
        if (t && !t->arrived) {
          t->arrived = true;
          t->outcome = TripOutcome::completed;
        } else if (!t && w->tick > START_SECONDS * rate)
          openTrip(w, p->seat, TripVia::walk);
      } else if (t && !t->arrived && p->channel == base::none && p->casting == base::none && w->tick - t->tick > rate) {
        closeTrip(p->seat, w->tick, false);
      } else if (t && t->arrived && !home && t->backSeconds == base::none &&
                 (e->x - t->x) * (e->x - t->x) + (e->y - t->y) * (e->y - t->y) <= BACK_METRES * BACK_METRES) {
        t->backSeconds = sec(w->tick - t->tick);
      }
      s->inBase = home;
      if (p->build->programs.length() > programs[p->seat] && f->firstProgramSecond == base::none) f->firstProgramSecond = sec(w->tick);
      programs.set(p->seat, p->build->programs.length());
    }
    const auto now = earned[0] == earned[1] ? lead : earned[0] > earned[1] ? 1 : -1;
    if (now != lead && lead != 0) match->lastLeadChangeSecond = sec(w->tick);
    lead = now;
    for (double i = 0; i < PRICE_MINUTES().length(); i++)
      if (w->tick == PRICE_MINUTES()[i] * 60 * rate)
        for (const auto& p : w->players) seats[p->seat]->priceAt.set(i, p->price);
    if (w->tick == 4 * 60 * rate) match->leaderAt4 = lead == 0 ? -1 : lead > 0 ? 0 : 1;
    for (const auto& minute : REFERENCE_MINUTES()) {
      if (w->tick != minute * 60 * rate) continue;
      // Seat against the seat opposite: mitigated damage per second of basic attacks against full Integrity.
      double sum = 0;
      for (const auto& p : w->players) {
        const auto a = body(w, p->seat);
        const auto b = body(w, base::mod(p->seat + ctx->teamSize, ctx->seats));
        const auto perSecond =
            (sim::mitigate(ctx->rules->mitigationBase, a->atkDamage, sim::DamageType::kinetic, b->plating, b->firewall, a->kineticPen) * rate) /
            base::max(1, a->atkCooldown);
        sum += b->maxHp / perSecond;
      }
      match->referenceTtk.push(base::make<MatchFeelReferenceTtk>({.minute = minute, .seconds = sum / ctx->seats}));
    }
  }
  void window(base::Ref<sim::World> w) override {
    const auto passive = (ctx->rules->credits->passivePerSecond * ctx->windowTicks) / rate;
    for (const auto& p : w->players) slice(p->seat, w->tick)->passive += passive;
    for (const auto& ev : w->events) {
      if (const auto evDamage = ev.tryAs<sim::SimEventDamage>()) {
        const auto from = evDamage->instance->attackerSeat;
        const auto to = seatOf.get(evDamage->targetId);
        if (from >= 0) acted(from, evDamage->tick);
        if (to == base::none) continue;
        acted(*to, evDamage->tick);
        if (evDamage->tick < LANE_SECONDS * rate && evDamage->instance->attackerTeam != w->players[*to]->team) {
          const auto lane = seats[*to]->laneTaken;
          const auto kind = evDamage->instance->sourceKind;
          if (kind == sim::SourceKind::drone)
            lane->drone += evDamage->amount;
          else if (kind == sim::SourceKind::structure)
            lane->structure += evDamage->amount;
          else if (from >= 0)
            lane->operative += evDamage->amount;
        }
        if (from < 0 || w->players[from]->team == w->players[*to]->team) continue;
        const auto s = state[*to];
        if (match->firstContactSecond == base::none) match->firstContactSecond = sec(evDamage->tick);
        if (s->engStart < 0 || evDamage->tick - s->engLast > gap) {
          s->engStart = evDamage->tick;
          s->attackHits = 0;
          s->programHits = 0;
        }
        s->engLast = evDamage->tick;
        if (evDamage->instance->sourceKind == sim::SourceKind::basicAttack)
          s->attackHits++;
        else if (evDamage->instance->directHit == true)
          s->programHits++;
      } else if (const auto evKill = ev.tryAs<sim::SimEventKill>()) {
        const auto s = state[evKill->victimSeat];
        const auto e = body(w, evKill->victimSeat);
        const auto engaged = s->engStart >= 0 && evKill->tick - s->engLast <= gap;
        const auto underTower = w->structures.some([&](base::Ref<sim::Entity> t) {
          return t->alive && t->team != e->team &&
                 (t->x - e->x) * (t->x - e->x) + (t->y - e->y) * (t->y - e->y) <= (t->atkRange + e->radius) * (t->atkRange + e->radius);
        });
        const auto death = base::make<Death>({.second = sec(evKill->tick),
                                              .respawnSeconds = base::max(0, sec(e->respawnTick - evKill->tick)),
                                              .ttkSeconds = engaged ? base::Null<double>(sec(evKill->tick - s->engStart)) : base::none,
                                              .attackHits = engaged ? s->attackHits : 0,
                                              .programHits = engaged ? s->programHits : 0,
                                              .underTower = underTower,
                                              .structuresLost = 0,
                                              .source = base::str(evKill->source)});
        seats[evKill->victimSeat]->deaths.push(death);
        s->openDeath = death;
        s->engStart = -1;
        match->kills++;
        if (match->firstBloodSecond == base::none) match->firstBloodSecond = sec(evKill->tick);
        const auto credits = ctx->rules->credits;
        if (evKill->killerSeat >= 0) slice(evKill->killerSeat, evKill->tick)->takedowns += credits->kill;
        for (const auto& a : evKill->assistSeats)
          slice(a, evKill->tick)->takedowns += base::floor(credits->assistShared / evKill->assistSeats.length());
      } else if (const auto evLastHit = ev.tryAs<sim::SimEventLastHit>()) {
        acted(evLastHit->seat, evLastHit->tick);
        if (evLastHit->denied) continue;
        slice(evLastHit->seat, evLastHit->tick)->lastHits += evLastHit->credits;
        if (drones.has(evLastHit->entityId)) seats[evLastHit->seat]->lastHits++;
      } else if (const auto evCast = ev.tryAs<sim::SimEventCast>()) {
        acted(evCast->seat, evCast->tick);
        if (evCast->program == uplinkId) openTrip(w, evCast->seat, TripVia::uplink);
      } else if (const auto evPurchase = ev.tryAs<sim::SimEventPurchase>();
                 evPurchase && evPurchase->cost > 0 && evPurchase->tick > START_SECONDS * rate) {
        const auto f = seats[evPurchase->seat];
        f->purchases++;
        if (!body(w, evPurchase->seat)->alive) f->purchasesWhileDead++;
        if (f->firstPurchaseSecond == base::none) {
          f->firstPurchaseSecond = sec(evPurchase->tick);
          f->firstPurchaseCredits = w->players[evPurchase->seat]->credits + evPurchase->cost - evPurchase->refund;
        }
      } else if (const auto evStructure = ev.tryAs<sim::SimEventStructure>(); evStructure && evStructure->change == sim::StructureChange::destroyed) {
        const auto fallen = w->structures.find([&](base::Ref<sim::Entity> t) { return t->id == evStructure->structureId; });
        const auto team = fallen ? fallen->team : 1 - evStructure->byTeam;
        match->structures.push(base::make<MatchFeelStructures>({.team = team, .id = evStructure->mapId, .second = sec(evStructure->tick)}));
        for (const auto& p : w->players)
          if (p->team == team && state[p->seat]->openDeath) (*state[p->seat]->openDeath)->structuresLost++;
      }
    }
    const base::Map<double, base::Ref<CreateFeelDrones>> next;
    for (const auto& e : w->entities)
      if (e->kind == sim::EntityKind::drone && e->alive && !e->removed && (e->team == 0 || e->team == 1))
        next.set(e->id, base::make<CreateFeelDrones>({.team = e->team, .x = e->x, .y = e->y}));
    for (const auto& [id, d] : drones) {
      if (next.has(id)) continue;
      for (const auto& p : w->players) {
        const auto e = body(w, p->seat);
        if (p->team != d->team && e->alive && (e->x - d->x) * (e->x - d->x) + (e->y - d->y) * (e->y - d->y) <= BACK_METRES * BACK_METRES)
          seats[p->seat]->dronesDiedNear++;
      }
    }
    drones = next;
  }
  base::Ref<MatchFeel> result(base::Ref<sim::World> w) override {
    match->seconds = sec(w->tick);
    for (const auto& p : w->players) {
      const auto f = seats[p->seat];
      const auto s = state[p->seat];
      closeTrip(p->seat, w->tick, false);
      if (s->alive && w->tick - s->lastAction >= IDLE_SECONDS * rate) f->idleSeconds += sec(w->tick - s->lastAction);
      f->unspentShare = s->ticks > 0 ? s->unspentSum / s->ticks : 0;
    }
    return match;
  }
};
}  // namespace

base::Ref<FeelCollector> createFeel(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world) {
  return base::create<CreateFeelObject>(ctx, world);
}

}  // namespace cl::league
