// The prediction of the own casts (src/game/castPredict.ts) against the real rules core, with simulated time and
// latency as in prediction.test.ts: a 60 Hz client, a 30 Hz server with its command windows, 25 ms one way. The
// prediction draws in the present what the core creates one lead later; it is taken back when the core refuses
// the cast, when no confirmation comes, or when the wind-up is interrupted. Also the action gate (actionGate.ts),
// which keeps a quick action from replacing a cast in the same window.
#include "client/game/castPredict.h"
#include "base/inexact.h"
#include "base/test.h"
#include "bots/builds.h"
#include "client/game/actionGate.h"
#include "client/game/holoShape.h"
#include "client/game/nav.h"
#include "client/game/predict.h"
#include "client/game/timeline.h"
#include "client/programs/model.h"
#include "league/content.h"
#include "protocol/snapshot.h"
#include "sim/context.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/systems/step.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "sim/world/world.h"

namespace cl::client {
namespace {
static base::Ref<sim::ProgramDef> botProgram(std::string id) {
  for (const auto& b : bots::BUILDS().values()) {
    for (const auto& s : b->opening) {
      if (const auto p = s.tryAs<bots::StepProgram>(); p && p->program->id == id) return p->program;
      if (const auto p = s.tryAs<bots::StepReplace>(); p && p->program->id == id) return p->program;
    }
  }
  throw base::Error(base::cat("no ", id));
}

struct DrawnShapes {
  HoloShape shape;
  base::Ref<HoloStyle> style;
};
CL_FIELDS(DrawnShapes, shape, style);

struct Drawn {
  double ms;
  double est;
  base::Array<base::Ref<DrawnShapes>> shapes;
};
CL_FIELDS(Drawn, ms, est, shapes);

struct ServerAtResult {
  double x;
  double y;
};
CL_FIELDS(ServerAtResult, x, y);

struct HarnessServerZones {
  std::string kind;
  double x;
  double y;
};
CL_FIELDS(HarnessServerZones, kind, x, y);

struct SetupO {
  base::Opt<double> latencyMs = base::none;
  base::Opt<std::string> mode = base::none;
  base::Opt<std::string> map = base::none;
  base::Opt<bool> charges = base::none;
};
CL_FIELDS(SetupO, latencyMs, mode, map, charges);

struct InboxAck {
  double n;
  double applies;
  double w;
  double seq;
};
CL_FIELDS(InboxAck, n, applies, w, seq);

struct Inbox {
  double at;
  base::Opt<base::Ref<sim::PlayerView>> view;
  base::Opt<base::Ref<InboxAck>> ack;
};
CL_FIELDS(Inbox, at, view, ack);

struct ToServer {
  double at;
  double n;
  double x;
  double y;
};
CL_FIELDS(ToServer, at, n, x, y);

struct Pending {
  double ms;
  double ax;
  double ay;
  bool deliver;
};
CL_FIELDS(Pending, ms, ax, ay, deliver);

struct Bolts {
  double x;
  double opacity;
};
CL_FIELDS(Bolts, x, opacity);

struct Blocked {
  double x;
  double y;
  double wall;
};
CL_FIELDS(Blocked, x, y, wall);

class Harness {
 public:
  base::Ref<CastPredictor> pred;
  base::Ref<Timeline> timeline;
  base::Ref<ProgramInfo> info;
  double windowTicks;
  base::Ref<sim::Entity> self() { return *sim::getEntity(world, world->players[0]->entityId); }
  /** Positions of the server's own Program objects by tick (shots and zones). */
  base::Map<double, base::Ref<ServerAtResult>> serverShots;
  base::Map<double, base::Array<base::Ref<HarnessServerZones>>> serverZones;
  base::Array<base::Ref<Drawn>> frames;
  /** Releases the Program at `ms` towards (ax, ay); `deliver` false drops the command on the way. */
  void release(double ms, double ax, double ay, bool deliver = true) { pending = base::make<Pending>({ms, ax, ay, deliver}); }
  void run(double untilMs);
  /** Command number of the last release and the tick the server applies it (from the acknowledgement). */
  double n = -1;
  base::Null<double> applies = base::none;
  /** Handles (the client's aliases) of the own shots and zones the views carried. */
  base::Set<double> handles;
  base::Array<sim::ViewEvent> events;

