// The league's search: the generator makes legal builds and is reproducible, mutation and crossover keep builds
// legal, the statistics are right, the pool remembers matches in its journal, an evaluation stops early for
// clear cases, and the report names the price terms of a build.
#include "league/search/search.h"
#include "base/fspath.h"
#include "base/inexact.h"
#include "base/test.h"
#include "bots/builds.h"
#include "league/content.h"
#include "league/host.h"
#include "league/search/evaluate.h"
#include "league/search/genome.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"
#include "league/search/report.h"
#include "league/search/setup.h"
#include "league/search/stats.h"
#include "sim/math/prng.h"

#include <filesystem>

namespace cl::league {

static base::Ref<sim::Preview> preview() {
  static thread_local const auto value = previewFor("backstreet", "1v1");
  return value;
}

/** A folder of this run alone: the suites of two compilers may run at the same time. */
static std::string TMP() {
  static thread_local const auto value =
      base::fsGenericString(std::filesystem::temp_directory_path() / base::cat("cl-league-", base::floor(base::nowMs() * 1000)));
  return value;
}

CL_TEST("search: random Programs are legal, cover the block axes, and the generator is reproducible") {
  const auto rng = sim::createPrng(11);
  const base::Set<std::string> blocks;
  for (double i = 0; i < 400; i++) {
    const auto def = randomProgram(rng, "p1");
    const auto r = preview()->validate(base::toJson(def));
    test::ok(r->program, base::cat("random Program ", i, " is legal: ", r->errors.join(" | ")));
    for (const auto& n : r->program->nodes) blocks.add(n->block);
  }
  for (const auto& id : base::Array<std::string>{
           "act.active", "act.passive", "act.channel", "act.toggle",        "del.target_enemy", "del.line",     "del.circle",   "del.nova",
           "del.cone",   "del.attack",  "wld.zone",    "cc.stun",           "cc.root",          "cc.slow",      "dmg.direct",   "dmg.dot",
           "def.shield", "def.heal",    "mob.dash",    "trg.on_attack_hit", "rch.hit",          "rch.last_hit", "rch.distance", "hit.pierce"}) {
    test::ok(blocks.has(id), base::cat("the generator uses ", id));
  }
  test::ok(blocks.size() >= 40, base::cat(blocks.size(), " different blocks"));
  const auto a = randomLegalGenome(sim::createPrng(5), preview());
  const auto b = randomLegalGenome(sim::createPrng(5), preview());
  test::equal(genomeKey(a), genomeKey(b), "same seed, same build");
  test::notEqual(genomeKey(a), genomeKey(randomLegalGenome(sim::createPrng(6), preview())));
}

CL_TEST("search: mutation and crossover give legal builds that differ from their parents; Programs get combined") {
  const auto rng = sim::createPrng(3);
  double combined = 0;
  for (double i = 0; i < 60; i++) {
    const auto a = randomLegalGenome(rng, preview());
    const auto b = randomLegalGenome(rng, preview());
    const auto m = mutate(rng, a, preview());
    test::ok(isLegal(m, preview()));
    test::notEqual(genomeKey(m), genomeKey(a));
    const auto c = crossover(rng, a, b, preview());
    test::ok(isLegal(c, preview()));
    const auto ids = programsOf(c).map([&](base::Ref<sim::ProgramDef> p) { return p->id; });
    test::equal(base::Set<std::string>::from(ids).size(), ids.length(), "ids are unique within a build");
    if (ids.filter([&](std::string id) { return id != "uplink"; }).length() >= 2) combined++;
  }
  test::ok(combined > 20, base::cat(combined, " of 60 children carry several Programs"));
  // A registered build survives the round trip, and its description names its blocks.
  const auto burst = fromBuildSpec(bots::BUILDS()["burst"]);
  test::deepEqual(toBuildSpec(burst, "x")->opening, bots::BUILDS()["burst"]->opening);
  test::match(describeGenome(burst), R"(cc\.stun\(seconds 0\.8\))");
  test::ok(blocksOf(burst).includes("del.target_enemy"));
}

CL_TEST("search: a purchase order and a budget give the build owned at that point") {
  const auto g = fromBuildSpec(bots::BUILDS()["burst"]);
  const auto early = buildAt(g, 900, preview());
  const auto late = buildAt(g, 4500, preview());
  test::deepEqual(early->programs.map([&](base::Ref<sim::ProgramDef> p) { return p->id; }), base::Array<std::string>{"spike", "uplink"});
  test::ok(early->price <= 900 && late->price <= 4500 && late->price > 3500, base::cat(early->price, " ", late->price));
  test::deepEqual(late->programs.map([&](base::Ref<sim::ProgramDef> p) { return p->id; }), base::Array<std::string>{"spike", "uplink", "lock"});
  test::ok(late->augments.get("compute").orElse(0) >= 2, "the cycle continues after the opening");
  const auto plain = buildAt(augmentGenome({"weapon", "integrity"}), 1000, preview());
  test::ok(plain->programs.length() == 0 && plain->price > 700);
}

CL_TEST("search: statistics: Wilson interval, price slope, ridge regression, quantiles") {
  const auto ci = wilson(50, 100);
  test::ok(base::abs(ci->low - 0.4038) < 0.001 && base::abs(ci->high - 0.5962) < 0.001, base::stringify(ci));
  test::deepEqual(wilson(0, 0), base::make<Interval>({.low = 0, .high = 1}));
  test::ok(wilson(16, 16)->low > 0.79 && wilson(0, 16)->high < 0.21);
  // Wins that follow the price ratio give a positive slope; coin flips give none.
  const base::Array<double> x;
  const base::Array<double> y;
  const base::Array<double> flat;
  const auto rng = sim::createPrng(1);
  for (double i = 0; i < 2000; i++) {
    const double r = rng->next() - 0.5;
    x.push(r);
    y.push(rng->next() < 1 / (1 + base::inexact::exp(-4 * r)) ? 1 : 0);
    flat.push(rng->next() < 0.5 ? 1 : 0);
  }
  test::ok(base::abs(fitPriceSlope(x, y) - 4) < 0.8, base::str(fitPriceSlope(x, y)));
  test::ok(base::abs(fitPriceSlope(x, flat)) < 0.5);
  const auto b = ridge({{1, 0}, {0, 1}, {1, 1}, {2, 1}}, {2, -1, 1, 3}, {1, 1, 1, 1}, 1e-9);
  test::ok(base::abs(b[0] - 2) < 1e-6 && base::abs(b[1] + 1) < 1e-6, base::stringify(b));
  test::equal(quantile({1, 2, 3, 4, 5}, 0.5), 3);
  test::equal(quantile({1, 2, 3, 4, 5}, 0.9), 4.6);
}

CL_TEST("search: a job is plain data, its result is deterministic, and its key follows what it depends on") {
  const auto job = base::make<MatchJob>({.map = "backstreet",
                                         .mode = "1v1",
                                         .seed = 4,
                                         .a = base::make<TeamSpec>({.name = "burst"}),
                                         .b = searchTeamOf("cand", fromBuildSpec(bots::BUILDS()["poke"])),
                                         .sampleMinutes = {3, 6},
                                         .maxMinutes = 40});
  const auto one = runJob(job);
  const auto two = runJob(base::deepClone(job));
  const auto oneCopy = base::make<MatchOutcome>(*one);
  oneCopy->wallSeconds = 0;
  const auto twoCopy = base::make<MatchOutcome>(*two);
  twoCopy->wallSeconds = 0;
  test::deepEqual(oneCopy, twoCopy);
  test::ok(one->winner == MatchOutcomeWinner::A || one->winner == MatchOutcomeWinner::B);
  test::ok(one->a->price[0] > 500 && one->b->price[0] > 500 && one->b->casts > 0, "both sides bought and the candidate cast its Programs");
  test::equal(jobKey(job), jobKey(base::deepClone(job)));
  const auto seeded = base::make<MatchJob>(*job);
  seeded->seed = 5;
  test::notEqual(jobKey(job), jobKey(seeded));
  const auto repriced = base::make<MatchJob>(*job);
  repriced->coefficients = base::Record<double>{{"stunPerSecond", 150}};
  test::notEqual(jobKey(job), jobKey(repriced));
  // Coefficients given with the job change prices in that match.
  const auto dearJob = base::make<MatchJob>(*job);
  dearJob->coefficients = base::Record<double>{{"creditsPerValue", 3.2}};
  const auto dear = runJob(dearJob);
  test::ok(dear->a->price[1] != one->a->price[1] || dear->winner != one->winner || dear->minutes != one->minutes);
}

CL_TEST("search: the pool never uses more than twelve workers, eight unless asked, answers in job order, and resumes from its journal") {
  test::equal(MAX_WORKERS, 12);
  test::ok(workerCount(64) <= 12 && workerCount(base::none) <= 8 && workerCount(2) <= 2 && workerCount(0) == 0);
  makeDirectory(TMP());
  const auto journal = joinPath(TMP(), "journal.jsonl");
  base::writeTextFile(journal, "");
  const auto jobs = base::Array<double>{1, 2, 3, 4}.map([&](double seed) {
    return base::make<MatchJob>({.map = "backstreet",
                                 .mode = "1v1",
                                 .seed = seed,
                                 .a = base::make<TeamSpec>({.name = "augments"}),
                                 .b = base::make<TeamSpec>({.name = "tank"}),
                                 .sampleMinutes = {3},
                                 .maxMinutes = 40});
  });
  const auto first = createPool(base::make<PoolOptions>({.workers = 2, .journal = journal}));
  const auto a = first->run(jobs);
  first->close();
  test::equal(first->stats->played, 4);
  test::equal(base::split(base::trim(base::readTextFile(journal)), "\n").length(), 4);
  // A cut-off last line (an interrupted run) is skipped, everything else is taken from the file.
  base::writeTextFile(journal, base::readTextFile(journal) + R"({"k":"broken","r":{"win)");
  const auto second = createPool(base::make<PoolOptions>({.workers = 0, .journal = journal}));
  const auto b = second->run(jobs.slice().reverse());
  second->close();
  test::deepEqual(base::Array<double>{second->stats->played, second->stats->fromJournal}, base::Array<double>{0, 4});
  test::deepEqual(b.map([&](base::Ref<MatchOutcome> o) { return o->minutes; }),
                  a.map([&](base::Ref<MatchOutcome> o) { return o->minutes; }).reverse(), "results follow the order of the jobs");
  test::ok(base::fileExists(journal));
  std::filesystem::remove_all(base::fsPath(TMP()));
}

CL_TEST("search: an evaluation plays swapped sides against the reference group and stops early when the case is clear") {
  const auto pool = createPool(base::make<PoolOptions>({.workers = 4}));
  const auto refs = referenceGroup({"augments", "tank"});
  test::ok(refs.every([&](base::Ref<TeamSpec> r) { return r->build.has() && r->build->dodge; }), "the reference group dodges");
  // A candidate that never buys anything loses everything: clear after the first rounds.
  const auto nothing = base::make<TeamSpec>(
      {.name = "nothing",
       .build = base::make<bots::BuildSpec>(
           {.name = "nothing", .idea = "", .opening = {}, .kit = {}, .plans = {{"weapon"}}, .dodge = false, .uplink = base::none})});
  const auto broke = base::make<TeamSpec>(*nothing);
  broke->build = base::make<bots::BuildSpec>(**nothing->build);
  broke->build->opening = {base::make<bots::StepProgram>(
      {.program = base::make<sim::ProgramDef>(
           {.id = "dear",
            .root = base::JsonObject{
                {"block", "act.active"},
                {"charges",
                 base::JsonObject{
                     {"block", "act.charges"}, {"max", 10}, {"sources", base::JsonArray{base::JsonObject{{"block", "rch.time"}, {"seconds", 0.5}}}}}},
                {"do",
                 base::JsonArray{base::JsonObject{{"block", "del.global"},
                                                  {"effects", base::JsonArray{base::JsonObject{{"block", "cc.stun"}, {"seconds", 5}},
                                                                              base::JsonObject{{"block", "dmg.direct"}, {"amount", 5000}}}}}}}}})})};
  const auto o = base::make<EvalOptions>({.map = "backstreet",
                                          .mode = "1v1",
                                          .refs = refs,
                                          .sampleMinutes = {3, 6},
                                          .maxMinutes = 40,
                                          .seedBase = 50,
                                          .minRounds = 2,
                                          .maxRounds = 6,
                                          .band = base::make<Interval>({.low = 0.3, .high = 0.7}),
                                          .z = 1.64});
  const auto evaluations =
      evaluateMany(pool, {broke, searchTeamOf("plain", augmentGenome({"weapon", "integrity", "weapon", "fireRate", "plating"}))}, o);
  const auto ev = evaluations[0];
  const auto same = evaluations[1];
  pool->close();
  test::equal(ev->stopped, SearchEvaluationStopped::below);
  test::equal(ev->rounds, 2);
  test::equal(ev->games, 2 * refs.length() * 2, "two rounds, every reference build, both sides");
  test::ok(ev->rate < 0.1 && ev->interval->high < 0.3);
  test::ok(ev->records.every([&](base::Ref<SearchMatchRecord> r) { return r->logRatio < 0; }), "it spent less than its opponents in every match");
  test::deepEqual(
      base::Set<std::string>::from(ev->records.map([&](base::Ref<SearchMatchRecord> r) { return base::str(r->side); })).values().toArray().sort(),
      base::Array<std::string>{"A", "B"});
  test::ok(same->games >= ev->games && same->rate > ev->rate);
  test::ok(same->priceAt[0] > 1000 && same->refPriceAt[0] > 1000);
}

CL_TEST("search: the report ranks by win rate above expectation and names terms and blocks") {
  const auto burst = fromBuildSpec(bots::BUILDS()["burst"]);
  const auto at = buildAt(burst, 4500, preview());
  const auto explained = preview()->explain(base::JsonObject{{"augments", base::toJson(at->augments)}, {"programs", base::toJson(at->programs)}});
  test::ok(!explained.is<sim::BuildProblem>());
  const auto shares = termShares(explained.as<sim::PriceBreakdown>(), at->programs);
  test::ok(shares["cc.stun"] > 0.03 && shares["via del.target_enemy"] > shares["cc.stun"], base::stringify(shares));
  test::ok(shares["defence"] > 0 && shares["res.cost runtime cost"] < 0);
  // Synthetic results: every build with a stun wins, every build without loses.
  const auto rng = sim::createPrng(9);
  const base::Array<base::Ref<Entry>> entries;
  for (double i = 0; i < 24; i++) {
    const bool strong = base::mod(i, 2) == 0;
    const auto genome =
        strong ? mutate(rng, burst, preview())
               : augmentGenome(
                     base::Array<std::string>{"integrity", "plating", "integrity", base::mod(i, 4) == 1 ? "firewall" : "weapon", "compute"}.slice(
                         0, 3 + base::mod(i, 3)));
    const double wins = strong ? 28 : 6;
    const base::Array<base::Ref<SearchMatchRecord>> records;
    for (double k = 0; k < 32; k++) {
      records.push(base::make<SearchMatchRecord>(
          {.ref = "r", .seed = k, .side = SearchMatchRecordSide::A, .result = k < wins ? 1.0 : 0.0, .logRatio = 0, .minutes = 12}));
    }
    entries.push(base::make<Entry>({.id = base::cat("e", i),
                                    .generation = 0,
                                    .origin = "test",
                                    .genome = genome,
                                    .evaluation = base::make<SearchEvaluation>({.name = base::cat("e", i),
                                                                                .games = 32,
                                                                                .wins = wins,
                                                                                .rate = wins / 32,
                                                                                .interval = wilson(wins, 32),
                                                                                .rounds = 2,
                                                                                .stopped = SearchEvaluationStopped::limit,
                                                                                .records = records,
                                                                                .priceAt = {2000},
                                                                                .refPriceAt = {2000},
                                                                                .kills = 0,
                                                                                .deaths = 0,
                                                                                .casts = 0,
                                                                                .minutes = 12})}));
  }
  const auto report = analyseEntries(entries, preview(), base::make<AnalyseOptions>({.budget = 4500, .margin = 0.1, .z = 1.64}));
  test::ok(report->findings[0]->excess > 0.3 && report->findings[report->findings.length() - 1]->excess < -0.3);
  test::ok(report->findings[0]->blocks.includes("act.active"));
  const auto active = report->blocks.find([&](base::Ref<BlockRow> b) { return b->block == "act.active"; });
  test::ok(active && active->strong >= 10 && active->weak == 0, base::stringify(active));
  const auto targeted = report->terms.find([&](base::Ref<TermRow> t) { return t->term == "via del.target_enemy"; });
  const auto defence = report->terms.find([&](base::Ref<TermRow> t) { return t->term == "defence"; });
  test::ok(targeted && defence && targeted->coefficient > 0 && defence->coefficient < 0, "the term that goes with winning has the positive trend");
  test::ok(report->findings[0]->suspects.length() > 0);
  const auto text = formatReport(report, 3);
  test::match(text, "builds that win most above what their price lets expect");
  test::match(text, "looks too cheap");
  test::match(text, "== Blocks");
}

}  // namespace cl::league
