// Programs over the real connection: quotes, whole-build commits bound to a quote, casts and their refusals,
// attack-move, and the large build messages, all through the WebSocket, the protocol checks and the core.
#include <tuple>

#include "base/test.h"
#include "protocol/messages.h"
#include "server/server.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"
#include "tests/server/helpers.h"

namespace cl::server {

static base::Ref<sim::ProgramDef> NEEDLE();
static base::Array<sim::ViewEvent> events(base::Ref<TestClient> c, sim::ViewEventTag type);
static std::tuple<base::Ref<TestClient>, base::Fn<void()>> startSolo(double speed);

static base::Ref<sim::ProgramDef> NEEDLE() {
  static thread_local const auto value = base::make<sim::ProgramDef>({
      .id = "needle",
      .name = "Needle",
      .root = json({
          {"block", "act.active"},
          {"castTime", 0.1},
          {"charges", json({{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{json({{"block", "rch.time"}, {"seconds", 6}})}}})},
          {"do", base::JsonArray{json({{"block", "del.line"},
                                       {"range", 13},
                                       {"width", 1.2},
                                       {"speed", 26},
                                       {"onHit", base::JsonArray{json({{"block", "dmg.direct"}, {"amount", 40}})}}})}},
      }),
  });
  return value;
}

static base::Array<sim::ViewEvent> events(base::Ref<TestClient> c, sim::ViewEventTag type) {
  return c->views.flatMap([](auto v) { return v->events; }).filter([&](sim::ViewEvent e) { return CL_GET(e, type) == type; });
}

static std::tuple<base::Ref<TestClient>, base::Fn<void()>> startSolo(double speed) {
  const auto server = startServer(base::make<ServerOptions>({.port = 0, .speed = speed, .seed = 5, .log = [](std::string) {}}));
  const auto c = connect(server->wsUrl, "Caster");
  c->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}, {"bots", "programs"}}));
  c->until([&] { return c->room != base::none; });
  c->send(json({{"t", "start"}}));
  c->until([&] { return c->views.length() > 2; }, 10000, "first views");
  return {c, [=] {
            c->close();
            server->close();
          }};
}

