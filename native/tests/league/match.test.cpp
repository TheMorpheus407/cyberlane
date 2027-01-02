#include "league/match.h"
#include "base/test.h"
#include "bots/index.h"
#include "league/args.h"
#include "league/content.h"
#include "league/log.h"
#include "league/replay.h"

namespace cl::league {

CL_TEST("args: options, flags, positionals and seed lists") {
  const auto a = parseArgs({"--map", "district", "--seed=7", "--no-log", "file.jsonl"});
  test::deepEqual(a->options, base::Record<std::string>{{"map", "district"}, {"seed", "7"}, {"no-log", "true"}});
  test::deepEqual(a->positional, base::Array<std::string>{"file.jsonl"});
  test::equal(intOption(a, "seed", 1), 7);
  test::equal(intOption(a, "missing", 42), 42);
  test::throws([&] { intOption(parseArgs({"--seed", "x"}), "seed", 1); }, "must be an integer");
  test::deepEqual(seedList("1-3,7,10-11"), base::Array<double>{1, 2, 3, 7, 10, 11});
  test::throws([&] { seedList("5-2"); }, "invalid seed list");
}

CL_TEST("content: loads map, balance and mode, and refuses mismatches") {
  const auto c = loadContent("backstreet", "1v1");
  test::equal(c->map->id, "backstreet");
  test::equal(c->mode->teamSize, 1);
  test::match(c->fingerprint->balance, "^[0-9a-f]{16}$");
  test::throws([&] { loadContent("backstreet", "4v4"); }, "not played on backstreet");
  test::throws([&] { loadContent("district", "9v9"); }, "unknown mode");
  test::throws([&] { loadContent("../secrets", "1v1"); }, "invalid map id");
}

CL_TEST("formatTime: match time as minutes and seconds") {
  test::equal(formatTime(0, 30), "0:00");
  test::equal(formatTime(30 * 65, 30), "1:05");
  test::equal(formatTime(30 * 60 * 25 + 29, 30), "25:00");
}

CL_TEST("match: a Backstreet 1v1 runs to a destroyed Core and reports it") {
  const auto content = loadContent("backstreet", "1v1");
  const auto runMatchResult = runMatch(content, base::make<MatchOptions>({.seed = 3}));
  const auto log = runMatchResult->log;
  const auto summary = runMatchResult->summary;
  test::equal(summary->finished, true);
  test::equal(summary->aborted, false);
  test::ok(summary->winner == "A" || summary->winner == "B" || summary->winner == "draw");
  test::ok(summary->durationSeconds > 60 && summary->durationSeconds < 90 * 60);
  test::equal(summary->players.length(), 2);
  for (const auto& p : summary->players) {
    test::equal(p->credits + p->creditsSpent, p->creditsEarned);
    test::ok(p->lastHits >= 0 && p->kills >= 0);
  }
  const std::string loser = summary->winner == "A" ? "B" : "A";
  const auto last = summary->structures[summary->structures.length() - 1];
  test::deepEqual(base::Array<std::string>{last->structure, last->change}, base::Array<std::string>{base::cat(loser, ".core"), "destroyed"});
  test::ok(
      summary->structures.some([&](base::Ref<StructureEvent> e) { return e->structure == base::cat(loser, ".mid.gate") && e->change == "down"; }),
      "the Gate fell before the Core");
  test::equal(log->windows.length(), summary->windows);
  test::equal(log->end["winner"], base::toJson(summary->winner));
  test::equal(log->end["h"], summary->finalHash);
  // How fast a match runs against the machine's clock is measured by `npm run perf` on a quiet machine; here only
  // that the summary reports it.
  test::ok(base::isFinite(summary->gameMinutesPerSecond) && summary->gameMinutesPerSecond > 0,
           base::cat("game minutes per second: ", summary->gameMinutesPerSecond));
  test::match(formatSummary(summary), "backstreet 1v1 seed 3: winner [AB]");
}

CL_TEST("match: the same seed gives the same match, another seed another one") {
  const auto content = loadContent("backstreet", "1v1");
  const auto a = runMatch(content, base::make<MatchOptions>({.seed = 5}));
  const auto b = runMatch(content, base::make<MatchOptions>({.seed = 5}));
  const auto c = runMatch(content, base::make<MatchOptions>({.seed = 6}));
  test::equal(serialiseLog(a->log), serialiseLog(b->log), "identical hashes and commands in every window");
  test::notEqual(a->summary->finalHash, c->summary->finalHash);
}

CL_TEST("match: a bot gets what it sees by handle, not in the order in which it was made") {
  struct Watcher : bots::Bot {
    base::Ref<bots::Bot> inner;
    double* views;
    double* unsorted;
    Watcher(base::Ref<bots::Bot> inner, double* views, double* unsorted) : inner(inner), views(views), unsorted(unsorted) {}
    base::Array<sim::Command> onWindow(base::Ref<sim::PlayerView> view) override {
      ++*views;
      const auto entities = view->entities;
      for (double i = 1; i < entities.length(); i++)
        if (entities[i - 1]->id >= entities[i]->id) {
          ++*unsorted;
          break;
        }
      return inner->onWindow(view);
    }
  };
  double views = 0;
  double unsorted = 0;
  runMatch(loadContent("backstreet", "1v1"),
           base::make<MatchOptions>({.seed = 3, .maxMinutes = 3, .createBot = [&](base::Ref<BotSpec> spec, base::Ref<bots::BotInit> init) {
                                       return base::Ref<bots::Bot>(base::create<Watcher>(bots::createBot(spec->type, init), &views, &unsorted));
                                     }}));
  test::ok(views > 1000);
  test::equal(unsorted, 0);
}

CL_TEST("replay: a log reproduces every window hash without bots") {
  const auto content = loadContent("backstreet", "2v2");
  const auto runMatchResult = runMatch(content, base::make<MatchOptions>({.seed = 2}));
  const auto log = runMatchResult->log;
  const auto summary = runMatchResult->summary;
  const auto fromDisk = parseLog(serialiseLog(log));
  test::deepEqual(fromDisk, log, "the log survives being written and read");
  const auto r = replayMatch(content, fromDisk);
  test::deepEqual(r->problems, base::Array<std::string>{});
  test::equal(r->ok, true);
  test::equal(r->windowsChecked, log->windows.length());
  test::equal(r->finalHash, summary->finalHash);
  test::equal(r->winner, summary->winner);
}

CL_TEST("replay: a tampered log is detected at the window where it diverges") {
  const auto content = loadContent("backstreet", "1v1");
  const auto log = runMatch(content, base::make<MatchOptions>({.seed = 4}))->log;
  const auto tampered = parseLog(serialiseLog(log));
  const double index = tampered->windows.findIndex([&](base::Json w, double i) {
    return i > 200 && !w["c"].isUndefined() && w["c"].asArray().some([&](base::Json c) { return c[2]["type"] == "move"; });
  });
  const auto entry = tampered->windows[index];
  for (const auto& c : entry["c"].isNullish() ? base::JsonArray{} : entry["c"].asArray()) {
    if (c[2]["type"] == "move") {
      c.asArray().set(2, base::JsonObject{{"type", "move"}, {"x", c[2]["x"].asNumber() + 2}, {"y", c[2]["y"]}});
    }
  }
  const auto r = replayMatch(content, tampered);
  test::equal(r->ok, false);
  test::ok(r->firstMismatch.asNumber() > entry["w"].asNumber() && r->firstMismatch.asNumber() <= entry["w"].asNumber() + 3,
           base::cat("diverged at window ", r->firstMismatch, ", changed ", entry["w"]));
  test::notEqual(r->expected, r->actual);
}

CL_TEST("replay: changed content is reported") {
  const auto content = loadContent("backstreet", "1v1");
  const auto log = runMatch(content, base::make<MatchOptions>({.seed = 4, .maxMinutes = 2}))->log;
  const auto other = loadContent("backstreet", "1v1");
  other->balance->operative->attack->damage += 1;
  other->fingerprint->balance = "0000000000000000";
  const auto r = replayMatch(other, log);
  test::equal(r->ok, false);
  test::ok(r->problems.some([&](std::string p) { return base::RegExp("balance.json differs").test(p); }));
}

CL_TEST("match: the safety limit stops a match and marks it as failed") {
  const auto runMatchResult = runMatch(loadContent("backstreet", "1v1"), base::make<MatchOptions>({.seed = 1, .maxMinutes = 2}));
  const auto log = runMatchResult->log;
  const auto summary = runMatchResult->summary;
  test::equal(summary->finished, false);
  test::equal(summary->aborted, true);
  test::equal(summary->winner, base::none);
  test::equal(summary->duration, "2:00");
  test::equal(log->end["aborted"], true);
  test::match(formatSummary(summary), R"(ABORTED by the safety limit \(failed run\))");
}

CL_TEST("match: a District 4v4 with eight bots ends with a destroyed Core and replays identically") {
  const auto content = loadContent("district", "4v4");
  const auto runMatchResult = runMatch(content, base::make<MatchOptions>({.seed = 1}));
  const auto log = runMatchResult->log;
  const auto summary = runMatchResult->summary;
  test::equal(summary->finished, true);
  test::equal(summary->players.length(), 8);
  test::deepEqual(summary->players.map([&](base::Ref<PlayerSummary> p) { return p->bot; }),
                  base::Array<std::string>{"laner", "laner", "denier", "jungler", "laner", "laner", "denier", "jungler"});
  test::ok(summary->players.filter([&](base::Ref<PlayerSummary> p) { return p->bot == "jungler"; }).every([&](base::Ref<PlayerSummary> p) {
    return p->campKills > 0;
  }),
           "junglers cleared camps");
  test::ok(summary->players.some([&](base::Ref<PlayerSummary> p) { return p->denies > 0; }), "a denier denied");
  test::ok(summary->structures.some([&](base::Ref<StructureEvent> e) { return base::endsWith(e->structure, ".core") && e->change == "destroyed"; }));
  const auto r = replayMatch(content, log);
  test::deepEqual(r->problems, base::Array<std::string>{});
}

CL_TEST("match: the roster must fit the team size") {
  test::throws(
      [&] { runMatch(loadContent("backstreet", "1v1"), base::make<MatchOptions>({.seed = 1, .roster = base::Array<base::Ref<BotSpec>>{}})); },
      "roster needs 1 bots");
}

}  // namespace cl::league
