// The generic casting tactic: plays any legal build from what its definitions say (analyse.ts). Once per window
// it picks at most one cast, in this order:
//
//   1. stay alive   heal and shield when hurt, flee with dashes, blinks and haste, peel with control
//   2. finish       executes and conditional damage on a target that is low enough
//   3. combine      control first, then everything dodgeable while the target is held, then the rest;
//                   a second control only when the first is about to end (a chain, not an overlap)
//   4. poke         sure hits always, dodgeable ones while resources are above half
//   5. commit       gap closers and pulls into a fight the bot expects to win; attack buffs while attacking
//   6. farm, siege  areas and piercing shots on Drone waves, structure damage on structures, with resources
//                   kept back for the next fight
//
// It reads charges, costs, ranges and shapes from the definitions and the view. It is not a clever player; it is
// meant to show what a build can do, so that the league measures the build and not a hand-written script.
#include "bots/tactic.h"

#include "bots/geometry.h"

namespace cl::bots {

namespace {
struct LeadResult;
struct ReachesE;
struct WaveCentreResult;
}  // namespace

static void observeHits(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st);
static void refresh(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st);
static bool ready(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st, base::Ref<Play> p);
static double reserveAfter(base::Ref<sim::PlayerView> view, base::Ref<Play> p);
static base::Ref<LeadResult> lead(base::Ref<Brain> b, base::Ref<sim::EntityView> e, double seconds);
static double heldTicks(base::Ref<sim::EntityView> e);
static double sureDistance(base::Ref<Brain> b, base::Ref<Play> p, base::Ref<sim::EntityView> target);
static bool reaches(base::Ref<sim::PlayerView> view, base::Ref<Play> p, base::Ref<ReachesE> e, std::string cls);
static bool sure(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Play> p, base::Ref<sim::EntityView> e, bool held);
static sim::Command castAt(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Play> p, base::Ref<sim::EntityView> e);
static base::Null<sim::Command> castOnPlace(base::Ref<Play> p, double x, double y, base::Null<double> id);
static base::Array<base::Ref<sim::EntityView>> enemyOperatives(base::Ref<Brain> b, base::Ref<sim::PlayerView> view);
static base::Null<base::Ref<WaveCentreResult>> waveCentre(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range, double spread);
static bool isControl(base::Ref<Play> p);

base::Ref<TacticState> createTacticState(base::Null<std::string> uplink) {
  return base::make<TacticState>(
      {.plays = {}, .revision = -1, .borrowedSig = "", .castAt = {}, .lockId = -1, .lockUntil = 0, .uplink = uplink, .landed = {}, .waiting = {}});
}

/** Reads from the window's events which of the bot's dodgeable casts found an Operative. */
static void observeHits(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st) {
  const auto me = view->self;
  for (const auto& ev : view->events) {
    const auto evDamage = ev.tryAs<sim::ViewEventDamage>();
    if (!evDamage || evDamage->attacker != me->id || !evDamage->program.has() || !evDamage->program->has()) continue;
    if (!st->waiting.has(**evDamage->program)) continue;
    const auto t = view->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == evDamage->target; });
    if (!t || t->kind != sim::EntityViewKind::operative) continue;
    st->landed.set(**evDamage->program, st->landed.get(**evDamage->program).orElse(0.5) * 0.7 + 0.3);
    st->waiting.del(**evDamage->program);
  }
  // A cast that has not hit within two seconds has missed.
  for (const auto& id : st->waiting.keys()) {
    if (view->tick - st->waiting[id] > 2 * b->init->tickRate) {
      st->landed.set(id, st->landed.get(id).orElse(0.5) * 0.7);
      st->waiting.del(id);
    }
  }
}