CL_TEST("programs: quote, a commit bound to it, a stale quote refused with fresh numbers, all over the connection") {
  const auto [c, close] = startSolo(4);
  try {
    const auto seat = c->room->seats.find([](auto s) { return s->human == base::none; });
    test::equal(seat->bot, "tank", "team B starts half-way through the rotation");
    const auto build = json({{"augments", json({})}, {"programs", base::JsonArray{base::toJson(NEEDLE())}}});
    c->cmd(json({{"type", "quote"}, {"build", build}}));
    c->until([&] { return events(c, sim::ViewEventTag::quote).length() > 0; }, 10000, "quote");
    const auto q = events(c, sim::ViewEventTag::quote)[0].as<sim::ViewEventQuote>();
    test::ok(q->type == sim::ViewEventTag::quote && q->ok && q->cost > 0 && q->price >= q->cost, base::stringify(q));
    test::equal(q->revision, c->view()->self->revision);
    // A quote changes nothing.
    test::equal(c->view()->self->build->programs.length(), 0);
    c->cmd(json({{"type", "commit"}, {"build", build}, {"quote", json({{"revision", q->revision}, {"cost", q->cost}})}}));
    c->until([&] { return c->view() && c->view()->self->build->programs.length() == 1; }, 10000, "purchase");
    const auto v = *c->view();
    const auto bought = events(c, sim::ViewEventTag::purchase)[0].as<sim::ViewEventPurchase>();
    test::ok(bought->type == sim::ViewEventTag::purchase && bought->cost == q->cost && bought->revision == q->revision + 1);
    test::equal(v->self->revision, q->revision + 1);
    test::equal(v->self->programs[0]->id, "needle");
    test::equal(v->self->programs[0]->charges, 0, "a newly bought Program starts empty");
    test::equal(v->self->buildPrice, q->price);
    test::equal(v->players[v->seat]->buildPrice, q->price, "the standing price is public");
    // The same quote again is stale now: refused, and the current numbers come with the refusal.
    const auto quotes = events(c, sim::ViewEventTag::quote).length();
    c->cmd(json({{"type", "commit"},
                 {"build", json({{"augments", json({{"weapon", 1}})}, {"programs", base::JsonArray{base::toJson(NEEDLE())}}})},
                 {"quote", json({{"revision", q->revision}, {"cost", q->cost}})}}));
    const auto rejectedCommit = [](sim::ViewEvent e) {
      const auto event = e.tryAs<sim::ViewEventRejected>();
      return event && event->command == "commit";
    };
    c->until([&] { return events(c, sim::ViewEventTag::rejected).some(rejectedCommit); }, 10000, "stale refusal");
    const auto refused = events(c, sim::ViewEventTag::rejected).find(rejectedCommit);
    test::ok(refused && refused->is<sim::ViewEventRejected>() && refused->as<sim::ViewEventRejected>()->reason == "staleQuote");
    c->until([&] { return events(c, sim::ViewEventTag::quote).length() > quotes; }, 10000, "fresh quote");
    const auto fresh = events(c, sim::ViewEventTag::quote)[quotes].as<sim::ViewEventQuote>();
    test::ok(fresh->type == sim::ViewEventTag::quote && fresh->revision == q->revision + 1 && fresh->cost > 0, base::stringify(fresh));
    // An invalid Program is refused by the core with readable reasons.
    const auto bad = base::make<sim::ProgramDef>(*NEEDLE());
    bad->root = NEEDLE()->root.asObject().clone();
    bad->root.asObject().set(
        "do", base::JsonArray{json({{"block", "del.line"}, {"range", 500}, {"width", 1}, {"speed", 20}, {"onHit", base::JsonArray{}}})});
    c->cmd(json({{"type", "quote"}, {"build", json({{"augments", json({})}, {"programs", base::JsonArray{base::toJson(bad)}}})}}));
    const auto invalidProgram = [](sim::ViewEvent e) {
      const auto event = e.tryAs<sim::ViewEventQuote>();
      return event && event->reason == "invalidProgram";
    };
    c->until([&] { return events(c, sim::ViewEventTag::quote).some(invalidProgram); }, 10000, "refused quote");
    const auto no = events(c, sim::ViewEventTag::quote).find(invalidProgram);
    test::ok(no && no->is<sim::ViewEventQuote>() && no->as<sim::ViewEventQuote>()->reason == "invalidProgram" &&
                 no->as<sim::ViewEventQuote>()->errors.some([](std::string m) { return base::includes(m, "\"range\" must be"); }),
             base::stringify(no));
  } catch (...) {
    close();
    throw;
  }
  close();
}

