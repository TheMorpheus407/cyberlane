// The figure must not walk back after a gap closer, one cast
// towards a wall, away from the enemy for example. The real rules core against the client's order
// handling (prediction, order gate, attack-move following), over a link with and without lag: every kind of dash
// and blink, towards the lane's wall (cut short there) and into open ground, with no order, a walk, an attack or
// an attack-move standing when it is cast. From the cast on the drawn figure never comes back towards where it
// was, and the server's figure stands where the gap closer ended.
#include "base/inexact.h"
#include "base/test.h"
#include "client/game/nav.h"
#include "client/game/orderGate.h"
#include "client/game/predict.h"
#include "client/game/timeline.h"
#include "sim/content/data.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"
#include "sim/view/types.h"
#include "tests/client/lagLink.h"

namespace cl::client {

namespace {
CL_ENUM_NAMED(PlayOpening, (no_order, "no order"), (a_walk, "a walk"), (an_attack, "an attack"), (an_attack_move, "an attack-move"));
struct Result;
}  // namespace
static base::Ref<Result> play(std::string closer, PlayOpening opening, bool wall, double lagMs);

static base::Record<base::JsonObject> CLOSERS() {
  static thread_local const base::Record<base::JsonObject> value = {
      {"dash", {{"block", "mob.dash"}, {"distance", 12}, {"speed", 30}, {"toward", "aim"}}},
      {"dash away from the aim", {{"block", "mob.dash"}, {"distance", 12}, {"speed", 30}, {"toward", "away"}}},
      {"leap", {{"block", "mob.leap"}, {"distance", 12}, {"speed", 25}}},
      {"blink", {{"block", "mob.blink"}, {"distance", 12}}}};
  return value;
}

static base::Array<PlayOpening> OPENINGS() {
  static thread_local const base::Array<PlayOpening> value = {PlayOpening::no_order, PlayOpening::a_walk, PlayOpening::an_attack,
                                                              PlayOpening::an_attack_move};
  return value;
}
constexpr double CAST = 1600;
constexpr double END = 4000;

namespace {
struct Result {
  /** Largest distance the drawn figure came back towards the place of the cast. */
  double backtrack;
  /** How far the server's figure moved after the gap closer had ended. */
  double serverDrift;
  /** How far the gap closer took the server's figure. */
  double travelled;
};
CL_FIELDS(Result, backtrack, serverDrift, travelled);
}  // namespace

static base::Ref<Result> play(std::string closer, PlayOpening opening, bool wall, double lagMs) {
  const auto link = base::create<LagLink>(lagMs);
  const auto ctx = link->ctx;
  const auto world = link->world;
  const auto me = link->me;
  const double ux = link->ux;
  const double uy = link->uy;
  world->players[0]->credits = 1000000;
  const base::JsonObject program{
      {"id", "gap"},
      {"root", base::JsonObject{{"block", "act.active"},
                                {"charges", base::JsonObject{{"block", "act.charges"},
                                                             {"max", 1},
                                                             {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 10}}}}}},
                                {"do", base::JsonArray{CLOSERS()[closer]}}}}};
  test::ok(sim::commitBuild(ctx, world, 0, base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{program}}})->ok);
  for (const auto& ps : world->players[0]->programs) ps->charges = ps->prog->maxCharges;
  link->put(me, -3);
  link->put(link->foe, 2);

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
  const auto order = [&](double ms, sim::Command cmd, double est) {
    const double n = link->send(ms, cmd);
    if (const auto attack = cmd.tryAs<sim::CommandAttack>())
      predictor->issueAttack(n, attack->target, est);
    else if (const auto move = cmd.tryAs<sim::CommandMove>())
      predictor->issueMove(n, move->x, move->y, est);
    else if (const auto attackMove = cmd.tryAs<sim::CommandAttackMove>())
      predictor->issueMove(n, attackMove->x, attackMove->y, est);
    gate->ordered(n, est);
  };

  const auto result = base::make<Result>({.backtrack = 0, .serverDrift = 0, .travelled = 0});
  bool opened = false;
  base::Null<base::Ref<sim::Point>> cast = base::none;
  double farthest = 0;
  base::Null<base::Ref<sim::Point>> landed = base::none;
  double castApplied = -1;
  const auto ticked = [&] {
    if (castApplied < 0 || world->tick <= castApplied || me->dispTicks > 0) return;
    if (!landed) landed = base::make<sim::Point>({.x = me->x, .y = me->y});
    result->serverDrift = base::max(result->serverDrift, base::inexact::hypot(me->x - landed->x, me->y - landed->y));
  };
  for (double ms = 0; ms <= END; ms += FRAME) {
    for (const auto& m : link->advance(ms, ticked, [&](sim::Command cmd, base::Ref<sim::CommandEnvelope> env) {
           if (CL_GET(cmd, type) == sim::CommandTag::cast) castApplied = (env->window + 1) * ctx->windowTicks;
         })) {
      if (m->ack) {
        predictor->ack(m->ack->n, m->ack->applies, m->ack->seq);
        gate->ack(m->ack->n, m->ack->applies);
      }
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
      if (const auto followAttack = follow ? follow->tryAs<FollowStepAttack>() : base::none)
        predictor->adoptAttack(followAttack->target);
      else if (const auto followMove = follow ? follow->tryAs<FollowStepMove>() : base::none)
        predictor->adoptMove(followMove->x, followMove->y);
      else if (follow && follow->is<FollowStepStand>())
        predictor->endOrder();
    }
    const double est = timeline->now(ms);
    const auto enemy = latest ? latest->entities.find([&](base::Ref<sim::EntityView> e) {
      return e->kind == sim::EntityViewKind::operative && base::str(e->team) != base::str(latest->team);
    })
                              : base::none;
    if (!opened && ms >= 1000 && enemy) {
      opened = true;
      // The walk and the attack-move aim past the enemy: after a gap closer away, that point lies behind.
      const auto past = link->at(12);
      if (opening == PlayOpening::a_walk)
        order(ms, base::make<sim::CommandMove>({.x = past->x, .y = past->y}), est);
      else if (opening == PlayOpening::an_attack)
        order(ms, base::make<sim::CommandAttack>({.target = enemy->id, .keep = true}), est);
      else if (opening == PlayOpening::an_attack_move)
        order(ms, base::make<sim::CommandAttackMove>({.x = past->x, .y = past->y}), est);
    }
    if (!cast && ms >= CAST) {
      cast = base::make<sim::Point>({.x = predictor->visualX(), .y = predictor->visualY()});
      // Towards the wall beside the lane, or back along the lane, away from the enemy; "away" aims the other way.
      const double sign = base::endsWith(closer, "away from the aim") ? -1 : 1;
      const double dx = (wall ? -uy : -ux) * sign * 12;
      const double dy = (wall ? ux : -uy) * sign * 12;
      const double n = link->send(ms, base::make<sim::CommandCast>({.program = "gap", .x = predictor->x + dx, .y = predictor->y + dy}));
      // What Game.escaped does for a cast whose shape is a movement.
      predictor->endOrder();
      gate->ordered(n, est);
    }
    predictor->update(est, FRAME, lookup);
    if (cast) {
      const double d = base::inexact::hypot(predictor->visualX() - cast->x, predictor->visualY() - cast->y);
      farthest = base::max(farthest, d);
      result->backtrack = base::max(result->backtrack, farthest - d);
    }
  }
  result->travelled = landed ? base::inexact::hypot(landed->x - (cast ? cast->x : 0), landed->y - (cast ? cast->y : 0)) : 0;
  return result;
}

