// Auto-buy in a match against bots (docs/build-orders.md): the client against the native match server over a real
// socket, as tests/live/quickMatch.test.cpp, started from the menu with the intents the Build orders tile sends.
// What the server's world holds of the own seat is read at every window boundary: each purchase must be the build
// order's entries up to some point, in the order's order, and nothing may be bought while auto-buy is off.
//
// Auto-buy once bought nothing in a match. The game's menu had no Operative, so its tile offered no
// "Auto-buy for <Operative>" and the first build order saved was put in force for none (session.cpp followFigure,
// orders.cpp adoptUnchosen). The first case is the store as it was: one build order for any Operative, none chosen.
#include "base/test.h"
#include "client/presets/autoBuyPlan.h"
#include "client/presets/entries.h"
#include "client/presets/referencePreview.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "client/shop/purchase.h"
#include "net/loop.h"
#include "protocol/presets.h"
#include "server/room.h"
#include "server/server.h"
#include "sim/types.h"

#include <chrono>

namespace cl::client {

namespace {

/** A player's library as it was stored then (client.json): one order for any Operative, no choice made. */
const char* const SAVED_ORDER_LIBRARY = R"({"version":2,"presets":[{"id":"p693c","name":"Build order","figure":null,"steps":[
"add:stride:stride","prog:stride:root.do[0]:distance:up","prog:stride:root.do[0]:distance:up","prog:stride:root.do[0]:distance:up",
"prog:stride:root.do[0]:distance:up","prog:stride:root.do[0]:distance:up","prog:stride:root.do[0]:distance:up",
"prog:stride:root.do[0]:distance:up","prog:stride:root.charges.sources[0]:seconds:up","prog:stride:root.charges.sources[0]:seconds:up",
"prog:stride:root.charges.sources[0]:seconds:up","prog:stride:root.charges.sources[0]:seconds:up",
"prog:stride:root.charges.sources[0]:seconds:up","prog:stride:root.charges.sources[0]:seconds:up","stat:weapon:up","stat:fireRate:up",
"stat:attackRange:up","stat:attackRange:up","stat:attackRange:up","stat:attackRange:up","stat:attackRange:up","stat:attackRange:up",
"stat:attackRange:up","stat:attackRange:up","add:ricochet:ricochet","prog:ricochet:root:act:trg.on_attack_hit"]}],"chosen":{}})";

base::Record<base::Json> intent(std::string type, base::Record<base::Json> fields = {}) {
  fields.set("type", type);
  return fields;
}

/** One purchase of the own seat as the server's world holds it right after. */
struct Bought {
  double tick;
  double revision;
  base::Ref<sim::BuildRequest> build;
};

struct Run {
  /** The Build orders tile at home, before Play: for whom, what it says, what is in force. */
  std::string figure, chooserLabel, chosen, note;
  base::Array<std::string> toasts;
  /** How long each of `toasts` stood, on the client's clock. */
  base::Array<double> toastMs;
  /** What a toast said while the loading screen was up. */
  base::Array<std::string> hidden;
  std::string autoBuyLabel;
  double matchFrames = 0;
  /** Match tick of the first window the client saw running. */
  double firstTick = -1;
  base::Array<Bought> bought;
};