static void refresh(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st) {
  const auto me = view->self;
  std::string sig = "";
  for (const auto& ps : me->programs)
    if (ps->borrowed.has() && *ps->borrowed) sig += base::cat(ps->id, ":", (*ps->borrowed)->name.orElse("undefined"), ";");
  if (st->revision == me->revision && st->borrowedSig == sig) return;
  st->revision = me->revision;
  st->borrowedSig = sig;
  st->plays = {};
  const auto stats = base::make<OwnerStats>({
      .weaponPower = me->attackDamage,
      .compute = me->compute,
      .maxIntegrity = me->maxIntegrity,
      .fireRate = me->attackCooldown > 0 ? b->init->tickRate / me->attackCooldown : 1,
      .attackRange = me->attackRange,
      .projectileSpeed = me->projectileSpeed,
      .critChance = me->critChance,
      .lifesteal = me->lifesteal,
      .kineticPen = me->kineticPen,
      .techPen = me->techPen,
      .regen = me->regen,
      .plating = me->plating,
      .firewall = me->firewall,
      .radius = me->radius,
      .resilience = me->resilience,
      .healPower = me->healPower,
      .moveSpeed = me->moveSpeed,
      .visionRange = me->visionRange,
      .bandwidth = me->maxBandwidth,
      .bandwidthRegen = me->bandwidthRegen,
      .energy = me->maxEnergy,
      .energyRegen = me->energyRegen,
      .rechargeHaste = me->rechargeHaste,
  });
  for (const auto& def : me->build->programs) {
    const auto ps = me->programs.find([&](base::Ref<sim::ProgramStateView> s) { return s->id == def->id; });
    const auto activeDef = ps && ps->borrowed.has() ? ps->borrowed->orElse(def) : def;
    const auto r = b->preview->validate(base::toJson(activeDef));
    if (r->program) st->plays.push(analyse(*r->program, stats));
  }
}

static bool ready(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st, base::Ref<Play> p) {
  const auto me = view->self;
  if (p->kind == PlayKind::passive || p->teleport || p->id == st->uplink) return false;
  if (p->bandwidth > me->bandwidth || p->energy > me->energy || p->integrity >= me->integrity || p->credits > me->credits) return false;
  if (p->groundMobility && me->rooted) return false;
  // Silenced: no cast is accepted, except switching a toggle off.
  if (me->effects.some([&](base::Ref<sim::EffectView> f) { return f->kind == "silence"; })) return false;
  if (view->tick - st->castAt.get(p->id).orElse(-1000) < 2 * b->init->windowTicks) return false;
  for (const auto& s : me->programs)
    if (s->id == p->id) return s->charges >= 1 || s->stage > 0;
  return false;
}

/** Share of the scarcer resource the bot would have left after the cast, 1 if the Program costs nothing. */
static double reserveAfter(base::Ref<sim::PlayerView> view, base::Ref<Play> p) {
  const auto me = view->self;
  double r = 1;
  if (p->bandwidth > 0) r = base::min(r, (me->bandwidth - p->bandwidth) / base::max(1, me->maxBandwidth));
  if (p->energy > 0) r = base::min(r, (me->energy - p->energy) / base::max(1, me->maxEnergy));
  if (p->integrity > 0) r = base::min(r, (me->integrity - p->integrity) / base::max(1, me->maxIntegrity) - 0.3);
  // Credits are for the build: a use that costs them is for sure hits in fights, never for farming or poking.
  if (p->credits > 0) r = base::min(r, 0.2);
  return r;
}

namespace {
struct LeadResult {
  double x;
  double y;
};
CL_FIELDS(LeadResult, x, y);
}  // namespace

static base::Ref<LeadResult> lead(base::Ref<Brain> b, base::Ref<sim::EntityView> e, double seconds) {
  const auto s = b->seen.get(e->id);
  if (!s || e->disabled || e->rooted) return base::make<LeadResult>({.x = e->x, .y = e->y});
  return base::make<LeadResult>({.x = e->x + s->vx * seconds, .y = e->y + s->vy * seconds});
}

/** Ticks for which a unit is visibly held (stunned, knocked up or rooted). */
static double heldTicks(base::Ref<sim::EntityView> e) {
  double t = 0;
  for (const auto& f : e->effects) {
    if ((f->kind == "stun" || f->kind == "airborne" || f->kind == "root") && f->hostile) t = base::max(t, f->ticksLeft.orElse(0));
  }
  if (t == 0 && (e->disabled || e->rooted)) t = 2;
  return t;
}

