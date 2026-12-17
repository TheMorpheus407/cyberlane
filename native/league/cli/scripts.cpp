// node packages/league/src/cli/scripts.ts <task> [options]      (--help prints the usage below)
//
// The league of the script packages in content/scripts: the ten example bots, and the generic bot that plays
// any build it is handed. Matches are spread over up to eight processes; with --journal every finished match is
// remembered, so a run that was interrupted continues where it stopped.
// Exit code: 0 fine, 2 a match did not end, a script was halted or a replay diverged, 1 error.
//
// Written for the port from packages/league/src/cli/scripts.ts (port/design/port-league.md). The
// processes are the threads of a Runner (league/runner.h): a match goes to a thread as the JSON of its pairing and
// comes back as the JSON of its record, so the worker's mode of the TypeScript (`--only`, a mark on every line of
// its output) is gone. What the command prints is also its result (`runScripts`), for `search` and `yardstick`.
#include "league/cli/scripts.h"

#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "league/meta/luaPool.h"
#include "league/probes.h"
#include "league/runner.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"
#include "league/search/setup.h"

namespace cl::league {

namespace {

struct Plan {
  base::Array<base::Ref<Pairing>> list;
  /** Candidates of a confirmation, as bot types. */
  base::Array<std::string> candidates;
  BuildBook book;
};
CL_FIELDS(Plan, list, candidates, book);

struct ReadBookResult {
  BuildBook book;
  base::Array<std::string> names;
};
CL_FIELDS(ReadBookResult, book, names);

/** What a thread of the runner is handed: one pairing and how to play it (what a worker process had from its arguments). */
struct ScriptsJob {
  base::Ref<Pairing> pairing;
  std::string map;
  std::string mode;
  bool verify;
  double maxMinutes;
  BuildBook book;
};
CL_FIELDS(ScriptsJob, pairing, map, mode, verify, maxMinutes, book);

}  // namespace

static base::Ref<ReadBookResult> readBook(base::Opt<std::string> file, std::string which, double top);
static base::Ref<Plan> planFor(std::string task, base::Array<double> seeds, base::Array<std::string> bots, base::Record<std::string> options);
static std::string format(std::string task, base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> bots, base::Ref<Plan> plan,
                          base::Record<std::string> options);
static std::string playScriptsJob(std::string text);

static const std::string USAGE = R"(node packages/league/src/cli/scripts.ts <task> [options]

Tasks
  finish    every example script plays in every seed; fails unless every match ends with a destroyed Core, no
            script is halted and (with --verify) every replay from the command log is identical
  versus    every ported script against the TypeScript bot it was ported from, sides swapped
  table     every example script against every other, sides swapped: the yardstick of a balance round, with
            the 95 % interval of every rate
  confirm   --in <file>: the builds of a search (top.json) or of a family file, each played by the generic
            script against the ten example scripts, sides swapped: what a search found counts only if it
            holds here
  probes    one purchase at a time against the Augments it displaces: every probe of probes.ts (a build of
            Augments with one Program bought first) against its twin without it; --probes a,b narrows them
  duel      --a <type> --b <type>: two bot types against each other, sides swapped
  speed     the same bot on every seat: Lua scripts and their TypeScript models
  help      this text

Bot types
  <name>                  a build of @cyberlane/botclient, played by the TypeScript bot (poke, burst, ...)
  lua:<package>[:variant] a script package of content/scripts (lua:bot-mire); the variant reaches the script as
                          params.variant (nododge, nopatience, nodeny, lanes, joined with +)
  gen:<build>[:variant]   the generic script package playing a build: one of --in <file>, else a registered one
  ts:<build>              the TypeScript bot playing a build of --in <file>

Options
  --map backstreet|district   default backstreet        --mode 1v1|2v2|4v4   default by map
  --seeds 1-10                seeds, as a range or a list (1,4,9)
  --jobs 8                    processes, at most twelve
  --bots a,b,c                narrows the example scripts (for confirm: the reference group)
  --in <file>                 builds: a search's top.json ({ strong, weak }), a list of { name, build }, or
                              { name: build }
  --which strong|weak         which list of a top.json (default strong)      --top 20   only the first n
  --as gen|ts                 confirm: who plays the candidates (default gen, the generic script)
  --variant <words>           table, confirm: every example script plays with this variant (noflee: the scripts
                              as they were before they cast on the way home; olddodge: the dodger before it
                              read which classes a threat touches; handorder: the purchase orders as written)
  --journal <file>            remembers every match; start the same command again to continue
  --out <file.json>           writes the records           --verify   replays every match from its command log
  --max-minutes 60            safety limit per match

Rule variants and coefficients without editing content/: CYBERLANE_BALANCE='{"programs":{"droneDamageFactor":0.5}}'
and CYBERLANE_PRICING='{"droneValue":0.6}' in the environment (see packages/league/src/content.ts).)";

