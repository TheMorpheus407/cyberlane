// Information over the real connection: two clients on different teams play a District match against and with
// bots. At every window boundary the test records, straight from the world, what each team sees. Every view a
// client rebuilds from its messages must contain exactly that and nothing more, and no message may carry a field
// outside the protocol.
//
// Since the M2/M3 merge the free seats are played by the Program bots, and both humans buy a Program through a
// quote and a bound commit and cast it at enemies, so that casts, shots, zones, statuses, charges and builds all
// travel. Besides the checks against the world, every rebuilt view must equal the core's own view of that seat at
// that boundary, field for field.
#include <string>
#include <tuple>
#include "base/inexact.h"
#include "base/test.h"
#include "league/host.h"
#include "protocol/snapshot.h"
#include "server/match.h"
#include "server/server.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/types.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/entity.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {
constexpr double TICK_MS = 1000.0 / 30;
namespace {
struct TruthEntity {
  double x;
  double y;
  double hp;
  std::string kind;
  /** Projectiles: the Program id the team may know (its owner is seen), else null. */
  base::Null<std::string> program;
  /** Stack names on the unit that the team may know (the stack's owner is seen or on its own team). */
  base::Set<std::string> stacks;
};
CL_FIELDS(TruthEntity, x, y, hp, kind, program, stacks);

struct Truth {
  /** Per team: handle to the true state of every non-structure, non-zone entity that team sees right now. */
  base::Array<base::Map<double, base::Ref<TruthEntity>>> sees;
  /** Per team: handles of structures the team sees right now. */
  base::Array<base::Set<double>> structures;
  /** Per team: handle of every zone the team sees, with the Program id it may know. */
  base::Array<base::Map<double, base::Null<std::string>>> zones;
  /** Per seat: the events the core filtered for that seat's team plus its private ones. */
  base::Array<base::Array<sim::ViewEvent>> events;
  /** Per watched seat: the core's own view of that seat at this boundary, in wire form. */
  base::Map<double, protocol::Snapshot> wire;
};
CL_FIELDS(Truth, sees, structures, zones, events, wire);
}  // namespace

static bool ownerSeen(base::Ref<sim::World> world, base::Ref<sim::Entity> e, double team) {
  const auto o = sim::getEntity(world, e->srcId);
  return o && !o->removed && sim::seenByTeam(*o, team);
}