/** Distance inside which a travelling shot cannot be walked out of (docs/architecture.md, section 6). */
static double sureDistance(base::Ref<Brain> b, base::Ref<Play> p, base::Ref<sim::EntityView> target) {
  const auto speed = base::max(0.5, target->moveSpeed);
  const auto reaction = (2 * b->init->windowTicks) / b->init->tickRate;
  return base::max(0, p->speed * ((p->width / 2 + target->radius) / speed + reaction - p->windup));
}

namespace {
struct ReachesE {
  double x;
  double y;
  double radius;
};
CL_FIELDS(ReachesE, x, y, radius);
}  // namespace

/** True if the hostile part of `p` can touch `e` from where the bot stands. */
static bool reaches(base::Ref<sim::PlayerView> view, base::Ref<Play> p, base::Ref<ReachesE> e, std::string cls) {
  if (p->affects.indexOf(cls) < 0) return false;
  const auto me = view->self;
  const auto edge = dist(e->x, e->y, me->x, me->y) - e->radius;
  // A cast that names a unit needs that unit in cast range, whatever else the Program does.
  if (p->aim == PlayAim::enemy && (p->castClasses.indexOf(cls) < 0 || edge > p->castRange - 0.2)) return false;
  switch (p->shape) {
    case Shape::target:
      return p->aim == PlayAim::enemy;
    case Shape::line:
      return edge <= p->reach * 0.92;
    case Shape::lineArea:
    case Shape::cone:
      return edge <= p->reach - 0.3;
    case Shape::circle:
      return edge <= p->reach - p->radius * 0.5;
    case Shape::nova:
      return edge <= p->radius * 0.85;
    case Shape::trap:
      return edge <= p->reach;
    case Shape::global:
      return true;
    default:
      return false;
  }
}

/** Whether a cast now lands for certain on an Operative, short of a blink. */
static bool sure(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Play> p, base::Ref<sim::EntityView> e, bool held) {
  if (p->shape == Shape::target || p->shape == Shape::global) return true;
  if (held) return p->windup + p->delay <= 0.8;
  const auto me = view->self;
  const auto d = dist(e->x, e->y, me->x, me->y);
  if (p->shape == Shape::line) return d <= sureDistance(b, p, e);
  const auto warning = p->windup + p->delay;
  if (p->shape == Shape::circle) return warning <= 0.2 + (p->radius * 0.5) / base::max(0.5, e->moveSpeed);
  if (p->shape == Shape::nova || p->shape == Shape::cone || p->shape == Shape::lineArea) return warning <= 0.3;
  return false;
}

/** The cast command for a hostile Program on an Operative. */
static sim::Command castAt(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<Play> p, base::Ref<sim::EntityView> e) {
  const auto me = view->self;
  if (p->aim == PlayAim::enemy) return base::make<sim::CommandCast>({.program = p->id, .target = e->id});
  if (p->aim == PlayAim::none) return base::make<sim::CommandCast>({.program = p->id});
  const auto d = dist(e->x, e->y, me->x, me->y);
  const auto t = p->windup + (p->shape == Shape::line ? d / base::max(1, p->speed) : p->delay) + 0.1;
  const auto at = lead(b, e, t);
  return base::make<sim::CommandCast>({.program = p->id, .x = at->x, .y = at->y});
}

static base::Null<sim::Command> castOnPlace(base::Ref<Play> p, double x, double y, base::Null<double> id) {
  if (p->aim == PlayAim::enemy)
    return id == base::none ? base::Null<sim::Command>(base::none) : base::make<sim::CommandCast>({.program = p->id, .target = id});
  if (p->aim == PlayAim::none) return base::make<sim::CommandCast>({.program = p->id});
  if (p->aim == PlayAim::point) return base::make<sim::CommandCast>({.program = p->id, .x = x, .y = y});
  return base::none;
}

