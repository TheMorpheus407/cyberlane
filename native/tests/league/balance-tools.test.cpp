// The tools of a balance round: win rates with their intervals, the confirmation and probe lists and reports,
// the match-length line, the journal key, rule and coefficient patches through the environment, the team
// numbers of the telemetry, and the command line of the script league.
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>

#include <chrono>
#include <filesystem>
#include <memory>
#include <random>
#include <thread>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <future>

#include "base/test.h"
#include "bots/builds.h"
#include "league/cli/scripts.h"
#include "league/content.h"
#include "league/host.h"
#include "league/match.h"
#include "league/probes.h"
#include "league/scriptLeague.h"
#include "league/search/stats.h"

namespace cl::league {

namespace {
struct RunResult {
  base::Null<double> code;
  std::string out;
  std::string err;
};
CL_FIELDS(RunResult, code, out, err);
}  // namespace

static base::Ref<MatchRecord> rec(std::string a, std::string b, base::Null<std::string> winner, base::JsonObject more = {});
static base::Array<base::Ref<MatchRecord>> series(std::string type, std::string other, double n, double wins, base::JsonObject more = {});
static std::string row(std::string report, std::string name);
static base::Ref<RunResult> run(base::Array<std::string> args, base::Opt<double> limitMs = base::none, std::string stuck = "");

// Journals of the command-line test go into the league's output folder (ignored by the repository: out/).
static std::string SCRATCH() {
  static thread_local const auto value = joinPath(getEnv("CYBERLANE_TEST_SCRATCH").orElse(base::repoPath("packages/league/out")), "test-journals");
  return value;
}

/** A record of a match that never ran: only the fields the reports read carry meaning. */
static base::Ref<MatchRecord> rec(std::string a, std::string b, base::Null<std::string> winner, base::JsonObject more) {
  const auto record = base::make<MatchRecord>(
      {{a, b, 1}, "backstreet", "1v1", winner != base::none, winner, 12, base::none, base::none, {}, base::none, 1, 0, 0, 2, 100, 0, 0, 0, {0, 0},
       {0, 0},    {0, 0},       {0, 0}});
  const auto fields = base::toJson(record).asObject();
  fields.assign(more);
  return base::fromJson<base::Ref<MatchRecord>>(base::Json(fields));
}

/** `n` matches of `type` against `other`, sides alternating, of which `type` wins `wins` and loses the rest. */
static base::Array<base::Ref<MatchRecord>> series(std::string type, std::string other, double n, double wins, base::JsonObject more) {
  const base::Array<base::Ref<MatchRecord>> out{};
  for (double i = 0; i < n; i++) {
    const bool first = base::mod(i, 2) == 0;
    const bool won = i < wins;
    const base::JsonObject fields{{"seed", base::floor(i / 2) + 1}};
    fields.assign(more);
    out.push(rec(first ? type : other, first ? other : type, won == first ? "A" : "B", fields));
  }
  return out;
}

/** The row of a report that starts with `name`. */
static std::string row(std::string report, std::string name) {
  const auto line = base::split(report, "\n").find([&](std::string l) { return base::startsWith(l, name + " "); });
  test::ok(line, base::cat("a row for ", name, " in:\n", report));
  return *line;
}

// ---- 1. standing ------------------------------------------------------------------------------------------------

CL_TEST("standing: wins count one, draws and unfinished matches a half, with the Wilson interval") {
  const std::string x = "gen:x";
  const base::Array<base::Ref<MatchRecord>> records = {
      rec(x, "lua:bot-needle", "A", {{"minutes", 10}}),       rec("lua:bot-needle", x, "B", {{"minutes", 12}}),
      rec(x, "lua:bot-ghost", "B", {{"minutes", 14}}),        rec("lua:bot-ghost", x, "draw", {{"minutes", 16}}),
      rec(x, "lua:bot-ghost", base::none, {{"minutes", 18}}), rec("lua:bot-needle", "lua:bot-ghost", "A", {{"minutes", 99}}),
  };
  const auto s = standing(records, x);
  test::equal(s->games, 5);
  test::equal(s->wins, 3);
  test::equal(s->rate, 0.6);
  test::equal(s->minutes, 14);
  const auto ci = wilson(3, 5);
  test::equal(s->low, ci->low);
  test::equal(s->high, ci->high);
  test::ok(s->low < 0.6 && s->high > 0.6 && s->low > 0 && s->high < 1);
  // The reference values of the Wilson interval for 3 of 5 at 95 %.
  test::ok(base::abs(ci->low - 0.2307) < 1e-3 && base::abs(ci->high - 0.8824) < 1e-3, base::cat(ci->low, " ", ci->high));
  const auto none = standing(records, "gen:absent");
  test::deepEqual(none, base::make<StandingResult>({.games = 0, .wins = 0, .rate = 0, .low = 0, .high = 1, .minutes = 0}));
  const auto all = standing(series(x, "lua:bot-needle", 20, 20), x);
  test::equal(all->rate, 1);
  test::equal(all->high, 1);
  test::ok(all->low > 0.8);
}

// ---- 2. confirmation and probes --------------------------------------------------------------------------------

CL_TEST("lists: confirm meets every reference on both sides in every seed; probes meet their twins") {
  const base::Array<std::string> candidates = {"gen:a", "gen:b", "ts:c"};
  const base::Array<std::string> refs = {"needle", "ghost"};
  const base::Array<double> seeds = {1, 2, 3};
  const auto list = confirmList(candidates, seeds, refs);
  test::equal(list.length(), candidates.length() * refs.length() * seeds.length() * 2);
  const auto has = [&](base::Ref<Pairing> p) {
    return list.some([&](base::Ref<Pairing> q) { return q->a == p->a && q->b == p->b && q->seed == p->seed; });
  };
  for (const auto& c : candidates) {
    for (const auto& ref : refs) {
      for (const auto& seed : seeds) {
        test::ok(has(base::make<Pairing>({c, scriptType(ref), seed})), base::cat(c, " against ", ref, ", seed ", seed));
        test::ok(has(base::make<Pairing>({scriptType(ref), c, seed})), base::cat(ref, " against ", c, ", seed ", seed));
      }
    }
  }
  test::equal(base::Set<std::string>::from(list.map([](base::Ref<Pairing> p) { return base::stringify(p); })).size(), list.length(),
              "no pairing twice");
  // The default reference group is the eleven example bots.
  test::equal(confirmList({"gen:a"}, {1}).length(), 22);
  const base::Array<std::string> probes = {"aug+heal", "aug+dash"};
  const auto plist = probeList(probes, {1, 2}, twinOf);
  test::equal(plist.length(), probes.length() * 2 * 2);
  for (const auto& p : probes) {
    for (const auto& seed : base::Array<double>{1, 2}) {
      test::ok(plist.some([&](base::Ref<Pairing> q) { return q->a == "gen:" + p && q->b == "gen:aug" && q->seed == seed; }));
      test::ok(plist.some([&](base::Ref<Pairing> q) { return q->a == "gen:aug" && q->b == "gen:" + p && q->seed == seed; }));
    }
  }
}

CL_TEST("reports: formatConfirm gives above, below and open, and counts the candidates above 65 %") {
  const std::string strong = "gen:strong";
  const std::string weak = "gen:weak";
  const std::string edge = "gen:edge";
  const auto records = series(strong, scriptType("needle"), 20, 20)
                           .concat(series(strong, scriptType("ghost"), 20, 20))
                           .concat(series(weak, scriptType("needle"), 20, 0))
                           .concat(series(weak, scriptType("ghost"), 20, 0))
                           .concat(series(edge, scriptType("needle"), 6, 4))
                           .concat(series(edge, scriptType("ghost"), 4, 3));
  test::ok(standing(records, edge)->rate == 0.7 && standing(records, edge)->low < 0.65, "edge is above 65 % with an open interval");
  const auto report = formatConfirm(records, {strong, weak, edge}, {"needle", "ghost", "ram"});
  test::match(report, "^backstreet 1v1: 3 candidates against 2 reference scripts, sides swapped, 90 matches");
  test::match(report, "95 % interval");
  test::match(row(report, strong), " above ");
  test::match(row(report, strong), "40/40 +100 %");
  test::match(row(report, weak), " below ");
  test::match(row(report, edge), " open ");
  test::match(row(report, edge), "7/10 +70 %");
  // Against each reference: the edge candidate won 4 of 6 against needle and 3 of 4 against ghost.
  test::match(row(report, edge), " 67 +75$");
  test::match(report, "mean win rate 57 %; 2 of 3 candidates above 65 %, 1 of them with the whole 95 % interval above 65 %");
  test::match(report, R"(match length: mean 12\.0 minutes)");
  test::match(report, "every match ended, no script was halted");
  // A candidate without records is not counted; a halted script is a problem (edge won it: 8 of 11, still above).
  const auto halted = records.concat({rec(edge, scriptType("ghost"), "A", {{"halts", base::JsonArray{"seat 0 (x) halted at tick 9: boom"}}})});
  const auto second = formatConfirm(halted, {strong, weak, edge, "gen:absent"}, {"needle", "ghost"});
  test::match(second, "2 of 3 candidates above 65 %");
  test::match(second, R"(1 PROBLEMS:\n {2}backstreet 1v1 seed 1 gen:edge against ghost: seat 0 \(x\) halted at tick 9: boom)");
  test::equal(formatConfirm({}, {strong}), "no matches");
}

CL_TEST("reports: formatProbes gives too cheap, too dear and open, with the price of each probe") {
  const auto records =
      series("gen:aug+cheap", "gen:aug", 30, 30).concat(series("gen:aug+dear", "gen:aug", 30, 0)).concat(series("gen:aug+even", "gen:aug", 10, 5));
  const base::Record<double> prices = {{"aug+cheap", 410}, {"aug+dear", 1250}, {"aug+even", 777}, {"aug+unplayed", 5}};
  const auto report = formatProbes(records, {"aug+cheap", "aug+dear", "aug+even", "aug+unplayed"}, [&](std::string n) { return prices[n]; });
  test::match(report, "^backstreet 1v1: 4 probes, each against its twin .*, 70 matches");
  test::match(row(report, "aug+cheap"), R"(^aug\+cheap +410 +30/30 +100 % +\d+ to 100 % +too cheap )");
  test::match(row(report, "aug+dear"), R"(^aug\+dear +1250 +0/30 +0 % +0 to \d+ % +too dear )");
  test::match(row(report, "aug+even"), R"(^aug\+even +777 +5/10 +50 % +\d+ to \d+ % +open )");
  test::ok(!base::includes(report, "aug+unplayed "), "a probe without matches has no row");
  test::match(report, "every match ended, no script was halted");
  test::equal(formatProbes({}, {"aug+cheap"}, [](std::string) { return 0; }), "no matches");
}

// ---- 3. table and match length ---------------------------------------------------------------------------------

CL_TEST("reports: formatTable shows the 95 % interval and the match length; lengthLine uses the map's target") {
  const auto needle = scriptType("needle");
  const auto ghost = scriptType("ghost");
  // Needle wins the first three (as A, as B, as A) and loses the last one (ghost wins as A).
  const base::Array<base::Ref<MatchRecord>> records = {
      rec(needle, ghost, "A", {{"minutes", 9}, {"seed", 1}}),
      rec(ghost, needle, "B", {{"minutes", 12}, {"seed", 1}}),
      rec(needle, ghost, "A", {{"minutes", 14}, {"seed", 2}}),
      rec(ghost, needle, "A", {{"minutes", 17}, {"seed", 2}}),
  };
  const auto table = formatTable(records);
  const auto header = base::split(table, "\n")[1];
  test::match(header, "rate +95 % interval");
  const auto ci = wilson(3, 4);
  test::match(row(table, "needle"), base::cat(" ", base::toFixed(ci->low * 100, 0), " to ", base::toFixed(ci->high * 100, 0), " %"));
  test::match(table, R"(match length: mean 13\.0 minutes, median 14\.0, 50 % inside the target of 10 to 15 minutes, 25 % shorter, 25 % longer)");
  test::equal(lengthLine(records),
              "match length: mean 13.0 minutes, median 14.0, 50 % inside the target of 10 to 15 minutes, 25 % shorter, 25 % longer");
  const auto district = base::Array<double>{19, 25, 31, 25}.map(
      [&](double m) { return rec(needle, ghost, "A", {{"map", "district"}, {"mode", "4v4"}, {"minutes", m}}); });
  test::equal(lengthLine(district),
              "match length: mean 25.0 minutes, median 25.0, 50 % inside the target of 20 to 30 minutes, 25 % shorter, 25 % longer");
  test::match(formatTable(district), "target of 20 to 30 minutes");
  test::equal(lengthLine({}), "");
}

// ---- 4. journal key ---------------------------------------------------------------------------------------------

CL_TEST("journal: pairingKey changes with everything a match depends on; codeFingerprint is stable") {
  const auto content = loadContent("backstreet", "1v1");
  const BuildBook bookA = {{"x", bots::BUILDS()["burst"]}};
  const BuildBook bookB = {{"x", bots::BUILDS()["poke"]}};
  const auto p = base::make<Pairing>({"gen:x", scriptType("needle"), 1});
  const auto key = pairingKey(content, p, true, 60, bookA);
  test::match(key, "^[0-9a-f]+$");
  test::equal(pairingKey(content, base::make<Pairing>(*p), true, 60, {{"x", base::deepClone(bots::BUILDS()["burst"])}}), key,
              "equal input, equal key");
  const base::Record<std::string> others = {
      {"another seed", pairingKey(content, base::make<Pairing>({p->a, p->b, 2}), true, 60, bookA)},
      {"the sides swapped", pairingKey(content, base::make<Pairing>({p->b, p->a, 1}), true, 60, bookA)},
      {"another build behind gen:x", pairingKey(content, p, true, 60, bookB)},
      {"without verify", pairingKey(content, p, false, 60, bookA)},
      {"another safety limit", pairingKey(content, p, true, 30, bookA)},
      {"another mode", pairingKey(loadContent("backstreet", "2v2"), p, true, 60, bookA)},
  };
  for (const auto& [what, other] : others.entries()) test::notEqual(other, key, what);
  test::equal(base::Set<std::string>::from(others.values()).size(), others.keys().length(), "all keys differ from each other too");
  // A registered build: the key does not need a book.
  test::equal(pairingKey(content, base::make<Pairing>({"gen:burst", "augments", 1}), true, 60),
              pairingKey(content, base::make<Pairing>({"gen:burst", "augments", 1}), true, 60, {}));
  const auto print = codeFingerprint();
  test::equal(base::toJson(print).typeOf(), "string");
  test::ok(base::length(print) > 0);
  test::equal(codeFingerprint(), print);
}

// ---- 5. rule and coefficient patches through the environment ---------------------------------------------------

CL_TEST("content: CYBERLANE_BALANCE and CYBERLANE_PRICING patch the content and its fingerprints") {
  const auto balance = getEnv("CYBERLANE_BALANCE");
  const auto pricing = getEnv("CYBERLANE_PRICING");
  const auto restore = [&] {
    if (balance.has())
      setEnv("CYBERLANE_BALANCE", *balance);
    else
      deleteEnv("CYBERLANE_BALANCE");
    if (pricing.has())
      setEnv("CYBERLANE_PRICING", *pricing);
    else
      deleteEnv("CYBERLANE_PRICING");
  };
  try {
    deleteEnv("CYBERLANE_BALANCE");
    deleteEnv("CYBERLANE_PRICING");
    const auto plain = loadContent("backstreet", "1v1");
    test::equal(plain->balance->waveRules->areaDroneHits, 1, "the shipped value: the provisional recommendation of balance round 1");
    const auto droneValue = plain->pricing->coefficients["droneValue"]->value;

    setEnv("CYBERLANE_BALANCE", R"({"waveRules":{"areaDroneHits":2}})");
    const auto patched = loadContent("backstreet", "1v1");
    test::equal(patched->balance->waveRules->areaDroneHits, 2);
    test::ok(patched->balance->waveRules.has() && base::toJson(*patched->balance->waveRules).asObject().has("guardRange"));
    test::equal(patched->balance->waveRules->guardRange, plain->balance->waveRules->guardRange, "the rest of the section stays");
    test::notEqual(patched->fingerprint->balance, plain->fingerprint->balance);
    test::equal(patched->fingerprint->map, plain->fingerprint->map);
    test::equal(patched->fingerprint->pricing, plain->fingerprint->pricing);
    setEnv("CYBERLANE_BALANCE", R"({"waveRules":{"noSuchRule":1}})");
    test::throws([&] { loadContent("backstreet", "1v1"); }, R"(unknown value balance\.waveRules\.noSuchRule)");
    deleteEnv("CYBERLANE_BALANCE");

    setEnv("CYBERLANE_PRICING", R"({"droneValue":0.6})");
    const auto priced = loadContent("backstreet", "1v1");
    test::notEqual(droneValue, 0.6);
    test::equal(priced->pricing->coefficients["droneValue"]->value, 0.6);
    test::notEqual(priced->fingerprint->pricing, plain->fingerprint->pricing);
    test::equal(priced->fingerprint->balance, plain->fingerprint->balance);
    setEnv("CYBERLANE_PRICING", R"({"droneValue":"0.6"})");
    test::throws([&] { loadContent("backstreet", "1v1"); }, R"(CYBERLANE_PRICING: "droneValue" must be a number)");
    deleteEnv("CYBERLANE_PRICING");

    const auto again = loadContent("backstreet", "1v1");
    test::deepEqual(again->fingerprint, plain->fingerprint, "without the variables everything is as before");
  } catch (...) {
    restore();
    throw;
  }
  restore();
}

// ---- 6. team telemetry ------------------------------------------------------------------------------------------

CL_TEST("telemetry: a match with telemetry counts what each team did to Drones and structures") {
  const auto content = loadContent("backstreet", "1v1");
  const auto summary = runMatch(content, base::make<MatchOptions>({.seed = 1, .maxMinutes = 6, .telemetry = true}))->summary;
  const auto teams = summary->teamTelemetry;
  test::ok(teams, "teamTelemetry is there");
  test::equal(teams->length(), 2);
  test::deepEqual(teams->map([](base::Ref<TeamTelemetry> t) { return t->team; }), base::Array<double>{0, 1});
  for (const auto& t : *teams) {
    const auto numbers = t->structureDamage.values()
                             .concat(t->droneDamage.values())
                             .concat({t->droneSeconds, t->droneSecondsAtStructure, t->operativeSecondsAtStructure, t->operativeSecondsCovered});
    for (const auto& n : numbers) test::ok(base::isFinite(n) && n >= 0, base::cat("team ", t->team, ": ", base::stringify(t)));
    test::ok(t->droneSeconds > 0, base::cat("team ", t->team, " had Drones"));
    test::ok(t->droneDamage["drone"] > 0, base::cat("team ", t->team, ": its Drones hit enemy Drones"));
    test::ok(t->operativeSecondsCovered <= t->operativeSecondsAtStructure + 1e-9);
  }
  test::equal(runMatch(content, base::make<MatchOptions>({.seed = 1, .maxMinutes = 1}))->summary->teamTelemetry, base::none,
              "without telemetry there are no team numbers");
}

// ---- 7. the command line ----------------------------------------------------------------------------------------

/**
 * Runs the command line. `limitMs` is a safety net, not a measurement: a command that has not exited by then is
 * stopped, and the test fails with `stuck` as the reason.
 */
#ifdef _WIN32
// Windows has no fork: the command runs in this process, on a thread of its own (the league keeps its state per
// thread, so a fresh thread starts as fresh as a child process would), with standard output and error sent to files
// for as long as it runs. A command that does not end within the limit fails the test; its thread is left behind.
static base::Ref<RunResult> run(base::Array<std::string> args, base::Opt<double> limitMs, std::string stuck) {
  namespace fs = std::filesystem;
  std::random_device rng;
  const fs::path dir = fs::temp_directory_path();
  const std::string stem = base::cat("cl-balance-tools-", std::to_string(rng()), "-", std::to_string(rng()));
  const fs::path outFile = dir / (stem + ".out"), errFile = dir / (stem + ".err");
  const auto openFile = [](const fs::path& path) {
    int fd = -1;
    if (_wsopen_s(&fd, path.c_str(), _O_CREAT | _O_TRUNC | _O_WRONLY | _O_BINARY, _SH_DENYNO, _S_IREAD | _S_IWRITE) != 0)
      throw base::Error("could not create a file for command output");
    return fd;
  };
  const int outFd = openFile(outFile), errFd = openFile(errFile);
  std::fflush(nullptr);
  const int savedOut = _dup(1), savedErr = _dup(2);
  _dup2(outFd, 1);
  _dup2(errFd, 2);
  struct Shared {
    std::promise<int> code;
  };
  const auto shared = std::make_shared<Shared>();
  auto done = shared->code.get_future();
  std::thread([shared, args] {
    try {
      shared->code.set_value(static_cast<int>(scriptsMain(args)));
    } catch (const base::Error& e) {
      writeStderr(e.message() + "\n");
      shared->code.set_value(1);
    } catch (...) {
      shared->code.set_exception(std::current_exception());
    }
  }).detach();
  const bool ended = !limitMs.has() || done.wait_for(std::chrono::duration<double, std::milli>(*limitMs)) == std::future_status::ready;
  if (!limitMs.has()) done.wait();
  std::fflush(nullptr);
  _dup2(savedOut, 1);
  _dup2(savedErr, 2);
  _close(savedOut);
  _close(savedErr);
  _close(outFd);
  _close(errFd);
  const auto out = base::readTextFile(outFile.string());
  const auto err = base::readTextFile(errFile.string());
  std::error_code ignored;
  fs::remove(outFile, ignored);
  fs::remove(errFile, ignored);
  if (!ended)
    throw base::Error(base::cat("\"", args.join(" "), "\" did not exit within ", *limitMs / 1000,
                                " s (output so far: ", base::stringify(base::slice(out, -200)), "): ", stuck));
  return base::make<RunResult>({base::Null<double>(static_cast<double>(done.get())), out, err});
}
#else
static base::Ref<RunResult> run(base::Array<std::string> args, base::Opt<double> limitMs, std::string stuck) {
  decltype(STDOUT_FILENO) outPipe[2] = {-1, -1};
  decltype(STDERR_FILENO) errPipe[2] = {-1, -1};
  const auto closePipes = [&] {
    for (const auto fd : {outPipe[0], outPipe[1], errPipe[0], errPipe[1]}) {
      if (fd >= 0) close(fd);
    }
  };
  if (pipe(outPipe) < 0 || pipe(errPipe) < 0) {
    closePipes();
    throw base::Error("could not create pipe for command output");
  }
  std::fflush(nullptr);
  const auto child = fork();
  if (child == 0) {
    if (dup2(outPipe[1], STDOUT_FILENO) < 0 || dup2(errPipe[1], STDERR_FILENO) < 0) _exit(127);
    closePipes();
    const auto input = open("/dev/null", O_RDONLY);
    if (input < 0 || dup2(input, STDIN_FILENO) < 0) {
      writeStderr("could not ignore standard input\n");
      _exit(127);
    }
    if (input != STDIN_FILENO) close(input);
    try {
      _exit(static_cast<decltype(EXIT_SUCCESS)>(scriptsMain(args)));
    } catch (const base::Error& e) {
      writeStderr(e.message() + "\n");
      _exit(1);
    }
  }
  if (child < 0) {
    closePipes();
    throw base::Error("could not start command");
  }
  close(outPipe[1]);
  close(errPipe[1]);
  const auto readOutput = [](auto fd) {
    std::string output;
    std::string data(4096, '\0');
    for (;;) {
      const auto count = read(fd, data.data(), data.size());
      if (count == 0) break;
      if (count < 0) {
        if (errno == EINTR) continue;
        close(fd);
        throw base::Error("could not read command output");
      }
      output.append(data, 0, static_cast<std::string::size_type>(count));
    }
    close(fd);
    return output;
  };
  auto stdoutData = std::async(std::launch::async, readOutput, outPipe[0]);
  auto stderrData = std::async(std::launch::async, readOutput, errPipe[0]);
  const auto started = base::nowMs();
  auto status = 0;
  bool timedOut = false;
  for (;;) {
    const auto waited = waitpid(child, &status, limitMs.has() && !timedOut ? WNOHANG : 0);
    if (waited == child) break;
    if (waited < 0) {
      if (errno == EINTR) continue;
      throw base::Error("could not wait for command");
    }
    if (base::nowMs() - started >= *limitMs) {
      kill(child, SIGKILL);
      timedOut = true;
    } else {
      usleep(1000);
    }
  }
  const auto out = stdoutData.get();
  const auto err = stderrData.get();
  if (timedOut)
    throw base::Error(base::cat("\"", args.join(" "), "\" did not exit within ", *limitMs / 1000,
                                " s (output so far: ", base::stringify(base::slice(out, -200)), "): ", stuck));
  return base::make<RunResult>({WIFEXITED(status) ? base::Null<double>(WEXITSTATUS(status)) : base::none, out, err});
}
#endif

CL_TEST("cli: --help, help, -h and no task print the usage; an unknown task is an error") {
  for (const auto& args : base::Array<base::Array<std::string>>{{"--help"}, {"help"}, {"-h"}, {}}) {
    // The usage and nothing else: no match is started (the command used to start the completion run instead).
    // How fast it answers is measured by `npm run perf`.
    const auto r = run(args, 180000, "the usage should print without starting any match");
    test::equal(r->code, 0, base::cat(args.join(" "), ": ", r->err));
    test::ok(base::startsWith(r->out, "node packages/league/src/cli/scripts.ts <task>"), base::cat(args.join(" "), ": ", base::slice(r->out, 0, 80)));
    test::match(r->out, R"(Tasks\n {2}finish)");
    test::ok(base::endsWith(r->out, "(see packages/league/src/content.ts).\n"),
             base::cat(args.join(" "), ": the output ends with the usage: ", base::stringify(base::slice(r->out, -120))));
    test::equal(base::split(r->out, "node packages/league/src/cli/scripts.ts <task>").length(), 2, "the usage once");
  }
  const auto bad = run({"no-such-task"});
  test::equal(bad->code, 1);
  test::match(bad->err, R"(unknown task "no-such-task")");
}

CL_TEST("cli: a duel with --journal is answered from the journal the second time") {
  makeDirectory(SCRATCH());
  const auto journal = joinPath(SCRATCH(), base::cat("journal-", base::toFixed(base::nowMs() * 1e6, 0), ".jsonl"));
  const base::Array<std::string> args = {"duel", "--a", "augments", "--b", "dodger", "--seeds", "1", "--max-minutes", "2", "--journal", journal};
  const auto first = run(args);
  // Two minutes end no match: the command says so with exit code 2.
  test::equal(first->code, 2, first->err);
  test::match(first->out, R"(2 matches, \d+ game minutes; 2 played in \d+ s on 1 process, 0 taken from the journal)");
  test::equal(base::split(base::trim(base::readTextFile(journal)), "\n").length(), 2);
  const auto second = run(args);
  test::equal(second->code, 2, second->err);
  test::match(second->out, R"(0 played in \d+ s on 1 process, 2 taken from the journal)");
  const auto result = [](std::string out) {
    return base::split(out, "\n\n")[0];
  };
  test::match(result(first->out), "^backstreet 1v1: augments against dodger, 2 matches, sides swapped");
  test::equal(result(second->out), result(first->out));
  test::equal(base::split(base::trim(base::readTextFile(journal)), "\n").length(), 2, "nothing was added the second time");
}

}  // namespace cl::league