/** Builds of a file: a search's top.json, a list of teams, or a record of builds by name. */
static base::Ref<ReadBookResult> readBook(base::Opt<std::string> file, std::string which, double top) {
  const BuildBook book{};
  const base::Array<std::string> names{};
  if (!file.has() || file->empty()) return base::make<ReadBookResult>({.book = book, .names = names});
  const base::Json raw = base::Json::parse(base::readTextFile(*file));
  base::JsonArray teams{};
  if (raw.isArray()) {
    teams = raw.asArray();
  } else if (raw.isObject() && raw[which].isArray()) {
    teams = raw[which].asArray();
  } else {
    teams = raw.asObject().keys().map([&](std::string name) {
      const base::JsonObject team{};
      team.set("name", name);
      team.set("build", raw[name]);
      return base::Json(team);
    });
  }
  for (const auto& t : teams.slice(0, top)) {
    if (!t["build"].truthy()) continue;
    book.set(t["name"].asString(), base::castJson<base::Ref<bots::BuildSpec>>(t["build"]));
    names.push(t["name"].asString());
  }
  return base::make<ReadBookResult>({.book = book, .names = names});
}

static base::Ref<Plan> planFor(std::string task, base::Array<double> seeds, base::Array<std::string> bots, base::Record<std::string> options) {
  const auto readBookResult = readBook(options.get("in"), options.get("which").orElse("strong"),
                                       options.get("top").has() && !options["top"].empty() ? base::toNumber(options["top"]) : 1000);
  const BuildBook book = readBookResult->book;
  const base::Array<std::string> names = readBookResult->names;
  const auto plan = [&](base::Array<base::Ref<Pairing>> list, base::Array<std::string> candidates = {}) {
    return base::make<Plan>({.list = list, .candidates = candidates, .book = book});
  };
  if (task == "duel") {
    if (options.get("a").orElse("").empty() || options.get("b").orElse("").empty())
      throw base::Error("duel needs --a and --b (see --help for bot types)");
    return plan(duelList(options["a"], options["b"], seeds));
  }
  if (task == "confirm") {
    if (names.length() == 0) throw base::Error("confirm needs --in <file> with builds");
    const std::string prefix = options.get("as").orElse("") == "ts" ? TS_PREFIX : GENERIC_PREFIX;
    const auto candidates = names.map([&](std::string n) { return prefix + n; });
    // --variant gives every script of the reference group that variant (olddodge: the dodger before it read classes).
    const std::string v = options.get("variant").orElse("");
    const auto list = confirmList(candidates, seeds, bots);
    const auto ref = [&](std::string type) {
      return !v.empty() && base::startsWith(type, "lua:") ? base::cat(type, ":", v) : type;
    };
    return plan(!v.empty() ? list.map([&](base::Ref<Pairing> p) {
      const auto copy = base::make<Pairing>(*p);
      copy->a = ref(p->a);
      copy->b = ref(p->b);
      return copy;
    })
                           : list,
                candidates);
  }
  if (task == "probes") {
    const auto all = probeBook();
    for (const auto& name : all.keys()) book.set(name, all[name]);
    const auto wanted =
        options.get("probes").orElse("").empty() ? base::Opt<base::Array<std::string>>(base::none) : base::split(options["probes"], ",");
    const auto probes = all.keys().filter(
        [&](std::string n) { return base::includes(n, "+") && (!wanted.has() || wanted->includes(base::split(n, "+")[1]) || wanted->includes(n)); });
    return plan(probeList(probes, seeds, twinOf), probes);
  }
  if (task == "finish") return plan(finishList(seeds, bots));
  if (task == "versus") {
    return plan(versusList(seeds).filter([&](base::Ref<Pairing> p) {
      return bots.some([&](std::string b) { return base::startsWith(p->a, scriptType(b) + ":") || base::startsWith(p->b, scriptType(b) + ":"); });
    }));
  }
  if (task == "table") {
    // --variant switches a habit off for every script of the table (to measure what the habit is worth).
    const std::string v = options.get("variant").orElse("");
    const auto list = tableList(seeds, bots);
    return plan(!v.empty() ? list.map([&](base::Ref<Pairing> p) {
      const auto copy = base::make<Pairing>(*p);
      copy->a = base::cat(p->a, ":", v);
      copy->b = base::cat(p->b, ":", v);
      return copy;
    })
                           : list);
  }
  if (task == "speed") {
    const auto lua = bots.map([](std::string b) { return scriptType(b); });
    const auto models = bots.filter([](std::string b) { return MODEL_OF().has(b); }).map([](std::string b) { return MODEL_OF()[b]; });
    return plan(speedList(seeds, lua.concat(models)));
  }
  throw base::Error(base::cat("unknown task \"", task, "\" (finish, versus, table, confirm, probes, duel, speed; --help for more)"));
}

