// The client's prediction and interpolation against the real rules core, with simulated time and latency:
// a 60 Hz client, a 30 Hz server with 3-tick windows, 25 ms one way. No browser needed: predictor and timeline
// take their clocks as arguments.
#include "base/inexact.h"
#include "base/test.h"
#include "client/game/nav.h"
#include "client/game/predict.h"
#include "client/game/timeline.h"
#include "league/content.h"
#include "protocol/snapshot.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/systems/step.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::client {
namespace {

struct ServerResult {
  double x;
  double y;
};
CL_FIELDS(ServerResult, x, y);

class Sim {
 public:
  virtual ~Sim() = default;
  virtual void run(double untilMs, base::Opt<base::Fn<void(double)>> onFrame = base::none) = 0;
  virtual void click(double ms, double x, double y) = 0;
  base::Ref<Predictor> predictor;
  base::Ref<Timeline> timeline;
  virtual base::Ref<ServerResult> server() = 0;
  /** The server takes the Operative to a place and ends its order, as the Uplink's arrival does. */
  virtual void relocate(double x, double y) = 0;
  double firstMoveFrameMs;
};

static base::Ref<Sim> setup(double latencyMs);

struct InboxAck {
  double n;
  double applies;
  double seq;
};
CL_FIELDS(InboxAck, n, applies, seq);

struct Inbox {
  double at;
  base::Opt<base::Ref<sim::PlayerView>> view = base::none;
  base::Opt<base::Ref<InboxAck>> ack = base::none;
};
CL_FIELDS(Inbox, at, view, ack);

struct ToServer {
  double at;
  double n;
  double x;
  double y;
};
CL_FIELDS(ToServer, at, n, x, y);

class SetupObject : public Sim {
 public:
  explicit SetupObject(double latencyMs) : latencyMs(latencyMs) {
    const auto content = league::loadContent("backstreet", "1v1");
    ctx = sim::createContext(content->map, content->balance, content->mode);
    world = sim::createWorld(ctx, 1);
    const auto nav = base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A);
    predictor = base::create<Predictor>(nav);
    timeline = base::create<Timeline>(30, ctx->windowTicks);
    firstMoveFrameMs = -1;
  }

  base::Ref<ServerResult> server() override;
  void relocate(double x, double y) override;
  void click(double ms, double x, double y) override;
  void run(double untilMs, base::Opt<base::Fn<void(double)>> onFrame) override;

 private:
  double latencyMs;
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  base::Array<base::Ref<Inbox>> inbox;
  base::Array<base::Ref<ToServer>> toServer;
  double serverMs = 0;
  double clickedAt = -1;
  double nextN = 0;
  double clickX = 0;
  double clickY = 0;
};

base::Ref<ServerResult> SetupObject::server() {
  const auto e = world->byId.get(world->players[0]->entityId);
  return base::make<ServerResult>({.x = e ? e->x : 0, .y = e ? e->y : 0});
}

void SetupObject::relocate(double x, double y) {
  const auto e = world->byId.get(world->players[0]->entityId);
  if (!e) return;
  e->x = e->prevX = x;
  e->y = e->prevY = y;
  e->path = {};
  e->pathIdx = 0;
  e->order = 0;
}

void SetupObject::click(double ms, double x, double y) {
  clickedAt = ms;
  clickX = x;
  clickY = y;
}

