// The feel numbers (src/feel.ts) agree with what the match itself reports, and the report's spreads are right.
#include "league/feel.h"
#include "base/test.h"
#include "league/content.h"
#include "league/feelReport.h"
#include "league/match.h"
#include "sim/types.h"

namespace cl::league {

namespace {
struct PlayedResult {
  base::Ref<MatchFeel> feel;
  base::Ref<MatchSummary> summary;
};
CL_FIELDS(PlayedResult, feel, summary);
}  // namespace

static base::Ref<PlayedResult> played(double minutes);

static base::Ref<PlayedResult> played(double minutes) {
  const auto content = loadContent("backstreet", "1v1");
  base::Null<base::Ref<FeelCollector>> collector = base::none;
  base::Null<base::Ref<sim::World>> world = base::none;
  const auto summary = runMatch(content, base::make<MatchOptions>({
                                             .seed = 3,
                                             .maxMinutes = minutes,
                                             .keepLog = false,
                                             .observe = base::Fn<base::Ref<MatchObserver>(base::Ref<sim::MatchContext>, base::Ref<sim::World>)>(
                                                 [&](base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> w) {
                                                   world = w;
                                                   collector = createFeel(ctx, w);
                                                   return *collector;
                                                 }),
                                         }))
                           ->summary;
  test::ok(collector.has() && world.has());
  return base::make<PlayedResult>({.feel = (*collector)->result(*world), .summary = summary});
}

CL_TEST("feel: Credits, time and deaths of a short match add up to what the match reports") {
  const auto playedResult = played(5);
  const auto feel = playedResult->feel;
  const auto summary = playedResult->summary;
  test::equal(feel->seconds, summary->durationSeconds);
  test::equal(feel->seats.length(), summary->players.length());
  const auto content = loadContent("backstreet", "1v1");
  const auto overrides = content->mode->balanceOverrides;
  const auto credits = overrides ? overrides->get("credits").orElse(base::Json{}) : base::Json{};
  const auto passive = credits.isNullish() ? base::Json{} : credits["passivePerSecond"];
  const double passivePerSecond = passive.isNullish() ? content->balance->credits->passivePerSecond : passive.asNumber();
  for (const auto& seat : feel->seats) {
    const auto player = summary->players[seat->seat];
    test::equal(seat->slices.reduce([&](double n, base::Ref<Slice> s) { return n + s->earned; }, 0.0), player->creditsEarned,
                "the slices hold everything the seat earned");
    test::equal(seat->slices.length(), base::ceil(feel->seconds / SLICE_SECONDS));
    test::ok(base::abs(seat->slices[0]->passive - passivePerSecond * SLICE_SECONDS) <= passivePerSecond,
             base::cat("passive income of a full slice: ", seat->slices[0]->passive));
    for (const auto& s : seat->slices) test::ok(s->lastHits + s->takedowns <= s->earned, "sources never exceed the slice");
    test::ok(base::abs(seat->aliveSeconds + seat->deadSeconds - feel->seconds) < 0.2, "alive and dead time are the whole match");
    test::equal(seat->deaths.length(), player->deaths);
    for (const auto& d : seat->deaths) test::ok(d->respawnSeconds > 0 && d->second <= feel->seconds);
    test::ok(seat->idleSeconds <= seat->aliveSeconds + 0.1 && seat->baseSeconds <= seat->aliveSeconds + 0.1);
    test::ok(seat->unspentShare >= 0 && seat->unspentShare <= 1);
    test::equal(seat->priceAt.length(), 2, "prices were noted at minutes 2 and 4");
    test::ok(seat->lastHits <= player->lastHits);
    for (const auto& t : seat->trips) test::ok(t->second <= feel->seconds && (!t->awaySeconds.has() || *t->awaySeconds >= 0));
  }
  test::equal(feel->kills, summary->players.reduce([&](double n, base::Ref<PlayerSummary> p) { return n + p->deaths; }, 0.0));
  test::equal(feel->structures.length(), summary->structures.filter([&](base::Ref<StructureEvent> s) { return s->change == "destroyed"; }).length());
  test::equal(feel->referenceTtk.length(), 1, "one reference at minute 3");
  test::ok(feel->referenceTtk[0]->seconds > 3 && feel->referenceTtk[0]->seconds < 30, base::cat(feel->referenceTtk[0]->seconds, " s"));
}

CL_TEST("feel: the same match gives the same numbers") {
  test::deepEqual(played(2)->feel, played(2)->feel);
}

CL_TEST("feel report: spreads and shares of a made-up sample") {
  const auto s = spread({1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11});
  test::deepEqual(base::Array<double>{s->n, s->p10, s->median, s->p90, s->mean}, base::Array<double>{11, 2, 6, 10, 6});
  test::equal(spread({})->n, 0);
  const auto feel = played(2)->feel;
  const auto record = base::make<FeelRecord>(
      {.map = "backstreet", .mode = "1v1", .seed = 3, .bots = {"laner", "laner"}, .winner = base::none, .finished = false, .feel = feel});
  const auto report = aggregate({record, record});
  test::equal(report->matches, 2);
  test::equal(report->unfinished, 2);
  test::equal(report->spreads["match length, minutes"]->n, 2);
  test::equal(report->spreads["match length, minutes"]->median, feel->seconds / 60);
  test::equal(report->shares["matches without a kill"]->of, 2);
  test::ok(report->byBot.keys().includes("laner"));
  test::match(formatFeel(report, "title"), R"(^title\n2 matches, 2 not finished)");
}

}  // namespace cl::league