/** Home: `home(frame, n)` is asked on every home frame and returns the intents to send; Play once it returns QuickPlay. */
Run play(base::Ref<Store> store, base::Fn<base::Array<base::Record<base::Json>>(base::Record<base::Json>, double)> home, double seconds,
         bool waitsForScreen = false) {
  Run run;
  double revision = 0;
  const auto options = base::make<server::ServerOptions>({});
  options->port = 0;
  options->seed = 21;
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 1000});
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  options->hooks = base::make<server::ServerHooks>({.boundary = [&](base::Ref<server::Room> room, base::Ref<server::LiveMatch> match) {
    for (double seat = 0; seat < room->seats.length(); seat++) {
      if (!room->seats[seat]) continue;
      const auto player = match->world->players.find([&](base::Ref<sim::Player> p) { return p->seat == seat; });
      if (!player || (*player)->revision == revision) continue;
      revision = (*player)->revision;
      const auto build = base::castJson<base::Ref<sim::BuildRequest>>(base::toJson((*player)->build));
      run.bought.push(Bought{.tick = match->world->tick, .revision = revision, .build = build});
    }
  }});
  const auto server = server::startServer(options);
  const auto client =
      base::create<HeadlessClient>(base::make<ClientOptions>({.serverUrl = server->wsUrl, .transport = createNetTransport(), .store = store}));
  client->session->startWaitsForScreen = waitsForScreen;

  double homeFrames = 0, loaded = 0;
  bool asked = false;
  auto last = std::chrono::steady_clock::now();
  for (double i = 0; i < 60 * (seconds + 20) && run.matchFrames < 60 * seconds; i++) {
    net::runFor(1000.0 / 60);
    const auto at = std::chrono::steady_clock::now();
    const double delta = std::chrono::duration<double>(at - last).count();
    last = at;
    const base::Record<base::Json> frame = client->advance(delta);
    const std::string screen = frame["screen"].asString();
    if (screen == "Home" && !asked) {
      homeFrames++;
      const base::Json orders = frame["orders"];
      run.figure = orders["figure"].asString();
      run.chooserLabel = orders["chooserLabel"].asString();
      run.note = orders["note"].asString();
      run.chosen = "";
      for (const auto& c : orders["chooser"].asArray())
        if (c["selected"].truthy()) run.chosen = c["label"].asString();
      for (const auto& sent : home(frame, homeFrames)) {
        client->send(sent);
        if (sent["type"].asString() == "QuickPlay") asked = true;
      }
    }
    if (screen == "Loading") {
      loaded = base::min(1.0, loaded + 1.0 / 30);
      const double done = base::round(loaded * 40);
      client->send(intent("LoadingProgress", {{"modelsDone", done},
                                              {"modelsTotal", 40},
                                              {"soundsDone", done},
                                              {"soundsTotal", 40},
                                              {"built", loaded >= 0.6 ? 1 : 0},
                                              {"warm", base::max(0.0, (loaded - 0.6) / 0.3)},
                                              {"settled", loaded >= 1},
                                              {"ready", loaded >= 1}}));
    }
    if (screen == "Loading" && frame["hud"].isObject() && frame["hud"]["toast"].isString() && !frame["hud"]["toast"].asString().empty())
      run.hidden.push(frame["hud"]["toast"].asString());
    if (screen != "Match") continue;
    run.matchFrames++;
    if (run.firstTick < 0 && frame["serverTick"].isNumber()) run.firstTick = frame["serverTick"].asNumber();
    const std::string toast = frame["hud"]["toast"].isString() ? frame["hud"]["toast"].asString() : "";
    if (!toast.empty() && (run.toasts.length() == 0 || run.toasts[run.toasts.length() - 1] != toast)) {
      run.toasts.push(toast);
      run.toastMs.push(0);
    }
    if (!toast.empty()) run.toastMs.set(run.toastMs.length() - 1, run.toastMs[run.toastMs.length() - 1] + delta * 1000);
    const base::Json shop = frame["shop"];
    if (shop.isObject() && shop["autoBuy"].isObject()) run.autoBuyLabel = shop["autoBuy"]["label"].asString();
  }
  server->close();
  net::runFor(50);
  return run;
}

/** The build after the order's first `count` entries, made as auto-buy makes it (a plan with Credits to spare). */
base::Ref<sim::BuildRequest> after(base::Ref<StepFinder> finder, base::Array<std::string> steps, double count) {
  auto build = base::make<sim::BuildRequest>({.augments = {}, .programs = base::Array<base::Ref<sim::ProgramDef>>{}});
  double pointer = 0;
  const auto head = steps.slice(0, count);
  while (pointer < count) {
    const auto plan = planAutoBuy(finder, build, head, pointer, 1e12);
    if (plan->pointer <= pointer) break;
    build = plan->build;
    pointer = plan->pointer;
  }
  return build;
}

