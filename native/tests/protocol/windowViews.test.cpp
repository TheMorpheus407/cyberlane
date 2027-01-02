// The views as the server builds them for a whole window (windowViews.h, SharedDeltas) against the straightforward way,
// seat by seat: buildPlayerView, wireView, toPlayerView, and a message that shares nothing. Compared as texts, so that the
// order of the keys counts too. The other way knows one seat only, so an equal text is also the proof that nothing of the
// other team got into a view.
#include "protocol/windowViews.h"

#include <string>
#include <vector>

#include "base/test.h"
#include "bots/api.h"
#include "bots/index.h"
#include "league/content.h"
#include "protocol/codec.h"
#include "protocol/messages.h"
#include "protocol/snapshot.h"
#include "sim/context.h"
#include "sim/math/prng.h"
#include "sim/systems/commands.h"
#include "sim/systems/hashState.h"
#include "sim/systems/step.h"
#include "sim/view/view.h"
#include "sim/world/world.h"

namespace cl::protocol {

namespace {

struct Setup {
  std::string mapId;
  std::string modeId;
  double seed;
  double windows;
  /** Every how many windows all seats are compared; in the others one seat is, in turn. */
  double allSeatsEvery;
};

struct Seen {
  double compared = 0;
  double privateEvents = 0;
  double deltas = 0;
  /** Views sent whole in the middle of a match, as to somebody who connects again. */
  double whole = 0;
  /** Views that show a Program copied from an enemy (frm.copy). */
  double borrowed = 0;
};

/** What a human's connection remembers between two windows, once per way. */
struct Previous {
  base::Null<Snapshot> shared = base::none;
  base::Null<Snapshot> plain = base::none;
};

/** The message for a seat, built without anything another seat has. */
std::string plainMessage(const base::Null<Snapshot>& before, const Snapshot& next, const base::Array<sim::ViewEvent>& events) {
  const auto message = base::make<ViewMessage>({.key = !before.has(), .s = next, .e = events});
  if (before.has()) message->s = diffSnapshot(*before, next);
  return encodeMessage(base::create<ServerMessage>(message));
}

std::string viewText(base::Ref<sim::PlayerView> view) {
  return base::stringify(base::toJson(view));
}

/** No bot buys a Program that copies: puts what one does into the world, the enemy's last Program over the first of `seat`. */
void lendProgram(base::Ref<sim::World> world, double seat, double enemy) {
  const auto player = world->players[seat];
  const auto theirs = world->players[enemy]->programs;
  if (player->programs.length() == 0 || theirs.length() == 0) return;
  const auto source = theirs[theirs.length() - 1]->prog;
  const auto def = base::make<sim::ProgramDef>(*source->def);
  def->id = player->programs[0]->prog->id;
  const auto prog = base::make<sim::CompiledProgram>(*source);
  prog->id = def->id;
  prog->def = def;
  const auto state = base::make<sim::ProgramState>(*player->programs[0]);
  state->prog = prog;
  state->granted = true;
  player->copy =
      base::make<sim::PlayerCopy>({.source = player->programs[0]->prog, .rawProg = source, .budget = 0, .state = state, .until = world->tick + 60});
}

/** Plays a match of bots that are given the new views, and compares them with the old way. */
Seen play(const Setup& setup) {
  const auto content = league::loadContent(setup.mapId, setup.modeId);
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto world = sim::createWorld(ctx, setup.seed);
  const auto types = bots::BOT_TYPES().keys().concat(bots::BUILD_BOTS().keys());
  const auto roster = content->mode->defaultBots.orElse({});
  const base::Array<base::Ref<bots::Bot>> players;
  for (double seat = 0; seat < ctx->seats; seat++) {
    const auto spec = roster[base::mod(seat, roster.length())];
    // Team A plays the mode's own bots, team B one type after the other: Programs of every kind on both sides.
    const std::string type = seat < ctx->teamSize ? spec->type : types[base::mod(seat + setup.seed, types.length())];
    players.push(bots::createBot(type, base::make<bots::BotInit>({.seat = seat,
                                                                  .team = sim::teamName(world->players[seat]->team),
                                                                  .slot = world->players[seat]->slot,
                                                                  .teamSize = ctx->teamSize,
                                                                  .seed = setup.seed,
                                                                  .tickRate = ctx->rules->tickRate,
                                                                  .windowTicks = ctx->windowTicks,
                                                                  .map = content->map,
                                                                  .balance = ctx->balance,
                                                                  .mode = content->mode,
                                                                  .pricing = content->pricing,
                                                                  .lane = spec->lane})));
  }
  Seen seen;
  const auto definitions = base::create<ShownDefinitions>();
  const auto deltas = base::create<SharedDeltas>();
  const auto prng = sim::createPrng(setup.seed);
  std::vector<Previous> previous(static_cast<std::size_t>(ctx->seats));
  for (double w = 0; w < setup.windows && world->winner == sim::WINNER_NONE; w++) {
    if (base::mod(w, 100) == 99) lendProgram(world, 0, ctx->teamSize);
    WindowViews views(ctx, world, definitions);
    const base::Array<base::Ref<sim::PlayerView>> given;
    const base::Array<std::string> givenTexts;
    const base::Array<Snapshot> sent;
    const base::Array<std::string> sentTexts;
    for (double seat = 0; seat < ctx->seats; seat++) {
      const auto view = views.forBot(seat);
      const bool compare = base::mod(w, setup.allSeatsEvery) == 0 || base::mod(w, ctx->seats) == seat;
      if (compare) {
        const auto where = base::cat(setup.modeId, " seed ", setup.seed, " window ", w, " seat ", seat);
        const auto plain = wireView(sim::buildPlayerView(ctx, world, seat));
        const auto wire = views.wire(seat);
        const auto text = base::stringify(wire->snapshot);
        test::equal(text, base::stringify(plain->snapshot), base::cat("snapshot, ", where));
        test::equal(base::stringify(base::toJson(wire->events)), base::stringify(base::toJson(plain->events)), base::cat("events, ", where));
        const auto botText = viewText(view);
        test::equal(botText, viewText(toPlayerView(plain->snapshot, plain->events)), base::cat("the bot's view, ", where));

        auto& before = previous[static_cast<std::size_t>(seat)];
        if (before.shared.has() && prng->int_(50) == 0) {
          before = {};
          seen.whole++;
        }
        const auto message = base::make<ViewMessage>({.key = !before.shared.has(), .s = wire->snapshot, .e = wire->events});
        if (before.shared.has()) {
          message->s = diffSnapshot(*before.shared, wire->snapshot, deltas);
          seen.deltas++;
        }
        test::equal(deltas->encode(*message), plainMessage(before.plain, plain->snapshot, plain->events), base::cat("message, ", where));
        before = {.shared = wire->snapshot, .plain = plain->snapshot};
        given.push(view);
        givenTexts.push(botText);
        sent.push(wire->snapshot);
        sentTexts.push(text);
        seen.compared++;
        if (view->self->programs.some([](base::Ref<sim::ProgramStateView> p) { return p->borrowed.has() && *p->borrowed; })) seen.borrowed++;
        seen.privateEvents += world->seatEvents[seat].length();
      }
      for (const auto& cmd : players[seat]->onWindow(view)) sim::submitCommand(ctx, world, seat, base::toJson(cmd));
    }
    // Whatever the bots did with their views: the parts they share with others are as they were.
    for (double i = 0; i < given.length(); i++) {
      test::equal(viewText(given[i]), givenTexts[i], "a bot changed a view");
      test::equal(base::stringify(sent[i]), sentTexts[i], "a snapshot was changed");
    }
    for (double i = 0; i < ctx->windowTicks; i++) sim::step(ctx, world);
  }
  return seen;
}

/** Writes over everything that can be reached from `value`: a bot at its worst. */
template <class T>
void scribble(T& value) {
  if constexpr (std::same_as<T, double>) {
    value = 98765;
  } else if constexpr (std::same_as<T, bool>) {
    value = !value;
  } else if constexpr (std::same_as<T, std::string>) {
    value = "scribbled";
  } else if constexpr (base::NamedEnum<T>) {
    // The kinds stay, so that the result can still be written as JSON.
  } else if constexpr (std::same_as<T, base::Json>) {
    if (value.isObject()) value.asObject().set("scribbled", 98765);
    if (value.isArray()) value.asArray().push(98765);
  } else if constexpr (base::IsMaybe<T>::value) {
    if (!value.has()) return;
    typename T::Value inner = *value;
    scribble(inner);
    value = T(inner);
  } else if constexpr (base::detail::IsRef<T>::value) {
    clEachField(*value, [](std::string_view, auto& field) { scribble(field); });
  } else if constexpr (base::detail::IsUnion<T>::value) {
    value.visit([](auto alternative) { scribble(alternative); });
  } else if constexpr (base::detail::IsArray<T>::value) {
    for (double i = 0; i < value.length(); i++) {
      typename T::Element element = value[i];
      scribble(element);
      value.set(i, element);
    }
    if (value.length() > 0) value.push(value[0]);
  } else if constexpr (base::detail::IsRecord<T>::value) {
    value.set("scribbled", 98765);
  } else {
    static_assert(false, "scribble: a kind of field no view has had so far");
  }
}

/** A value as snapshots hold them, small enough that two of them are often alike. */
base::Json randomValue(base::Ref<sim::Prng> prng, double depth) {
  const double kind = prng->int_(depth > 0 ? 9 : 6);
  if (kind == 0) return nullptr;
  if (kind == 1) return prng->int_(2) == 0;
  if (kind == 2) return prng->int_(2) == 0 ? "a" : "b";
  if (kind == 3) return prng->int_(6) == 0 ? base::NaN : prng->int_(3) / 2;
  if (kind == 4) return prng->int_(4) == 0 ? base::Json() : base::Json(1);
  if (kind == 5) return prng->int_(2) == 0 ? -0.0 : 0;
  if (kind == 6) {
    const base::JsonArray list;
    for (double i = prng->int_(3); i > 0; i--) list.push(randomValue(prng, depth - 1));
    return list;
  }
  const base::JsonObject object;
  const base::Array<std::string> names{"x", "y", "id", "7"};
  for (double i = prng->int_(4); i > 0; i--) object.set(names[prng->int_(names.length())], randomValue(prng, depth - 1));
  if (prng->int_(4) == 0) object.del("x");
  return object;
}

Snapshot around(const base::Json& whole) {
  return Snapshot{{"tick", 0},
                  {"window", 0},
                  {"timeSeconds", 0},
                  {"winner", nullptr},
                  {"self", base::JsonObject{}},
                  {"players", base::JsonArray{}},
                  {"structures", base::JsonArray{}},
                  {"entities", base::JsonArray{}},
                  {"whole", whole}};
}

}  // namespace

CL_TEST("window views: a duel, every seat in every window, equals the way seat by seat") {
  for (const auto& seed : base::Array<double>{1, 2, 3}) {
    const auto seen = play({.mapId = "backstreet", .modeId = "1v1", .seed = seed, .windows = 400, .allSeatsEvery = 1});
    test::ok(seen.compared == 800 && seen.deltas + seen.whole == 798 && seen.whole > 0, base::cat("compared ", seen.compared));
    test::ok(seen.privateEvents > 0, "seats had events of their own");
    test::ok(seen.borrowed > 0, "a copied Program was shown");
  }
}

CL_TEST("window views: two teams, in every window one seat and often all, equal the way seat by seat") {
  for (const auto& seed : base::Array<double>{4, 5}) {
    const auto seen = play({.mapId = "district", .modeId = "4v4", .seed = seed, .windows = 700, .allSeatsEvery = 35});
    test::ok(seen.compared > 800, base::cat("compared ", seen.compared));
    test::ok(seen.privateEvents > 0, "seats had events of their own");
    test::ok(seen.borrowed > 0, "a copied Program was shown");
  }
}

CL_TEST("window views: a bot that writes into its view changes nothing that people are sent, on either team") {
  const auto content = league::loadContent("district", "4v4");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto world = sim::createWorld(ctx, 6);
  const auto types = bots::BUILD_BOTS().keys();
  const auto players = world->players.map([&](base::Ref<sim::Player> player, double seat) {
    return bots::createBot(types[base::mod(seat, types.length())], base::make<bots::BotInit>({.seat = seat,
                                                                                              .team = sim::teamName(player->team),
                                                                                              .slot = player->slot,
                                                                                              .teamSize = ctx->teamSize,
                                                                                              .seed = 6,
                                                                                              .tickRate = ctx->rules->tickRate,
                                                                                              .windowTicks = ctx->windowTicks,
                                                                                              .map = content->map,
                                                                                              .balance = ctx->balance,
                                                                                              .mode = content->mode,
                                                                                              .pricing = content->pricing,
                                                                                              .lane = "mid"}));
  });
  const auto definitions = base::create<ShownDefinitions>();
  base::Array<Snapshot> before;
  base::Array<std::string> beforeTexts;
  double programs = 0;
  double events = 0;
  for (double w = 0; w < 240; w++) {
    WindowViews views(ctx, world, definitions);
    const auto hash = sim::hashWorld(world);
    const auto plain = world->players.map([&](base::Ref<sim::Player> player) { return wireView(sim::buildPlayerView(ctx, world, player->seat)); });
    const base::Array<Snapshot> sent;
    const base::Array<std::string> sentTexts;
    // In turn: all bots come before the first person, each bot before the person on its seat, after them, after all people.
    const double ahead = base::Array<double>{ctx->seats, 1, 0, -ctx->seats}[base::mod(w, 4)];
    double scribbled = 0;
    const auto scribbleUpTo = [&](double seats) {
      for (; scribbled < base::min(seats, ctx->seats); scribbled++) {
        auto view = views.forBot(scribbled);
        scribble(view);
      }
    };
    for (double seat = 0; seat < ctx->seats; seat++) {
      scribbleUpTo(seat + ahead);
      const auto where = base::cat("window ", w, " seat ", seat);
      const auto wire = views.wire(seat);
      const auto text = base::stringify(wire->snapshot);
      test::equal(text, base::stringify(plain[seat]->snapshot), base::cat("snapshot, ", where));
      test::equal(base::stringify(base::toJson(wire->events)), base::stringify(base::toJson(plain[seat]->events)), base::cat("events, ", where));
      sent.push(wire->snapshot);
      sentTexts.push(text);
      programs += world->players[seat]->programs.length();
      events += wire->events.length();
    }
    scribbleUpTo(ctx->seats);
    // What was sent is what the next delta starts from.
    for (double i = 0; i < before.length(); i++) test::equal(base::stringify(before[i]), beforeTexts[i], "the last window's snapshot");
    for (double i = 0; i < sent.length(); i++) test::equal(base::stringify(sent[i]), sentTexts[i], "this window's snapshot");
    before = sent;
    beforeTexts = sentTexts;
    test::equal(sim::hashWorld(world), hash, "the world");
    for (double seat = 0; seat < ctx->seats; seat++) {
      const auto view = toPlayerView(plain[seat]->snapshot, plain[seat]->events);
      for (const auto& cmd : players[seat]->onWindow(view)) sim::submitCommand(ctx, world, seat, base::toJson(cmd));
    }
    for (double i = 0; i < ctx->windowTicks; i++) sim::step(ctx, world);
  }
  test::ok(programs > 0 && events > 0, base::cat("Programs shown: ", programs, ", events: ", events));
}

CL_TEST("window views: a view asked for after a tick shows the world after it") {
  const auto content = league::loadContent("backstreet", "1v1");
  const auto ctx = sim::createContext(content->map, content->balance, content->mode, content->pricing);
  const auto world = sim::createWorld(ctx, 1);
  WindowViews views(ctx, world, base::create<ShownDefinitions>());
  test::equal(views.wire(0)->snapshot["tick"], 0);
  sim::step(ctx, world);
  test::equal(views.wire(0)->snapshot["tick"], 1);
  test::equal(views.forBot(1)->tick, 1);
}

CL_TEST("window views: a definition is copied once, never handed out itself, and let go with the world's") {
  const auto definitions = base::create<ShownDefinitions>();
  const auto def = base::make<sim::ProgramDef>({.id = "p", .name = "P", .root = base::JsonObject{{"block", "trg.active"}, {"n", 1.005}}});
  const auto copy = definitions->copyOf(def);
  test::ok(copy != def && copy->root.asObject() != def->root.asObject());
  test::ok(definitions->copyOf(def) == copy);
  test::equal(base::stringify(definitions->jsonOf(copy)), base::stringify(base::toJson(def)), "exact, not rounded");
  // Somebody commits a new Program again and again: the copies of those that are gone go too.
  const base::Array<base::WeakRef<sim::ProgramDef>> copies;
  for (double i = 0; i < 2000; i++) {
    const auto passing = base::make<sim::ProgramDef>({.id = "q", .name = "Q", .root = base::JsonObject{{"n", i}}});
    const auto shown = definitions->copyOf(passing);
    definitions->jsonOf(shown);
    copies.push(base::WeakRef<sim::ProgramDef>(shown));
  }
  test::ok(copies.filter([](const auto& weak) { return weak.lock() != nullptr; }).length() < 300);
  test::ok(definitions->copyOf(def) == copy, "what the world still has stays");
}

CL_TEST("deltas: a value travels exactly when its text changed") {
  const auto prng = sim::createPrng(5);
  double same = 0;
  for (double i = 0; i < 30000; i++) {
    const base::JsonArray before{randomValue(prng, 2)};
    const base::JsonArray after{randomValue(prng, 2)};
    const bool changed = base::stringify(before) != base::stringify(after);
    const auto delta = diffSnapshot(around(before), around(after));
    test::equal(delta.has("whole"), changed, base::cat(base::stringify(before), " to ", base::stringify(after)));
    if (!changed) same++;
  }
  test::ok(same > 1000 && same < 29000, base::cat("alike: ", same));
}

CL_TEST("deltas: lists that are shared are compared once, others never answered from memory") {
  const auto entity = [](double id, double x) {
    return base::Json(base::JsonObject{{"id", id}, {"x", x}});
  };
  const auto with = [&](base::JsonArray entities) {
    const auto s = around(1);
    s.set("entities", entities);
    return s;
  };
  const auto shared = base::create<SharedDeltas>();
  const auto a = with({entity(1, 1), entity(2, 1)});
  const auto b = with({entity(1, 2), entity(3, 1)});
  const auto first = shared->lists(a, b);
  test::ok(shared->lists(a.clone(), b.clone()) == first, "the same lists in the snapshots of another seat");
  test::equal(base::stringify(first), R"({"upd":[{"x":2,"id":1}],"add":[{"id":3,"x":1}],"del":[2]})");
  const auto back = shared->lists(b, a);
  test::equal(base::stringify(back), R"({"upd":[{"x":1,"id":1}],"add":[{"id":2,"x":1}],"del":[3]})");
  test::equal(base::stringify(shared->lists(a, with({entity(1, 1), entity(2, 1)}))), "{}");
  test::equal(base::stringify(diffSnapshot(a, b, shared)), base::stringify(diffSnapshot(a, b)));
}

}  // namespace cl::protocol
