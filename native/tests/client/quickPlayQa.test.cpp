// Black-box acceptance of the Home screen's QuickPlay (docs/unreal/modules/Game.md section 3, Home row;
// docs/unreal/modules/ui/menus.md section 0.6 item 3): "Play" creates a room of mode "1v1" on that mode's first map,
// with bots, and starts it at once when the room arrives and the player hosts it; without a "1v1" mode that has a map
// the default mode is played ("4v4" if present, else the first mode); a mode chosen before with ChooseMode is played
// instead, on the map of ChooseMap if that mode has it, otherwise on its first map. CreateRoom keeps creating a room
// that does not start by itself.
// Every session is the client against the real match server (tapeRecord.h); what the client sent and received is read
// from the wire, the screens from the frames the hand is shown. Servers without a "1v1" mode run on a copy of the
// repository's content with modes.json changed, made in a temporary directory and removed afterwards.
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "base/test.h"
#include "tests/client/tapeRecord.h"

namespace cl::client {

namespace {

using Intent = base::Record<base::Json>;
/** What the hand sends on the k-th frame of the Home screen after the server's modes are known; a step per frame. */
using Plan = std::vector<std::vector<Intent>>;

base::Json at(const base::Json& v, const char* key) {
  return v.isObject() ? v[key] : base::Json();
}

std::string text(const base::Json& v) {
  return v.isString() ? v.asString() : std::string();
}

Intent quickPlay() {
  return {{"type", "QuickPlay"}};
}
Intent createRoom() {
  return {{"type", "CreateRoom"}};
}
Intent chooseMode(const std::string& id) {
  return {{"type", "ChooseMode"}, {"id", id}};
}
Intent chooseMap(const std::string& id) {
  return {{"type", "ChooseMap"}, {"id", id}};
}

struct Sent {
  double f = 0;
  base::Json msg;
};

struct Run {
  std::vector<Sent> tx;              // every message the client sent, with its frame
  std::vector<Sent> rx;              // every message the server sent (views as their envelope), with the frame it arrived
  std::vector<std::string> screens;  // per frame
  double planStart = -1;             // the frame the first planned intent went in with
  double firstMatchPlayers = -1;
  base::Json welcome;

