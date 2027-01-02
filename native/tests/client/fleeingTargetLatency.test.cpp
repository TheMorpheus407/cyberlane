// An attack that has been cast arrives. In a played match that seemed to break this rule,
// the core lost no shot on its way; what was seen were attacks the client showed and the core never released. The
// client started its foreseen attack by the target's drawn place, which lies a moment in the past: a target that
// flees is drawn nearer than it is, so at the edge of the range the client showed shot after shot that faded in
// flight. A scripted chase on the real rules core, the client fed as the game feeds it (the target's drawn place,
// its place in the newest view and how far it can have walked since): no shown attack is taken back.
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
namespace {

struct Chase {
  double released;
  double shown;
  double confirmed;
  double takenBack;
  double damage;
};
CL_FIELDS(Chase, released, shown, confirmed, takenBack, damage);

/**
 * The own Operative attacks an enemy 5 m away who walks away along the lane at `foeSpeed` m/s
 * after `fleeAfter` ticks. `known` hands the client the core's place of the target as the game does; without it the
 * client has the drawn place only, as before.
 */
base::Ref<Chase> chase(double lagMs, double foeSpeed, bool known, double fleeAfter = 45, double endMs = 12000) {
  // Without the standing guard: the enemy only walks its script and does not turn to fight.
  const auto link = base::create<LagLink>(lagMs, false);
  const auto ctx = link->ctx;
  const auto world = link->world;
  const auto me = link->me;
  const auto foe = link->foe;
  link->put(me, -3);
  link->put(foe, 2);
  const auto predictor = base::create<Predictor>(base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A));
  const auto gate = base::create<OrderGate>();
  const auto timeline = base::create<Timeline>(30, ctx->windowTicks);
  const auto flights = base::create<AttackFlights>(ctx->balance->operative->attack->projectileSpeed, ctx->windowTicks, 30);
  base::Null<base::Ref<sim::PlayerView>> latest = base::none;
  double est = 0;
  double delay = 0;
  const auto lookup = [&](double id) -> base::Null<base::Ref<TargetInfo>> {
    if (!latest) return base::none;
    const auto e = latest->entities.find([&](base::Ref<sim::EntityView> x) { return x->id == id; });
    if (!e) return base::none;
    if (!known) return base::make<TargetInfo>({.x = e->x, .y = e->y, .radius = e->radius});
    return predictor->targetInfo(*e, *latest, est, timeline->tickRate, flights);
  };
  // Match draws at render time and measures range from the newest view.
  const auto drawn = [&](double id) -> base::Null<base::Ref<Target>> {
    const auto ip = timeline->at(est - delay);
    const auto now = lookup(id);
    if (!ip || !now) return base::none;
    const auto p = interpolate(*ip).find([&](base::Ref<EntityState> state) { return state->e->id == id; });
    if (!p) return base::none;
    if (!known) return base::make<Target>({{.x = p->x, .y = p->y}, p->e->radius});
    return base::make<Target>({{.x = p->x, .y = p->y}, now->radius, base::none, now->x, now->y, now->drift});
  };
  double released = 0;
  double ready = me->atkReadyTick;
  bool fled = false;
  const double hp = foe->hp;
  const auto ticked = [&]() {
    if (me->atkReadyTick > ready) released++;
    ready = me->atkReadyTick;
    foe->speed = foeSpeed / 30;
    foe->baseSpeed = foeSpeed / 30;
    if (!fled && world->tick > fleeAfter) {
      fled = true;
      const auto p = link->at(35);
      sim::submitCommand(ctx, world, 1, base::JsonObject{{"type", "move"}, {"x", p->x}, {"y", p->y}});
    }
  };
  bool opened = false;
  for (double ms = 0; ms <= endMs; ms += FRAME) {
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
      // The source also tests `ev.target !== null`: a damage event's target is a number in the declared view, always there.
      for (const auto& ev : m->view->events) {
        if (const auto attack = ev.tryAs<sim::ViewEventAttack>(); attack && attack->attacker == m->view->self->id)
          flights->confirm(attack->target, attack->tick);
        if (const auto damage = ev.tryAs<sim::ViewEventDamage>();
            damage && damage->attacker == m->view->self->id && damage->sourceKind == sim::SourceKind::basicAttack)
          flights->scheduleHit(damage->target, damage->tick);
      }
    }
    est = timeline->now(ms);
    delay = timeline->delay(ms);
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
    flights->update(ms, est, predictor->attackPrediction(), drawn, latest ? latest->self->alive : false, est - delay);
  }
  return base::make<Chase>({.released = released,
                            .shown = flights->stats->fired,
                            .confirmed = flights->stats->confirmed,
                            .takenBack = flights->stats->takenBack,
                            .damage = hp - foe->hp});
}

}  // namespace

CL_TEST("fleeing target: by its drawn place alone the client shows attacks the core never releases") {
  // The fault of the played match, on a local connection (5 ms each way): the enemy flees a little faster than the own
  // Operative follows, and of the attacks the client shows a third and more fade in flight.
  const auto r = chase(5, 5.5, false);
  test::ok(r->shown > r->released, base::cat("the client showed more attacks (", r->shown, ") than the core released (", r->released, ")"));
  test::ok(r->takenBack >= 3, base::cat("and took them back (", r->takenBack, ")"));
}

CL_TEST("fleeing before the click: wait for the pursuit to bring the opening attack into range") {
  const auto r = chase(150, 4, true, 20, 2500);
  test::equal(r->released, 1);
  test::equal(r->shown, 1);
  test::equal(r->confirmed, r->shown);
  test::equal(r->takenBack, 0);
}

CL_TESTS() {
  for (const double foeSpeed : base::Array<double>{4, 5, 5.5}) {
    test::add(base::cat("fleeing target at ", foeSpeed, " m/s: every attack the client shows is released and hits"), [=] {
      const auto r = chase(5, foeSpeed, true);
      test::ok(r->released >= 5, base::cat("the core released attacks during the chase (", r->released, ")"));
      test::equal(r->takenBack, 0, "the client took back no attack");
      test::equal(r->confirmed, r->shown, "every shown attack was confirmed by the core");
      test::ok(r->shown <= r->released, "an attack the client did not foresee is shown when the core's arrives");
      test::ok(r->shown >= r->released - 2, base::cat("nearly every attack is still shown ahead (", r->shown, " of ", r->released, ")"));
      test::ok(r->damage > r->released * 20, "and the attacks hit");
    });
    test::add(base::cat("fleeing target at ", foeSpeed, " m/s with 150 ms latency: every shown attack is confirmed"), [=] {
      const auto r = chase(150, foeSpeed, true);
      test::ok(r->shown >= 3, base::cat("the client predicts at least two follow-up attacks (", r->shown, " shown)"));
      test::equal(r->takenBack, 0);
      test::equal(r->confirmed, r->shown);
      test::ok(r->shown <= r->released);
    });
  }
}

CL_TEST("fleeing target: a target that stands is attacked as before, every attack shown ahead") {
  for (const double lagMs : base::Array<double>{5, 40}) {
    const auto r = chase(lagMs, 0.001, true);
    test::equal(r->takenBack, 0);
    test::equal(r->shown, r->released, base::cat("every attack was shown ahead at ", lagMs, " ms"));
    test::ok(r->released >= 10);
  }
}

}  // namespace cl::client
