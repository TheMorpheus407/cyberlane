// npm run match -- --map district --mode 4v4 --seed 1 [--out <dir>] [--max-minutes 90] [--no-log]
// Writes <map>-<mode>-seed<n>.log.jsonl and .summary.json to packages/league/out/matches unless --out is given.
// Exit code: 0 a Core was destroyed, 2 stopped by the safety limit (failed run) or a script was halted, 1 error.
#include "league/cli/match.h"

#include "base/host.h"
#include "bots/builds.h"
#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "league/log.h"
#include "league/match.h"
#include "league/scripts.h"
#include "script/host.h"

namespace cl::league {

static std::string DEFAULT_OUT();

// Logs go below the league package unless --out says otherwise (the folder is ignored by git).
static std::string DEFAULT_OUT() {
  static thread_local const std::string value = base::repoPath("packages/league/out/matches");
  return value;
}

double matchMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto mapId = args->options.get("map").orElse("district");
  const auto modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const double seed = intOption(args, "seed", 1);
  const double maxMinutes = intOption(args, "max-minutes", 90);
  const auto content = loadContent(mapId, modeId);
  // --a and --b put one bot on every seat of a team: a build of @cyberlane/botclient (see BUILD_NAMES) or a
  // script package of content/scripts as lua:<name>. Without them the mode's default bots play.
  // --in <file> adds builds for gen:<name> and ts:<name> (a search's top.json or a family file, strong list).
  const BuildBook book{};
  if (!args->options.get("in").orElse("").empty()) {
    const auto raw = base::Json::parse(base::readTextFile(args->options["in"]));
    for (const auto& t : raw["strong"].isNullish() ? base::Array<base::Json>{} : raw["strong"].asArray()) {
      if (t["build"].truthy()) book.set(t["name"].asString(), base::castJson<base::Ref<bots::BuildSpec>>(t["build"]));
    }
  }
  const auto roster =
      !args->options.get("a").orElse("").empty() ? base::Opt<base::Array<base::Ref<BotSpec>>>(teamOf(content, args->options["a"], book)) : base::none;
  const auto rosterB =
      !args->options.get("b").orElse("").empty() ? base::Opt<base::Array<base::Ref<BotSpec>>>(teamOf(content, args->options["b"], book)) : base::none;
  const auto runScriptMatchResult =
      runScriptMatch(content, base::make<MatchOptions>({.seed = seed, .roster = roster, .rosterB = rosterB, .maxMinutes = maxMinutes}));
  const auto log = runScriptMatchResult->log;
  const auto summary = runScriptMatchResult->summary;
  const auto scripts = runScriptMatchResult->scripts;
  base::consoleLog(formatSummary(summary));
  if (scripts.length() > 0) {
    base::consoleLog("  scripts (VM instructions per window: mean and peak; memory peak; seconds packing views and in Lua):");
    for (const auto& s : scripts) {
      base::consoleLog(
          base::cat("    seat ", s->seat, " ", base::padEnd(s->name, 14), " ", base::padStart(base::str(base::round(s->instructionsMean)), 7), " ",
                    base::padStart(base::str(s->instructionsPeak), 8), " ") +
          base::cat(base::padStart(base::toFixed(s->memoryPeakBytes / 1048576, 1), 5), " MB ", base::padStart(base::toFixed(s->packSeconds, 2), 6),
                    " s ", base::padStart(base::toFixed(s->luaSeconds, 2), 6), " s  ", s->commands, " commands, ", s->blocked, " held back"));
      // What the script printed: the first lines, and the last ones before the end or the halt.
      for (const auto& line : s->log) base::consoleLog(base::cat("      | ", line));
      if (s->logDropped > 0) base::consoleLog(base::cat("      | ... ", s->logDropped, " more lines ..."));
      for (const auto& line : s->logTail) base::consoleLog(base::cat("      | ", line));
      if (s->halted != base::none) {
        base::consoleLog(base::cat("      halted at tick ", s->halted->tick, ": ", s->halted->message));
        for (const auto& line : base::split(s->halted->detail, "\n")) base::consoleLog(base::cat("      ! ", line));
      }
    }
    for (const auto& line : haltLines(scripts)) base::consoleLog(base::cat("  SCRIPT HALTED: ", line));
  }
  if (!args->options.has("no-log")) {
    const auto dir = resolvePath(args->options.get("out").orElse(DEFAULT_OUT()));
    makeDirectory(dir);
    const auto stem = joinPath(dir, base::cat(mapId, "-", modeId, "-seed", seed));
    base::writeTextFile(base::cat(stem, ".log.jsonl"), serialiseLog(log));
    const auto output = base::toJson(summary).asObject();
    output.set("scripts", base::toJson(scripts));
    base::writeTextFile(base::cat(stem, ".summary.json"), base::stringify(output, 2) + "\n");
    base::consoleLog(base::cat("  log      ", stem, ".log.jsonl"));
    base::consoleLog(base::cat("  summary  ", stem, ".summary.json"));
  }
  return summary->finished && haltLines(scripts).length() == 0 ? 0 : 2;
}

}  // namespace cl::league
