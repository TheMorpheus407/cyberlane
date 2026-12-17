// Live WebSocket purchase safety and server-validator equivalence tests (invariants a, b, f).
#include "base/test.h"
#include "protocol/validate.h"
#include "server/match.h"
#include "server/server.h"
#include "sim/programs/types.h"
#include "sim/shop/index.h"
#include "sim/shop/offers.h"
#include "sim/systems/commands.h"
#include "sim/systems/transaction.h"
#include "sim/world/entity.h"
#include "tests/server/clock.h"
#include "tests/server/helpers.h"

namespace cl::server {

namespace {
struct StartDuelResult {
  base::Ref<RunningServer> server;
  base::Ref<ManualClock> clock;
  base::Ref<LiveMatch> live;
  base::Ref<TestClient> client;
  base::Fn<void(double)> stepWindows;

  ~StartDuelResult() {
    client->close();
    server->close();
  }
};
}  // namespace

static StartDuelResult startDuel();

static void quiet(std::string) {}
constexpr double TICK_MS = 1000.0 / 30;

static StartDuelResult startDuel() {
  const auto clock = base::create<ManualClock>();
  const base::Cell<base::Null<base::Ref<LiveMatch>>> match(base::none);
  const auto hooks = base::make<ServerHooks>({.matchStart = [=](base::Ref<Room>, base::Ref<LiveMatch> m) { match.set(m); }});
  const auto server = startServer(base::make<ServerOptions>(
      {.port = 0, .clock = clock, .loading = base::make<LoadingTimesPatch>({.countdownMs = 0}), .hooks = hooks, .log = quiet}));
  const auto client = connect(server->wsUrl);
  client->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
  client->until([&] { return client->room != base::none; });
  client->send(json({{"t", "start"}}));
  client->until([&] { return client->loading && client->loading->phase == protocol::MatchLoadingPhase::running; }, 15000, "the clock");
  test::ok(match.get().has(), "match should have started");
  const auto live = *match.get();
  const auto stepWindows = [=](double count) {
    client->flush();
    const double target = live->world->tick + count * live->ctx->windowTicks;
    clock->advance(count * live->ctx->windowTicks * TICK_MS + 1);
    client->until(
        [&] {
          const auto view = client->view();
          return (view ? view->tick : -1) >= target;
        },
        15000, base::cat("view tick ", target));
  };
  return {server, clock, live, client, stepWindows};
}

CL_TEST("server purchase safety: live WS refuses un-toggled negative-stat maxed build at tick 0") {
  const auto [server, clock, live, client, stepWindows] = startDuel();
  const auto augments = json({{"weapon", 30},
                              {"fireRate", 20},
                              {"attackRange", 12},
                              {"projectileSpeed", 10},
                              {"plating", 20},
                              {"firewall", 20},
                              {"mobility", 6},
                              {"compute", 30},
                              {"integrityRegen", 30},
                              {"integrity", 3}});
  const auto charges = json({{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{json({{"block", "rch.time"}, {"seconds", 1}})}}});
  const base::JsonArray effects = {
      json({{"block", "st.debuff"}, {"stat", "weaponPower"}, {"amount", 500}, {"seconds", 2}}),
      json({{"block", "st.debuff"}, {"stat", "plating"}, {"amount", 200}, {"seconds", 2}}),
      json({{"block", "st.debuff"}, {"stat", "firewall"}, {"amount", 200}, {"seconds", 2}}),
      json({{"block", "cc.slow"}, {"pct", 0.8}, {"seconds", 2}}),
  };
  const auto root = json({{"block", "act.toggle"},
                          {"charges", charges},
                          {"upkeep", json({{"block", "res.cost"}, {"energy", 20}})},
                          {"while", base::JsonArray{json({{"block", "del.self"}, {"effects", effects}})}}});
  const auto exploit = json({{"augments", augments}, {"programs", base::JsonArray{json({{"id", "sub"}, {"root", root}})}}});
  client->cmd(json({{"type", "commit"}, {"build", exploit}}));
  stepWindows(2);

  const auto p0 = live->world->players[0];
  const auto op0 = sim::getEntity(live->world, p0->entityId);
  test::ok(op0.has());
  test::equal(p0->revision, 0, "exploit build must not commit");
  test::equal(p0->build->programs.length(), 0, "no exploit Program equipped");
  test::equal(op0->atkDamage, live->ctx->rules->operative->attack->damage, "live Operative AD must remain at base");
  test::ok(sim::buildPrice(live->ctx, exploit) > 160000, "authoritative price must remain > 160,000 Cr");
  const auto refusal = client->views.flatMap([](base::Ref<sim::PlayerView> v) { return v->events; }).find([](sim::ViewEvent ev) {
    return ev.is<sim::ViewEventRejected>();
  });
  test::ok(refusal && refusal->is<sim::ViewEventRejected>());
  test::equal(refusal->as<sim::ViewEventRejected>()->reason, "insufficientCredits");
}

CL_TEST("server purchase safety: live WS delayed-shield buy -> cast -> sell -> rebuy -> sell mints zero Credits") {
  const auto [server, clock, live, client, stepWindows] = startDuel();
  const auto pc = live->ctx->pricing;
  const auto addBuf = sim::findStep(pc, base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}}),
                                    "add:buffer", sim::DEFAULT_CATALOGUE());
  test::ok(addBuf.has());
  const auto wrapDelay = sim::findStep(pc, addBuf->build, "prog:buffer:root.do[0]:wrap:del.delay", sim::DEFAULT_CATALOGUE());
  test::ok(wrapDelay.has());

  const auto p0 = live->world->players[0];
  const double startCredits = p0->credits;
  // Buy delayed buffer.
  client->cmd(json({{"type", "commit"}, {"build", base::toJson(wrapDelay->build)}}));
  stepWindows(2);
  test::equal(p0->revision, 1);

  // Wait for 1 charge to fill (buffer recharge is 16 seconds = 160 command windows).
  stepWindows(170);
  // Cast in base, wait 3 windows (0.3s) so delay is scheduled in fxDelayed, then attempt to sell before it lands.
  client->cmd(json({{"type", "cast"}, {"program", "buffer"}}));
  stepWindows(3);
  const double beforeSell = p0->credits;
  client->cmd(json({{"type", "commit"}, {"build", json({{"augments", json({})}, {"programs", base::JsonArray{}}})}}));
  stepWindows(2);
  // Even if passive ticked a Credit or two, no full 294-Credit refund was granted while delayed shield was pending.
  test::ok(p0->credits - beforeSell < 50, base::cat("delayed buffer refunded before resolving (delta=", p0->credits - beforeSell, ")"));

  // Rebuy and sell after expiry.
  stepWindows(6);
  client->cmd(json({{"type", "commit"}, {"build", base::toJson(wrapDelay->build)}}));
  stepWindows(2);
  stepWindows(60);  // wait for shield expiry
  client->cmd(json({{"type", "commit"}, {"build", json({{"augments", json({})}, {"programs", base::JsonArray{}}})}}));
  stepWindows(2);

  // Compare against theoretical maximum (start + passive Credits at current tick).
  const double maxPassive = base::ceil((live->world->tick / live->ctx->rules->tickRate) * live->ctx->rules->credits->passivePerSecond) + 5;
  test::ok(p0->credits <= startCredits + maxPassive,
           base::cat("live WS Credit conservation violated: credits=", p0->credits, " > start(", startCredits, ") + maxPassive(", maxPassive, ")"));
}