  Harness(base::Ref<sim::ProgramDef> def, base::Ref<SetupO> o) : latency(o->latencyMs.orElse(25)) {
    const auto content = league::loadContent(o->map.orElse("backstreet"), o->mode.orElse("1v1"));
    ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
    world = sim::createWorld(ctx, 1);
    world->players[0]->credits = 1000000;
    const auto q = sim::commitBuild(ctx, world, 0, base::toJson(base::make<sim::Build>({{}, {def}})));
    test::ok(q->ok, base::cat("build refused: ", q->reason.orElse("null")));
    if (o->charges != false) {
      for (const auto& ps : world->players[0]->programs) ps->charges = ps->prog->maxCharges;
    }
    const auto nav = base::create<Nav>(ctx->map, ctx->balance, sim::TeamName::A);
    const auto book = base::create<ProgramBook>(content->balance);
    info = *book->info(base::toJson(world->players[0]->build->programs[0]));
    timeline = base::create<Timeline>(30, ctx->windowTicks);
    pred = base::create<CastPredictor>(
        base::make<CastPredictorOptions>({30, ctx->windowTicks, [=](double a, double b, double c, double d) { return nav->lineOfSight(a, b, c, d); },
                                          ctx->map->width, ctx->map->height}));
    windowTicks = ctx->windowTicks;
  }

