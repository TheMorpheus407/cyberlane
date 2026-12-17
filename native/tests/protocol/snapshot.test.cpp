#include <string>
#include <tuple>

#include "base/test.h"
#include "bots/api.h"
#include "bots/index.h"
#include "league/content.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "sim/context.h"
#include "sim/systems/commands.h"
#include "sim/systems/step.h"
#include "sim/view/types.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::protocol {

static void playWindows(std::string mapId, std::string modeId, double seed, double windows, base::Fn<void(double, base::Ref<sim::PlayerView>)> visit,
                        base::Opt<base::Array<std::string>> botTypes = base::none);

/** Plays a bot match window by window and hands every seat's view at every boundary to `visit`. */
static void playWindows(std::string mapId, std::string modeId, double seed, double windows, base::Fn<void(double, base::Ref<sim::PlayerView>)> visit,
                        base::Opt<base::Array<std::string>> botTypes) {
  const auto content = league::loadContent(mapId, modeId);
  const auto ctx = sim::createContext(content->map, content->balance, content->mode);
  const auto world = sim::createWorld(ctx, seed);
  const auto roster = content->mode->defaultBots.orElse({});
  const base::Array<base::Ref<bots::Bot>> bots;
  for (double seat = 0; seat < ctx->seats; seat++) {
    const auto spec = roster[base::mod(seat, ctx->teamSize)];
    bots.push(bots::createBot(botTypes ? (*botTypes)[base::mod(seat, botTypes->length())] : spec->type,
                              base::make<bots::BotInit>({.seat = seat,
                                                         .team = sim::teamName(world->players[seat]->team),
                                                         .slot = world->players[seat]->slot,
                                                         .teamSize = ctx->teamSize,
                                                         .seed = seed,
                                                         .tickRate = ctx->rules->tickRate,
                                                         .windowTicks = ctx->windowTicks,
                                                         .map = content->map,
                                                         .balance = ctx->balance,
                                                         .mode = content->mode,
                                                         .lane = spec->lane})));
  }
  for (double w = 0; w < windows && world->winner == -1; w++) {
    for (double seat = 0; seat < ctx->seats; seat++) {
      const auto view = sim::buildPlayerView(ctx, world, seat);
      visit(seat, view);
      for (const auto& cmd : bots[seat]->onWindow(view)) sim::submitCommand(ctx, world, seat, base::toJson(cmd));
    }
    for (double i = 0; i < ctx->windowTicks; i++) sim::step(ctx, world);
  }
}

CL_TEST("roundNumber and roundDeep: 0.01 steps, integers unchanged, no negative zero, fresh copies") {
  test::equal(roundNumber(1.23456), 1.23);
  test::equal(roundNumber(-0.001), 0);
  test::ok(1.0 / roundNumber(-0.001) == base::Infinity);
  test::ok(1.0 / roundNumber(-0.0) == base::Infinity);
  test::equal(roundNumber(41.666666), 41.67);
  test::equal(roundNumber(123456789), 123456789);
  const base::JsonObject src{{"a", base::JsonArray{1.005, base::JsonObject{{"b", 2.4449}}}}, {"c", "x"}, {"d", nullptr}, {"e", true}};
  const auto out = roundDeep(src);
  test::deepEqual(out, base::JsonObject{{"a", base::JsonArray{1, base::JsonObject{{"b", 2.44}}}}, {"c", "x"}, {"d", nullptr}, {"e", true}});
  test::notEqual(out["a"], src["a"]);
}

CL_TEST("wireView: canonical form, entities by handle, no shared references with the core's view") {
  playWindows("district", "4v4", 5, 400, [&](double seat, base::Ref<sim::PlayerView> view) {
    if (seat != 0 || base::mod(view->window, 100) != 99) return;
    const auto wireViewResult = wireView(view);
    const auto snapshot = wireViewResult->snapshot;
    const auto events = wireViewResult->events;
    for (double i = 1; i < snapshot["entities"].asArray().length(); i++)
      test::ok(snapshot["entities"].asArray()[i - 1]["id"].asNumber() < snapshot["entities"].asArray()[i]["id"].asNumber());
    test::notEqual(snapshot["self"].asObject().identity(), view->self.identity());
    test::notEqual(snapshot["players"][0]["build"].asObject().identity(), view->players[0]->build.identity());
    test::equal(snapshot["entities"].asArray().length(), view->entities.length());
    test::equal(events.length(), view->events.length());
    test::deepEqual(snapshot["self"]["build"], view->self->build, "the shop sees exact bought values");
    test::deepEqual(snapshot["players"].asArray().map([](base::Json p) { return p["build"]; }),
                    view->players.map([](base::Ref<sim::PlayerInfo> p) { return p->build; }), "the public builds remain exact");
    const auto self = snapshot["self"];
    const auto players = snapshot["players"].asArray();
    const auto live = snapshot.clone();
    live.del("self");
    live.del("players");
    test::deepEqual(roundDeep(live), live, "live values are already canonical");
    test::equal(self["x"], roundNumber(view->self->x));
    test::equal(players.length(), view->players.length());
    test::ok(!snapshot.has("events"));
  });
}