  std::vector<base::Json> sent(const std::string& t) const {
    std::vector<base::Json> out;
    for (const Sent& s : tx)
      if (text(at(s.msg, "t")) == t) out.push_back(s.msg);
    return out;
  }
  double sentAt(const std::string& t) const {
    for (const Sent& s : tx)
      if (text(at(s.msg, "t")) == t) return s.f;
    return -1;
  }
  double receivedAt(const std::string& t) const {
    for (const Sent& s : rx)
      if (text(at(s.msg, "t")) == t) return s.f;
    return -1;
  }
  base::Json received(const std::string& t) const {
    for (const Sent& s : rx)
      if (text(at(s.msg, "t")) == t) return s.msg;
    return base::Json();
  }
  int screenCount(const std::string& name, double from = 0) const {
    int n = 0;
    for (std::size_t i = static_cast<std::size_t>(from < 0 ? 0 : from); i < screens.size(); i++)
      if (screens[i] == name) n++;
    return n;
  }
  std::string screenPath() const {
    std::string out, last;
    for (const std::string& s : screens) {
      if (s == last) continue;
      out += (out.empty() ? "" : " -> ") + s;
      last = s;
    }
    return out;
  }
};

struct Seen {
  std::vector<std::string> screens;
  double planStart = -1;
  double firstMatchPlayers = -1;
};

/** Plays `plan` at home, then reports ready on the loading screen at once. */
Run play(const std::string& scenario, const Plan& plan, double seconds, base::Opt<std::string> contentDir = base::none) {
  const auto seen = std::make_shared<Seen>();
  const auto step = std::make_shared<std::size_t>(0);
  const base::Fn<TapeHand(base::Fn<double()>)> hand = [seen, step, plan](base::Fn<double()> /*random*/) -> TapeHand {
    return [seen, step, plan](base::Record<base::Json> frame, double index) {
      const base::Array<Intent> intents;
      const base::Json fr(frame);
      const std::string screen = text(fr["screen"]);
      seen->screens.push_back(screen);
      if (screen == "Home") {
        const base::Json modes = at(at(at(at(fr, "home"), "model"), "play"), "modes");
        const bool ready = modes.isArray() && modes.asArray().length() > 0;
        if (ready && *step < plan.size()) {
          if (*step == 0) seen->planStart = index + 1;  // handed in with the next frame
          for (const Intent& i : plan[*step]) intents.push(i);
          (*step)++;
        }
      }
      if (screen == "Loading") intents.push({{"type", "LoadingProgress"}, {"ready", true}});
      if (screen == "Match" && seen->firstMatchPlayers < 0) {
        const base::Json players = at(fr, "players");
        seen->firstMatchPlayers = players.isArray() ? players.asArray().length() : 0;
      }
      return intents;
    };
  };
  TapeSession session{.scenario = scenario, .hand = hand, .seconds = seconds};
  if (contentDir.has()) session.contentDir = *contentDir;
  const TapeFiles files = recordTape(session);
  Run run;
  run.screens = seen->screens;
  run.planStart = seen->planStart;
  run.firstMatchPlayers = seen->firstMatchPlayers;
  std::size_t from = 0;
  const std::string& wire = files.wire;
  while (from < wire.size()) {
    std::size_t end = wire.find('\n', from);
    if (end == std::string::npos) end = wire.size();
    const std::string line = wire.substr(from, end - from);
    from = end + 1;
    if (line.empty()) continue;
    const base::Json l = base::Json::parse(line);
    if (!at(l, "f").isNumber()) continue;
    const double f = l["f"].asNumber();
    if (at(l, "tx").isArray())
      for (const base::Json& m : l["tx"].asArray()) run.tx.push_back({f, m});
    if (at(l, "rx").isArray())
      for (const base::Json& ev : l["rx"].asArray()) {
        if (text(at(ev, "kind")) != "message") continue;
        const base::Json msg = base::Json::parse(text(ev["text"]));
        run.rx.push_back({f, msg});
        if (text(at(msg, "t")) == "welcome" && run.welcome.isUndefined()) run.welcome = msg;
      }
  }
  std::printf("# %s: screens %s\n", scenario.c_str(), run.screenPath().c_str());
  for (const Sent& s : run.tx) {
    const std::string t = text(at(s.msg, "t"));
    if (t == "create" || t == "start" || t == "join" || t == "configure") std::printf("#   f%.0f tx %s\n", s.f, s.msg.stringify().c_str());
  }
  return run;
}

/** A copy of the repository's content with modes.json replaced by what `change` makes of it; returns the directory. */
std::string contentWith(const std::function<base::JsonObject(base::JsonObject)>& change) {
  std::string dir;
  for (int i = 0;; i++) {
    dir = base::cat((std::filesystem::temp_directory_path() / "cl-quickplay-qa-").string(), i);
    if (std::filesystem::create_directory(dir)) break;
  }
  std::filesystem::copy(base::contentPath(""), dir, std::filesystem::copy_options::recursive);
  const std::string path = base::cat(dir, "/modes.json");
  const base::JsonObject modes = base::Json::parse(base::readTextFile(path)).asObject();
  base::writeTextFile(path, base::Json(change(modes)).stringify(2));
  return dir;
}

/** The ids of the modes the server's welcome lists, in its order. */
std::string welcomeModes(const Run& run) {
  std::string out;
  const base::Json modes = at(run.welcome, "modes");
  if (modes.isArray())
    for (const base::Json& m : modes.asArray()) {
      out += (out.empty() ? "" : ",") + text(at(m, "id"));
      const base::Json maps = at(m, "maps");
      out += "[";
      if (maps.isArray())
        for (const base::Json& id : maps.asArray()) out += text(id) + " ";
      out += "]";
    }
  return out;
}

/** Exactly one create, of this mode and map, with bots; exactly one start after it, at once when the room arrived. */
void expectQuickStart(const Run& run, const std::string& mode, const std::string& map) {
  const auto creates = run.sent("create");
  test::equal(static_cast<double>(creates.size()), 1.0, "exactly one create is sent");
  test::equal(text(at(creates[0], "mode")), mode, "the create's mode");
  test::equal(text(at(creates[0], "map")), map, "the create's map");
  test::ok(!text(at(creates[0], "bots")).empty(), base::cat("the create asks for bots: ", creates[0].stringify()));
  test::ok(run.sentAt("create") >= run.planStart, "the create follows the intent");
  const auto starts = run.sent("start");
  test::equal(static_cast<double>(starts.size()), 1.0, "exactly one start is sent");
  const double roomAt = run.receivedAt("room");
  test::ok(roomAt >= 0, "the room arrived");
  const base::Json room = at(run.received("room"), "room");
  test::equal(text(at(room, "mode")), mode, "the room's mode");
  test::equal(text(at(room, "map")), map, "the room's map");
  test::ok(at(room, "isHost").truthy(), "the player hosts the room");
  const double startAt = run.sentAt("start");
  test::ok(startAt >= roomAt, base::cat("the start is not sent before the room arrives (room f", roomAt, ", start f", startAt, ")"));
  test::ok(startAt - roomAt <= 1, base::cat("the start goes at once when the room arrives (room f", roomAt, ", start f", startAt, ")"));
  test::ok(run.receivedAt("start") > startAt, "the server starts the match");
  const base::Json match = at(run.received("start"), "match");
  test::equal(text(at(match, "modeId")), mode, "the match's mode");
  test::equal(text(at(match, "mapId")), map, "the match's map");
}

/** The roster of the server's start: seats per team, and how many are bots. */
struct Roster {
  int a = 0, b = 0, bots = 0, humans = 0;
};
Roster roster(const Run& run) {
  Roster r;
  const base::Json list = at(at(run.received("start"), "match"), "roster");
  if (!list.isArray()) return r;
  for (const base::Json& seat : list.asArray()) {
    const std::string team = text(at(seat, "team"));
    if (team == "A") r.a++;
    if (team == "B") r.b++;
    if (at(seat, "bot").isString()) {
      r.bots++;
    } else {
      r.humans++;
    }
  }
  std::printf("#   roster: team A %d, team B %d, bots %d, humans %d\n", r.a, r.b, r.bots, r.humans);
  return r;
}

const Run& defaultRun() {
  static const Run run = play("quickplay-default", {{quickPlay()}}, 12);
  return run;
}

}  // namespace

// ---- Requirement 1: Play with no mode chosen.

CL_TEST("quickplay qa: Play with no mode chosen creates 1v1 on backstreet with bots and starts it at once") {
  const Run& run = defaultRun();
  std::printf("#   welcome modes: %s\n", welcomeModes(run).c_str());
  test::ok(base::includes(welcomeModes(run), "1v1[backstreet ]"), "the repository's server offers 1v1 on backstreet");
  expectQuickStart(run, "1v1", "backstreet");
}

CL_TEST("quickplay qa: the duel runs as 1 vs 1, one Operative per team, the opponent a bot") {
  const Run& run = defaultRun();
  const Roster r = roster(run);
  test::equal(r.a, 1, "one seat on team A");
  test::equal(r.b, 1, "one seat on team B");
  test::equal(r.humans, 1, "the player is the only human");
  test::equal(r.bots, 1, "the opponent is a bot");
  std::printf("#   players in the first Match frame: %.0f\n", run.firstMatchPlayers);
  test::ok(run.screenCount("Match") > 0, base::cat("the match is reached: ", run.screenPath()));
  test::equal(run.firstMatchPlayers, 2.0, "two players in the match");
}

CL_TEST("quickplay qa: the room screen is not shown on the way from Home to Loading") {
  const Run& run = defaultRun();
  const int room = run.screenCount("Room", run.planStart);
  std::printf("#   frames with screen Room after QuickPlay: %d (room arrived f%.0f, server start f%.0f)\n", room, run.receivedAt("room"),
              run.receivedAt("start"));
  test::ok(run.screenCount("Loading") > 0, "Loading is reached");
  test::equal(room, 0, base::cat("no frame shows the Room screen; screens were ", run.screenPath()));
}

// ---- Requirement 3: a mode chosen before.

CL_TEST("quickplay qa: ChooseMode 4v4 with ChooseMap district plays 4v4 on district, four per team") {
  const Run run = play("quickplay-4v4", {{chooseMode("4v4")}, {chooseMap("district")}, {}, {quickPlay()}}, 8);
  expectQuickStart(run, "4v4", "district");
  const Roster r = roster(run);
  test::equal(r.a, 4, "four seats on team A");
  test::equal(r.b, 4, "four seats on team B");
}

CL_TEST("quickplay qa: ChooseMode 2v2 with ChooseMap of a map 2v2 lacks plays 2v2 on its first map") {
  const Run run = play("quickplay-2v2-wrongmap", {{chooseMode("2v2")}, {chooseMap("district")}, {}, {quickPlay()}}, 8);
  expectQuickStart(run, "2v2", "backstreet");
  const Roster r = roster(run);
  test::equal(r.a, 2, "two seats on team A");
  test::equal(r.b, 2, "two seats on team B");
}

CL_TEST("quickplay qa: ChooseMode in the same frame as QuickPlay is played") {
  const Run run = play("quickplay-2v2-sameframe", {{chooseMode("2v2"), quickPlay()}}, 8);
  expectQuickStart(run, "2v2", "backstreet");
}

CL_TEST("quickplay qa: ChooseMode with an unknown id behaves like no choice (1v1 on backstreet)") {
  const Run run = play("quickplay-unknown-mode", {{chooseMode("no-such-mode")}, {}, {quickPlay()}}, 8);
  expectQuickStart(run, "1v1", "backstreet");
}

CL_TEST("quickplay qa: ChooseMode 1v1 with ChooseMap of a map 1v1 lacks plays 1v1 on backstreet") {
  const Run run = play("quickplay-1v1-wrongmap", {{chooseMode("1v1")}, {chooseMap("district")}, {}, {quickPlay()}}, 8);
  expectQuickStart(run, "1v1", "backstreet");
}

// ---- A pending QuickPlay.

CL_TEST("quickplay qa: QuickPlay again while one is pending creates no second room and sends no second start") {
  // Two in the first frame, then one on every following frame the Home screen is still up (the room has not arrived).
  const Run run = play("quickplay-twice", {{quickPlay(), quickPlay()}, {quickPlay()}, {quickPlay()}, {quickPlay()}, {quickPlay()}}, 8);
  expectQuickStart(run, "1v1", "backstreet");
}

// ---- Requirement 4: CreateRoom.

CL_TEST("quickplay qa: CreateRoom still creates a room of the draft mode (4v4 on district) and does not start it") {
  const Run run = play("createroom", {{createRoom()}}, 8);
  const auto creates = run.sent("create");
  test::equal(static_cast<double>(creates.size()), 1.0, "exactly one create is sent");
  test::equal(text(at(creates[0], "mode")), std::string("4v4"), "the draft's default mode");
  test::equal(text(at(creates[0], "map")), std::string("district"), "the draft's default map");
  test::ok(run.receivedAt("room") >= 0, "the room arrived");
  test::equal(static_cast<double>(run.sent("start").size()), 0.0, "no start is sent");
  test::equal(run.receivedAt("start"), -1.0, "the server starts no match");
  test::ok(run.screenCount("Room") > 0, base::cat("the Room screen is shown: ", run.screenPath()));
  test::equal(run.screenCount("Loading"), 0, "Loading is not reached");
  test::equal(run.screens.back(), std::string("Room"), "the session ends in the room");
}

CL_TEST("quickplay qa: CreateRoom after ChooseMode 2v2 creates a 2v2 room and does not start it") {
  const Run run = play("createroom-2v2", {{chooseMode("2v2")}, {}, {createRoom()}}, 8);
  const auto creates = run.sent("create");
  test::equal(static_cast<double>(creates.size()), 1.0, "exactly one create is sent");
  test::equal(text(at(creates[0], "mode")), std::string("2v2"), "the chosen mode");
  test::equal(static_cast<double>(run.sent("start").size()), 0.0, "no start is sent");
  test::equal(run.screenCount("Loading"), 0, "Loading is not reached");
}

// ---- Requirement 2: servers without a "1v1" mode that has a map.

CL_TEST("quickplay qa: without a 1v1 mode Play uses the default mode 4v4") {
  const std::string dir = contentWith([](base::JsonObject modes) {
    modes.del("1v1");
    return modes;
  });
  const Run run = play("quickplay-no1v1", {{quickPlay()}}, 8, dir);
  std::filesystem::remove_all(dir);
  std::printf("#   welcome modes: %s\n", welcomeModes(run).c_str());
  test::ok(!base::includes(welcomeModes(run), "1v1"), "the server offers no 1v1");
  expectQuickStart(run, "4v4", "district");
}

CL_TEST("quickplay qa: without 1v1 and 4v4 Play uses the first mode the server lists") {
  // The first mode is put first on purpose so that "first" is told apart from "smallest" or "last".
  const std::string dir = contentWith([](base::JsonObject modes) {
    base::JsonObject out;
    out.set("4v4-human", modes["4v4-human"]);
    out.set("2v2", modes["2v2"]);
    return out;
  });
  const Run run = play("quickplay-first-mode", {{quickPlay()}}, 8, dir);
  std::filesystem::remove_all(dir);
  std::printf("#   welcome modes: %s\n", welcomeModes(run).c_str());
  test::ok(base::includes(welcomeModes(run), "4v4-human[district ],2v2[backstreet ]"), "the server lists 4v4-human first, then 2v2");
  expectQuickStart(run, "4v4-human", "district");
}

CL_TEST("quickplay qa: a 1v1 mode without maps does not count; Play uses the default mode 4v4") {
  const std::string dir = contentWith([](base::JsonObject modes) {
    const base::JsonObject duel = modes["1v1"].asObject().clone();
    duel.set("maps", base::JsonArray());
    modes.set("1v1", duel);
    return modes;
  });
  const Run run = play("quickplay-1v1-nomaps", {{quickPlay()}}, 8, dir);
  std::filesystem::remove_all(dir);
  std::printf("#   welcome modes: %s\n", welcomeModes(run).c_str());
  test::ok(base::includes(welcomeModes(run), "1v1[]"), "the server lists 1v1 without maps");
  expectQuickStart(run, "4v4", "district");
}

// ---- The first map, and ChooseMap on a mode with two maps.

namespace {
std::string twoMapDuel() {
  return contentWith([](base::JsonObject modes) {
    const base::JsonObject duel = modes["1v1"].asObject().clone();
    duel.set("maps", base::JsonArray{base::Json("district"), base::Json("backstreet")});
    modes.set("1v1", duel);
    return modes;
  });
}
}  // namespace

CL_TEST("quickplay qa: Play takes the 1v1 mode's first map (1v1 offering district, backstreet)") {
  const std::string dir = twoMapDuel();
  const Run run = play("quickplay-two-maps", {{quickPlay()}}, 8, dir);
  std::filesystem::remove_all(dir);
  std::printf("#   welcome modes: %s\n", welcomeModes(run).c_str());
  test::ok(base::includes(welcomeModes(run), "1v1[district backstreet ]"), "the server lists 1v1 with district first");
  expectQuickStart(run, "1v1", "district");
}

CL_TEST("quickplay qa: ChooseMode 1v1 with ChooseMap of its second map plays that map") {
  const std::string dir = twoMapDuel();
  const Run run = play("quickplay-two-maps-chosen", {{chooseMode("1v1")}, {chooseMap("backstreet")}, {}, {quickPlay()}}, 8, dir);
  std::filesystem::remove_all(dir);
  expectQuickStart(run, "1v1", "backstreet");
}

CL_TEST("quickplay qa: ChooseMap alone (no mode chosen) does not move Play off the 1v1 mode's first map") {
  // Requirement 1 says Play without a chosen mode takes the 1v1 mode's first map; ChooseMap only counts for a chosen
  // mode (menus.md 0.6 item 3, as playModel.ts's `quick` ignores the draft's map).
  const std::string dir = twoMapDuel();
  const Run run = play("quickplay-two-maps-maponly", {{chooseMap("backstreet")}, {}, {quickPlay()}}, 8, dir);
  std::filesystem::remove_all(dir);
  expectQuickStart(run, "1v1", "district");
}

}  // namespace cl::client
