// The neutral objectives in league matches (M5): script teams and the default bots play them, the summary counts
// what each team got, and a match with them replays to identical hashes.
#include "base/test.h"
#include "league/content.h"
#include "league/match.h"
#include "league/replay.h"
#include "league/scripts.h"

namespace cl::league {

CL_TEST("district: a script team plays camps, buffs and the Relay; the variant noobjectives leaves them alone; the replay is identical") {
  const auto content = loadContent("district", "4v4");
  const auto runScriptMatchResult = runScriptMatch(content, base::make<MatchOptions>({
                                                                .seed = 2,
                                                                .roster = teamOf(content, "lua:bot-lockdown:noobjectives"),
                                                                .rosterB = teamOf(content, "lua:bot-baseline"),
                                                                .maxMinutes = 9,
                                                            }));
  const auto log = runScriptMatchResult->log;
  const auto summary = runScriptMatchResult->summary;
  const auto scripts = runScriptMatchResult->scripts;
  test::deepEqual(haltLines(scripts), base::Array<std::string>{}, "no script was halted");
  const auto o = summary->objectives;
  test::ok(o->camps[0] > 0 && o->camps[1] > 0, base::cat("both junglers clear camps (", o->camps.join(), ")"));
  test::ok(o->buffs[1] > 0, "the team that plays the objectives collects buffs");
  test::ok(o->relayCaptures[1] > 0 && o->relaySeconds[1] > 60 && o->relayCredits[1] > 0, "and holds the Relay");
  test::deepEqual(base::Array<double>{o->relayCaptures[0], o->wreckers[0]}, base::Array<double>{0, 0}, "the team with the variant does neither");
  test::equal(o->relayCredits[0], 0);
  test::ok(o->leadByMinute.length() >= 8, "the Credit lead is noted every minute");
  test::ok(o->events.every([&](base::Ref<ObjectiveEvent> e) { return e->team == 1 || e->kind == ObjectiveEventKind::steal; }),
           "every take is team B's");
  test::match(formatSummary(summary), R"(objectives \(A:B\): camps \d+:\d+)");
  test::ok(replayMatch(content, log)->ok, "the command log replays to the same hashes");
}

CL_TEST("district: the default bots take Relay, buffs and the Wrecker in a full match, and it replays") {
  const auto content = loadContent("district", "4v4");
  const auto runMatchResult = runMatch(content, base::make<MatchOptions>({.seed = 3}));
  const auto log = runMatchResult->log;
  const auto summary = runMatchResult->summary;
  test::ok(summary->finished);
  const auto o = summary->objectives;
  test::ok(o->relayCaptures[0] + o->relayCaptures[1] >= 2, base::cat("Relay captures ", o->relayCaptures.join()));
  test::ok(o->buffs[0] > 0 && o->buffs[1] > 0, base::cat("buffs ", o->buffs.join()));
  test::ok(o->wreckers[0] + o->wreckers[1] >= 1, base::cat("Wreckers ", o->wreckers.join()));
  test::ok(o->relayCredits[0] + o->relayCredits[1] > 0);
  test::ok(replayMatch(content, log)->ok);
}

}  // namespace cl::league
