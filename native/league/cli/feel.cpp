// node packages/league/src/cli/feel.ts --out <directory> [--map backstreet|district] [--seeds 1-3] [--opponents 2]
//      [--bots needle,carry,...] [--jobs 2] [--max-minutes 60]
//
// What a match feels like (feel.ts): plays matches of the example scripts and reports, with the 10th percentile,
// the median and the 90th, how soon the first purchase comes, how Credits flow, how long a kill, a death and a
// trip home take, and how much of the time nothing happens.
//
// Written for the port from packages/league/src/cli/feel.ts (port/design/port-league.md). The TypeScript
// started itself once per share of the matches (`--share i/n`), and each share wrote a journal of its own; here the
// matches run on the threads of a Runner and this thread writes one journal, `journal-<map>.0.jsonl`. The journals of
// the TypeScript (`journal-<map>.<i>.jsonl`) are read as before.
#include "league/cli/feel.h"

#include "league/args.h"
#include "league/content.h"
#include "league/feel.h"
#include "league/feelReport.h"
#include "league/host.h"
#include "league/match.h"
#include "league/meta/luaPool.h"
#include "league/runner.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"

namespace cl::league {

namespace {

struct Planned {
  std::string key;
  double seed;
  base::Array<std::string> a;
  base::Array<std::string> b;
};
CL_FIELDS(Planned, key, seed, a, b);

/** What a thread of the runner is handed: one planned match and where it is played. */
struct FeelJob {
  std::string map;
  std::string mode;
  base::Ref<Planned> planned;
  double maxMinutes;
};
CL_FIELDS(FeelJob, map, mode, planned, maxMinutes);

/** A line of a journal: `{ k: key, r: record }`. */
struct FeelJournalLine {
  std::string k;
  base::Ref<FeelRecord> r;
};
CL_FIELDS(FeelJournalLine, k, r);

}  // namespace

static base::Array<base::Ref<Planned>> plan(base::Ref<MatchContent> content, base::Array<std::string> bots, base::Array<double> seeds,
                                            double opponents);
static base::Array<base::Ref<BotSpec>> roster(base::Ref<MatchContent> content, base::Array<std::string> names);
static base::Ref<FeelRecord> play(base::Ref<MatchContent> content, base::Ref<Planned> p, double maxMinutes);
static std::string playFeelJob(std::string text);

static base::Array<base::Ref<Planned>> plan(base::Ref<MatchContent> content, base::Array<std::string> bots, base::Array<double> seeds,
                                            double opponents) {
  const base::Array<base::Ref<Planned>> out{};
  const double size = content->mode->teamSize;
  const auto push = [&](double seed, base::Array<std::string> a, base::Array<std::string> b) {
    out.push(base::make<Planned>({.key = base::cat(content->mapId, "|", seed, "|", a.join(","), "|", b.join(",")), .seed = seed, .a = a, .b = b}));
    out.push(base::make<Planned>({.key = base::cat(content->mapId, "|", seed, "|", b.join(","), "|", a.join(",")), .seed = seed, .a = b, .b = a}));
  };
  if (size == 1) {
    for (double i = 0; i < bots.length(); i++) {
      for (double k = 1; k <= opponents; k++) {
        for (const auto& seed : seeds) push(seed, base::Array<std::string>{bots[i]}, base::Array<std::string>{bots[base::mod(i + k, bots.length())]});
      }
    }
  } else {
    const auto team = [&](double from) {
      const base::Array<std::string> members{};
      for (double j = 0; j < size; j++) members.push(bots[base::mod(from + j, bots.length())]);
      return members;
    };
    for (double n = 0; n < seeds.length(); n++) push(seeds[n], team(n), team(n + size));
  }
  return out;
}

static base::Array<base::Ref<BotSpec>> roster(base::Ref<MatchContent> content, base::Array<std::string> names) {
  const auto defaults = content->mode->defaultBots.orElse(base::Array<base::Ref<sim::ModeDataDefaultBots>>{});
  const base::Array<base::Ref<BotSpec>> out{};
  for (double i = 0; i < defaults.length(); i++) {
    const auto d = defaults[i];
    out.push(base::make<BotSpec>({.type = scriptType(names[i]), .lane = d->lane, .role = d->type == "jungler" ? "jungle" : "lane"}));
  }
  return out;
}

static base::Ref<FeelRecord> play(base::Ref<MatchContent> content, base::Ref<Planned> p, double maxMinutes) {
  base::Null<base::Ref<FeelCollector>> collector = base::none;
  base::Null<base::Ref<sim::World>> world = base::none;
  const auto result = runScriptMatch(content, base::make<MatchOptions>({.seed = p->seed,
                                                                        .roster = roster(content, p->a),
                                                                        .rosterB = roster(content, p->b),
                                                                        .maxMinutes = maxMinutes,
                                                                        .keepLog = false,
                                                                        .observe = [&](base::Ref<sim::MatchContext> ctx, base::Ref<sim::World> w) {
                                                                          world = w;
                                                                          const auto made = createFeel(ctx, w);
                                                                          collector = made;
                                                                          return base::Ref<MatchObserver>(made);
                                                                        }}));
  if (collector == base::none || world == base::none) throw base::Error("the match did not start");
  const auto halts = haltLines(result->scripts);
  if (halts.length() > 0) writeStderr(base::cat("  ", p->key, ": ", halts.join("; "), "\n"));
  return base::make<FeelRecord>({.map = content->mapId,
                                 .mode = content->modeId,
                                 .seed = p->seed,
                                 .bots = p->a.concat(p->b).map([](std::string name) { return scriptType(name); }),
                                 .winner = result->summary->winner,
                                 .finished = result->summary->finished,
                                 .feel = (*collector)->result(*world)});
}

/** The work of the runner's threads, what a share of the TypeScript did for each of its matches. */
static std::string playFeelJob(std::string text) {
  const auto job = base::parse<base::Ref<FeelJob>>(text);
  return base::stringify(play(contentOf(job->map, job->mode), job->planned, job->maxMinutes));
}

double feelMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const base::Opt<std::string> outOption = args->options.get("out");
  if (!outOption.has() || outOption->empty()) throw base::Error("--out <directory> is required");
  const std::string out = *outOption;
  makeDirectory(out);
  const std::string mapId = args->options.get("map").orElse("backstreet");
  const auto content = loadContent(mapId, args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1"));
  const auto bots = !args->options.get("bots").orElse("").empty() ? base::split(args->options["bots"], ",") : SCRIPT_BOTS();
  for (const auto& b : bots) {
    if (!SCRIPT_BOTS().includes(b)) throw base::Error(base::cat("unknown script \"", b, "\" (known: ", SCRIPT_BOTS().join(", "), ")"));
  }
  const auto list = plan(content, bots, seedList(args->options.get("seeds").orElse("1-3")), intOption(args, "opponents", 2));
  const double maxMinutes = intOption(args, "max-minutes", 60);
  const base::Map<std::string, base::Ref<FeelRecord>> done{};
  const auto journals = [&] {
    return base::readDir(out).filter([&](std::string f) { return base::startsWith(f, base::cat("journal-", mapId, ".")); }).map([&](std::string f) {
      return joinPath(out, f);
    });
  };
  const auto read = [&] {
    for (const auto& file : journals()) {
      for (const auto& line : base::split(base::readTextFile(file), "\n")) {
        if (base::length(line) == 0) continue;
        const auto entry = base::parse<base::Ref<FeelJournalLine>>(line);
        done.set(entry->k, entry->r);
      }
    }
  };
  read();
  const double jobs = base::max(1.0, base::min(12.0, intOption(args, "jobs", 2)));
  const auto missing = list.filter([&](base::Ref<Planned> p) { return !done.has(p->key); });
  if (missing.length() > 0) {
    const std::string journal = joinPath(out, base::cat("journal-", mapId, ".0.jsonl"));
    const auto runner = base::create<Runner>(jobs, playFeelJob);
    runner->run(missing.map([&](base::Ref<Planned> p) {
      return base::stringify(base::make<FeelJob>({.map = content->mapId, .mode = content->modeId, .planned = p, .maxMinutes = maxMinutes}));
    }),
                [&](double k, std::string text) {
                  const auto record = base::parse<base::Ref<FeelRecord>>(text);
                  done.set(missing[k]->key, record);
                  appendTextFile(journal, base::stringify(base::make<FeelJournalLine>({.k = missing[k]->key, .r = record})) + "\n");
                });
    runner->close();
  }
  const auto records =
      list.filter([&](base::Ref<Planned> p) { return done.has(p->key); }).map([&](base::Ref<Planned> p) { return *done.get(p->key); });
  if (records.length() != list.length()) throw base::Error(base::cat(list.length(), " matches were planned and ", records.length(), " came back"));
  const auto report = aggregate(records);
  const std::string text =
      formatFeel(report, base::cat("What a match feels like: ", content->mapId, " ", content->modeId, ", ", bots.length(), " example scripts"));
  base::consoleLog(text);
  base::writeTextFile(joinPath(out, base::cat("report-", mapId, ".txt")), text);
  base::writeTextFile(joinPath(out, base::cat("report-", mapId, ".json")), base::stringify(report, 1) + "\n");
  base::writeTextFile(joinPath(out, base::cat("matches-", mapId, ".json")),
                      "[\n" + records.map([](base::Ref<FeelRecord> r) { return base::stringify(r); }).join(",\n") + "\n]\n");
  return records.some([](base::Ref<FeelRecord> r) { return !r->finished; }) ? 2 : 0;
}

}  // namespace cl::league