CL_TEST("view messages: deltas rebuild exactly the snapshot the server meant, over a whole match start") {
  for (const auto& [mapId, modeId, seats] :
       base::Array<std::tuple<std::string, std::string, base::Array<double>>>{{"backstreet", "1v1", {0, 1}}, {"district", "4v4", {0, 5}}}) {
    const base::Map<double, base::Ref<ViewEncoder>> encoders;
    const base::Map<double, base::Ref<ViewDecoder>> decoders;
    double keyBytes = 0;
    double deltaBytes = 0;
    double deltas = 0;
    playWindows(mapId, modeId, 11, 1800, [&](double seat, base::Ref<sim::PlayerView> view) {
      if (!seats.includes(seat)) return;
      auto enc = encoders.get(seat);
      auto dec = decoders.get(seat);
      if (!enc || !dec) {
        enc = base::create<ViewEncoder>();
        dec = base::create<ViewDecoder>();
        encoders.set(seat, *enc);
        decoders.set(seat, *dec);
      }
      const auto wireViewResult = wireView(view);
      const auto snapshot = wireViewResult->snapshot;
      const auto events = wireViewResult->events;
      const auto msg = enc->message(snapshot, events);
      const std::string text = encodeMessage(base::make<ServerMessage>(ServerMessage(msg)));
      const std::string full = base::stringify(base::JsonObject{{"t", "view"}, {"key", true}, {"s", snapshot}, {"e", base::toJson(events)}});
      keyBytes += base::length(full);
      if (!msg->key) {
        deltaBytes += base::length(text);
        deltas++;
      }
      const auto received = base::castJson<base::Ref<ViewMessage>>(*decodeServerMessage(text));
      const auto rebuilt = dec->apply(received);
      test::ok(rebuilt, "a delta always has its base on an ordered connection");
      const auto expected = base::deepClone(snapshot);
      expected.set("events", base::toJson(base::deepClone(events)));
      test::deepEqual(rebuilt, expected);
    });
    test::ok(deltas > 1000);
    test::ok(deltaBytes / deltas < (keyBytes / (deltas + seats.length())) * 0.6, base::cat(mapId, ": deltas are much smaller than full snapshots"));
  }
}

CL_TEST("view messages: a reset encoder sends a full snapshot, a decoder without base waits for one") {
  const auto enc = base::create<ViewEncoder>();
  const auto dec = base::create<ViewDecoder>();
  double n = 0;
  playWindows("backstreet", "1v1", 2, 40, [&](double seat, base::Ref<sim::PlayerView> view) {
    if (seat != 0) return;
    n++;
    if (n == 20) enc->reset();
    const auto wireViewResult = wireView(view);
    const auto snapshot = wireViewResult->snapshot;
    const auto events = wireViewResult->events;
    const auto msg = enc->message(snapshot, events);
    test::equal(msg->key, n == 1 || n == 20);
    if (n < 10) return;  // the decoder joins late: the first deltas it sees have no base
    const auto out = dec->apply(base::parse<base::Ref<ViewMessage>>(encodeMessage(base::make<ServerMessage>(ServerMessage(msg)))));
    if (n < 20)
      test::equal(out, base::none);
    else
      test::equal(out ? base::Json(out->tick) : base::Json{}, snapshot["tick"]);
  });
}

CL_TEST("view messages: Programs, zones, casts and charge states survive the delta encoding exactly (Program bots)") {
  const auto enc = base::create<ViewEncoder>();
  const auto dec = base::create<ViewDecoder>();
  double zones = 0;
  double programShots = 0;
  double charged = 0;
  playWindows(
      "backstreet", "1v1", 4, 5000,
      [&](double seat, base::Ref<sim::PlayerView> view) {
        if (seat != 0) return;
        const auto wireViewResult = wireView(view);
        const auto snapshot = wireViewResult->snapshot;
        const auto events = wireViewResult->events;
        const auto msg = enc->message(snapshot, events);
        const auto rebuilt = dec->apply(base::parse<base::Ref<ViewMessage>>(encodeMessage(base::make<ServerMessage>(ServerMessage(msg)))));
        const auto expected = base::deepClone(snapshot);
        expected.set("events", base::toJson(base::deepClone(events)));
        test::deepEqual(rebuilt, expected);
        if (snapshot["zones"].asArray().length() > 0) zones++;
        if (snapshot["entities"].asArray().some([](base::Json e) { return e["subtype"] == "program"; })) programShots++;
        if (snapshot["self"]["programs"].asArray().some([](base::Json p) { return p["charges"].asNumber() > 0; })) charged++;
      },
      base::Array<std::string>{"zone", "poke"});
  test::ok(zones > 20, base::cat("saw zones in ", zones, " views"));
  test::ok(programShots > 20, base::cat("saw Program shots in ", programShots, " views"));
  test::ok(charged > 100, base::cat("saw charged Programs in ", charged, " views"));
}