static base::Array<base::Ref<sim::EntityView>> enemyOperatives(base::Ref<Brain> b, base::Ref<sim::PlayerView> view) {
  const auto me = view->self;
  const auto out = view->entities.filter([&](base::Ref<sim::EntityView> e) {
    return e->kind == sim::EntityViewKind::operative && base::str(e->team) != base::str(b->init->team) && e->integrity > 0;
  });
  out.sort([&](base::Ref<sim::EntityView> p, base::Ref<sim::EntityView> q) {
    return base::truthyOr(dist(p->x, p->y, me->x, me->y) - dist(q->x, q->y, me->x, me->y), p->id - q->id);
  });
  return out;
}

namespace {
struct WaveCentreResult {
  base::Ref<sim::EntityView> at;
  double count;
};
CL_FIELDS(WaveCentreResult, at, count);
}  // namespace

/** The Drone of an enemy wave with most others around it, if at least three stand within `range`. */
static base::Null<base::Ref<WaveCentreResult>> waveCentre(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, double range, double spread) {
  const auto me = view->self;
  const auto drones = view->entities.filter([&](base::Ref<sim::EntityView> e) {
    return e->kind == sim::EntityViewKind::drone && base::str(e->team) != base::str(b->init->team) && dist(e->x, e->y, me->x, me->y) <= range;
  });
  if (drones.length() < 3) return base::none;
  base::Null<base::Ref<sim::EntityView>> best = base::none;
  double bestN = 0;
  for (const auto& d : drones) {
    double n = 0;
    for (const auto& o : drones)
      if (dist(d->x, d->y, o->x, o->y) <= spread) n++;
    if (n > bestN || (n == bestN && best != base::none && d->id < best->id)) {
      best = d;
      bestN = n;
    }
  }
  return best == base::none ? base::Null<base::Ref<WaveCentreResult>>(base::none) : base::make<WaveCentreResult>({.at = *best, .count = bestN});
}

static bool isControl(base::Ref<Play> p) {
  return p->stun > 0 || p->root > 0;
}