 private:
  double latency;
  base::Ref<sim::MatchContext> ctx;
  base::Ref<sim::World> world;
  base::Array<base::Ref<Inbox>> inbox;
  base::Array<base::Ref<ToServer>> toServer;
  base::Map<double, double> nOfSeq;
  double serverMs = 0;
  base::Null<base::Ref<Pending>> pending;
  double nextN = 1;
};

void Harness::run(double untilMs) {
  for (double ms = serverMs; ms <= untilMs; ms += 1000.0 / 60) {
    while (world->tick < base::floor(ms * 30 / 1000)) {
      for (double i = toServer.length() - 1; i >= 0; i--) {
        const auto c = toServer[i];
        if (c->at > world->tick * 1000 / 30) continue;
        toServer.splice(i, 1);
        const auto env = sim::submitCommand(ctx, world, 0, base::toJson(base::make<sim::CommandCast>({.program = info->id, .x = c->x, .y = c->y})));
        if (env)
          inbox.push(base::make<Inbox>({world->tick * 1000 / 30 + latency, base::none,
                                        base::make<InboxAck>({c->n, (env->window + 1) * ctx->windowTicks, env->window, env->seq})}));
      }
      sim::step(ctx, world);
      for (const auto& e : world->entities) {
        if (e->removed || e->srcId != self()->id) continue;
        if (e->kind == sim::EntityKind::projectile && e->subtype == "program") serverShots.set(world->tick, base::make<ServerAtResult>({e->x, e->y}));
        if (e->kind == sim::EntityKind::zone) {
          const auto list = serverZones.get(world->tick).orElse({});
          list.push(base::make<HarnessServerZones>({e->subtype, e->x, e->y}));
          serverZones.set(world->tick, list);
        }
      }
      if (base::mod(world->tick, ctx->windowTicks) == 0) {
        const auto v = protocol::wireView(sim::buildPlayerView(ctx, world, 0));
        inbox.push(base::make<Inbox>({world->tick * 1000 / 30 + latency, protocol::toPlayerView(v->snapshot, v->events), base::none}));
      }
    }
    inbox.sort([](base::Ref<Inbox> a, base::Ref<Inbox> b) { return a->at - b->at; });
    while (inbox.length() > 0 && inbox[0]->at <= ms) {
      const auto m = *inbox.shift();
      const double est = timeline->now(ms);
      if (m->ack) {
        pred->ack(m->ack->n, m->ack->applies, m->ack->w);
        nOfSeq.set(m->ack->seq, m->ack->n);
        if (m->ack->n == n) applies = m->ack->applies;
      }
      if (m->view) {
        timeline->push(*m->view, m->at);
        pred->onView(*m->view, timeline->now(ms), ms);
        for (const auto& e : m->view->entities)
          if (e->kind == sim::EntityViewKind::projectile && e->sourceId == m->view->self->id) handles.add(e->id);
        for (const auto& z : m->view->zones)
          if (z->sourceId == m->view->self->id) handles.add(z->id);
        for (const auto& ev : m->view->events) {
          events.push(ev);
          if (const auto cast = ev.tryAs<sim::ViewEventCast>(); cast && cast->caster == m->view->self->id) pred->confirm(*cast);
          if (const auto rejected = ev.tryAs<sim::ViewEventRejected>(); rejected && rejected->command == "cast") {
            const auto number = nOfSeq.get(rejected->seq);
            if (number.has()) pred->takeBack(*number, ms);
          }
          if (const auto ended = ev.tryAs<sim::ViewEventCastEnded>()) pred->castEnded(ended->program, est, ms);
        }
      }
    }
    const double est = timeline->now(ms);
    if (pending && ms >= pending->ms) {
      const auto p = *pending;
      pending = base::none;
      n = nextN++;
      applies = base::none;
      const auto s = self();
      const auto aim = base::make<CastAimInfo>({s->x, s->y, p->ax, p->ay, base::none, "A"});
      pred->begin(n, info, 0, aim, est);
      if (p->deliver) toServer.push(base::make<ToServer>({ms + latency, n, p->ax, p->ay}));
    }
    const auto s = self();
    const auto frame = base::make<Drawn>({ms, est, {}});
    pred->draw(
        est, ms, base::make<DrawSelf>({s->x, s->y, s->radius}), {}, [](double) { return base::none; }, 0xffffff,
        [&](HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece>) { frame->shapes.push(base::make<DrawnShapes>({shape, style})); });
    frames.push(frame);
    serverMs = ms + 1000.0 / 60;
  }
}

static base::Ref<Harness> setup(base::Ref<sim::ProgramDef> def, base::Ref<SetupO> o = base::make<SetupO>({})) {
  return base::create<Harness>(def, o);
}

/** Server position of the shot at a fractional tick, between the ticks around it. */
static base::Null<base::Ref<ServerAtResult>> serverAt(base::Ref<Harness> h, double t) {
  const auto a = h->serverShots.get(base::floor(t));
  const auto b = h->serverShots.get(base::floor(t) + 1);
  if (!a || !b) return base::none;
  const double f = t - base::floor(t);
  return base::make<ServerAtResult>({a->x + (b->x - a->x) * f, a->y + (b->y - a->y) * f});
}
}  // namespace

CL_TEST("cast prediction: a skillshot's wind-up shows in the frame of the release and its shot flies where the server's will, one lead earlier") {
  const auto h = setup(botProgram("needle"));
  h->run(1000);
  const auto s = h->self();
  h->release(1003, s->x + 10, s->y);
  h->run(2600);
  const auto release = *h->frames.find([&](base::Ref<Drawn> f) { return f->ms >= 1003; });
  test::ok(release->shapes.some([](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeLine>() && x->style->progress.has(); }),
           "the wind-up line is drawn in the first frame after the release");
  test::ok(h->applies.has(), "acknowledged");
  const double lead = *h->applies - release->est;
  test::ok(lead > 0 && lead <= h->windowTicks + 2, base::cat("the prediction leads by the wait for the window (", base::toFixed(lead, 2), " ticks)"));
  // The shot leaves when the wind-up ends: 0.1 s = 3 ticks after the release, in the prediction's time, plus the
  // tick in which the core creates it (it moves from the next tick on).
  const auto firstBolt =
      *h->frames.find([&](base::Ref<Drawn> f) { return f->shapes.some([&](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeBolt>(); }); });
  test::ok(firstBolt->est - release->est >= 4 - 0.01 && firstBolt->est - release->est < 4 + 0.6,
           base::cat("the shot leaves after the wind-up (", base::toFixed(firstBolt->est - release->est, 2), " ticks)"));
  // Each drawn bolt against the server's shot one lead later.
  double compared = 0;
  double largest = 0;
  for (const auto& f : h->frames) {
    const auto bolt = f->shapes.find([](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeBolt>(); });
    if (!bolt || !bolt->shape.is<HoloShapeBolt>() || bolt->style->opacity.orElse(1) < 0.99) continue;
    const auto srv = serverAt(h, f->est + lead);
    if (!srv) continue;
    const auto shape = bolt->shape.as<HoloShapeBolt>();
    largest = base::max(largest, base::inexact::hypot(shape->x - srv->x, shape->y - srv->y));
    compared++;
  }
  test::ok(compared >= 10, base::cat(compared, " frames compared"));
  test::ok(largest < 0.1, base::cat("the predicted shot stays within ", base::toFixed(largest, 2), " m of the server's (one lead later)"));
  test::equal(h->pred->stats->confirmed, 1);
  test::equal(h->pred->stats->takenBack, 0);
  test::ok(h->pred->stats->corrected >= 1, "moved onto the server's shot once it was in a view");
  test::ok(h->handles.values().toArray().some([&](double id) { return h->pred->covers(id); }), "the server's own shot is not drawn a second time");
  // Nothing of it is left once the shot has flown its range.
  test::equal(h->frames[h->frames.length() - 1]->shapes.length(), 0);
}

CL_TEST("cast prediction: a delayed ground circle shows its telegraph at once, at the point and with the landing time of the server's") {
  const auto h = setup(botProgram("mire"));
  h->run(1000);
  const auto s = h->self();
  // Aimed 20 m away: the core pulls the centre in to the 11 m cast range, and so does the prediction.
  h->release(1010, s->x + 20, s->y);
  h->run(5500);
  const auto release = *h->frames.find([&](base::Ref<Drawn> f) { return f->ms >= 1010; });
  const double lead = *h->applies - release->est;
  const auto tele = release->shapes.find([](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeCircle>() && x->style->progress.has(); });
  test::ok(tele && tele->shape.is<HoloShapeCircle>(), "the telegraph is drawn in the frame of the release (no wind-up)");
  base::Null<base::Ref<HarnessServerZones>> serverTele;
  double serverLanded = -1;
  base::Null<base::Ref<HarnessServerZones>> serverZone;
  const auto entries = h->serverZones.entries().toArray();
  entries.sort([](const auto& a, const auto& b) { return a.first - b.first; });
  for (const auto& [tick, zones] : entries) {
    const auto t = zones.find([](base::Ref<HarnessServerZones> z) { return z->kind == "telegraph"; });
    if (t) {
      if (!serverTele) serverTele = *t;
      serverLanded = tick + 1;
    }
    if (!serverZone) serverZone = zones.find([](base::Ref<HarnessServerZones> z) { return z->kind == "zone"; });
  }
  test::ok(serverTele && serverZone, "the server had a telegraph and then a zone");
  test::ok(base::inexact::hypot(tele->shape.as<HoloShapeCircle>()->x - serverTele->x, tele->shape.as<HoloShapeCircle>()->y - serverTele->y) < 0.05,
           "same centre as the server's (pulled in to the range)");
  const auto lastTele = *h->frames.slice().reverse().find([&](base::Ref<Drawn> f) {
    return f->shapes.some([&](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeCircle>() && x->style->progress.has(); });
  });
  test::ok(base::abs(lastTele->est + lead - serverLanded) < 1.6,
           base::cat("lands with the server's, one lead earlier (", base::toFixed(lastTele->est + lead - serverLanded, 2), " ticks)"));
  const auto zoneFrame = h->frames.find([&](base::Ref<Drawn> f) {
    return f->est > lastTele->est &&
           f->shapes.some([&](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeCircle>() && !x->style->progress.has(); });
  });
  test::ok(zoneFrame, "then the zone the circle leaves behind");
  const auto zone = zoneFrame->shapes.find([](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeCircle>() && !x->style->progress.has(); });
  test::ok(zone && zone->shape.is<HoloShapeCircle>() &&
           base::inexact::hypot(zone->shape.as<HoloShapeCircle>()->x - serverZone->x, zone->shape.as<HoloShapeCircle>()->y - serverZone->y) < 0.05);
  test::ok(h->pred->stats->corrected >= 2, "telegraph and zone of the server were both claimed by the prediction");
  test::ok(h->handles.values().toArray().some([&](double id) { return h->pred->covers(id); }), "and are not drawn a second time");
}

CL_TEST("cast prediction: a cast the core refuses is taken back (refused style, then gone)") {
  const auto h = setup(botProgram("needle"), base::make<SetupO>({.charges = false}));
  h->run(1000);
  const auto s = h->self();
  h->release(1003, s->x + 10, s->y);
  h->run(1700);
  test::ok(h->events.some([](sim::ViewEvent e) {
    const auto rejected = e.tryAs<sim::ViewEventRejected>();
    return rejected && rejected->reason == "noCharge";
  }),
           "the core refused it (no charge)");
  test::equal(h->pred->stats->takenBack, 1);
  test::equal(h->pred->stats->confirmed, 0);
  const auto refusedAt =
      h->frames.find([&](base::Ref<Drawn> f) { return f->shapes.some([&](base::Ref<DrawnShapes> x) { return x->style->invalid == true; }); });
  test::ok(refusedAt, "drawn in the refused style once taken back");
  const auto later = h->frames.filter([&](base::Ref<Drawn> f) { return f->ms > refusedAt->ms + 260; });
  test::ok(later.length() > 0 && later.every([](base::Ref<Drawn> f) { return f->shapes.length() == 0; }), "and gone after the fade");
  test::ok(!h->frames.some([&](base::Ref<Drawn> f) {
    return f->shapes.some(
        [&](base::Ref<DrawnShapes> x) { return x->shape.is<HoloShapeBolt>() && x->style->invalid != true && f->ms > refusedAt->ms; });
  }),
           "no shot flies on after it");
}

CL_TEST("cast prediction: without the server's confirmation the prediction is taken back after two windows and 9 ticks") {
  const auto h = setup(botProgram("needle"));
  h->run(1000);
  const auto s = h->self();
  h->release(1003, s->x + 10, s->y, false);
  h->run(2200);
  test::equal(h->pred->stats->takenBack, 1);
  const auto release = *h->frames.find([&](base::Ref<Drawn> f) { return f->ms >= 1003; });
  const auto firstRefused =
      *h->frames.find([&](base::Ref<Drawn> f) { return f->shapes.some([&](base::Ref<DrawnShapes> x) { return x->style->invalid == true; }); });
  const double waited = firstRefused->est - release->est;
  const double limit = 2 * h->windowTicks + CONFIRM_SLACK_TICKS;
  // Views come once per window: the timeout is noticed at the first view after the limit.
  test::ok(waited > limit && waited <= limit + h->windowTicks + 1,
           base::cat("taken back after ", base::toFixed(waited, 1), " ticks (limit ", limit, ")"));
}

CL_TEST("cast prediction: an interrupted wind-up takes back what was not created yet; an own order ends a channel") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto book = base::create<ProgramBook>(content->balance);
  const auto nav = base::create<Nav>(content->map, content->balance, sim::TeamName::A);
  const auto pred = base::create<CastPredictor>(base::make<CastPredictorOptions>(
      {30, 3, [=](double a, double b, double c, double d) { return nav->lineOfSight(a, b, c, d); }, content->map->width, content->map->height}));
  const auto lance = *book->info(base::toJson(botProgram("lance")));
  const auto aim = base::make<CastAimInfo>({20, 41, 30, 41, base::none, "A"});
  pred->begin(1, lance, 0, aim, 100);
  test::equal(pred->busyUntil(), 106, "0.2 s of wind-up hold the Operative");
  test::equal(pred->serverBusyUntil(), 109, "on the server the wind-up starts a window later (until acknowledged)");
  pred->ack(1, 105, 34);
  test::equal(pred->serverBusyUntil(), 111, "a further cast must reach the core after the server's wind-up");
  pred->castEnded("lance", 102, 0);
  test::equal(pred->stats->takenBack, 1, "nothing was out yet: the whole cast is taken back");
  // A channel (the Uplink): four seconds of standing still, ended by an own move.
  const auto uplink = *book->info(base::toJson(bots::UPLINK()));
  pred->begin(2, uplink, 0, aim, 200);
  test::equal(pred->busyUntil(), 320);
  pred->ownerActed(230);
  test::equal(pred->busyUntil(), 230, "the channel ends where the owner acted");
}