CL_TEST("server purchase safety: live WS bound commit rejects omitted quote.refund when refund is nonzero") {
  const auto [server, clock, live, client, stepWindows] = startDuel();
  const auto p0 = live->world->players[0];
  const auto buyWeapon = json({{"augments", json({{"weapon", 1}})}, {"programs", base::JsonArray{}}});
  client->cmd(json({{"type", "commit"}, {"build", buyWeapon}}));
  stepWindows(2);
  test::equal(p0->revision, 1);

  // Omitting refund (treated as 0) when selling weapon:1 must be rejected as priceChanged.
  const auto empty = json({{"augments", json({})}, {"programs", base::JsonArray{}}});
  client->cmd(json({{"type", "commit"}, {"build", empty}, {"quote", json({{"revision", 1}, {"cost", 0}})}}));
  stepWindows(2);
  test::equal(p0->revision, 1, "omitted quote.refund must not commit when refund > 0");
  const auto refusal = client->views.flatMap([](base::Ref<sim::PlayerView> v) { return v->events; }).find([](sim::ViewEvent ev) {
    return ev.is<sim::ViewEventRejected>();
  });
  test::ok(refusal && refusal->is<sim::ViewEventRejected>() && refusal->as<sim::ViewEventRejected>()->reason == "priceChanged");

  // Providing exact quote.refund commits cleanly.
  const double expectedRefund = sim::buildPrice(live->ctx, buyWeapon);
  client->cmd(json({{"type", "commit"}, {"build", empty}, {"quote", json({{"revision", 1}, {"cost", 0}, {"refund", expectedRefund}})}}));
  stepWindows(2);
  test::equal(p0->revision, 2, "bound commit with exact quote.refund should succeed");
}