void SetupObject::run(double untilMs, base::Opt<base::Fn<void(double)>> onFrame) {
  for (double ms = serverMs; ms <= untilMs; ms += 1000.0 / 60) {
    // Server: ticks up to this moment, commands that have arrived, a view at every window boundary.
    while (world->tick < base::floor((ms * 30) / 1000)) {
      for (double i = toServer.length() - 1; i >= 0; i--) {
        const auto c = toServer[i];
        if (c->at > (world->tick * 1000) / 30) continue;
        toServer.splice(i, 1);
        const auto env = sim::submitCommand(ctx, world, 0, base::JsonObject{{"type", "move"}, {"x", c->x}, {"y", c->y}});
        if (env) {
          inbox.push(base::make<Inbox>({.at = (world->tick * 1000) / 30 + latencyMs,
                                        .ack = base::make<InboxAck>({.n = c->n, .applies = (env->window + 1) * ctx->windowTicks, .seq = env->seq})}));
        }
      }
      sim::step(ctx, world);
      if (base::mod(world->tick, ctx->windowTicks) == 0) {
        const auto wireViewResult = protocol::wireView(sim::buildPlayerView(ctx, world, 0));
        const auto snapshot = wireViewResult->snapshot;
        const auto events = wireViewResult->events;
        const auto view = snapshot.clone();
        view.set("events", base::toJson(events));
        inbox.push(base::make<Inbox>({.at = (world->tick * 1000) / 30 + latencyMs, .view = base::castJson<base::Ref<sim::PlayerView>>(view)}));
      }
    }
    // Client frame: deliveries, the click, prediction.
    inbox.sort([](base::Ref<Inbox> a, base::Ref<Inbox> b) { return a->at - b->at; });
    while (inbox.length() > 0 && inbox[0]->at <= ms) {
      const auto m = *inbox.shift();
      if (m->view) {
        timeline->push(*m->view, m->at);
        predictor->onView(*m->view);
      }
      if (m->ack) predictor->ack(m->ack->n, m->ack->applies, m->ack->seq);
    }
    const auto before = base::make<ServerResult>({.x = predictor->visualX(), .y = predictor->visualY()});
    if (clickedAt >= 0 && ms >= clickedAt) {
      const double n = nextN++;
      predictor->issueMove(n, clickX, clickY, timeline->now(ms));
      toServer.push(base::make<ToServer>({.at = ms + latencyMs, .n = n, .x = clickX, .y = clickY}));
      clickedAt = -1;
      predictor->update(timeline->now(ms), 1000.0 / 60, [](double) { return base::none; });
      if (base::inexact::hypot(predictor->visualX() - before->x, predictor->visualY() - before->y) > 0 && firstMoveFrameMs < 0) {
        firstMoveFrameMs = ms;
      }
    } else {
      predictor->update(timeline->now(ms), 1000.0 / 60, [](double) { return base::none; });
    }
    if (onFrame.has()) (*onFrame)(ms);
    serverMs = ms + 1000.0 / 60;
  }
}

static base::Ref<Sim> setup(double latencyMs) {
  return base::create<SetupObject>(latencyMs);
}

}  // namespace

CL_TEST("prediction: the own Operative moves in the frame of the click and ends where the server does") {
  const auto sim = setup(25);
  sim->run(1000);
  const auto start = sim->server();
  const auto goal = base::make<ServerResult>({.x = start->x + 12, .y = start->y});
  sim->click(1003, goal->x, goal->y);
  double gapDuringMove = 0;
  sim->run(1100, [&](double ms) {
    if (ms > 1003) {
      gapDuringMove = base::max(gapDuringMove, base::inexact::hypot(sim->predictor->x - sim->server()->x, sim->predictor->y - sim->server()->y));
    }
  });
  test::ok(sim->firstMoveFrameMs >= 1003 && sim->firstMoveFrameMs < 1003 + 17, "moves in the first frame after the click");
  sim->run(5000);
  const auto end = sim->server();
  test::ok(base::inexact::hypot(end->x - goal->x, end->y - goal->y) < 0.05, "the server arrived");
  test::ok(base::inexact::hypot(sim->predictor->visualX() - end->x, sim->predictor->visualY() - end->y) < 0.02,
           "prediction and server agree at rest");
  // The bound is a fiftieth of a second of walking: 0.1 m at the regulation 5 m/s, twice that inside the own
  // base, where the sortie doubles the speed (balance round 3).
  const double band = 0.02 * sim->predictor->speed * 30;
  test::ok(sim->predictor->stats->largest < band,
           base::cat("no rubber band on a free route (largest correction ", base::toFixed(sim->predictor->stats->largest, 3), " m, bound ",
                     base::toFixed(band, 2), ")"));
  // The lead: while walking, the prediction is ahead of the server by about the time the command waited, never more
  // than one window plus the round trip at 5 m/s.
  test::ok(gapDuringMove < (100 + 50 + 34) * 0.005 + 0.1, base::cat("lead stays small (", base::toFixed(gapDuringMove, 2), " m)"));
}

