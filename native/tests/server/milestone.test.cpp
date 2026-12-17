// The milestone of the match server: a whole match with the mode's built-in bots on every seat, from its first boundary
// to its end, must give the state hashes, the commands and the end recorded in native/tests/server/milestone/ (see the
// README there). The test plays each match on the C++ LiveMatch and compares its command log with the reference: a
// chain over all lines, and every 50th hash to name where a difference starts.
//
// CL_MILESTONE_RECORD=1 writes the references from the same matches instead, after a deliberate change to the rules,
// the bots or content/.
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>

#include "base/test.h"
#include "league/content.h"
#include "net/loop.h"
#include "server/match.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"

namespace cl::server {

namespace {

/** A clock nobody moves: the match is advanced by hand, tick by tick. */
class StillClock : public MatchClock {
 public:
  double now() override { return 0; }
  base::Ref<net::Timer> setTimeout(base::Fn<void()> /*fn*/, double /*ms*/) override { return nullptr; }
  void clearTimeout(base::Ref<net::Timer> /*handle*/) override {}
};

/** FNV-1a (32 bit, as hex) over every line of the log, each ended by a newline. */
std::string chainOf(const base::Array<std::string>& lines) {
  std::uint32_t chain = 0x811c9dc5U;
  for (const std::string& line : lines) {
    for (const char c : line) chain = (chain ^ static_cast<unsigned char>(c)) * 0x01000193U;
    chain = (chain ^ 10U) * 0x01000193U;
  }
  static const char* digits = "0123456789abcdef";
  std::string out;
  for (int shift = 28; shift >= 0; shift -= 4) out.push_back(digits[(chain >> shift) & 15U]);
  return out;
}

/** A match the milestone plays; its reference is native/tests/server/milestone/<name>.json. */
struct Milestone {
  std::string name;
  std::string mode;
  std::string map;
  double seed;
};

/** How long a match may run: an hour. */
constexpr double MAX_TICKS = 30 * 60 * 60;

std::string referencePath(const std::string& name) {
  return base::repoPath("native/tests/server/milestone/" + name + ".json");
}

/** Plays the match and gives its reference: the setup, the log's header and end, and what stands for every window. */
base::Json record(const Milestone& m) {
  const auto content = league::loadContent(m.map, m.mode);
  // As Room::botFor seats the mode's default bots.
  const auto roster = content->mode->defaultBots.orElse({});
  const auto firstLane = content->map->lanes.get(0);
  base::Array<SeatPlan> seats{};
  base::JsonArray seatsJson{};
  for (double seat = 0; seat < content->mode->teamSize * 2; seat++) {
    const auto spec = roster.get(base::mod(seat, content->mode->teamSize));
    const std::string bot = spec ? spec->type : "laner";
    const std::string lane = spec ? spec->lane : firstLane ? firstLane->id : "mid";
    seats.push(SeatPlan(base::make<SeatPlanBot>({.bot = bot, .lane = lane})));
    seatsJson.push(base::JsonObject{{"kind", "bot"}, {"bot", bot}, {"lane", lane}});
  }
  const std::string logFile =
      (std::filesystem::temp_directory_path() / base::cat("cl-milestone-", m.name, "-", base::nowMs(), ".log.jsonl")).string();
  const base::Ref<LiveMatch> match = base::create<LiveMatch>(base::make<LiveMatchOptions>({
      .content = content,
      .seed = m.seed,
      .seats = seats,
      .clock = base::Ref<MatchClock>(base::create<StillClock>()),
      .logFile = base::Null<std::string>(logFile),
  }));
  match->start();
  while (match->running && match->world->tick < MAX_TICKS) match->advance(300);
  if (match->running) match->stop();

  const base::Array<std::string> lines = base::split(base::readTextFile(logFile), "\n").filter([](std::string l) { return !l.empty(); });
  std::filesystem::remove(logFile);
  double commands = 0;
  base::JsonArray every50{};
  for (double i = 1; i < lines.length() - 1; i++) {
    const base::Json window = base::Json::parse(lines[i]);
    if (window["c"].isArray()) commands += window["c"].asArray().length();
    if (base::mod(window["w"].asNumber(), 50) == 0) every50.push(window["h"]);
  }
  return base::JsonObject{
      {"mode", m.mode},
      {"map", m.map},
      {"seed", m.seed},
      {"maxTicks", MAX_TICKS},
      {"seats", seatsJson},
      {"header", base::Json::parse(lines[0])},
      {"windows", lines.length() - 2},
      {"commands", commands},
      {"every50", every50},
      {"chain", chainOf(lines)},
      {"end", base::Json::parse(lines[lines.length() - 1])},
  };
}

void play(const Milestone& m) {
  const base::Json got = record(m);
  if (std::getenv("CL_MILESTONE_RECORD") != nullptr) {
    base::writeTextFile(referencePath(m.name), got.stringify() + "\n");
    base::consoleLog(base::cat("# ", m.name, ": recorded ", got["windows"].asNumber(), " windows, ", got["commands"].asNumber(), " commands, end ",
                               got["end"].stringify()));
    return;
  }
  const base::Json want = base::readJsonFile(referencePath(m.name));
  test::equal(got["header"].stringify(), want["header"].stringify(), "the log's header");
  // Where the first difference is, to the nearest fifty windows.
  const base::JsonArray mine = got["every50"].asArray();
  const base::JsonArray recorded = want["every50"].asArray();
  for (double k = 0; k < recorded.length(); k++) {
    if (k >= mine.length())
      test::fail(base::cat("the match ended before window ", k * 50, "; the reference has ", want["windows"].asNumber(), " windows"));
    test::equal(mine[k].asString(), recorded[k].asString(), base::cat("the state hash at window ", k * 50, " (tick ", k * 50 * 3, ")"));
  }
  test::equal(got["windows"].asNumber(), want["windows"].asNumber(), "the number of windows");
  test::equal(got["end"].stringify(), want["end"].stringify(), "the end record");
  test::equal(got["chain"].asString(), want["chain"].asString(), "the chain over every line of the log (hashes and commands of every window)");
  test::equal(got.stringify(), want.stringify(), "the rest of the reference (setup, seats, number of commands)");
  base::consoleLog(base::cat("# ", m.name, ": ", got["windows"].asNumber(), " windows, ", got["commands"].asNumber(), " commands, end ",
                             got["end"].stringify(), ": as recorded"));
}

}  // namespace

CL_TEST("a 1v1 on Backstreet, bots on both seats, from the first boundary to the end: the recorded log") {
  play({.name = "1v1-backstreet-5", .mode = "1v1", .map = "backstreet", .seed = 5});
}

CL_TEST("a 4v4 on District, bots on every seat, from the first boundary to the end: the recorded log") {
  play({.name = "4v4-district-7", .mode = "4v4", .map = "district", .seed = 7});
}

}  // namespace cl::server
