// A script the player writes in the Scripts tile plays a match: the client against the native match server over
// a real socket, as tests/live/quickMatch.test.cpp, with the intents the tile sends. The package is made in the
// editor (New script, its fields, its text), checked, saved and chosen, and the room is told; the match locks it,
// and the script walks the own Operative while no hand gives an order. The HUD's chip and panel and the tile's
// locked line say so.
#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "net/loop.h"
#include "server/server.h"

#include <chrono>
#include <filesystem>

#include "base/inexact.h"

namespace cl::client {

namespace {

const char* const WALKER = R"(-- Walks a few metres east every second window and says where it went.
local cl = require("cyberlane")
local windows = 0

function on_start(init)
  cl.log("walker ready on seat " .. init.seat)
end

function on_window(view)
  windows = windows + 1
  local me = view.self
  if not me.alive then return end
  if windows % 2 == 0 then cl.move(me.x + 4, me.y) end
  if windows % 50 == 0 then cl.log("window " .. windows .. " at " .. math.floor(me.x)) end
  cl.draw_text("walker", me)
end
)";

base::Record<base::Json> intent(std::string type, base::Record<base::Json> fields = {}) {
  fields.set("type", type);
  return fields;
}

}  // namespace

CL_TEST("live: a script written in the Scripts tile walks the own Operative in a match against bots") {
  const auto options = base::make<server::ServerOptions>({});
  options->port = 0;
  options->seed = 11;
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 1000});
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  const auto server = server::startServer(options);

  const auto client = base::create<HeadlessClient>(
      base::make<ClientOptions>({.serverUrl = server->wsUrl, .transport = createNetTransport(), .store = createMemoryStore()}));

  double homeFrames = 0;
  double homeMs = 0;
  double homeMsFrames = 0;
  double matchFrames = 0;
  double runningFrames = 0;
  double loaded = 0;
  double examples = 0;
  std::string checked;
  std::string saved;
  std::string chosenNote;
  std::string lockedNote;
  std::string chip;
  std::string instructions;
  std::string timing;
  double drawn = 0;
  double startX = -1;
  double furthest = 0;
  bool asked = false;
  auto last = std::chrono::steady_clock::now();
  for (double i = 0; i < 60 * 40 && matchFrames < 60 * 15; i++) {
    net::runFor(1000.0 / 60);
    const auto at = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(at - last).count();
    last = at;
    const auto before = std::chrono::steady_clock::now();
    const base::Record<base::Json> frame = client->advance(seconds);
    const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
    const std::string screen = frame["screen"].asString();
    // What a frame at home costs with the tile open and its list built (the frames after the first opening).
    if (screen == "Home" && homeFrames >= 3) {
      homeMs += took;
      homeMsFrames++;
    }
    if (screen == "Home") {
      homeFrames++;
      const base::Json tile = frame["scripts"];
      if (homeFrames == 2) client->send(intent("ScriptsOpen", {{"open", true}}));
      if (homeFrames == 3) {
        for (const auto& row : tile["rows"].asArray())
          if (row["id"].isString() && base::startsWith(row["id"].asString(), "example:")) examples++;
        client->send(intent("ScriptNew"));
      }
      if (homeFrames == 4) {
        client->send(intent("ScriptDraftField", {{"field", "name"}, {"value", "live-walker"}}));
        client->send(intent("ScriptDraftField", {{"field", "level"}, {"value", "full"}}));
        client->send(intent("ScriptDraftText", {{"text", WALKER}}));
        client->send(intent("ScriptCheck"));
      }
      if (homeFrames == 5) {
        checked = tile["editor"]["status"].asString();
        client->send(intent("ScriptSave", {{"use", true}}));
      }
      if (homeFrames == 6) {
        saved = tile["editor"]["status"].asString();
        chosenNote = tile["note"].asString();
        client->send(intent("ScriptEditorClose"));
      }
      if (homeFrames == 10 && !asked) {
        asked = true;
        client->send(intent("QuickPlay"));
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
    if (screen != "Match") continue;
    matchFrames++;
    lockedNote = frame["scripts"]["note"].asString();
    const base::Json hud = frame["scriptHud"];
    if (hud.isObject()) {
      if (hud["panel"]["state"].isString() && hud["panel"]["state"].asString() == "running") runningFrames++;
      chip = hud["overlay"]["chip"].isString() ? hud["overlay"]["chip"].asString() : chip;
      instructions = hud["panel"]["instructions"].isString() ? hud["panel"]["instructions"].asString() : instructions;
      timing = hud["panel"]["timing"].isString() ? hud["panel"]["timing"].asString() : timing;
      drawn = base::max(drawn, hud["overlay"]["texts"].isArray() ? hud["overlay"]["texts"].asArray().length() : 0);
    }
    const double selfId = frame["self"]["entity"].asNumber();
    for (const auto& e : frame["entities"].asArray()) {
      if (e["id"].asNumber() != selfId) continue;
      const double x = e["pos"]["x"].asNumber();
      if (startX < 0) startX = x;
      furthest = base::max(furthest, x - startX);
    }
  }
  server->close();
  net::runFor(50);

  base::consoleLog(base::cat("# examples ", examples, " | check: ", checked, " | save: ", saved, " | home note: ", chosenNote,
                             " | match note: ", lockedNote, " | chip: ", chip, " | running frames ", runningFrames, " of ", matchFrames, " | ",
                             timing, " | ", instructions, " | texts drawn ", drawn, " | walked ", furthest,
                             " m | a home frame with the tile open: ", base::toFixed(homeMsFrames > 0 ? homeMs / homeMsFrames : 0, 2), " ms"));
  test::ok(examples >= 4, base::cat("the tile lists the examples that ship with the game (", examples, ")"));
  test::ok(base::startsWith(checked, "Loads and starts (on a 1v1 on Backstreet): Fully scripted"), base::cat("Check started the package: ", checked));
  test::ok(base::startsWith(saved, "Saved and chosen. Hash "), base::cat("Save and use: ", saved));
  test::equal(chosenNote, std::string("live-walker"), "the closed tile names the chosen package");
  test::equal(lockedNote, std::string("locked: live-walker"), "in the match the tile says the package is locked");
  test::ok(matchFrames >= 60 * 15, base::cat("fifteen seconds of the match were played (", matchFrames, " frames)"));
  test::ok(runningFrames > 60 * 10, base::cat("the script ran (", runningFrames, " frames with the panel saying running)"));
  test::ok(base::startsWith(chip, "live-walker · running"), base::cat("the chip: ", chip));
  test::ok(!timing.empty(), base::cat("the script's commands were sent: ", timing));
  test::ok(!instructions.empty(), base::cat("the budget line: ", instructions));
  test::ok(drawn >= 1, base::cat("what the script drew is in the frame (", drawn, " texts)"));
  test::ok(furthest > 8, base::cat("the script walked the own Operative east without a hand's order (", furthest, " m)"));
}

namespace {

const char* const KEYED_MANIFEST = R"({"name": "live-keys", "api": 1, "automation": "full", "main": "main.lua",
  "keys": [{"id": "hello", "key": "KeyV", "title": "Say hello"}]})";

