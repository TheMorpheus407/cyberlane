// A 1v1 match on the real rules core seen by the client's order handling over a slow connection: each way `lagMs`
// (150 ms unless given) plus up to as much jitter, in order (one connection), a view per command window. Used by the
// latency tests.
#pragma once

#include "base/base.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/types.h"
#include "sim/view/types.h"

namespace cl::client {

inline constexpr double FRAME = 1000.0 / 60;

struct DeliveryAck {
  double n;
  double applies;
  double seq;
};
CL_FIELDS(DeliveryAck, n, applies, seq);

struct Delivery {
  double at;
  base::Opt<base::Ref<sim::PlayerView>> view = base::none;
  base::Opt<base::Ref<DeliveryAck>> ack = base::none;
};
CL_FIELDS(Delivery, at, view, ack);

struct LagLinkMid {
  double x;
  double y;
};
CL_FIELDS(LagLinkMid, x, y);

struct LagLinkToServer {
  double at;
  double n;
  sim::Command cmd;
};
CL_FIELDS(LagLinkToServer, at, n, cmd);

struct AtResult {
  double x;
  double y;
};
CL_FIELDS(AtResult, x, y);

class LagLink {
 public:
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  base::Ref<sim::Entity> me;
  base::Ref<sim::Entity> foe;
  /** The lane's middle and its direction: the tests place the fight along it. */
  base::Ref<LagLinkMid> mid;
  double ux;
  double uy;

 private:
  double seed = 7;
  double lastDown = 0;
  double lastUp = 0;
  double nextN = 0;
  base::Array<base::Ref<Delivery>> inbox;
  base::Array<base::Ref<LagLinkToServer>> toServer;
  double lagMs;

 public:
  /**
   * `guard`: whether Operatives without an order stand guard as shipped (sim, systems/orders.ts). A script in which
   * an Operative is only a target, or stands until its opening, switches it off.
   */
  explicit LagLink(double lagMs = 150, bool guard = true);

  /** The point `along` metres from the lane's middle, along the lane. */
  base::Ref<AtResult> at(double along);

  void put(base::Ref<sim::Entity> e, double along);

 private:
  double delay(double now, double last);

 public:
  /** Sends a command of the own seat at client time `ms`; returns its number. */
  double send(double ms, sim::Command cmd);

  /**
   * Runs the server up to client time `ms` (commands arriving, ticks, a view per window) and returns the messages
   * that have reached the client by then. `submitted` sees every own command the server accepted, `ticked` runs
   * after every tick.
   */
  base::Array<base::Ref<Delivery>> advance(double ms, base::Opt<base::Fn<void()>> ticked = base::none,
                                           base::Opt<base::Fn<void(sim::Command cmd, base::Ref<sim::CommandEnvelope> env)>> submitted = base::none);
};

}  // namespace cl::client
