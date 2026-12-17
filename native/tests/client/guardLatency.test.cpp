// An Operative that is attacked while it merely stands attacks by itself.
// The rules core makes an Operative without an order stand guard (sim
// systems/orders.ts); here the real core runs against the client's order handling over a connection with 150 ms
// delay and up to 150 ms jitter. The player gives no order at all: the drawn figure must follow the target the
// server's figure took by itself, walk with it, and stand again when the core lets the target go.
#include "base/inexact.h"
#include "base/test.h"
#include "client/game/nav.h"
#include "client/game/orderGate.h"
#include "client/game/predict.h"
#include "client/game/timeline.h"
#include "sim/context.h"
#include "sim/systems/damage.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "tests/client/lagLink.h"

namespace cl::client {

CL_TEST("guard under lag: the drawn figure follows the target the server's figure took by itself, and stands when it is let go") {
  const auto link = base::create<LagLink>();
  const auto ctx = link->ctx;
  const auto world = link->world;
  const auto me = link->me;
  const auto foe = link->foe;
  // 9 m apart along the lane: out of attack range, within what the guard's leash reaches. The enemy holds.
  link->put(me, -3);
  link->put(foe, 6);
  foe->hold = true;
  const double startX = me->x;
  const double startY = me->y;

  const auto predictor = base::create<Predictor>(base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A));
  const auto gate = base::create<OrderGate>();
  const auto timeline = base::create<Timeline>(30, ctx->windowTicks);
  base::Null<base::Ref<sim::PlayerView>> latest = base::none;
  const auto lookup = [&](double id) -> base::Null<base::Ref<TargetInfo>> {
    if (!latest) return base::none;
    const auto entity = latest->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == id; });
    if (!entity) return base::none;
    return base::make<TargetInfo>({.x = entity->x, .y = entity->y, .radius = entity->radius});
  };

  const double HIT = 30;
  const double AWAY = 150;
  bool serverAttacked = false;
  const auto ticked = [&]() {
    // The enemy hits once, a second into the match; four seconds later it is far out of the leash's reach.
    if (world->tick == HIT) {
      sim::applyDamage(ctx, world, me,
                       base::make<sim::DamageInstance>({
                           .targetId = me->id,
                           .amount = 5,
                           .type = sim::DamageType::override_,
                           .sourceKind = sim::SourceKind::basicAttack,
                           .attackerId = foe->id,
                           .attackerTeam = foe->team,
                           .attackerSeat = foe->seat,
                           .programId = base::none,
                           .tick = world->tick,
                       }));
    }
    if (world->tick == AWAY) link->put(foe, 20);
    if (me->order == sim::ORDER_ATTACK && me->targetId == foe->id) serverAttacked = true;
  };
  bool followed = false;
  double widest = 0;
  double midGap = -1;
  PredictorMode midMode = PredictorMode::idle;
  for (double ms = 0; ms <= 9000; ms += FRAME) {
    for (const auto& m : link->advance(ms, ticked)) {
      if (!m->view) continue;
      latest = *m->view;
      timeline->push(*m->view, m->at);
      predictor->onView(*m->view);
      const auto self = m->view->self;
      const auto follow = followAttackMove(
          base::make<OwnOrderView>({.alive = self->alive,
                                    .order = *base::enumFrom<OwnOrderViewOrder>(base::str(self->order)),
                                    .targetId = self->targetId,
                                    .attackMove = self->attackMove ? base::Null<base::Ref<OwnOrderViewAttackMove>>(base::make<OwnOrderViewAttackMove>(
                                                                         {.x = self->attackMove->x, .y = self->attackMove->y}))
                                                                   : base::none}),
          m->view->tick, timeline->now(ms), gate,
          base::make<FollowAttackMovePredicted>({.mode = base::str(predictor->mode), .target = predictor->target}));
      if (const auto followAttack = follow ? follow->tryAs<FollowStepAttack>() : base::none) {
        predictor->adoptAttack(followAttack->target);
        followed = true;
      } else if (const auto followMove = follow ? follow->tryAs<FollowStepMove>() : base::none)
        predictor->adoptMove(followMove->x, followMove->y);
      else if (follow && follow->is<FollowStepStand>())
        predictor->endOrder();
    }
    predictor->update(timeline->now(ms), FRAME, lookup);
    if (latest) widest = base::max(widest, base::inexact::hypot(predictor->x - latest->self->x, predictor->y - latest->self->y));
    if (midGap < 0 && ms >= 4500) {
      midGap = base::inexact::hypot(predictor->x - me->x, predictor->y - me->y);
      midMode = predictor->mode;
    }
  }
  test::ok(serverAttacked, "the server's figure answered the attacker without an order");
  test::ok(followed, "the prediction took the target over from the view");
  test::equal(midMode, PredictorMode::attack, "while the server's figure fights, the drawn one does");
  test::ok(midGap < 0.5, base::cat("fighting, the drawn figure is where the server's is (", base::toFixed(midGap, 2), " m)"));
  const double walked = base::inexact::hypot(me->x - startX, me->y - startY);
  test::ok(walked > 2 && walked <= ctx->rules->guard->leash + 0.2,
           base::cat("the server's figure went ", base::toFixed(walked, 2), " m from its place"));
  test::equal(me->order, sim::ORDER_NONE, "the attacker out of reach was let go");
  test::equal(predictor->mode, PredictorMode::idle, "and the drawn figure stands too");
  const double gap = base::inexact::hypot(predictor->x - me->x, predictor->y - me->y);
  test::ok(gap < 0.3, base::cat("where the server's figure stands (", base::toFixed(gap, 2), " m)"));
  test::ok(widest < 2.5, base::cat("the drawn figure never left the server's by more than the lag allows (", base::toFixed(widest, 2), " m)"));
}

}  // namespace cl::client