CL_TEST("view messages: buffs, pickups, Sensors and the objectives survive the delta encoding exactly (M5)") {
  const auto enc = base::create<ViewEncoder>();
  const auto dec = base::create<ViewDecoder>();
  double buffs = 0;
  double pickups = 0;
  double sensors = 0;
  double held = 0;
  double objectives = 0;
  playWindows("district", "4v4", 7, 3200, [&](double seat, base::Ref<sim::PlayerView> view) {
    if (seat != 3) return;
    const auto wireViewResult = wireView(view);
    const auto snapshot = wireViewResult->snapshot;
    const auto events = wireViewResult->events;
    const auto msg = enc->message(snapshot, events);
    const auto rebuilt = dec->apply(base::parse<base::Ref<ViewMessage>>(encodeMessage(base::make<ServerMessage>(ServerMessage(msg)))));
    const auto expected = base::deepClone(snapshot);
    expected.set("events", base::toJson(base::deepClone(events)));
    test::deepEqual(rebuilt, expected);
    if (snapshot["self"]["buffs"].asArray().length() > 0) buffs++;
    if (snapshot["entities"].asArray().some(
            [](base::Json e) { return e["kind"] == "pickup" && e["buffs"].asArray().length() == 1 && e["expiresIn"].asNumber() > 0; }))
      pickups++;
    if (snapshot["entities"].asArray().some([](base::Json e) { return e["kind"] == "sensor"; })) sensors++;
    if (snapshot["objectives"].asArray().some([](base::Json o) { return o["type"] == "relay" && !o["owner"].isNull(); })) held++;
    if (events.some([](sim::ViewEvent e) { return CL_GET(e, type) == sim::ViewEventTag::objective; })) objectives++;
    test::equal(snapshot["objectives"].asArray().length(), 2);
  });
  test::ok(buffs > 50, base::cat("the jungler held a buff in ", buffs, " views"));
  test::ok(pickups > 0, base::cat("saw a pickup in ", pickups, " views"));
  test::ok(sensors > 0, base::cat("saw Sensors in ", sensors, " views"));
  test::ok(held > 100, base::cat("the Relay was held in ", held, " views"));
  test::ok(objectives > 0, "an objective event arrived");
}

CL_TEST("view messages: EntityView.attackCharge delta drops from 1 back to 0 cleanly (protocol v5)") {
  const auto enc = base::create<ViewEncoder>();
  const auto dec = base::create<ViewDecoder>();
  const auto content = league::loadContent("backstreet", "1v1");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode);
  const auto world = sim::createWorld(ctx, 1);
  const auto baseView = sim::buildPlayerView(ctx, world, 0);
  const auto wireViewResult = wireView(baseView);
  const auto s0 = wireViewResult->snapshot;
  const auto e0 = wireViewResult->events;
  const auto s1 = s0.clone();
  s1.set("tick", s0["tick"].asNumber() + 3);
  s1.set("window", s0["window"].asNumber() + 1);
  s1.set("entities", s0["entities"].asArray().map([](base::Json ent, double idx) {
    if (idx == 0) {
      const auto copy = ent.asObject().clone();
      copy.set("attackCharge", 1);
      return base::Json(copy);
    }
    return ent;
  }));
  const auto s2 = s1.clone();
  s2.set("tick", s1["tick"].asNumber() + 3);
  s2.set("window", s1["window"].asNumber() + 1);
  s2.set("entities", s1["entities"].asArray().map([](base::Json ent, double idx) {
    if (idx == 0) {
      const auto copy = ent.asObject().clone();
      copy.set("attackCharge", 0);
      return base::Json(copy);
    }
    return ent;
  }));
  const auto m0 = base::parse<base::Ref<ViewMessage>>(encodeMessage(base::make<ServerMessage>(ServerMessage(enc->message(s0, e0)))));
  const auto m1 = base::parse<base::Ref<ViewMessage>>(encodeMessage(base::make<ServerMessage>(ServerMessage(enc->message(s1, {})))));
  const auto m2 = base::parse<base::Ref<ViewMessage>>(encodeMessage(
      base::make<ServerMessage>(ServerMessage(enc->message(s2, {base::make<sim::ViewEventAttackArc>({.tick = s2["tick"].asNumber(),
                                                                                                     .attacker = s0["entities"][0]["id"].asNumber(),
                                                                                                     .targets = {s0["entities"][0]["id"].asNumber()},
                                                                                                     .program = "chargedarc"})})))));
  const auto r0 = dec->apply(m0);
  test::equal(r0 ? base::Json(r0->entities[0]->attackCharge) : base::Json{}, 0);
  const auto r1 = dec->apply(m1);
  test::equal(r1 ? base::Json(r1->entities[0]->attackCharge) : base::Json{}, 1);
  const auto r2 = dec->apply(m2);
  test::equal(r2 ? base::Json(r2->entities[0]->attackCharge) : base::Json{}, 0, "delta must clear attackCharge back to 0");
  test::equal(r2 ? base::Json(base::str(CL_GET(r2->events[0], type))) : base::Json{}, "attackArc");
}

}  // namespace cl::protocol
