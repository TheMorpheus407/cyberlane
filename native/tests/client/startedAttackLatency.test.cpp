// An attack must not break off when the target walks out of range after the start
// animation has begun, because the figure follows it by itself. A scripted match on the real rules
// core over a connection with 150 ms delay and up to 150 ms jitter: the enemy walks away every time an attack
// has started. Every started attack is released and hits; the client shows no attack it has to take back.
#include "base/test.h"
#include "client/game/nav.h"
#include "client/game/orderGate.h"
#include "client/game/predict.h"
#include "client/game/timeline.h"
#include "client/game/vfxAttackFlight.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"
#include "sim/world/entity.h"
#include "tests/client/lagLink.h"

namespace cl::client {

CL_TEST("started attack under lag: the enemy walks away during every wind-up and every started attack still hits") {
  // Without the standing guard: nobody attacks before the opening, and the enemy only walks its script.
  const auto link = base::create<LagLink>(150, false);
  const auto ctx = link->ctx;
  const auto world = link->world;
  const auto me = link->me;
  const auto foe = link->foe;
  link->put(me, -3);
  link->put(foe, 3.2);
  const auto predictor = base::create<Predictor>(base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A));
  const auto gate = base::create<OrderGate>();
  const auto timeline = base::create<Timeline>(30, ctx->windowTicks);
  const auto flights = base::create<AttackFlights>(ctx->balance->operative->attack->projectileSpeed, ctx->windowTicks, 30);
  base::Null<base::Ref<sim::PlayerView>> latest = base::none;
  const auto lookup = [&](double id) -> base::Null<base::Ref<TargetInfo>> {
    if (!latest) return base::none;
    const auto e = latest->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == id; });
    if (!e) return base::none;
    return base::make<TargetInfo>({.x = e->x, .y = e->y, .radius = e->radius});
  };

  // The enemy's script: a step of 1.2 m away along the lane whenever the core has started an attack at it.
  double along = 3.2;
  double started = 0;
  double released = 0;
  double releasedOutOfRange = 0;
  double swing = 0;
  double ready = me->atkReadyTick;
  const double hp = foe->hp;
  const auto ticked = [&]() {
    if (me->atkReadyTick > ready) {
      released++;
      if (!sim::inAttackRange(me, foe)) releasedOutOfRange++;
    }
    ready = me->atkReadyTick;
    if (me->swingTarget != 0 && swing == 0) {
      started++;
      if (along < 14) {
        along += 1.2;
        const auto p = link->at(along);
        sim::submitCommand(ctx, world, 1, base::JsonObject{{"type", "move"}, {"x", p->x}, {"y", p->y}});
      }
    }
    swing = me->swingTarget;
  };
  bool opened = false;
  for (double ms = 0; ms <= 9000; ms += FRAME) {
    for (const auto& m : link->advance(ms, ticked)) {
      if (m->ack) {
        predictor->ack(m->ack->n, m->ack->applies, m->ack->seq);
        gate->ack(m->ack->n, m->ack->applies);
      }
      if (!m->view) continue;
      latest = *m->view;
      timeline->push(*m->view, m->at);
      predictor->onView(*m->view);
      flights->onView(
          base::make<ShotView>({.tick = m->view->tick,
                                .self = base::make<ShotViewSelf>({.id = m->view->self->id,
                                                                  .attackCooldown = m->view->self->attackCooldown,
                                                                  .attackReadyIn = m->view->self->attackReadyIn,
                                                                  .alive = m->view->self->alive}),
                                .entities = m->view->entities.map([](base::Ref<sim::EntityView> e) {
                                  return base::make<ShotViewEntities>(
                                      {.id = e->id, .sourceId = e->sourceId, .targetId = e->targetId, .kind = e->kind, .subtype = e->subtype});
                                })}));
      // As Game.onView: the attack event confirms the shown attack, the damage event times its hit.
      // The source also tests `ev.target !== null`: a damage event's target is a number in the declared view, always there.
      for (const auto& ev : m->view->events) {
        if (const auto attack = ev.tryAs<sim::ViewEventAttack>(); attack && attack->attacker == m->view->self->id)
          flights->confirm(attack->target, attack->tick);
        if (const auto damage = ev.tryAs<sim::ViewEventDamage>();
            damage && damage->attacker == m->view->self->id && damage->sourceKind == sim::SourceKind::basicAttack)
          flights->scheduleHit(damage->target, damage->tick);
      }
    }
    const double est = timeline->now(ms);
    const base::Opt<base::Ref<sim::EntityView>> enemy = latest ? latest->entities.find([&](base::Ref<sim::EntityView> e) {
      return e->kind == sim::EntityViewKind::operative && base::str(e->team) != base::str(latest->team);
    })
                                                               : base::none;
    if (!opened && ms >= 1000 && enemy) {
      opened = true;
      const double n = link->send(ms, base::make<sim::CommandAttack>({.target = enemy->id}));
      predictor->issueAttack(n, enemy->id, est);
      flights->setOrder(n);
      gate->ordered(n, est);
    }
    predictor->swing = flights->swing;
    predictor->update(est, FRAME, lookup);
    flights->update(
        ms, est,
        base::make<AttackPrediction>({{.x = predictor->x, .y = predictor->y}, base::str(predictor->mode), predictor->target, predictor->range}),
        [&](double id) -> base::Null<base::Ref<Target>> {
          const auto e = lookup(id);
          if (!e) return base::none;
          return base::make<Target>({{.x = e->x, .y = e->y}, e->radius});
        },
        latest ? latest->self->alive : false);
  }
  // The opening attack starts and leaves in one tick, so it is not counted as started.
  test::ok(started >= 6, base::cat("attacks started after the opening (", started, ")"));
  test::ok(releasedOutOfRange >= 6, base::cat("the enemy had walked out of range when attacks were released (", releasedOutOfRange, ")"));
  test::equal(released, started + 1, "every started attack was released");
  test::ok(foe->hp < hp - released * 20, "and hit");
  // The opening attack is shown at the click and confirmed a round trip later (up to 600 ms on this link), after
  // a shown attack stops waiting in this mode's 100 ms windows: that take-back is the link's, not the rule's.
  test::ok(flights->stats->takenBack <= 1, base::cat("the client took back no attack after the opening (", flights->stats->takenBack, ")"));
  test::equal(flights->stats->fired, released, "the client showed every released attack");
}

}  // namespace cl::client