CL_TEST("prediction: a teleport in the middle of a walk ends the walk, the drawn Operative stands where the server put it") {
  // A jump of about four metres is still eased by the correction; one of about ten is shown as a jump.
  for (const auto& walkedMs : base::Array<double>{800, 2000}) {
    const auto sim = setup(25);
    sim->run(1000);
    const auto home = sim->server();
    // Far enough to be still walking after two seconds at the sortie's double speed out of the base.
    sim->click(1003, home->x + 28, home->y);
    sim->run(1000 + walkedMs);
    test::ok(sim->predictor->moving, "walking when the teleport comes");
    sim->relocate(home->x, home->y);
    // Once the view with the jump is in and eased, nothing moves: no walking back along the old route between views.
    double drift = 0;
    sim->run(1000 + walkedMs + 2000, [&](double ms) {
      if (ms > 1000 + walkedMs + 600) {
        drift = base::max(drift, base::inexact::hypot(sim->predictor->visualX() - home->x, sim->predictor->visualY() - home->y));
      }
    });
    test::ok(drift < 0.05, base::cat("after ", walkedMs, " ms of walking: stands at the arrival point (drifted ", base::toFixed(drift, 2), " m)"));
    test::equal(sim->predictor->moving, false);
    test::equal(sim->predictor->mode, PredictorMode::idle);
  }
}

CL_TEST("prediction: spam clicks converge without large corrections") {
  const auto sim = setup(40);
  sim->run(800);
  const auto s = sim->server();
  const base::Array<base::Array<double>> pts = {{6, 3}, {-4, 5}, {8, -2}, {2, 6}, {-6, -3}, {10, 0}};
  double t = 810;
  for (const auto& pt : pts) {
    const double dx = pt[0];
    const double dy = pt[1];
    sim->click(t, s->x + dx, s->y + dy);
    sim->run(t + 90);
    t += 95;
  }
  sim->run(6000);
  const auto end = sim->server();
  test::ok(base::inexact::hypot(sim->predictor->visualX() - end->x, sim->predictor->visualY() - end->y) < 0.02);
  test::ok(sim->predictor->stats->largest < 0.6, base::cat("largest correction ", base::toFixed(sim->predictor->stats->largest, 3), " m"));
}

CL_TEST("interpolation: other units are drawn between two views, more than one and at most 1.5 windows back") {
  const auto sim = setup(25);
  double checked = 0;
  sim->run(20000, [&](double ms) {
    if (ms < 15000) return;
    const auto tl = sim->timeline;
    const double rt = tl->renderTick(ms);
    const auto ip = tl->at(rt);
    if (!ip || !ip->b) return;
    test::ok(ip->a->tick <= rt + 1e-9 && rt <= ip->b->tick + 1e-9, "render time lies between the two views");
    test::equal(rt, tl->now(ms) - tl->delay(ms));
    test::ok(tl->delay(ms) > tl->windowTicks && tl->delay(ms) < 1.5 * tl->windowTicks);
    for (const auto& s : interpolate(*ip)) {
      const auto b = ip->b->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == s->e->id; });
      const auto a = ip->a->entities.find([&](base::Ref<sim::EntityView> e) { return e->id == s->e->id; });
      if (a && b) {
        test::ok(base::min(a->x, b->x) - 1e-9 <= s->x && s->x <= base::max(a->x, b->x) + 1e-9);
        checked++;
      }
    }
  });
  test::ok(checked > 100);
}

