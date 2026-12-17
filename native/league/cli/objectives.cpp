// node packages/league/src/cli/objectives.ts --in <records.json>[,<records.json>...]
//
// Reads records written by `scripts.ts --out` and prints what they say about the neutral objectives (M5): how
// often each was taken, how often the team with more of one won, how that depends on the Credit lead the team
// had anyway, and how often a team that was behind came back. See objectiveStats.ts for what the numbers mean.
// Exit code: 0 fine, 1 error.
#include "league/cli/objectives.h"

#include "league/args.h"
#include "league/objectiveStats.h"
#include "league/scriptLeague.h"

namespace cl::league {

double objectivesMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  if (args->options.has("help") || args->options.get("in").orElse("").empty()) {
    base::consoleLog(
        base::cat("node packages/league/src/cli/objectives.ts --in <records.json>[,<records.json>...]\n\nRecords are what `npm run scripts -- <task> "
                  "--out <file.json>` writes. Several files are read as one run."));
    return !args->options.get("in").orElse("").empty() ? 0 : 1;
  }
  const base::Array<base::Ref<MatchRecord>> records = {};
  for (const auto& file : base::split(args->options["in"], ",")) {
    for (const auto& record : base::castJson<base::Array<base::Ref<MatchRecord>>>(base::Json::parse(base::readTextFile(file)))) {
      records.push(record);
    }
  }
  base::consoleLog(base::cat(formatObjectives(records)));
  return 0;
}

}  // namespace cl::league