const char* const KEYED_MAIN = R"(-- Says which of its keys the player pressed.
local cl = require("cyberlane")
function on_event(ev)
  if ev.type == "key" then cl.log("key " .. ev.action .. " " .. tostring(ev.down)) end
end
function on_window(view) end
)";

}  // namespace

CL_TEST("live: a package loaded from disk hears its key in a match") {
  // The package as a folder on this computer: manifest.json with a key action, main.lua.
  const std::string folder = base::cat(std::filesystem::temp_directory_path().string(), "/cl-live-keys-", base::floor(base::nowMs()));
  std::filesystem::create_directories(folder);
  base::writeTextFile(folder + "/manifest.json", KEYED_MANIFEST);
  base::writeTextFile(folder + "/main.lua", KEYED_MAIN);

  const auto options = base::make<server::ServerOptions>({});
  options->port = 0;
  options->seed = 12;
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 1000});
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  const auto server = server::startServer(options);
  const auto client = base::create<HeadlessClient>(
      base::make<ClientOptions>({.serverUrl = server->wsUrl, .transport = createNetTransport(), .store = createMemoryStore()}));

  double homeFrames = 0, matchFrames = 0, loaded = 0;
  std::string loadedNote, keyRow, log;
  bool asked = false;
  auto last = std::chrono::steady_clock::now();
  for (double i = 0; i < 60 * 30 && matchFrames < 60 * 6; i++) {
    net::runFor(1000.0 / 60);
    const auto at = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(at - last).count();
    last = at;
    const base::Record<base::Json> frame = client->advance(seconds);
    const std::string screen = frame["screen"].asString();
    if (screen == "Home") {
      homeFrames++;
      if (homeFrames == 2) client->send(intent("ScriptsOpen", {{"open", true}}));
      if (homeFrames == 3) client->send(intent("ScriptLoad", {{"path", folder}}));
      if (homeFrames == 4) {
        loadedNote = frame["scripts"]["message"].asString();
        client->send(intent("ScriptUse", {{"id", "own:live-keys"}}));
      }
      if (homeFrames == 6) {
        // The key list shows the chosen package's key after the game's (desk.ts, category scriptKeys).
        for (const auto& s : frame["settings"]["settings"].asArray())
          if (s["id"].isString() && s["id"].asString() == "script:hello")
            keyRow = base::cat(s["label"].asString(), " = ", s["key"].isString() ? s["key"].asString() : s["key"].stringify());
      }
      if (homeFrames == 8 && !asked) {
        asked = true;
        client->send(intent("QuickPlay"));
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
    if (screen != "Match") continue;
    matchFrames++;
    if (matchFrames == 120) client->send(intent("ScriptKey", {{"action", "hello"}, {"down", true}}));
    if (matchFrames == 140) client->send(intent("ScriptKey", {{"action", "hello"}, {"down", false}}));
    const base::Json lines = frame["scriptHud"]["panel"]["log"];
    if (lines.isArray()) log = lines.stringify();
  }
  server->close();
  net::runFor(50);
  std::filesystem::remove_all(folder);

  base::consoleLog(base::cat("# loaded: ", loadedNote, " | key row: ", keyRow, " | panel log: ", log));
  test::ok(base::startsWith(loadedNote, "Loaded \"live-keys\" (Fully scripted, hash "),
           base::cat("the package was loaded from its folder: ", loadedNote));
  test::ok(base::includes(keyRow, "Say hello"), base::cat("the key list shows the package's key: ", keyRow));
  test::ok(base::includes(log, "key hello true") && base::includes(log, "key hello false"),
           base::cat("the script heard its key go down and up: ", log));
}

}  // namespace cl::client