CL_TEST("a target's meter changes at contact even when the snapshot midpoint comes later") {
  const auto sim = setup(25);
  sim->run(800);
  const auto view = *sim->timeline->latest();
  const auto target = *view->entities.find([](base::Ref<sim::EntityView> e) { return e->kind == sim::EntityViewKind::operative; });
  const auto a = base::make<sim::PlayerView>(*view);
  a->tick = 10;
  a->entities = {target};
  const auto b = base::make<sim::PlayerView>(*a);
  b->tick = 13;
  b->entities = {base::make<sim::EntityView>(*target)};
  b->entities[0]->integrity = target->integrity - 50;
  b->events = {base::make<sim::ViewEventDamage>({.tick = 11,
                                                 .target = target->id,
                                                 .attacker = base::none,
                                                 .amount = 50,
                                                 .damageType = sim::DamageType::kinetic,
                                                 .sourceKind = sim::SourceKind::structure})};
  test::equal(interpolate(base::make<Interpolated>({.a = a, .b = b, .f = 0.3}))[0]->e->integrity, target->integrity);
  test::equal(interpolate(base::make<Interpolated>({.a = a, .b = b, .f = 1.0 / 3}))[0]->e->integrity, target->integrity - 50);
}

CL_TEST("timeline: the start's view comes before the clock; the countdown puts tick 0 on its end, and nothing reads below 0") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode);
  const auto world = sim::createWorld(ctx, 1);
  const auto tl = base::create<Timeline>(30, ctx->windowTicks);
  tl->push(sim::buildPlayerView(ctx, world, 0), 1000);
  test::equal(tl->now(11'000), 300, "while the match loads, the estimate runs on from the start's view");
  tl->anchor(0, 14'000);
  test::equal(tl->now(12'000), 0, "in the countdown the clock stands at 0");
  test::equal(tl->now(14'000), 0);
  test::equal(tl->now(15'000), 30);
  for (double i = 0; i < ctx->windowTicks; i++) sim::step(ctx, world);
  tl->push(sim::buildPlayerView(ctx, world, 0), 14'120);
  const double now = tl->now(14'120);
  test::ok(now > 3 && now < 4, base::cat("the first window's view keeps the anchored clock (", base::toFixed(now, 2), ")"));
}

CL_TEST("prediction: consecutive post-teleport views in one slow frame never overshoot or double-apply the jump") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode);
  const auto world = sim::createWorld(ctx, 1);
  const auto nav = base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A);
  const auto predictor = base::create<Predictor>(nav);

  const auto e = world->byId.get(world->players[0]->entityId);
  test::ok(e != base::none);
  const double startX = (*e)->x;
  const double startY = (*e)->y;

  // Initial view at lane position, then update() records history at tick 30.
  (*e)->x = (*e)->prevX = 62.76;
  (*e)->y = (*e)->prevY = 31.63;
  world->tick = 30;
  predictor->onView(sim::buildPlayerView(ctx, world, 0));
  predictor->update(30, 16.6, [](double) { return base::none; });
  test::ok(base::inexact::hypot(predictor->visualX() - 62.76, predictor->visualY() - 31.63) < 1e-6);

  // Server teleports Operative back to base pad and sends two views before the client's next slow frame calls update().
  (*e)->x = (*e)->prevX = startX;
  (*e)->y = (*e)->prevY = startY;
  world->tick = 33;
  predictor->onView(sim::buildPlayerView(ctx, world, 0));
  world->tick = 36;
  predictor->onView(sim::buildPlayerView(ctx, world, 0));
  test::ok(base::inexact::hypot(predictor->visualX() - startX, predictor->visualY() - startY) < 1e-6,
           base::cat("must stay at base (", predictor->visualX(), ", ", predictor->visualY(), ") without overshooting"));
  predictor->update(36, 100.0, [](double) { return base::none; });
  world->tick = 39;
  predictor->onView(sim::buildPlayerView(ctx, world, 0));
  test::ok(base::inexact::hypot(predictor->visualX() - startX, predictor->visualY() - startY) < 1e-6);
}

}  // namespace cl::client
