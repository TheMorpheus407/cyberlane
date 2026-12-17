// What players actually did in a match, counted from the authoritative event record: hits and damage by target
// class and by source (basic attack or Program), last hits, metres walked, damage taken. The price function
// prices recharge sources by "the highest rate reachable in play" and attacks by the share of time they land on
// each class of target; these counts are where those numbers come from (cli/rates.ts).
#include "league/telemetry.h"

#include "sim/systems/events.h"
#include "sim/world/entity.h"

namespace cl::league {

namespace {
struct Known;
}

static base::Record<double> zero();
static std::string classOf(double team, base::Ref<Known> e);

base::Array<std::string> TARGET_CLASSES() {
  static thread_local const base::Array<std::string> value = {"enemyOperative", "enemyDrone", "ownDrone", "neutral", "structure"};
  return value;
}

static base::Record<double> zero() {
  const base::Record<double> r{};
  for (const auto& c : TARGET_CLASSES()) r.set(c, 0);
  return r;
}

base::Array<std::string> DAMAGE_SOURCES() {
  static thread_local const base::Array<std::string> value = {"attack", "program", "drone", "structure"};
  return value;
}

namespace {
struct Known {
  std::string kind;
  double team;
  double seat;
};
CL_FIELDS(Known, kind, team, seat);
}  // namespace

static std::string classOf(double team, base::Ref<Known> e) {
  if (e->kind == "operative") return e->team != team ? "enemyOperative" : "";
  if (e->kind == "drone") return e->team != team ? "enemyDrone" : "ownDrone";
  if (e->kind == "neutral") return "neutral";
  if (e->kind == "structure") return e->team != team ? "structure" : "";
  return "";
}

namespace {

struct CreateTelemetryOpen {
  double start;
  double last;
};
CL_FIELDS(CreateTelemetryOpen, start, last);

struct CreateTelemetryLastSource {
  double seat;
  bool program;
};
CL_FIELDS(CreateTelemetryLastSource, seat, program);

class CreateTelemetryObject : public TelemetryCollector {
 private:
  base::Array<base::Ref<SeatTelemetry>> seats;
  base::Array<base::Ref<TeamTelemetry>> teams_;
  double dt;
  double gap;
  base::Array<base::Ref<CreateTelemetryOpen>> open;
  // The last damage a seat dealt to a unit says whether a killing blow was an attack or a Program.
  base::Map<double, base::Ref<CreateTelemetryLastSource>> lastSource;
  // Units are dropped from the world in the tick they die, so their class is remembered here by id.
  base::Map<double, base::Ref<Known>> known;
  double maxId;

 public:
  CreateTelemetryObject(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world) {
    seats = world->players.map([](base::Ref<sim::Player> p) {
      return base::make<SeatTelemetry>({
          .seat = p->seat,
          .aliveSeconds = 0,
          .metres = 0,
          .attackSlots = 0,
          .maxIntegritySeconds = 0,
          .stillSeconds = 0,
          .coverSeconds = 0,
          .engagements = 0,
          .engagedSeconds = 0,
          .attackHits = zero(),
          .programHits = zero(),
          .attackDamage = zero(),
          .programDamage = zero(),
          .damageTaken = zero(),
          .lastHitsByAttack = 0,
          .lastHitsByProgram = 0,
          .denies = 0,
          .takedowns = 0,
          .casts = 0,
      });
    });
    const auto zeroSources = []() {
      const base::Record<double> r{};
      for (const auto& s : DAMAGE_SOURCES()) r.set(s, 0);
      return r;
    };
    teams_ = base::Array<double>{0, 1}.map([&](double team) {
      return base::make<TeamTelemetry>({.team = team,
                                        .structureDamage = zeroSources(),
                                        .droneDamage = zeroSources(),
                                        .operativeDamage = zeroSources(),
                                        .droneSeconds = 0,
                                        .droneSecondsAtStructure = 0,
                                        .operativeSecondsAtStructure = 0,
                                        .operativeSecondsCovered = 0});
    });
    dt = 1 / ctx->rules->tickRate;
    // Engagements: damage between two enemy Operatives, in either direction, with no more than five seconds
    // between two events. A lone event counts as an engagement of one second.
    gap = 5 * ctx->rules->tickRate;
    open = world->players.map([](base::Ref<sim::Player>) { return base::make<CreateTelemetryOpen>({.start = -1, .last = -1}); });
    maxId = 0;
    learn(world);
  }

 private:
  std::string sourceOf(std::string kind) {
    return kind == "basicAttack" ? "attack" : kind == "drone" ? "drone" : kind == "structure" ? "structure" : kind == "neutral" ? "" : "program";
  }

  void close(double seat) {
    const auto o = open[seat];
    if (o->start < 0) return;
    seats[seat]->engagedSeconds += (o->last - o->start) * dt + 1;
    o->start = -1;
  }
  void exchange(double seat, double tick) {
    const auto o = open[seat];
    if (o->start >= 0 && tick - o->last > gap) close(seat);
    if (o->start < 0) {
      o->start = tick;
      seats[seat]->engagements++;
    }
    o->last = tick;
  }
  void learn(base::Ref<sim::World> w) {
    const auto list = w->entities;
    double top = maxId;
    for (double i = list.length() - 1; i >= 0 && list[i]->id > maxId; i--) {
      const base::Ref<sim::Entity> e = list[i];
      known.set(e->id, base::make<Known>({.kind = base::str(e->kind), .team = e->team, .seat = e->seat}));
      if (e->id > top) top = e->id;
    }
    maxId = top;
  }