CL_TEST("cast prediction: a shot that stops at the first unit waits where it meets one and flies on once the server's shot passed it") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto book = base::create<ProgramBook>(content->balance);
  const auto nav = base::create<Nav>(content->map, content->balance, sim::TeamName::A);
  const auto pred = base::create<CastPredictor>(
      base::make<CastPredictorOptions>({30, 3, [](double, double, double, double) { return true; }, content->map->width, content->map->height}));
  const auto needle = *book->info(base::toJson(botProgram("needle")));
  (void)nav;
  const auto aim = base::make<CastAimInfo>({20, 41, 30, 41, base::none, "A"});
  const auto c = pred->begin(7, needle, 0, aim, 100);
  pred->ack(7, 103, 33);
  const base::Array<base::Ref<DrawnUnit>> units = {base::make<DrawnUnit>({50, 26, 41.3, 0.4, "B", "drone"})};
  const auto self = base::make<DrawSelf>({20, 41, 0.5});
  const base::Array<base::Ref<Bolts>> bolts;
  const auto draw = [&](double est, double ms) {
    pred->draw(
        est, ms, self, units, [](double) { return base::none; }, 0xffffff,
        [&](HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece>) {
          if (const auto bolt = shape.tryAs<HoloShapeBolt>()) bolts.push(base::make<Bolts>({bolt->x, style->opacity.orElse(1)}));
        });
  };
  for (double k = 0; k <= 20; k++) draw(103 + k * 0.5, 1000 + k * 16.7);
  const auto held = c->pieces[0].tryAs<ShotPiece>();
  test::ok(held && held->held.has(), "it waits at the Drone");
  // Entry into the Drone: centre 6 m along, 0.3 m across, reach 0.6 + 0.4 m.
  test::ok(held && base::abs(*held->held - (6 - base::sqrt(1 - 0.09))) < 1e-6);
  test::ok(base::max(bolts.map([](base::Ref<Bolts> b) { return b->x; })) <= 20 + *held->held + 1e-6, "never drawn past the Drone");
  // The server's shot shows up beyond the Drone: the prediction flies on.
  const auto view = [&](double tick, double rangeLeft, double x) {
    const auto v = base::create<sim::PlayerView>();
    v->tick = tick;
    v->self = base::create<sim::SelfView>();
    v->self->id = 1;
    v->self->alive = true;
    v->zones = {};
    const auto e = base::create<sim::EntityView>();
    e->id = 900;
    e->kind = sim::EntityViewKind::projectile;
    e->subtype = "program";
    e->team = sim::ViewTeam::A;
    e->x = x;
    e->y = 41;
    e->vx = 26;
    e->vy = 0;
    e->rangeLeft = rangeLeft;
    e->sourceId = 1;
    e->program = "needle";
    e->radius = 0.6;
    v->entities = {e};
    return v;
  };
  pred->onView(view(111, 13 - 4, 24), 114, 1200);
  pred->onView(view(114, 13 - 7.5, 27.5), 117, 1300);
  test::ok(held && !held->held.has() && held->passed.includes(50), "flies on past the Drone it missed");
  test::equal(pred->stats->resumed, 1);
  bolts.setLength(0);
  draw(118, 1316);
  test::ok(bolts.length() == 1 && bolts[0]->x > 26 && bolts[0]->opacity > 0.9, "drawn again beyond the Drone");
}