static base::Ref<Truth> recordTruth(base::Ref<LiveMatch> match, base::Array<double> watched) {
  const auto world = match->world;
  const auto truth = base::make<Truth>({.sees = {{}, {}}, .structures = {{}, {}}, .zones = {{}, {}}, .events = {}, .wire = {}});
  for (const auto& team : base::Array<double>{0, 1}) {
    for (const auto& e : world->entities) {
      if (e->removed || !e->alive || !sim::seenByTeam(e, team)) continue;
      const auto alias = e->alias[team];
      if (e->kind == sim::EntityKind::structure) {
        truth->structures[team].add(alias);
        continue;
      }
      if (e->kind == sim::EntityKind::zone) {
        const auto o = e->obj;
        truth->zones[team].set(alias, o.has() && ownerSeen(world, e, team) ? base::Null<std::string>(CL_GET(*o, exec)->prog->id) : base::none);
        continue;
      }
      const base::Set<std::string> stacks;
      for (const auto& s : world->statuses) {
        if (s->targetId != e->id || s->kind != sim::StatusKind::stack) continue;
        const auto owner = sim::getEntity(world, s->exec->ownerId);
        if (s->exec->team == team || (owner && sim::seenByTeam(*owner, team))) stacks.add(base::slice(s->key, base::lastIndexOf(s->key, ":") + 1));
      }
      const base::Null<std::string> program = e->kind == sim::EntityKind::projectile && e->obj.has() && ownerSeen(world, e, team)
                                                  ? base::Null<std::string>(CL_GET(*e->obj, exec)->prog->id)
                                                  : base::none;
      truth->sees[team].set(alias, base::make<TruthEntity>({e->x, e->y, e->hp, base::str(e->kind), program, stacks}));
    }
  }
  for (double seat = 0; seat < world->players.length(); seat++) {
    const auto team = world->players[seat]->team;
    const auto evs = world->teamEvents[team].concat(world->seatEvents[seat]).sort([](sim::ViewEvent a, sim::ViewEvent b) {
      return CL_GET(a, tick) - CL_GET(b, tick);
    });
    truth->events.push(protocol::roundDeep(evs));
  }
  for (const auto& seat : watched) truth->wire.set(seat, protocol::wireView(sim::buildPlayerView(match->ctx, world, seat))->snapshot);
  return truth;
}
// Every key that may appear anywhere in a server message. Anything else is a leak or a protocol change.
static base::Set<std::string> ALLOWED_KEYS() {
  static thread_local const auto value = base::Set<std::string>::from(base::split(
      // M2
      "t v token name modes id maps teamSize windowTicks automation room code mode map state hostName isHost you seats seat team "
      "slot human connected bot lane watching lastWinner match modeId mapId tickRate balance roster key s e tick window "
      "timeSeconds winner players entities structures self kills deaths assists build augments credits lastHits alive "
      "respawnTick entityId kind subtype x y radius integrity maxIntegrity targetId sourceId inert mapId attackRange status "
      "vulnerable backOnlineTick visible add upd del type target attacker amount damageType sourceKind entity victimSeat "
      "killerSeat assistSeats structure change wave buff implemented reason seq command n w q c detail attackDamage "
      "attackCooldown attackReadyIn moveSpeed visionRange plating firewall inBase inCover canShop respawnIn order moving "
      "cost weapon fireRate mobility "
      // M3: Augments, the Program parts of builds and views, Program events
      "compute bandwidth energy programs buildPrice shield effects disabled rooted casting vx vy rangeLeft program zones "
      "maxBandwidth maxEnergy revision value ticksLeft hostile charges maxCharges fill stage stageTicksLeft on follows "
      // Balance round 3: what a field object stops (Walls, Enclosures, projectile barriers)
      "stopsMove stopsShots "
      "absorbed caster windup aim ok price errors root proc borrowed sellLockedUntil "
      // M2/M3 merge: bot style, published pricing, vision radii, own route, attack-move point, last-hit feedback
      "bots pricing vision route attackMove denied "
      // M6: the Operative (figure) of every seat, in the room and the roster
      "figure "
      // M7: whether a seat's player is known by an account, the kind of room, and (queue rooms) the tier
      "account kind ranked tier "
      // M5: buffs on Operatives and pickups, sensors, and the public state of Relay and Wrecker
      "buffs expiresIn detects objectives up owner lockedUntilTick captureRadius capturingTeam captureProgress objective ticks "
      // Full-body stats and refunds
      "regen bandwidthRegen energyRegen projectileSpeed integrityRegen refund chassis resilience "
      // Protocol v5: attack passive events and weapon-charge state
      "attackCharge extraTargets targets "
      // Protocol v6: six body stats on SelfView and BuildView.augments
      "critChance lifesteal kineticPen techPen healPower rechargeHaste critical source "
      // Concealment: own and allied Operatives concealed from the enemy (spec v3 section 7, concealment)
      "hidden "
      // Protocol v9: the start of a match, who has loaded and the countdown (loading.ts)
      "loading phase ms progress ready "
      // snapshot deltas: a patch of a list of records with ids (snapshot.ts)
      "$p",
      " "));
  return value;
}
// Published content (map, balance, mode, pricing) and Program definitions (block trees, public by rule) are checked
// by shape elsewhere; their inner keys are not listed here.
static base::Set<std::string> CONTENT_KEYS() {
  static thread_local const base::Set<std::string> value = {"map", "balance", "mode", "pricing"};
  return value;
}
static void checkKeys(base::Json value, std::string path, base::Array<std::string> out) {
  if (value.isArray()) {
    for (const auto& v : value.asArray()) checkKeys(v, path, out);
    return;
  }
  if (!value.isObject()) return;
  for (const auto& [k, v] : value.asObject().entries()) {
    // Delta lists of players and structures are [index, fields] pairs; plain arrays recurse above.

    if (!ALLOWED_KEYS().has(k)) out.push(base::cat(path, ".", k));
    if (base::endsWith(path, "match") && CONTENT_KEYS().has(k)) continue;
    if (k == "root" && base::endsWith(path, ".programs")) continue;
    checkKeys(v, base::cat(path, ".", k), out);
  }
}
static bool near(double a, double b) {
  return base::abs(a - b) <= 0.0051;
}