CL_TEST("programs: a cast is acknowledged, perceived, spends the charge, and its refusals come back with the core's reason") {
  const auto [c, close] = startSolo(4);
  try {
    c->cmd(json({{"type", "commit"}, {"build", json({{"augments", json({})}, {"programs", base::JsonArray{base::toJson(NEEDLE())}}})}}));
    c->until([&] { return c->view() && c->view()->self->programs.get(0) && c->view()->self->programs[0]->charges >= 1; }, 15000, "a charge");
    const auto before = c->views.length();
    const auto n = c->cmd(
        json({{"type", "cast"}, {"program", "needle"}, {"x", (c->view() ? c->view()->self->x : 0) + 8}, {"y", c->view() ? c->view()->self->y : 0}}));
    c->until([&] { return c->received.some([&](auto r) { return r->msg["t"] == "ack" && r->msg["n"] == n; }); }, 5000, "ack");
    c->until(
        [&] {
          return c->views.slice(before).some([](auto v) {
            return v->events.some([&](sim::ViewEvent e) {
              const auto cast = e.tryAs<sim::ViewEventCast>();
              return cast && cast->caster == v->self->id;
            });
          });
        },
        10000, "own cast event");
    const auto castEv = c->views.slice(before)
                            .flatMap([](auto v) { return v->events; })
                            .find([](sim::ViewEvent e) { return e.is<sim::ViewEventCast>(); })
                            ->as<sim::ViewEventCast>();
    test::equal(castEv->program, "needle");
    test::equal(castEv->aim, sim::ViewEventCastAim::point);
    test::ok(castEv->windup > 0, "the wind-up is announced");
    c->until(
        [&] {
          return c->views.slice(before).some([](auto v) {
            return v->entities.some([&](auto e) { return e->subtype == "program" && e->sourceId == v->self->id && e->program == "needle"; });
          });
        },
        10000, "own shot");
    const auto after = c->views.slice(before).find([](auto v) { return v->self->programs[0]->charges == 0; });
    test::ok(after, "the charge was spent");
    // Casting again at once: no charge.
    const auto m = c->cmd(json({{"type", "cast"}, {"program", "needle"}, {"x", 10}, {"y", 10}}));
    const auto rejectedCast = [](sim::ViewEvent e) {
      const auto event = e.tryAs<sim::ViewEventRejected>();
      return event && event->command == "cast";
    };
    c->until([&] { return events(c, sim::ViewEventTag::rejected).some(rejectedCast); }, 10000, "refusal");
    const auto r = events(c, sim::ViewEventTag::rejected).find(rejectedCast);
    test::ok(r && r->is<sim::ViewEventRejected>() && r->as<sim::ViewEventRejected>()->reason == "noCharge", base::stringify(r));
    const auto ack = c->received.find([&](auto x) { return x->msg["t"] == "ack" && x->msg["n"] == m; });
    test::ok(ack && ack->msg["t"] == "ack" && ack->msg["q"] == r->as<sim::ViewEventRejected>()->seq,
             "the refusal names the command's sequence number");
    c->cmd(json({{"type", "cast"}, {"program", "nothing"}, {"x", 1}, {"y", 1}}));
    c->until(
        [&] {
          return events(c, sim::ViewEventTag::rejected).some([](sim::ViewEvent e) {
            const auto event = e.tryAs<sim::ViewEventRejected>();
            return event && event->reason == "unknownProgram";
          });
        },
        10000, "unknown Program");
    c->cmd(json({{"type", "cancel"}}));
    c->until(
        [&] {
          return events(c, sim::ViewEventTag::rejected).some([](sim::ViewEvent e) {
            const auto event = e.tryAs<sim::ViewEventRejected>();
            return event && event->reason == "nothingToCancel";
          });
        },
        10000, "nothing to cancel");
  } catch (...) {
    close();
    throw;
  }
  close();
}

CL_TEST("programs: attack-move over the connection, and a 24-Program build in one message") {
  const auto [c, close] = startSolo(2);
  try {
    const auto v0 = *c->view();
    c->cmd(json({{"type", "attackMove"}, {"x", v0->self->x + 20}, {"y", v0->self->y}}));
    c->until([&] { return c->view() && c->view()->self->attackMove && c->view()->self->route.length() > 0; }, 10000, "attack-move in the own view");
    test::ok(c->view() && c->view()->self->attackMove && base::abs(c->view()->self->attackMove->x - (v0->self->x + 20)) < 0.5);
    base::Array<base::Ref<sim::ProgramDef>> programs;
    for (double i = 0; i < 24; i++) {
      const auto program = base::make<sim::ProgramDef>(*NEEDLE());
      program->id = base::cat("needle-", i);
      program->name = base::cat("Needle ", i);
      programs.push(program);
    }
    const auto text =
        base::stringify(json({{"t", "cmd"},
                              {"n", 99},
                              {"cmd", json({{"type", "quote"}, {"build", json({{"augments", json({})}, {"programs", base::toJson(programs)}})}})}}));
    test::ok(base::length(text) > protocol::MAX_CLIENT_MESSAGE_BYTES);
    c->sendRaw(text);
    c->until([&] { return c->received.some([](auto r) { return r->msg["t"] == "ack" && r->msg["n"] == 99; }); }, 5000, "ack of the large quote");
    c->until([&] { return events(c, sim::ViewEventTag::quote).length() > 0; }, 10000, "answer");
    const auto q = events(c, sim::ViewEventTag::quote)[0].as<sim::ViewEventQuote>();
    test::ok(q->type == sim::ViewEventTag::quote && q->cost > 1000 && (q->ok || q->reason == "insufficientCredits"),
             base::slice(base::stringify(q), 0, 300));
    test::equal(c->closed, false);
  } catch (...) {
    close();
    throw;
  }
  close();
}

}  // namespace cl::server