static std::string format(std::string task, base::Array<base::Ref<MatchRecord>> records, base::Array<std::string> bots, base::Ref<Plan> plan,
                          base::Record<std::string> options) {
  if (task == "duel") return formatDuel(records, options["a"], options["b"]);
  if (task == "probes") {
    // What the probe bought: the price of its opening alone, by the public price function of the mode.
    const auto preview = previewFor(records[0]->map, records[0]->mode);
    const auto opening = [&](std::string name) {
      const base::Record<double> augments{};
      const base::JsonArray programs{};
      for (const auto& step : plan->book[name]->opening) {
        if (const auto program = step.tryAs<bots::StepProgram>()) {
          programs.push(base::toJson(program->program));
        } else if (const auto replace = step.tryAs<bots::StepReplace>()) {
          programs.push(base::toJson(replace->program));
        } else if (const auto augment = step.tryAs<bots::StepAugment>()) {
          augments.set(augment->augment, augments.get(augment->augment).orElse(0) + 1);
        }
      }
      const base::JsonObject build{};
      build.set("augments", base::toJson(augments));
      build.set("programs", programs);
      return preview->price(build);
    };
    // The probe's opening against its twin's: the Credits the probe spent on what the twin does not have.
    return formatProbes(records, plan->candidates, [&](std::string name) { return opening(name) - opening(twinOf(name)); });
  }
  if (task == "confirm") return formatConfirm(records, plan->candidates, bots);
  if (task == "finish") return formatFinish(records);
  if (task == "versus") return formatVersus(records);
  if (task == "table") return formatTable(records, bots);
  return formatSpeed(records);
}

/** The work of the runner's threads, what a worker process did for each index of `--only`. */
static std::string playScriptsJob(std::string text) {
  const auto job = base::parse<base::Ref<ScriptsJob>>(text);
  return base::stringify(playPairing(contentOf(job->map, job->mode), job->pairing, job->verify, job->maxMinutes, job->book));
}

