// node packages/league/src/cli/yardstick.ts --out <directory> [--jobs 8] [--seeds-backstreet 1-20] [--seeds-district 1-4]
//      [--in <builds.json> [--top 20] [--confirm-backstreet 1-3] [--confirm-district 1]]
//
// The yardstick of a balance round, as one command: the table of the ten example scripts on both maps, every
// pair with swapped sides, with the 95 % interval of every rate. With --in it also confirms builds (a search's
// top.json, a family file) with the generic script against the ten. Every balance round runs it before and
// after its changes, with the same seeds, and compares.
//
// Written into the directory: table-<map>.txt and .json (the records), confirm-<map>.txt and .json, and the
// journals that make the run resumable: start the same command again to continue. A journal answers only
// matches played with the same content files, the same scripts and the same code (scriptLeague.ts), so the
// directory of one round is never mixed up with the next.
//
// Seeds: 20 on Backstreet are 360 matches per script (interval about 5 points to either side), 4 on District
// are 72 per script (about 11 points). District costs about five seconds of computing per game minute and
// process; four seeds are about half an hour on eight processes.
// Exit code: 0 done, 2 a match did not end or a script was halted, 1 error.
//
// Written for the port from packages/league/src/cli/yardstick.ts (port/design/port-league.md): a
// step, a child process of scripts.ts whose output was read, is the call `runScripts`.
#include "league/cli/yardstick.h"

#include "league/args.h"
#include "league/cli/scripts.h"
#include "league/host.h"

namespace cl::league {

namespace {

struct RunResult {
  double code;
  std::string text;
};
CL_FIELDS(RunResult, code, text);

struct YardstickStep {
  std::string name;
  base::Array<std::string> args;
};
CL_FIELDS(YardstickStep, name, args);

}  // namespace

static base::Ref<RunResult> run(base::Array<std::string> args);

static base::Ref<RunResult> run(base::Array<std::string> args) {
  try {
    const auto done = runScripts(args);
    return base::make<RunResult>({.code = done->code, .text = done->text});
  } catch (const base::Error& err) {
    // What the child process wrote to its error stream before it ended with 1.
    writeStderr(err.message() + "\n");
    return base::make<RunResult>({.code = 1, .text = ""});
  }
}

double yardstickMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const base::Opt<std::string> outOption = args->options.get("out");
  if (!outOption.has() || outOption->empty()) throw base::Error("--out <directory> is required: tables, records and journals are written there");
  const std::string out = *outOption;
  makeDirectory(out);
  const std::string jobs = args->options.get("jobs").orElse("8");
  const base::Array<base::Ref<YardstickStep>> steps{};
  const base::Array<std::tuple<std::string, std::string, std::string>> maps{
      {"backstreet", args->options.get("seeds-backstreet").orElse("1-20"), args->options.get("confirm-backstreet").orElse("1-3")},
      {"district", args->options.get("seeds-district").orElse("1-4"), args->options.get("confirm-district").orElse("1")},
  };
  for (const auto& [map, seeds, confirmSeeds] : maps) {
    if (seeds == "none") continue;
    steps.push(
        base::make<YardstickStep>({.name = base::cat("table-", map), .args = base::Array<std::string>{"table", "--map", map, "--seeds", seeds}}));
  }
  if (!args->options.get("in").orElse("").empty()) {
    for (const auto& [map, tableSeeds, seeds] : maps) {
      if (seeds == "none") continue;
      const auto step = base::Array<std::string>{
          "confirm", "--map", map, "--seeds", seeds, "--in", args->options["in"], "--top", args->options.get("top").orElse("20")};
      if (!args->options.get("which").orElse("").empty()) step.push("--which", args->options["which"]);
      steps.push(base::make<YardstickStep>({.name = base::cat("confirm-", map), .args = step}));
    }
  }
  double worst = 0;
  for (const auto& step : steps) {
    writeStderr(base::cat(step->name, "\n"));
    const auto result =
        run(step->args.concat(base::Array<std::string>{"--jobs", jobs, "--journal", joinPath(out, base::cat(step->name, ".journal.jsonl")), "--out",
                                                       joinPath(out, base::cat(step->name, ".json"))}));
    if (result->code == 1) throw base::Error(base::cat(step->name, " failed"));
    base::writeTextFile(joinPath(out, base::cat(step->name, ".txt")), result->text);
    base::consoleLog(result->text);
    worst = base::max(worst, result->code);
  }
  return worst;
}

}  // namespace cl::league