/**
 * For every purchase the server holds, how many of the order's entries it is (0 when it is no run of the order's
 * first entries). The counts must rise with every purchase: the order is bought in its order.
 */
base::Array<double> prefixes(const Run& run, base::Array<std::string> steps) {
  const auto preview = referencePreview();
  const auto finder = stepFinderOf(preview);
  base::Array<double> counts;
  double from = 1;
  for (const auto& b : run.bought) {
    double found = 0;
    for (double k = from; k <= steps.length(); k++)
      if (matchesPurchase(after(finder, steps, k), b.build, preview)) {
        found = k;
        break;
      }
    counts.push(found);
    if (found > 0) from = found;
  }
  return counts;
}

std::string describe(const Run& run, base::Array<double> counts) {
  std::string out;
  for (double i = 0; i < run.bought.length(); i++)
    out += base::cat(i > 0 ? ", " : "", "tick ", run.bought[i].tick, " rev ", run.bought[i].revision, " = ", counts[i], " entries");
  return out;
}

base::Array<std::string> savedOrderSteps() {
  return base::castJson<base::Ref<protocol::PresetLibrary>>(base::Json::parse(SAVED_ORDER_LIBRARY))->presets[0]->steps;
}

}  // namespace

CL_TEST("live: a build order saved before the menu knew the player's Operative buys by itself in a quick match") {
  const auto store = createMemoryStore();
  store->set("cyberlane.presets.v1", SAVED_ORDER_LIBRARY);
  const auto run = play(
      store,
      [](base::Record<base::Json>, double n) -> base::Array<base::Record<base::Json>> {
        if (n == 6) return {intent("QuickPlay")};
        return {};
      },
      50);
  const auto steps = savedOrderSteps();
  const auto counts = prefixes(run, steps);
  base::consoleLog(base::cat("# tile: ", run.figure, " | ", run.chooserLabel, " = ", run.chosen, " | note: ", run.note, " | first tick ",
                             run.firstTick, " | purchases: ", describe(run, counts), " | toasts: ", run.toasts.join(" / "),
                             " | shop: ", run.autoBuyLabel));
  test::equal(run.figure, std::string("lux"), "the tile is for the Operative a quick match gives a player without a pick");
  test::equal(run.chooserLabel, std::string("Auto-buy for LUX"), "the tile offers the choice at home");
  test::equal(run.chosen, std::string("Build order"), "the saved order is in force for LUX without a click");
  test::equal(run.note, std::string("LUX: Build order"), "the closed tile says so");
  test::ok(run.bought.length() >= 1, base::cat("auto-buy bought (", run.bought.length(), " purchases)"));
  test::ok(run.bought.length() >= 1 && counts[0] >= 2,
           base::cat("the first purchase took the order's first entries together: ", describe(run, counts)));
  for (double i = 0; i < counts.length(); i++)
    test::ok(counts[i] > 0, base::cat("purchase ", i + 1, " is the order up to an entry: ", describe(run, counts)));
  for (double i = 1; i < counts.length(); i++)
    test::ok(counts[i] > counts[i - 1], base::cat("purchase ", i + 1, " goes on in the order: ", describe(run, counts)));
  test::ok(run.bought.length() >= 1 && run.bought[0].tick <= 30,
           base::cat("the first purchase came within the first second of the clock (tick ", run.bought.length() > 0 ? run.bought[0].tick : -1, ")"));
  test::ok(run.bought.length() >= 2, base::cat("the passive income paid the next entry later in the match: ", describe(run, counts)));
  test::ok(run.toasts.some([](std::string t) { return t == "Build order Build order: auto-buy is on (pause it in the shop)"; }) ||
               run.toasts.some([](std::string t) { return base::startsWith(t, "Auto-buy: Stride"); }),
           base::cat("the HUD said it: ", run.toasts.join(" / ")));
  test::ok(run.toasts.some([](std::string t) { return base::startsWith(t, "Auto-buy: Stride"); }),
           base::cat("the purchase was named: ", run.toasts.join(" / ")));
  const double last = counts.length() > 0 ? counts[counts.length() - 1] : 0;
  test::equal(run.autoBuyLabel, base::cat("Auto-buy ", last, "/", steps.length(), " · pause"), "the shop's control counts what the server holds");
}

