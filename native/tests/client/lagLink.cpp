// A 1v1 match on the real rules core seen by the client's order handling over a slow connection: each way `lagMs`
// (150 ms unless given) plus up to as much jitter, in order (one connection), a view per command window. Used by the
// latency tests.
#include "tests/client/lagLink.h"

#include "base/inexact.h"
#include "league/content.h"
#include "protocol/snapshot.h"
#include "sim/content/rules.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/world.h"

namespace cl::client {

LagLink::LagLink(double lagMs, bool guard) {
  this->lagMs = lagMs;
  const auto content = league::loadContent("backstreet", "1v1");
  auto balance = sim::mergeBalance(content->balance, base::JsonObject{{"drones", base::JsonObject{{"firstWaveSeconds", 1000000}}},
                                                                      {"credits", base::JsonObject{{"usedProgramLockSeconds", 0}}}});
  if (!guard) balance = sim::mergeBalance(balance, base::JsonObject{{"operative", base::JsonObject{{"guard", base::JsonObject{{"leash", 0}}}}}});
  this->ctx = sim::createContext(content->map, balance, content->mode);
  this->world = sim::createWorld(this->ctx, 1);
  for (const auto& s : this->world->structures) s->atkDamage = 0;
  this->me = *sim::getEntity(this->world, this->world->players[0]->entityId);
  this->foe = *sim::getEntity(this->world, this->world->players[1]->entityId);
  this->foe->maxHp = this->foe->hp = 1000000;
  const auto lane = this->ctx->map->lanes[0]->waypoints;
  const auto a = lane[0];
  const auto b = lane[lane.length() - 1];
  const double len = base::inexact::hypot(b->x - a->x, b->y - a->y);
  this->ux = (b->x - a->x) / len;
  this->uy = (b->y - a->y) / len;
  this->mid = base::make<LagLinkMid>({.x = (a->x + b->x) / 2, .y = (a->y + b->y) / 2});
}

/** The point `along` metres from the lane's middle, along the lane. */
base::Ref<AtResult> LagLink::at(double along) {
  return base::make<AtResult>({.x = this->mid->x + this->ux * along, .y = this->mid->y + this->uy * along});
}

void LagLink::put(base::Ref<sim::Entity> e, double along) {
  const auto p = this->at(along);
  e->x = e->prevX = p->x;
  e->y = e->prevY = p->y;
  e->path = base::Array<double>{};
  e->pathIdx = 0;
  sim::refreshDerived(this->ctx, this->world);
}

double LagLink::delay(double now, double last) {
  this->seed = base::mod(this->seed * 1103515245 + 12345, 2147483648);
  return base::max(last, now + this->lagMs + (this->seed / 2147483648) * this->lagMs);
}

/** Sends a command of the own seat at client time `ms`; returns its number. */
double LagLink::send(double ms, sim::Command cmd) {
  const double n = this->nextN++;
  this->lastUp = this->delay(ms, this->lastUp);
  this->toServer.push(base::make<LagLinkToServer>({.at = this->lastUp, .n = n, .cmd = cmd}));
  return n;
}

/**
 * Runs the server up to client time `ms` (commands arriving, ticks, a view per window) and returns the messages
 * that have reached the client by then. `submitted` sees every own command the server accepted, `ticked` runs
 * after every tick.
 */
base::Array<base::Ref<Delivery>> LagLink::advance(double ms, base::Opt<base::Fn<void()>> ticked,
                                                  base::Opt<base::Fn<void(sim::Command cmd, base::Ref<sim::CommandEnvelope> env)>> submitted) {
  const auto ctx = this->ctx;
  const auto world = this->world;
  while (world->tick < base::floor((ms * 30) / 1000)) {
    const double now = (world->tick * 1000) / 30;
    for (double i = 0; i < this->toServer.length(); i++) {
      const auto c = this->toServer[i];
      if (c->at > now) continue;
      this->toServer.splice(i--, 1);
      const auto env = sim::submitCommand(ctx, world, 0, base::toJson(c->cmd));
      if (!env) continue;
      if (submitted) (*submitted)(c->cmd, *env);
      this->lastDown = this->delay(now, this->lastDown);
      this->inbox.push(base::make<Delivery>(
          {.at = this->lastDown, .ack = base::make<DeliveryAck>({.n = c->n, .applies = (env->window + 1) * ctx->windowTicks, .seq = env->seq})}));
    }
    sim::step(ctx, world);
    if (ticked) (*ticked)();
    if (base::mod(world->tick, ctx->windowTicks) == 0) {
      const auto wireViewResult = protocol::wireView(sim::buildPlayerView(ctx, world, 0));
      const auto snapshot = wireViewResult->snapshot;
      const auto events = wireViewResult->events;
      this->lastDown = this->delay((world->tick * 1000) / 30, this->lastDown);
      this->inbox.push(base::make<Delivery>({.at = this->lastDown, .view = protocol::toPlayerView(snapshot, events)}));
    }
  }
  this->inbox.sort([](base::Ref<Delivery> x, base::Ref<Delivery> y) { return x->at - y->at; });
  const base::Array<base::Ref<Delivery>> due;
  while (this->inbox.length() > 0 && this->inbox[0]->at <= ms) due.push(*this->inbox.shift());
  return due;
}

}  // namespace cl::client