namespace {
struct Seen {
  double zones;
  double enemyShots;
  double enemyCasts;
  double enemyCasting;
  double statuses;
  double ownCasts;
  double enemyBuilds;
};
CL_FIELDS(Seen, zones, enemyShots, enemyCasts, enemyCasting, statuses, ownCasts, enemyBuilds);
}  // namespace
static void checkView(base::Ref<sim::PlayerView> view, double team, double seat, base::Ref<Truth> truth, base::Ref<Seen> seen) {
  const auto where = base::cat("seat ", seat, " tick ", view->tick);
  const auto events = view->events;
  const auto state = base::toJson(view).asObject();
  state.del("events");
  const auto wire = truth->wire.get(seat);
  test::ok(wire, base::cat(where, ": the core's view was recorded"));
  test::deepEqual(state, *wire, base::cat(where, ": the rebuilt view is the core's view of this seat, field for field"));
  const auto sees = truth->sees[team];
  test::equal(view->entities.length(), sees.size(), base::cat(where, ": exactly the entities the team sees"));
  for (const auto& e : view->entities) {
    const auto t = sees.get(e->id);
    test::ok(t.has(), base::cat(where, ": entity ", e->id, " is not seen by the team"));
    test::ok(near(e->x, t->x) && near(e->y, t->y), base::cat(where, ": entity ", e->id, " at the true position"));
    test::ok(base::abs(e->integrity - t->hp) <= 0.0051, base::cat(where, ": entity ", e->id, " with its true Integrity"));
    const auto enemy = base::str(e->team) != base::str(view->team);
    if (e->kind == sim::EntityViewKind::operative && enemy) test::equal(e->targetId, base::none, base::cat(where, ": enemy intent is hidden"));
    if (enemy) test::equal(e->vision, 0, base::cat(where, ": vision radii only of own units"));
    if (enemy) test::equal(e->hidden, false, base::cat(where, ": concealment only of own units"));
    test::equal(e->program, t->program, base::cat(where, ": the Program behind a shot only with its owner"));
    for (const auto& fx : e->effects) {
      if (fx->kind == "stack") test::ok(t->stacks.has(fx->name), base::cat(where, ": stack name \"", fx->name, "\" only if its owner is seen"));
    }
    if (enemy && e->kind == sim::EntityViewKind::projectile && (e->subtype == "program" || e->subtype == "homing")) seen->enemyShots++;
    if (enemy && e->casting != base::none) seen->enemyCasting++;
    if (e->effects.length() > 0) seen->statuses++;
  }
  test::equal(view->zones.length(), truth->zones[team].size(), base::cat(where, ": exactly the zones the team sees"));
  for (const auto& z : view->zones) {
    test::ok(truth->zones[team].has(z->id), base::cat(where, ": zone ", z->id, " is not seen by the team"));
    test::equal(z->program, *truth->zones[team].get(z->id), base::cat(where, ": the Program behind a zone only with its owner"));
    seen->zones++;
  }
  for (const auto& s : view->structures) {
    const auto visible = truth->structures[team].has(s->id);
    test::equal(s->visible, visible, base::cat(where, ": structure ", s->mapId, " visibility"));
    if (!visible) {
      test::equal(s->integrity, base::none, base::cat(where, ": unseen structure ", s->mapId, " shows no Integrity"));
      test::equal(s->targetId, base::none);
    }
    if (s->team != view->team) test::equal(s->vision, 0, base::cat(where, ": vision radii only of own structures"));
  }
  for (const auto& p : view->players) {
    if (p->team == view->team) continue;
    if (view->winner == base::none) {
      test::equal(p->credits, base::none, base::cat(where, ": enemy Credits are private"));
      test::equal(p->lastHits, base::none);
    }
    test::equal(p->alive, base::none);
    test::equal(p->respawnTick, base::none);
    test::equal(p->programs, base::none, base::cat(where, ": enemy charges are private"));
    if (p->build->programs.length() > 0) seen->enemyBuilds++;
  }
  test::deepEqual(events, truth->events[seat], base::cat(where, ": exactly the team's and the seat's own events"));
  for (const auto& ev : events) {
    const auto cast = ev.tryAs<sim::ViewEventCast>();
    if (cast && cast->caster != view->self->id &&
        view->entities.some([&](base::Ref<sim::EntityView> e) { return e->id == cast->caster && base::str(e->team) != base::str(view->team); }))
      seen->enemyCasts++;
    if (cast && cast->caster == view->self->id) seen->ownCasts++;
  }
}
static base::Ref<sim::ProgramDef> NEEDLE() {
  static thread_local const auto value = base::make<sim::ProgramDef>(
      {.id = "needle",
       .name = "Needle",
       .root = json(
           {{"block", "act.active"},
            {"castTime", 0.15},
            {"charges", json({{"block", "act.charges"}, {"max", 2}, {"sources", base::JsonArray{json({{"block", "rch.time"}, {"seconds", 12}})}}})},
            {"do", base::JsonArray{json({{"block", "del.line"},
                                         {"range", 13},
                                         {"width", 1.2},
                                         {"speed", 26},
                                         {"onHit", base::JsonArray{json({{"block", "dmg.direct"}, {"amount", 30}}),
                                                                   json({{"block", "cc.slow"}, {"pct", 0.2}, {"seconds", 0.75}})}}})}}})});
  return value;
}
/**
 * Moves the match until `pred` holds, one command window at a time (see `step` in the test); fails after `windows`
 * windows with `what`.
 */