 public:
  void tick(base::Ref<sim::World> w) override {
    learn(w);
    for (const auto& p : w->players) {
      const auto e = sim::getEntity(w, p->entityId);
      if (!e || !e->alive) continue;
      seats[p->seat]->aliveSeconds += dt;
      seats[p->seat]->metres += e->walked;
      if (e->atkCooldown > 0) seats[p->seat]->attackSlots += 1 / e->atkCooldown;
      seats[p->seat]->maxIntegritySeconds += e->maxHp * dt;
      if (e->walked == 0) seats[p->seat]->stillSeconds += dt;
      if (e->coverId != -1) seats[p->seat]->coverSeconds += dt;
    }
    // Sampled once per ten ticks: who stands at whose structures.
    if (base::mod(w->tick, 10) != 0) return;
    const auto step = 10 * dt;
    for (const auto& s : w->structures) {
      if (!s->alive) continue;
      const auto foe = teams_[1 - s->team];
      double drones = 0;
      const auto inRange = [&](base::Ref<sim::Entity> e) {
        const auto reach = s->atkRange + e->radius;
        return (e->x - s->x) * (e->x - s->x) + (e->y - s->y) * (e->y - s->y) <= reach * reach;
      };
      for (const auto& e : w->entities)
        if (e->kind == sim::EntityKind::drone && e->alive && e->team != s->team && inRange(e)) drones++;
      foe->droneSecondsAtStructure += drones * step;
      for (const auto& p : w->players) {
        const auto e = sim::getEntity(w, p->entityId);
        if (!e || !e->alive || e->team == s->team || !inRange(*e)) continue;
        foe->operativeSecondsAtStructure += step;
        if (drones >= 2) foe->operativeSecondsCovered += step;
      }
    }
    for (const auto& e : w->entities)
      if (e->kind == sim::EntityKind::drone && e->alive && (e->team == 0 || e->team == 1)) teams_[e->team]->droneSeconds += step;
  }

  void window(base::Ref<sim::World> w) override {
    lastSource.clear();
    for (const auto& ev : w->events) {
      if (const auto evDamage = ev.tryAs<sim::SimEventDamage>()) {
        const auto inst = evDamage->instance;
        const auto target = known.get(evDamage->targetId);
        if (!target) continue;
        const auto source = sourceOf(base::str(inst->sourceKind));
        if (source != "" && (inst->attackerTeam == 0 || inst->attackerTeam == 1) && target->team != inst->attackerTeam) {
          if (target->kind == "structure")
            teams_[inst->attackerTeam]->structureDamage.set(source, teams_[inst->attackerTeam]->structureDamage[source] + evDamage->amount);
          else if (target->kind == "drone")
            teams_[inst->attackerTeam]->droneDamage.set(source, teams_[inst->attackerTeam]->droneDamage[source] + evDamage->amount);
          else if (target->kind == "operative")
            teams_[inst->attackerTeam]->operativeDamage.set(source, teams_[inst->attackerTeam]->operativeDamage[source] + evDamage->amount);
        }
        if (inst->attackerSeat >= 0) {
          const auto t = seats[inst->attackerSeat];
          const auto cls = classOf(inst->attackerTeam, *target);
          const auto viaAttack = inst->sourceKind == sim::SourceKind::basicAttack;
          if (cls != "") {
            if (viaAttack) {
              t->attackHits.set(cls, t->attackHits[cls] + 1);
              t->attackDamage.set(cls, t->attackDamage[cls] + evDamage->amount);
            } else {
              if (inst->directHit == true) t->programHits.set(cls, t->programHits[cls] + 1);
              t->programDamage.set(cls, t->programDamage[cls] + evDamage->amount);
            }
          }
          lastSource.set(evDamage->targetId, base::make<CreateTelemetryLastSource>({.seat = inst->attackerSeat, .program = !viaAttack}));
        }
        if (target->kind == "operative" && target->seat >= 0) {
          std::string from = "";
          if (inst->attackerSeat >= 0) {
            from = inst->attackerTeam != target->team ? "enemyOperative" : "";
            if (from != "") {
              exchange(inst->attackerSeat, evDamage->tick);
              exchange(target->seat, evDamage->tick);
            }
          } else if (inst->sourceKind == sim::SourceKind::drone)
            from = "enemyDrone";
          else if (inst->sourceKind == sim::SourceKind::neutral)
            from = "neutral";
          else
            from = "structure";
          if (from != "") seats[target->seat]->damageTaken.set(from, seats[target->seat]->damageTaken[from] + evDamage->amount);
        }
      } else if (const auto evLastHit = ev.tryAs<sim::SimEventLastHit>()) {
        const auto t = seats[evLastHit->seat];
        if (evLastHit->denied)
          t->denies++;
        else {
          const auto src = lastSource.get(evLastHit->entityId);
          if (src != base::none && src->seat == evLastHit->seat && src->program)
            t->lastHitsByProgram++;
          else
            t->lastHitsByAttack++;
        }
      } else if (const auto evKill = ev.tryAs<sim::SimEventKill>()) {
        if (evKill->killerSeat >= 0) seats[evKill->killerSeat]->takedowns++;
        for (const auto& s : evKill->assistSeats) seats[s]->takedowns++;
      } else if (const auto evCast = ev.tryAs<sim::SimEventCast>()) {
        seats[evCast->seat]->casts++;
      }
    }
  }

  base::Array<base::Ref<SeatTelemetry>> result() override {
    for (const auto& s : seats) close(s->seat);
    return seats;
  }

  base::Array<base::Ref<TeamTelemetry>> teams() override { return teams_; }
};

}  // namespace

base::Ref<TelemetryCollector> createTelemetry(base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> world) {
  return base::create<CreateTelemetryObject>(ctx, world);
}

}  // namespace cl::league