CL_TESTS() {
  for (const auto& closer : CLOSERS().keys()) {
    test::add(base::cat("gap closer (", closer,
                        "): towards a wall and into open ground, under every standing order, with and without lag, nothing walks the figure back"),
              [=] {
                const base::Array<std::string> failed;
                for (const auto& opening : OPENINGS()) {
                  for (const auto& wall : base::Array<bool>{true, false}) {
                    for (const auto& lagMs : base::Array<double>{0, 150}) {
                      const auto r = play(closer, opening, wall, lagMs);
                      const std::string name =
                          base::cat(base::str(opening), ", ", wall ? "towards the wall" : "into open ground", ", ", lagMs, " ms");
                      if (r->travelled < 4)
                        failed.push(base::cat(name, ": the gap closer took the figure only ", base::toFixed(r->travelled, 2), " m"));
                      if (r->backtrack > 0.3) failed.push(base::cat(name, ": the drawn figure came back ", base::toFixed(r->backtrack, 2), " m"));
                      if (r->serverDrift > 0.05)
                        failed.push(base::cat(name, ": the server's figure moved ", base::toFixed(r->serverDrift, 2), " m after it landed"));
                    }
                  }
                }
                test::deepEqual(failed, base::Array<std::string>{});
              });
  }
}

}  // namespace cl::client