CL_TEST("live: a build order made in the tile is in force at once and buys in its order; switched off, nothing is bought") {
  const base::Array<std::string> made = {"stat:weapon:up", "stat:weapon:up"};
  // The editor: two steps on the shop sheet (both paid by the starting Credits), then Save; the first order saved
  // is put to use for the Operative at hand.
  const auto edit = [](double n) -> base::Array<base::Record<base::Json>> {
    if (n == 3) return {intent("OrderNew")};
    if (n == 5 || n == 6) return {intent("ShopStep", {{"row", "stat:weapon"}, {"up", true}})};
    if (n == 9) return {intent("OrderName", {{"text", "Two steps"}}), intent("OrderSave"), intent("OrderClose")};
    return {};
  };
  const auto on = play(
      createMemoryStore(),
      [&](base::Record<base::Json>, double n) -> base::Array<base::Record<base::Json>> {
        if (n == 14) return {intent("QuickPlay")};
        return edit(n);
      },
      8);
  const auto counts = prefixes(on, made);
  base::consoleLog(base::cat("# on: ", on.chooserLabel, " = ", on.chosen, " | purchases: ", describe(on, counts),
                             " | toasts: ", on.toasts.join(" / "), " | shop: ", on.autoBuyLabel));
  test::equal(on.chosen, std::string("Two steps"), "the order saved first is in force for LUX at once");
  test::ok(on.bought.length() >= 1, base::cat("it bought (", on.bought.length(), " purchases)"));
  test::ok(counts.length() >= 1 && counts[counts.length() - 1] == 2, base::cat("both entries: ", describe(on, counts)));
  for (double i = 1; i < counts.length(); i++) test::ok(counts[i] > counts[i - 1], base::cat("in its order: ", describe(on, counts)));
  test::equal(on.autoBuyLabel, std::string("Auto-buy complete"), "the shop's control says the order is through");
  test::ok(on.toasts.some([](std::string t) { return base::startsWith(t, "Auto-buy: Weapon"); }),
           base::cat("the purchase was named: ", on.toasts.join(" / ")));

  const auto off = play(
      createMemoryStore(),
      [&](base::Record<base::Json>, double n) -> base::Array<base::Record<base::Json>> {
        // "Off: buy by hand" in the chooser (OrderTile.cpp sends the chooser's figure and an empty id).
        if (n == 11) return {intent("OrderChoose", {{"figure", "lux"}, {"id", ""}})};
        if (n == 14) return {intent("QuickPlay")};
        return edit(n);
      },
      8);
  base::consoleLog(base::cat("# off: ", off.chooserLabel, " = ", off.chosen, " | purchases ", off.bought.length(),
                             " | toasts: ", off.toasts.join(" / "), " | shop: '", off.autoBuyLabel, "'"));
  test::equal(off.chosen, std::string("Off: buy by hand"), "the tile shows auto-buy off");
  test::equal(off.bought.length(), 0.0, "with auto-buy off nothing was bought");
  test::equal(off.autoBuyLabel, std::string(""), "and the shop has no auto-buy control");
}