CL_TEST("cast prediction: the plan of a cast follows the core's geometry (walls, pulled-in circles, delays)") {
  const auto content = league::loadContent("district", "4v4");
  const auto book = base::create<ProgramBook>(content->balance);
  const auto nav = base::create<Nav>(content->map, content->balance, sim::TeamName::A);
  const auto opts = base::make<CastPredictorOptions>(
      {30, 3, [=](double a, double b, double c, double d) { return nav->lineOfSight(a, b, c, d); }, content->map->width, content->map->height});
  const auto needle = *book->info(base::toJson(botProgram("needle")));
  // Find a spot where a wall stands within the Needle's 13 m to the east.
  base::Null<base::Ref<Blocked>> blocked;
  for (double y = 5; y < content->map->height - 5 && !blocked; y += 1.5) {
    for (double x = 5; x < content->map->width - 20 && !blocked; x += 1.5) {
      if (!nav->isOpen(x, y)) continue;
      const auto plan = planCast(needle, 0, base::make<CastAimInfo>({x, y, x + 10, y, base::none, "A"}), opts);
      const auto p = plan[0]->piece.tryAs<ShotPiece>();
      if (p && p->wall > 2 && p->wall < 10) blocked = base::make<Blocked>({x, y, p->wall});
    }
  }
  test::ok(blocked, "a wall within reach somewhere on District");
  test::ok(!nav->lineOfSight(blocked->x + blocked->wall, blocked->y, blocked->x + blocked->wall + 26.0 / 30 + 0.01, blocked->y),
           "the shot ends where the core's step-wise wall test stops it");
  const auto mire = *book->info(base::toJson(botProgram("mire")));
  const auto plan = planCast(mire, 0, base::make<CastAimInfo>({50, 50, 50, 80, base::none, "A"}), opts);
  test::deepEqual(plan.map([](base::Ref<PlanCastResult> p) {
    const auto zone = p->piece.tryAs<ZonePiece>();
    return base::Json(base::JsonObject{
        {"delay", p->delay}, {"kind", base::str(CL_GET(p->piece, kind))}, {"mode", zone ? base::Json(base::str(zone->mode)) : base::Json(nullptr)}});
  }),
                  base::Json::parse(R"([{"delay":0,"kind":"zone","mode":"telegraph"},{"delay":12,"kind":"zone","mode":"zone"}])"),
                  "telegraph now, the zone when it lands (0.4 s)");
  const auto t = plan[0]->piece.tryAs<ZonePiece>();
  test::ok(t && t->x == 50 && base::abs(t->y - 61) < 1e-9, "centre pulled in to the 11 m range");
  const auto pulse = *book->info(base::toJson(botProgram("pulse")));
  const auto nova = planCast(pulse, 0, base::make<CastAimInfo>({50, 50, 60, 50, base::none, "A"}), opts);
  test::equal(nova.length(), 1);
  test::equal(CL_GET(nova[0]->piece, kind), PieceTag::area, "an instant area flashes; its hits are the server's");
  // Effects on units (the targeted Lock) are not predicted at all.
  const auto lock = *book->info(base::toJson(botProgram("lock")));
  test::equal(planCast(lock, 0, base::make<CastAimInfo>({50, 50, 55, 50, base::make<CastAimInfoTarget>({3, 55, 50, 0.5}), "A"}), opts).length(), 0);
}