CL_TEST("server purchase safety (invariant f): server & shared validators agree on malformed and deep ASTs") {
  const auto [server, clock, live, client, stepWindows] = startDuel();
  auto deep = json({{"block", "dmg.direct"}, {"amount", 50}});
  for (double i = 0; i < 16; i++) deep = json({{"block", "cnd.hp"}, {"who", "self"}, {"below", 0.9}, {"then", base::JsonArray{deep}}});

  const auto active = [](std::string id, base::Json node) {
    const auto charges = json({{"block", "act.charges"}, {"max", 1}, {"sources", base::JsonArray{json({{"block", "rch.time"}, {"seconds", 8}})}}});
    return json({{"id", id}, {"root", json({{"block", "act.active"}, {"charges", charges}, {"do", base::JsonArray{node}}})}});
  };
  const auto slow = json(
      {{"block", "del.target_enemy"}, {"range", 10}, {"speed", 1e-6}, {"effects", base::JsonArray{json({{"block", "dmg.direct"}, {"amount", 50}})}}});
  const auto hot = json({{"block", "del.self"}, {"effects", base::JsonArray{json({{"block", "def.heal"}, {"amount", 80}, {"seconds", 0.05}})}}});
  const auto onDeath = base::JsonArray{
      json({{"block", "wld.pet"}, {"range", 4}, {"integrity", 100}, {"attackDamage", 10}, {"attackRange", 4}, {"moveSpeed", 4}, {"seconds", 5}})};
  const auto repro = json({{"block", "wld.pet"},
                           {"range", 6},
                           {"integrity", 100},
                           {"attackDamage", 10},
                           {"attackRange", 4},
                           {"moveSpeed", 4},
                           {"seconds", 5},
                           {"onDeath", onDeath}});
  const base::JsonArray invalidProgs = {active("deep", deep), active("slow", slow), active("hot", hot), active("repro", repro)};

  for (const auto& prog : invalidProgs) {
    const auto req = json({{"augments", json({})}, {"programs", base::JsonArray{prog}}});
    const auto protoCheck = protocol::validateBuild(req);
    const auto simCheck = sim::normaliseBuild(live->ctx->rules, req);
    // Either protocol or sim rejects every single one of them.
    test::equal(protoCheck.ok && !simCheck.is<sim::BuildProblem>(), false,
                base::cat("expected ", prog["id"].asString(), " to be rejected by shared validators"));

    client->cmd(json({{"type", "commit"}, {"build", req}}));
    stepWindows(2);
    test::equal(live->world->players[0]->revision, 0, base::cat("server accepted invalid build ", prog["id"].asString()));
  }

  // Valid build accepted identically by validateBuild, normaliseBuild, and live WS commit.
  const auto okbolt = active(
      "okbolt", json({{"block", "del.target_enemy"}, {"range", 10}, {"effects", base::JsonArray{json({{"block", "dmg.direct"}, {"amount", 60}})}}}));
  const auto validReq = json({{"augments", json({{"compute", 1}})}, {"programs", base::JsonArray{okbolt}}});
  test::equal(protocol::validateBuild(validReq).ok, true);
  test::equal(!sim::normaliseBuild(live->ctx->rules, validReq).is<sim::BuildProblem>(), true);
  client->cmd(json({{"type", "commit"}, {"build", validReq}}));
  stepWindows(2);
  test::equal(live->world->players[0]->revision, 1, "valid build should commit cleanly over WS");
}

}  // namespace cl::server