CL_TEST("live: what the build order says at the start is read on the match's screen, one message after the other") {
  // An order with an entry no shop has: it says that auto-buy is on, and that an entry does not fit.
  const auto store = createMemoryStore();
  store->set("cyberlane.presets.v1", R"({"version":2,"presets":[{"id":"p1","name":"Odd order","figure":null,"steps":[
"stat:weapon:up","stat:nothing:up"]}],"chosen":{}})");
  const auto run = play(
      store,
      [](base::Record<base::Json>, double n) -> base::Array<base::Record<base::Json>> {
        if (n == 6) return {intent("QuickPlay")};
        return {};
      },
      8, true);
  base::consoleLog(base::cat("# toasts: ", run.toasts.join(" / "), " | ms: ", run.toastMs.map([](double ms) { return base::round(ms); }).join(", ")));
  test::equal(run.hidden.length(), 0, base::cat("nothing is said under the loading screen: ", run.hidden.join(" / ")));
  test::ok(run.toasts.length() >= 2, "both messages came");
  test::equal(run.toasts[0], "Build order Odd order: auto-buy is on (pause it in the shop)");
  test::ok(base::startsWith(run.toasts[1], "Build order Odd order: ") && run.toasts[1] != run.toasts[0], run.toasts[1]);
  // A frame's length less: the message ends within a frame.
  test::ok(run.toastMs[0] >= 1450 && run.toastMs[1] >= 1450, "each had its time");
  // The same message again right after itself would only add to its time.
  test::ok(run.toastMs[0] < 2000 && run.toastMs[1] < 2000, "and no more than that");
  for (double k = 0; k < 2; k++)
    test::equal(run.toasts.filter([&](std::string t) { return t == run.toasts[k]; }).length(), 1, base::cat("once: ", run.toasts[k]));
}

CL_TEST("live: a script that halts under a message of the start does not swallow it") {
  const auto store = createMemoryStore();
  store->set("cyberlane.presets.v1", R"({"version":2,"presets":[{"id":"p1","name":"Odd order","figure":null,"steps":[
"stat:weapon:up","stat:nothing:up"]}],"chosen":{}})");
  // The player's script fails in its third window, while the first message stands.
  const std::string failing =
      "local windows = 0\nfunction on_window(view)\n  windows = windows + 1\n  if windows == 3 then error('broken') end\nend\n";
  const auto run = play(
      store,
      [&](base::Record<base::Json>, double n) -> base::Array<base::Record<base::Json>> {
        if (n == 2) return {intent("ScriptsOpen", {{"open", true}})};
        if (n == 3) return {intent("ScriptNew")};
        if (n == 4)
          return {intent("ScriptDraftField", {{"field", "name"}, {"value", "fails"}}), intent("ScriptDraftText", {{"text", failing}}),
                  intent("ScriptCheck")};
        if (n == 5) return {intent("ScriptSave", {{"use", true}})};
        if (n == 6) return {intent("ScriptEditorClose")};
        if (n == 10) return {intent("QuickPlay")};
        return {};
      },
      12, true);
  base::consoleLog(base::cat("# toasts: ", run.toasts.join(" / "), " | ms: ", run.toastMs.map([](double ms) { return base::round(ms); }).join(", ")));
  test::ok(run.toasts.length() >= 4, "the interrupted message, the halt, and both messages");
  test::ok(base::startsWith(run.toasts[0], "Build order Odd order: "), run.toasts[0]);
  test::ok(run.toastMs[0] < 1450, "the halt cut the first message short");
  test::ok(!base::startsWith(run.toasts[1], "Build order"), base::cat("the halt: ", run.toasts[1]));
  test::equal(run.toasts[2], run.toasts[0], "the interrupted message comes again");
  test::ok(base::startsWith(run.toasts[3], "Build order Odd order: ") && run.toasts[3] != run.toasts[2], run.toasts[3]);
  test::ok(run.toastMs[1] >= 4900, "the halt had its time");
  test::ok(run.toastMs[2] >= 1450 && run.toastMs[3] >= 1450, "and so had both messages");
}

}  // namespace cl::client
