// The match logs' directory: one log and all of them together stay below their limits, the oldest go first, files of
// others are left alone, and a log that cannot be written costs no match.
#include <filesystem>
#include <string>

#include "base/test.h"
#include "server/matchlog.h"
#include "server/server.h"
#include "tests/server/helpers.h"

namespace cl::server {

/** A directory of this test's own, removed at its end. */
struct TempDir {
  std::string path;
  TempDir() {
    for (double i = 0;; i++) {
      path = (std::filesystem::temp_directory_path() / base::cat("cyberlane-logs-", i)).string();
      if (std::filesystem::create_directory(path)) return;
    }
  }
  TempDir(const TempDir&) = delete;
  TempDir& operator=(const TempDir&) = delete;
  ~TempDir() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
};

static std::string logName(double n) {
  return base::cat("backstreet-1v1-ABCD-20270101-00000", n, "-seed1.log.jsonl");
}

/** A finished log of 1000 bytes, `n` seconds after the first. */
static void oldLog(const std::string& dir, double n) {
  const std::string path = dir + "/" + logName(n);
  base::writeTextFile(path, base::repeat("x", 1000));
  std::filesystem::last_write_time(path, std::filesystem::file_time_type::clock::now() - std::chrono::seconds(3600 - static_cast<int>(n)));
}

static base::Ref<league::LogWindow> window(double w, const std::string& hash) {
  return base::make<league::LogWindow>({.w = w, .h = hash});
}

static base::Ref<league::LogHeader> header() {
  return base::make<league::LogHeader>({.type = "header",
                                        .format = league::LOG_FORMAT,
                                        .map = "backstreet",
                                        .mode = "1v1",
                                        .seed = 1,
                                        .tickRate = 30,
                                        .windowTicks = 3,
                                        .content = base::make<league::LogHeaderContent>({.map = "", .balance = "", .mode = "", .pricing = ""})});
}

CL_TEST("matchlog: the oldest logs go when all together are over the limit, other files stay") {
  const TempDir dir;
  base::writeTextFile(dir.path + "/notes.txt", base::repeat("x", 5000));
  base::writeTextFile(dir.path + "/replay.log.jsonl", base::repeat("x", 5000));
  for (const double n : {3, 1, 2, 4}) oldLog(dir.path, n);
  const auto store = base::create<MatchLogStore>(dir.path, 0, 3500);
  test::equal(store->problem, "");
  test::equal(store->deleted, 1, "over the limit at the start");
  test::ok(!base::fileExists(dir.path + "/" + logName(1)));
  const auto writer = base::create<MatchLogWriter>(dir.path + "/" + logName(5), header(), store);
  writer->window(window(0, base::repeat("a", 900)));
  test::ok(!base::fileExists(dir.path + "/" + logName(2)) && base::fileExists(dir.path + "/" + logName(4)), "the next oldest");
  for (double w = 1; w < 10; w++) writer->window(window(w, base::repeat("a", 900)));
  test::ok(!base::fileExists(dir.path + "/" + logName(4)), "all old logs");
  test::ok(base::fileExists(dir.path + "/" + logName(5)), "never the one being written");
  test::ok(writer->error.has() && base::includes(*writer->error, "limit of all logs"), "which ends at the limit instead");
  test::ok(std::filesystem::file_size(dir.path + "/" + logName(5)) <= 3500);
  test::deepEqual(base::readDir(dir.path), base::Array<std::string>{logName(5), "notes.txt", "replay.log.jsonl"});
  oldLog(dir.path, 6);
  const auto next = base::create<MatchLogWriter>(dir.path + "/" + logName(7), header(), store);
  for (double w = 0; w < 3; w++) next->window(window(w, base::repeat("a", 900)));
  test::ok(!next->error.has() && !base::fileExists(dir.path + "/" + logName(5)), "a log that is closed may go");
}

CL_TEST("matchlog: one log ends at its own limit") {
  const TempDir dir;
  const auto store = base::create<MatchLogStore>(dir.path, 2000, 0);
  const auto writer = base::create<MatchLogWriter>(dir.path + "/" + logName(1), header(), store);
  for (double w = 0; w < 10; w++) writer->window(window(w, base::repeat("a", 900)));
  test::ok(writer->error.has() && base::includes(*writer->error, "reached its limit"));
  test::ok(std::filesystem::file_size(dir.path + "/" + logName(1)) <= 2000);
}

/** One 1v1 on a server with this log directory, played until `enough` views; returns the server's log lines. */
static base::Array<std::string> play(const std::string& logDir, base::Ref<LimitsPatch> limits, bool started = true) {
  const base::Array<std::string> lines;
  const auto server = startServer(base::make<ServerOptions>({.port = 0,
                                                             .speed = 5,
                                                             .loading = base::make<LoadingTimesPatch>({.countdownMs = started ? 0.0 : 60000.0}),
                                                             .logDir = base::Null<std::string>(logDir),
                                                             .limits = limits,
                                                             .log = [=](std::string line) { lines.push(line); }}));
  try {
    const auto a = connect(server->wsUrl);
    a->send(json({{"t", "create"}, {"mode", "1v1"}, {"map", "backstreet"}}));
    a->until([&] { return a->room != base::none; });
    a->send(json({{"t", "start"}}));
    a->until([&] { return started ? a->views.length() > 20 : a->start != base::none; }, 20000, "the match is played");
    test::deepEqual(a->errors(), base::Array<std::string>{});
    a->send(json({{"t", "leave"}}));
    a->until([&] { return !a->last("lobby").isUndefined(); });
  } catch (...) {
    server->close();
    throw;
  }
  server->close();
  return lines;
}

CL_TEST("matchlog: a match is played when its log cannot be written, and the operator is told why") {
  const TempDir dir;
  // A directory below a file can be made by nobody, not even by root.
  base::writeTextFile(dir.path + "/file", "");
  const auto lines = play(dir.path + "/file/logs", base::make<LimitsPatch>({}));
  test::ok(base::includes(lines[0], "cannot write match logs to"), lines[0]);
  test::ok(lines.some([](const std::string& l) { return base::includes(l, "match ended") && base::includes(l, "incomplete: cannot write"); }));
}

CL_TEST("matchlog: a match is played to its end when its log is full") {
  const TempDir dir;
  const auto lines = play(dir.path, base::make<LimitsPatch>({.maxMatchLogBytes = 600}));
  test::ok(lines.some(
      [](const std::string& l) { return base::includes(l, "match ended") && base::includes(l, "incomplete: the log reached its limit"); }));
}

CL_TEST("matchlog: a match whose clock never ran leaves no file") {
  const TempDir dir;
  const auto lines = play(dir.path, base::make<LimitsPatch>({}), false);
  test::equal(base::readDir(dir.path).length(), 0);
  test::ok(lines.some([](const std::string& l) { return base::endsWith(l, "aborted"); }), "and no word of one");
}

}  // namespace cl::server