/** The cast the bot wants to make in this window, or null. */
base::Null<sim::Command> tacticCommand(base::Ref<Brain> b, base::Ref<sim::PlayerView> view, base::Ref<TacticState> st) {
  const auto me = view->self;
  observeHits(b, view, st);
  if (!me->alive || me->disabled || me->casting != base::none) return base::none;
  refresh(b, view, st);
  if (st->plays.length() == 0) return base::none;
  const auto hz = b->init->tickRate;
  const auto share = me->integrity / me->maxIntegrity;
  const auto foes = enemyOperatives(b, view);
  const auto nearest = foes.length() > 0 ? base::Null<base::Ref<sim::EntityView>>(foes[0]) : base::none;
  const auto nearestD = nearest ? dist(nearest->x, nearest->y, me->x, me->y) : base::Infinity;
  const auto hit = view->tick - b->attackedTick <= hz;
  const auto underFire = hit || nearestD <= 8;
  const auto fleeing = b->mode == BrainMode::home && !me->inBase;
  const auto done = [&](base::Ref<Play> p, base::Null<sim::Command> cmd) -> base::Null<sim::Command> {
    if (cmd != base::none) st->castAt.set(p->id, view->tick);
    return cmd;
  };
  // Toggles are on for fights and off in between, to save their upkeep.
  for (const auto& p : st->plays) {
    if (p->kind != PlayKind::toggle || p->aim != PlayAim::none) continue;
    const auto state = me->programs.find([&](base::Ref<sim::ProgramStateView> s) { return s->id == p->id; });
    if (!state || view->tick - st->castAt.get(p->id).orElse(-1000) < 4 * b->init->windowTicks) continue;
    const auto want = b->mode == BrainMode::field && nearestD <= 10;
    if (state->on != want && (!want || ready(b, view, st, p))) return done(p, base::make<sim::CommandCast>({.program = p->id}));
  }
  const auto usable = st->plays.filter([&](base::Ref<Play> p) { return p->kind != PlayKind::toggle && ready(b, view, st, p); });
  if (usable.length() == 0) return base::none;
  const auto selfCast = [&](base::Ref<Play> p) -> base::Null<sim::Command> {
    // Helpful Programs land on the owner; a movement part needs a point, which is the way home.
    if (p->aim == PlayAim::none || p->aim == PlayAim::ally) return base::make<sim::CommandCast>({.program = p->id});
    if (p->aim == PlayAim::point) return base::make<sim::CommandCast>({.program = p->id, .x = b->spawn->x, .y = b->spawn->y});
    return base::none;
  };

  // ---- 1. stay alive
  for (const auto& p : usable) {
    if (p->hostile && p->aim == PlayAim::enemy) continue;
    if (p->heal > 0 && share < 0.6 && me->maxIntegrity - me->integrity >= base::min(p->heal, 150) * 0.6) return done(p, selfCast(p));
    if (p->shield > 0 && share < 0.85 && underFire) return done(p, selfCast(p));
  }
  if (fleeing && nearest != base::none && nearestD <= 10) {
    for (const auto& p : usable) {
      if (p->move == PlayMove::aim && !p->hostile)
        return done(p, base::make<sim::CommandCast>({.program = p->id, .x = b->spawn->x, .y = b->spawn->y}));
      if (p->move == PlayMove::away && p->aim != PlayAim::enemy)
        return done(p, base::make<sim::CommandCast>({.program = p->id, .x = nearest->x, .y = nearest->y}));
      if (p->haste && !p->hostile) return done(p, selfCast(p));
    }
    // Peel: hold or push whoever is chasing.
    for (const auto& p : usable) {
      if ((isControl(p) || p->slow > 0 || p->push > 0) && p->pull == 0 && p->move != PlayMove::target &&
          reaches(view, p, base::make<ReachesE>({.x = nearest->x, .y = nearest->y, .radius = nearest->radius}), "operative"))
        return done(p, castAt(b, view, p, *nearest));
    }
    // Leaving does not mean holding fire: what lands for certain is still cast on the way out.
    const auto low = nearest->integrity / base::max(1, nearest->maxIntegrity);
    for (const auto& p : usable) {
      if (p->damage <= 0 || p->move != PlayMove::none || p->pull > 0 || p->channel > 0 || p->windup > 0.3) continue;
      if (p->needsLow > 0 && low > p->needsLow) continue;
      if (reaches(view, p, base::make<ReachesE>({.x = nearest->x, .y = nearest->y, .radius = nearest->radius}), "operative") &&
          sure(b, view, p, *nearest, heldTicks(*nearest) > 0))
        return done(p, castAt(b, view, p, *nearest));
    }
    return base::none;
  }

  // ---- 2 to 5: fights
  if (b->mode == BrainMode::field && foes.length() > 0) {
    const auto inReach = [&](base::Ref<sim::EntityView> e) -> bool {
      return usable.some([&](base::Ref<Play> p) {
        return p->hostile && reaches(view, p, base::make<ReachesE>({.x = e->x, .y = e->y, .radius = e->radius}), "operative");
      });
    };
    base::Null<base::Ref<sim::EntityView>> focus = base::none;
    for (const auto& e : foes) {
      if (!inReach(e)) continue;
      const auto held = heldTicks(e) > 0 || (st->lockId == e->id && view->tick < st->lockUntil);
      if (held) {
        focus = e;
        break;
      }
      if (focus == base::none || e->integrity < focus->integrity) focus = e;
    }
    if (focus != base::none) {
      const auto f = *focus;
      const auto fShare = f->integrity / base::max(1, f->maxIntegrity);
      const auto heldFor = base::max(heldTicks(f), st->lockId == f->id ? st->lockUntil - view->tick : 0);
      const auto held = heldFor > 0;
      const auto can = usable.filter([&](base::Ref<Play> p) {
        return p->hostile && reaches(view, p, base::make<ReachesE>({.x = f->x, .y = f->y, .radius = f->radius}), "operative") &&
               (p->needsLow == 0 || fShare <= p->needsLow);
      });
      const auto byDamage = [&](base::Ref<Play> x, base::Ref<Play> y) -> double {
        return y->damage - x->damage;
      };
      // 2. finish
      for (const auto& p : can.filter([&](base::Ref<Play> q) { return q->needsLow > 0; }).sort(byDamage)) return done(p, castAt(b, view, p, f));
      const auto plain = can.filter([&](base::Ref<Play> q) { return q->needsLow == 0 && q->move != PlayMove::target && q->pull == 0; });
      const auto controls =
          plain.filter(isControl).sort([&](base::Ref<Play> x, base::Ref<Play> y) { return y->stun + y->root - (x->stun + x->root); });
      const auto hasFollowUp = st->plays.some([&](base::Ref<Play> q) { return q->damage > 0 && !isControl(q); });
      if (held) {
        // 3. combine: while the target is held, what it could otherwise dodge goes first, then the rest.
        const auto follow = plain.filter([&](base::Ref<Play> q) { return !isControl(q) && q->damage > 0 && sure(b, view, q, f, true); })
                                .sort([&](base::Ref<Play> x, base::Ref<Play> y) {
                                  return base::truthyOr((y->shape == Shape::target ? 0 : 1) - (x->shape == Shape::target ? 0 : 1), byDamage(x, y));
                                });
        for (const auto& p : follow) return done(p, castAt(b, view, p, f));
        // A chain: the next control when this one is about to run out.
        if (heldFor <= 2 * b->init->windowTicks) {
          for (const auto& p : controls) {
            if (!sure(b, view, p, f, true)) continue;
            st->lockId = f->id;
            st->lockUntil = view->tick + base::round((p->windup + p->delay + base::max(p->stun, p->root)) * hz);
            return done(p, castAt(b, view, p, f));
          }
        }
      } else {
        // Control before damage: a sure control opens, and the follow-up comes while it lasts.
        for (const auto& p : controls) {
          const auto certain = sure(b, view, p, f, false);
          if (!certain && !(reserveAfter(view, p) >= 0.4 || !hasFollowUp)) continue;
          if (certain) {
            st->lockId = f->id;
            st->lockUntil = view->tick + base::round((p->windup + p->delay + base::max(p->stun, p->root)) * hz) + b->init->windowTicks;
          }
          return done(p, castAt(b, view, p, f));
        }
      }
      // 4. poke: sure hits always; dodgeable ones while there is plenty left for the next fight.
      const auto rest = plain.filter([&](base::Ref<Play> q) { return !isControl(q); }).sort(byDamage);
      for (const auto& p : rest)
        if (sure(b, view, p, f, held)) return done(p, castAt(b, view, p, f));
      for (const auto& p : rest) {
        // The more of these casts have landed lately, the less has to be kept back.
        const auto need = 0.6 - 0.5 * st->landed.get(p->id).orElse(0.5);
        if (reserveAfter(view, p) < need) continue;
        st->waiting.set(p->id, view->tick);
        return done(p, castAt(b, view, p, f));
      }
      // 5. commit: only onto a target that is weaker, and not from a retreat.
      const auto wants = fShare <= share + 0.15 && share > b->persona->retreatAt + 0.15;
      if (wants)
        for (const auto& p : can.filter([&](base::Ref<Play> q) { return q->move == PlayMove::target || q->pull > 0; }))
          return done(p, castAt(b, view, p, f));
    }
    // A gap closer with a free aim, toward a weaker target just out of reach.
    if (nearest != base::none && nearestD <= 14 && nearest->integrity / base::max(1, nearest->maxIntegrity) <= share + 0.1 &&
        share > b->persona->retreatAt + 0.2) {
      for (const auto& p : usable) {
        if (p->move == PlayMove::aim && p->hostile && nearestD - nearest->radius <= p->moveDistance + base::max(p->reach, 2))
          return done(p, base::make<sim::CommandCast>({.program = p->id, .x = nearest->x, .y = nearest->y}));
      }
    }
  }

  // ---- attack buffs: while shooting at something that is worth it
  if (me->order == sim::SelfViewOrder::attack && me->targetId != base::none && me->attackReadyIn <= 6) {
    base::Opt<base::Union<sim::EntityView, sim::StructureView>> t;
    if (const auto entity = view->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == me->targetId; })) {
      t = *entity;
    } else if (const auto structure = view->structures.find([&](base::Ref<sim::StructureView> s) { return s->id == me->targetId; })) {
      t = *structure;
    }
    if (t && t->visit([](const auto& unit) { return base::str(unit->kind); }) != "drone" &&
        dist(CL_GET(*t, x), CL_GET(*t, y), me->x, me->y) <= me->attackRange + CL_GET(*t, radius) + 0.5) {
      const std::string cls = t->visit([](const auto& unit) { return base::str(unit->kind); }) == "operative" ? "operative"
                              : t->visit([](const auto& unit) { return base::str(unit->kind); }) == "neutral" ? "neutral"
                                                                                                              : "structure";
      for (const auto& p : usable) {
        if (!p->attackBuff || (p->hostile && p->shape != Shape::attack)) continue;
        if (p->shape == Shape::attack && p->affects.indexOf(cls) < 0) continue;
        if (cls != "operative" && reserveAfter(view, p) < 0.3) continue;
        const auto cmd = selfCast(p);
        if (cmd) return done(p, cmd);
      }
      // ---- 6b. siege: Program damage on a structure the bot is shooting at.
      if (cls == "structure") {
        for (const auto& p : usable) {
          if (p->damage <= 0 || p->move != PlayMove::none || p->affects.indexOf("structure") < 0 || reserveAfter(view, p) < 0.35) continue;
          if (!reaches(view, p, base::make<ReachesE>({.x = CL_GET(*t, x), .y = CL_GET(*t, y), .radius = CL_GET(*t, radius)}), "structure")) continue;
          const auto cmd = castOnPlace(p, CL_GET(*t, x), CL_GET(*t, y), CL_GET(*t, id));
          if (cmd) return done(p, cmd);
        }
      }
    }
  }

  // ---- 6a. farm: areas and piercing shots on a wave, while nobody is near enough to punish it
  if (b->mode == BrainMode::field && nearestD > 9) {
    for (const auto& p : usable) {
      if (p->damage <= 0 || !p->multi || p->move != PlayMove::none || p->affects.indexOf("drone") < 0 || reserveAfter(view, p) < 0.55) continue;
      if (p->shape == Shape::nova) {
        const auto w = waveCentre(b, view, p->radius * 0.9, p->radius * 2);
        if (w && w->count >= 3) return done(p, base::make<sim::CommandCast>({.program = p->id}));
        continue;
      }
      const auto spread = p->shape == Shape::circle ? base::max(1.5, p->radius) : base::max(2, p->width);
      const auto w = waveCentre(b, view, (p->shape == Shape::circle ? p->reach - p->radius : p->reach) * 0.9, spread);
      if (w == base::none || w->count < 3) continue;
      const auto cmd = castOnPlace(p, w->at->x, w->at->y, w->at->id);
      if (cmd && (p->aim != PlayAim::enemy || p->castClasses.indexOf("drone") >= 0)) return done(p, cmd);
    }
  }

  // ---- neutral camp interaction: commandeer or bribe a visible camp monster in range
  if (b->mode == BrainMode::field) {
    for (const auto& p : usable) {
      if (!p->neutralControl) continue;
      const auto neutral = view->entities.find([&](base::Ref<sim::EntityView> e) {
        return e->kind == sim::EntityViewKind::neutral && e->integrity > 0 &&
               reaches(view, p, base::make<ReachesE>({.x = e->x, .y = e->y, .radius = e->radius}), "neutral");
      });
      if (neutral) {
        const auto cmd = castOnPlace(p, neutral->x, neutral->y, neutral->id);
        if (cmd) return done(p, cmd);
      }
    }
  }

  // ---- stat buffs and haste that are not for fleeing: before a fight that is about to start
  if (b->mode == BrainMode::field && nearest != base::none && nearestD <= 9) {
    for (const auto& p : usable) {
      if (p->hostile || p->heal > 0 || p->shield > 0 || p->move != PlayMove::none) continue;
      if ((p->statBuff || p->haste) && reserveAfter(view, p) >= 0.3) {
        const auto cmd = selfCast(p);
        if (cmd) return done(p, cmd);
      }
    }
  }
  return base::none;
}

}  // namespace cl::bots
