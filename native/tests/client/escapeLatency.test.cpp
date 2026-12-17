// After an escape spell the figure must not turn round once more and try to attack although the player has
// already run away, not even on a lagging machine. Here the real rules core runs against the client's
// order handling (prediction, order gate, attack-move following) over a connection with 150 ms delay, up to
// 150 ms jitter on top and a client frame that stalls for 400 ms right after the escape.
#include "base/inexact.h"
#include "base/test.h"
#include "client/game/nav.h"
#include "client/game/orderGate.h"
#include "client/game/predict.h"
#include "client/game/timeline.h"
#include "sim/context.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "tests/client/lagLink.h"

namespace cl::client {
namespace {

struct Report;
CL_ENUM(PlayOpening, attack, attackMove);

static base::Json DASH();
static base::Ref<Report> play(PlayOpening opening, bool walkOn);

static base::Json DASH() {
  static thread_local const base::Json value = base::JsonObject{
      {"id", "dash"},
      {"root",
       base::JsonObject{{"block", "act.active"},
                        {"charges", base::JsonObject{{"block", "act.charges"},
                                                     {"max", 1},
                                                     {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
                        {"do", base::JsonArray{base::JsonObject{{"block", "mob.dash"}, {"distance", 8}, {"speed", 30}, {"toward", "aim"}}}}}}};
  return value;
}

struct Report {
  /** Largest distance the drawn figure came back towards the enemy after the escape was pressed. */
  double turnedBack;
  bool attackModeAfterEscape;
  /** Views that arrived after the escape and still showed the old attack order: what the gate must hold back. */
  double staleViews;
  double serverAttacksAfterCast;
  bool serverOrderAttackAtEnd;
  double endDistance;
};
CL_FIELDS(Report, turnedBack, attackModeAfterEscape, staleViews, serverAttacksAfterCast, serverOrderAttackAtEnd, endDistance);

/** `opening`: the order the player fights under; `walkOn`: a move click 120 ms after the escape. */
static base::Ref<Report> play(PlayOpening opening, bool walkOn) {
  const auto link = base::create<LagLink>();
  const auto ctx = link->ctx;
  const auto world = link->world;
  const auto me = link->me;
  const auto foe = link->foe;
  const auto mid = link->mid;
  const double ux = link->ux;
  const double uy = link->uy;
  world->players[0]->credits = 1000000;
  test::ok(sim::commitBuild(ctx, world, 0, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{DASH()}}})->ok);
  for (const auto& ps : world->players[0]->programs) ps->charges = ps->prog->maxCharges;
  // Both on the lane's middle, 5 m apart along the lane; the escape goes back along the lane.
  link->put(me, -3);
  link->put(foe, 2);
  // The enemy is a target here: it holds, as after `stop`, and does not follow. The player's figure stands guard as
  // shipped, so this also holds the guard to the escape: it does not bring the figure back.
  foe->hold = true;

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

  const auto report = base::make<Report>({.turnedBack = 0,
                                          .attackModeAfterEscape = false,
                                          .staleViews = 0,
                                          .serverAttacksAfterCast = 0,
                                          .serverOrderAttackAtEnd = false,
                                          .endDistance = 0});
  const double OPEN = 1000;
  const double ESCAPE = 3000;
  const base::Array<double> STALL = {ESCAPE + 20, ESCAPE + 420};
  bool opened = false;
  bool escaped = false;
  bool walked = false;
  double castApplied = -1;
  double castSeq = -1;
  double farthest = 0;
  // A released basic attack starts the attack timer anew.
  double ready = me->atkReadyTick;
  const auto ticked = [&]() {
    if (castApplied >= 0 && world->tick > castApplied + 1 && me->atkReadyTick > ready) report->serverAttacksAfterCast++;
    ready = me->atkReadyTick;
  };
  for (double ms = 0; ms <= 8000; ms += FRAME) {
    if (ms > STALL[0] && ms < STALL[1]) continue;
    for (const auto& m : link->advance(ms, ticked, [&](sim::Command cmd, base::Ref<sim::CommandEnvelope> env) {
           if (!cmd.is<sim::CommandCast>()) return;
           castApplied = (env->window + 1) * ctx->windowTicks;
           castSeq = env->seq;
         })) {
      if (m->ack) {
        predictor->ack(m->ack->n, m->ack->applies, m->ack->seq);
        gate->ack(m->ack->n, m->ack->applies);
      }
      if (!m->view) continue;
      test::ok(!m->view->events.some([&](sim::ViewEvent ev) {
        const auto rejected = ev.tryAs<sim::ViewEventRejected>();
        return rejected && rejected->seq == castSeq;
      }),
               "the core accepted the escape");
      latest = *m->view;
      timeline->push(*m->view, m->at);
      predictor->onView(*m->view);
      const auto self = m->view->self;
      if (escaped && self->order == sim::SelfViewOrder::attack) report->staleViews++;
      base::Null<base::Ref<OwnOrderViewAttackMove>> attackMove = base::none;
      if (self->attackMove) {
        attackMove = base::make<OwnOrderViewAttackMove>({.x = self->attackMove->x, .y = self->attackMove->y});
      }
      const auto follow = followAttackMove(base::make<OwnOrderView>({.alive = self->alive,
                                                                     .order = *base::enumFrom<OwnOrderViewOrder>(base::str(self->order)),
                                                                     .targetId = self->targetId,
                                                                     .attackMove = attackMove}),
                                           m->view->tick, timeline->now(ms), gate,
                                           base::make<FollowAttackMovePredicted>({.mode = base::str(predictor->mode), .target = predictor->target}));
      if (follow) {
        if (const auto attack = follow->tryAs<FollowStepAttack>())
          predictor->adoptAttack(attack->target);
        else if (const auto move = follow->tryAs<FollowStepMove>())
          predictor->adoptMove(move->x, move->y);
        else if (follow->is<FollowStepStand>())
          predictor->endOrder();
      }
    }
    const double est = timeline->now(ms);
    const auto enemy = latest ? latest->entities.find([&](base::Ref<sim::EntityView> e) {
      return e->kind == sim::EntityViewKind::operative && base::str(e->team) != base::str(latest->team);
    })
                              : base::none;
    if (!opened && ms >= OPEN && enemy) {
      opened = true;
      if (opening == PlayOpening::attack) {
        const double n = link->send(ms, base::make<sim::CommandAttack>({.target = enemy->id}));
        predictor->issueAttack(n, enemy->id, est);
        gate->ordered(n, est);
      } else {
        const double n = link->send(ms, base::make<sim::CommandAttackMove>({.x = mid->x + ux * 4, .y = mid->y + uy * 4}));
        predictor->issueMove(n, mid->x + ux * 4, mid->y + uy * 4, est);
        gate->ordered(n, est);
      }
    }
    if (!escaped && ms >= ESCAPE) {
      escaped = true;
      test::equal(predictor->mode, PredictorMode::attack, "the fight is on when the escape is pressed");
      // What Game.escaped does for a cast whose shape is a movement.
      const double n = link->send(ms, base::make<sim::CommandCast>({.program = "dash", .x = mid->x - ux * 20, .y = mid->y - uy * 20}));
      predictor->endOrder();
      gate->ordered(n, est);
    }
    if (walkOn && escaped && !walked && ms >= ESCAPE + 120) {
      walked = true;
      const double n = link->send(ms, base::make<sim::CommandMove>({.x = mid->x - ux * 16, .y = mid->y - uy * 16}));
      predictor->issueMove(n, mid->x - ux * 16, mid->y - uy * 16, est);
      gate->ordered(n, est);
    }
    predictor->update(est, FRAME, lookup);
    if (escaped) {
      if (predictor->mode == PredictorMode::attack) report->attackModeAfterEscape = true;
      const double d = base::inexact::hypot(predictor->visualX() - foe->x, predictor->visualY() - foe->y);
      farthest = base::max(farthest, d);
      report->turnedBack = base::max(report->turnedBack, farthest - d);
    }
  }
  report->serverOrderAttackAtEnd = me->order == sim::ORDER_ATTACK;
  report->endDistance = base::inexact::hypot(me->x - foe->x, me->y - foe->y);
  return report;
}

}  // namespace

CL_TESTS() {
  for (const auto& opening : base::Array<PlayOpening>{PlayOpening::attack, PlayOpening::attackMove}) {
    for (const bool walkOn : base::Array<bool>{false, true}) {
      test::add(base::cat("escape under lag (", base::str(opening), walkOn ? ", then a move click" : "",
                          "): the figure does not turn round to its old target"),
                [=] {
                  const auto r = play(opening, walkOn);
                  test::ok(r->staleViews > 0, "views that still showed the attack arrived after the escape");
                  test::equal(r->attackModeAfterEscape, false, "the prediction never attacks again");
                  test::ok(r->turnedBack < 0.5, base::cat("the drawn figure did not walk back (", base::toFixed(r->turnedBack, 2), " m)"));
                  test::equal(r->serverAttacksAfterCast, 0, "the server's Operative fired no shot after the escape took effect");
                  test::equal(r->serverOrderAttackAtEnd, false);
                  test::ok(r->endDistance > (walkOn ? 14 : 10), base::cat("it ended away from the enemy (", base::toFixed(r->endDistance, 1), " m)"));
                });
    }
  }
}

}  // namespace cl::client