using Pump = base::Fn<void(base::Fn<bool()>, std::string, double)>;
/** Buys NEEDLE through a quote and a commit bound to it, as the shop does. */

static void buyNeedle(base::Ref<TestClient> c, Pump pump) {
  pump([&] { return c->views.length() > 0; }, "first view", 100);
  const auto build = json({{"augments", json({})}, {"programs", base::toJson(base::Array<base::Ref<sim::ProgramDef>>{NEEDLE()})}});
  const auto n = c->cmd(json({{"type", "quote"}, {"build", build}}));
  const auto quote = [](sim::ViewEvent e) {
    return e.is<sim::ViewEventQuote>();
  };
  const auto events = [](base::Ref<sim::PlayerView> v) {
    return v->events;
  };
  pump([&] { return c->views.some([&](base::Ref<sim::PlayerView> v) { return v->events.some(quote); }); }, base::cat("quote answer to ", n), 100);
  const auto q = c->views.flatMap(events).find(quote);
  test::ok(q.has() && q->is<sim::ViewEventQuote>() && q->as<sim::ViewEventQuote>()->ok, "the quote is accepted");
  const auto answer = q->as<sim::ViewEventQuote>();
  test::ok(answer->cost > 0 && answer->cost <= 500, base::cat("the needle costs ", answer->cost, ", within the starting Credits"));
  c->cmd(json({{"type", "commit"}, {"build", build}, {"quote", json({{"revision", answer->revision}, {"cost", answer->cost}})}}));
  pump([&] { return c->view() && c->view()->self->build->programs.some([](base::Ref<sim::ProgramDef> p) { return p->id == "needle"; }); },
       "the purchase", 100);
  const auto purchase = c->views.flatMap(events).find([](sim::ViewEvent e) { return e.is<sim::ViewEventPurchase>(); });
  test::ok(purchase.has() && purchase->is<sim::ViewEventPurchase>() && purchase->as<sim::ViewEventPurchase>()->cost == answer->cost,
           "the commit charged the quoted cost");
}
CL_TEST("information: each client's messages hold exactly what its team sees, over a real connection, with Programs") {
  const base::Map<double, base::Ref<Truth>> truths;
  const base::Array<double> watched = {0, 4};
  // The match clock is the test's: the match moves one command window at a time, and only once both clients have
  // the view of the last boundary and the server has answered every command they sent. The clients therefore decide
  // on the same views in every run, and the match is the same whatever the machine's load (with a real clock their
  // orders landed whenever the loaded test got to them, and whether a Needle was cast was luck).

  const auto clock = base::create<ManualClock>();
  const auto server = startServer(base::make<ServerOptions>(
      {.port = 0,
       .clock = base::Ref<MatchClock>(clock),
       .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}),
       .hooks = base::make<ServerHooks>(
           {.boundary = [=](base::Ref<Room>, base::Ref<LiveMatch> match) { truths.set(match->world->tick, recordTruth(match, watched)); }}),
       .seed = 77,
       .log = [](std::string) {}}));
  const base::Array<base::Ref<TestClient>> clients;
  const auto close = [&] {
    for (const auto& c : clients) c->close();
    server->close();
  };
  try {
    const auto a = connect(server->wsUrl, "Red");
    clients.push(a);
    a->send(json({{"t", "create"}, {"mode", "4v4"}, {"map", "district"}, {"bots", "programs"}}));
    a->until([&] { return a->room.has(); });
    test::equal(a->room->bots, protocol::BotStyle::programs);
    const auto b = connect(server->wsUrl, "Green");
    clients.push(b);
    b->send(json({{"t", "join"}, {"code", a->room->code}}));
    b->until([&] { return b->room.has(); });
    b->send(json({{"t", "seat"}, {"seat", 4}}));
    b->until([&] { return b->room && b->room->you == 4; });
    test::ok(b->room && b->room->seats.filter([](base::Ref<protocol::SeatInfo> s) { return s->human == base::none; })
                            .every([](base::Ref<protocol::SeatInfo> s) { return s->bot != "laner" && s->bot != "jungler" && s->bot != "denier"; }),
             "Program bots on the free seats");
    a->send(json({{"t", "start"}}));
    a->until(
        [&] {
          return a->loading && a->loading->phase == protocol::MatchLoadingPhase::running && b->loading &&
                 b->loading->phase == protocol::MatchLoadingPhase::running;
        },
        30000, "the clock");
    test::ok(a->start && a->start->pricing && base::toJson(a->start->pricing).isObject(), "the start message publishes the pricing in effect");
    double tick = 0;
    const auto step = [&] {
      for (const auto& c : clients)
        c->until([&] { return c->answeredCommands() == c->sentCommands(); }, 30000,
                 base::cat("the server's answers to the commands of seat ", c->start->seat));
      clock->advance(3 * TICK_MS);
      tick += 3;
      for (const auto& c : clients)
        c->until([&] { return (c->view() ? c->view()->tick : -1) >= tick; }, 30000, base::cat("seat ", c->start->seat, ": the view of tick ", tick));
    };
    const Pump pump = [&](base::Fn<bool()> pred, std::string what, double windows) {
      for (double k = 0; !pred(); k++) {
        if (k >= windows) throw base::Error(base::cat(what, ": not within ", windows, " command windows (at tick ", tick, ")"));
        step();
      }
    };
    // Every step of the clock ends half a tick past a boundary, never on one.
    clock->advance(TICK_MS / 2);
    buyNeedle(a, pump);
    buyNeedle(b, pump);

    // Both humans walk their top lane towards each other, attack whatever enemy they see and shoot the needle at
    // it when a charge is ready, so that units, shots and statuses come into sight and leave it again.

    const base::Record<base::Array<base::Array<double>>> route;
    route.set("A", {{48, 33}, {90, 26}, {118, 25}, {140, 26}, {100, 44}, {70, 47}});
    route.set("B", {{192, 33}, {150, 26}, {122, 25}, {100, 26}, {140, 44}, {170, 47}});
    // Every client decides every three seconds of match time (90 ticks), on its view of that window.

    const base::Map<base::Ref<TestClient>, double> lastOrder;
    const base::Map<base::Ref<TestClient>, double> leg;
    for (const auto& c : clients) {
      lastOrder.set(c, -1000);
      leg.set(c, 0);
    }
    const auto decide = [&](base::Ref<TestClient> c) {
      const auto v = *c->view();
      if (v->tick < lastOrder.get(c).orElse(0) + 90) return;
      lastOrder.set(c, v->tick);
      const auto enemy = v->entities.find([&](base::Ref<sim::EntityView> e) {
        return base::str(e->team) != base::str(v->team) && e->team != sim::ViewTeam::N && e->kind != sim::EntityViewKind::projectile;
      });
      const auto needle = v->self->programs.find([](base::Ref<sim::ProgramStateView> p) { return p->id == "needle"; });
      if (enemy && needle && needle->charges > 0 && base::inexact::hypot(enemy->x - v->self->x, enemy->y - v->self->y) < 12) {
        c->cmd(json({{"type", "cast"}, {"program", "needle"}, {"x", enemy->x}, {"y", enemy->y}}));
      } else if (enemy && base::mod(v->tick, 2) == 0) {
        c->cmd(json({{"type", "attack"}, {"target", enemy->id}}));
      } else {
        const auto pts = route[base::str(v->team)];
        const auto k = leg.get(c).orElse(0);
        const auto xy = pts[base::mod(k, pts.length())];
        leg.set(c, k + 1);
        c->cmd(json({{"type", "move"}, {"x", xy[0]}, {"y", xy[1]}}));
      }
    };
    while (tick < 30 * 150) {
      for (const auto& c : clients) decide(c);
      step();
    }
    double checked = 0;
    double sawEnemy = 0;
    double sawHiddenStructure = 0;
    const auto seen = base::make<Seen>({0, 0, 0, 0, 0, 0, 0});
    for (const auto& [c, team] : base::Array<std::tuple<base::Ref<TestClient>, double>>{{a, 0}, {b, 1}}) {
      const auto seat = c->start ? c->start->seat : -1;
      for (const auto& view : c->views) {
        const auto truth = truths.get(view->tick);
        if (!truth) continue;  // the final view of an ended match is taken between boundaries

        checkView(view, team, seat, *truth, seen);
        checked++;
        if (view->entities.some(
                [&](base::Ref<sim::EntityView> e) { return base::str(e->team) != base::str(view->team) && e->team != sim::ViewTeam::N; }))
          sawEnemy++;
        if (view->structures.some([](base::Ref<sim::StructureView> s) { return !s->visible; })) sawHiddenStructure++;
      }
      const base::Array<std::string> leaks;
      for (const auto& r : c->received) checkKeys(base::Json::parse(r->raw), r->msg["t"].asString(), leaks);
      test::deepEqual(base::Set<std::string>::from(leaks).values().toArray(), base::Array<std::string>{}, "no field outside the protocol");
    }
    if (!league::getEnv("INFO_VERBOSE").orElse("").empty()) {
      const auto report = json({{"checked", checked}, {"sawEnemy", sawEnemy}}).asObject();
      report.assign(base::toJson(seen).asObject());
      base::consoleLog(base::stringify(report));
    }
    test::ok(checked > 2500, base::cat("checked ", checked, " views"));
    test::ok(sawEnemy > 50, "the clients met enemies, so the check covered units coming into and out of sight");
    test::ok(sawHiddenStructure > 1000);
    // The Program parts were exercised, not just present.
    test::ok(seen->enemyBuilds > 1000, base::cat("enemy builds with Programs in ", seen->enemyBuilds, " views"));
    test::ok(seen->ownCasts >= 2, base::cat("own casts seen: ", seen->ownCasts));
    test::ok(seen->enemyShots + seen->enemyCasts + seen->enemyCasting > 5, base::cat("enemy Program activity seen: ", base::stringify(seen)));
    test::ok(seen->statuses > 5, base::cat("statuses seen: ", seen->statuses));

  } catch (...) {
    close();
    throw;
  }
  close();
}
}  // namespace cl::server