base::Ref<ScriptsRun> runScripts(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const std::string task = args->positional.get(0).orElse("help");
  if (task == "help" || args->options.has("help") || argv.includes("-h")) return base::make<ScriptsRun>({.code = 0, .text = USAGE + "\n"});
  const std::string mapId = args->options.get("map").orElse("backstreet");
  const std::string modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto seeds = seedList(args->options.get("seeds").orElse("1-10"));
  const bool verify = args->options.has("verify");
  const double maxMinutes = intOption(args, "max-minutes", 60);
  const auto bots = args->options.get("bots").orElse("").empty() ? SCRIPT_BOTS() : base::split(args->options["bots"], ",");
  for (const auto& b : bots) {
    if (!SCRIPT_BOTS().includes(b)) throw base::Error(base::cat("unknown script \"", b, "\" (known: ", SCRIPT_BOTS().join(", "), ")"));
  }
  const auto plan = planFor(task, seeds, bots, args->options);
  const auto list = plan->list;
  const auto content = loadContent(mapId, modeId);
  const auto records = base::Array<base::Opt<base::Ref<MatchRecord>>>::filled(list.length(), base::none);
  // The journal: one line per finished match, keyed by everything its result depends on.
  const base::Opt<std::string> journal = args->options.get("journal");
  const auto keys = journal.has() ? list.map([&](base::Ref<Pairing> p) { return pairingKey(content, p, verify, maxMinutes, plan->book); })
                                  : base::Array<std::string>{};
  double fromJournal = 0;
  if (journal.has() && base::fileExists(*journal)) {
    const base::Map<std::string, base::Ref<MatchRecord>> known{};
    for (const auto& line : base::split(base::readTextFile(*journal), "\n")) {
      if (base::length(line) == 0) continue;
      try {
        const auto rec = base::Json::parse(line);
        known.set(rec["k"].asString(), base::castJson<base::Ref<MatchRecord>>(rec["r"]));
      } catch (const base::Error&) {
        // A line cut off by an interruption: that match is simply played again.
      }
    }
    for (double i = 0; i < list.length(); i++) {
      const auto have = known.get(keys[i]);
      if (have.has()) {
        records.set(i, *have);
        fromJournal++;
      }
    }
  }
  const base::Array<double> todo{};
  for (double i = 0; i < list.length(); i++) {
    if (!records[i].has()) todo.push(i);
  }
  const double jobs = base::max(1.0, base::min(base::min(12.0, intOption(args, "jobs", 1)), base::max(1.0, todo.length())));
  const double started = base::nowMs() / 1000;
  double played = 0;
  const auto note = [&](double i, base::Ref<MatchRecord> r) {
    records.set(i, r);
    played++;
    if (journal.has()) {
      const base::JsonObject line{};
      line.set("k", keys[i]);
      line.set("r", base::toJson(r));
      appendTextFile(*journal, base::Json(line).stringify() + "\n");
    }
    const double tenth = base::floor((played * 10) / todo.length());
    if (tenth > base::floor(((played - 1) * 10) / todo.length())) writeStderr(base::cat("  ", played, " of ", todo.length(), " matches\n"));
  };
  if (todo.length() > 0 && jobs == 1) {
    for (const auto& i : todo) note(i, playPairing(content, list[i], verify, maxMinutes, plan->book));
  } else if (todo.length() > 0) {
    const auto texts = todo.map([&](double i) {
      return base::stringify(
          base::make<ScriptsJob>({.pairing = list[i], .map = mapId, .mode = modeId, .verify = verify, .maxMinutes = maxMinutes, .book = plan->book}));
    });
    const auto runner = base::create<Runner>(jobs, playScriptsJob);
    runner->run(texts, [&](double k, std::string text) { note(todo[k], base::parse<base::Ref<MatchRecord>>(text)); });
    runner->close();
  }
  const auto done =
      records.filter([](base::Opt<base::Ref<MatchRecord>> r) { return r.has(); }).map([](base::Opt<base::Ref<MatchRecord>> r) { return *r; });
  if (done.length() != list.length()) throw base::Error(base::cat(list.length(), " matches were planned and ", done.length(), " came back"));
  const double elapsed = base::nowMs() / 1000 - started;
  std::string text = format(task, done, bots, plan, args->options) + "\n";
  const double gameMinutes = done.reduce([](double n, base::Ref<MatchRecord> r) { return n + r->minutes; }, 0.0);
  text += base::cat("\n", done.length(), " matches, ", base::toFixed(gameMinutes, 0), " game minutes; ", played, " played in ",
                    base::toFixed(elapsed, 0), " s on ", jobs, " process", jobs == 1 ? "" : "es",
                    journal.has() ? base::cat(", ", fromJournal, " taken from the journal") : "", "\n");
  // One record per line: a table of 1800 matches stays readable in a diff and small in the repository.
  if (args->options.has("out")) {
    base::writeTextFile(args->options["out"], "[\n" + done.map([](base::Ref<MatchRecord> r) { return base::stringify(r); }).join(",\n") + "\n]\n");
  }
  const bool bad = done.some([](base::Ref<MatchRecord> r) { return !r->finished || r->halts.length() > 0 || r->replayIdentical == false; });
  return base::make<ScriptsRun>({.code = bad ? 2.0 : 0.0, .text = text});
}

double scriptsMain(base::Array<std::string> argv) {
  const auto run = runScripts(argv);
  writeStdout(run->text);
  return run->code;
}

}  // namespace cl::league