CL_TEST("prediction: the own Operative stands during its wind-up and walks on afterwards") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto nav = base::create<Nav>(content->map, content->balance, sim::TeamName::A);
  const auto p = base::create<Predictor>(nav);
  const auto view = base::create<sim::PlayerView>();
  view->tick = 0;
  view->self = base::create<sim::SelfView>();
  view->self->alive = true;
  view->self->x = 20;
  view->self->y = 41;
  view->self->moveSpeed = 5;
  view->self->attackRange = 6;
  view->self->radius = 0.5;
  p->onView(view);
  p->issueMove(1, 30, 41, 0);
  p->update(0, 16, [](double) { return base::none; });
  p->holdUntil = 6;
  for (double t = 1; t <= 6; t++) p->update(t, 33, [](double) { return base::none; });
  test::ok(base::inexact::hypot(p->x - 20, p->y - 41) < 1e-9, "no step during the six ticks of wind-up");
  p->update(9, 100, [](double) { return base::none; });
  test::ok(base::abs(base::inexact::hypot(p->x - 20, p->y - 41) - 3 * (5.0 / 30)) < 1e-6,
           "three ticks of walking after it (along the first leg of the route)");
}

CL_TEST("action gate: an action waits while an own cast has not reached its window boundary; a replaced action is reported") {
  const auto g = base::create<ActionGate>(3);
  test::equal(g->castOpen(10), false);
  g->note(1, ActionKind::cast, 10);
  test::equal(g->castOpen(10.5), true, "before the acknowledgement");
  test::deepEqual(g->ack(1, 3), base::Array<base::Ref<AckResult>>{});
  test::equal(g->castOpen(11.9), true, "acknowledged for window 3: applied at tick 12");
  test::equal(g->castOpen(12), false, "the boundary has passed");
  // An attack and a cast acknowledged for the same window: the core keeps the later one.
  g->note(2, ActionKind::attack, 20);
  g->note(3, ActionKind::cast, 20.2);
  test::deepEqual(g->ack(2, 6), base::Array<base::Ref<AckResult>>{});
  test::deepEqual(g->ack(3, 6), base::Array<base::Ref<AckResult>>{base::make<AckResult>({2, ActionKind::attack})});
  // A refused cast holds nothing back; neither does one whose acknowledgement never comes.
  g->note(4, ActionKind::cast, 30);
  g->forget(4);
  test::equal(g->castOpen(30), false);
  g->note(5, ActionKind::cast, 40);
  test::equal(g->castOpen(69), true);
  test::equal(g->castOpen(70), false);
}

CL_TEST("cast prediction: render-tick impact pacing keeps a skillshot alive until the exact damage tick") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto book = base::create<ProgramBook>(content->balance);
  const auto pred = base::create<CastPredictor>(
      base::make<CastPredictorOptions>({30, 3, [](double, double, double, double) { return true; }, content->map->width, content->map->height}));
  const auto needle = *book->info(base::toJson(botProgram("needle")));
  const auto aim = base::make<CastAimInfo>({20, 41, 30, 41, base::none, "A"});
  pred->begin(9, needle, 0, aim, 100);
  pred->ack(9, 103, 33);
  const auto self = base::make<DrawSelf>({20, 41, 0.5});
  const auto target = base::make<CastAimInfoTarget>({77, 26.5, 41, 0.5});
  const base::Array<base::Ref<DrawnUnit>> units = {base::make<DrawnUnit>({77, target->x, target->y, target->radius, "B", "operative"})};
  const auto drawAt = [&](double est, double renderTick, double ms) {
    const base::Array<base::Ref<Bolts>> bolts;
    pred->draw(
        est, ms, self, units,
        [&](double id) -> base::Null<base::Ref<DrawUnitAtResult>> {
          if (id == 77) return base::make<DrawUnitAtResult>({target->x, target->y, target->radius});
          return base::none;
        },
        0xff4f9a,
        [&](HoloShape shape, base::Ref<HoloStyle> style, base::Opt<Piece>) {
          if (const auto bolt = shape.tryAs<HoloShapeBolt>()) bolts.push(base::make<Bolts>({bolt->x, style->opacity.orElse(1)}));
        },
        renderTick);
    return bolts;
  };
  // Advance in render-paced mode before server damage arrives (renderTick trails est by 5 ticks).
  for (double k = 0; k < 8; k++) {
    const double est = 104 + k;
    const auto bolts = drawAt(est, est - 5, 1000 + k * 33.3);
    test::equal(bolts.length(), 1, base::cat("bolt stays visible before damage event at est=", est));
    test::ok(bolts[0]->opacity > 0.99, "no premature fade while approaching target");
  }
  // Server damage arrives for tick 114 while renderTick is 107; bolt glides to target and ends on renderTick=114.
  pred->scheduleHit("needle", 77, 114);
  double lastX = 0;
  for (double rt = 108; rt < 114; rt++) {
    const auto bolts = drawAt(rt + 5, rt, 1300 + (rt - 108) * 33.3);
    test::equal(bolts.length(), 1, base::cat("bolt stays visible until hitTick at renderTick=", rt));
    test::ok(bolts[0]->opacity > 0.99);
    lastX = bolts[0]->x;
  }
  test::ok(lastX > 25.0 && lastX <= 26.5, base::cat("bolt arrives at target front surface (", base::toFixed(lastX, 2), ")"));
  test::equal(drawAt(119, 114, 1500).length(), 0, "bolt terminates on the exact scheduled damage tick");
}

}  // namespace cl::client
