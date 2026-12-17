// npm run replay -- packages/league/out/matches/district-4v4-seed1.log.jsonl
// Plays the log again without bots and compares the state hash at every window boundary.
// Exit code: 0 identical, 3 the replay diverged, 1 error.
#include "league/cli/replay.h"

#include "league/args.h"
#include "league/content.h"
#include "league/log.h"
#include "league/replay.h"

namespace cl::league {

double replayMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto file = args->positional.get(0);
  if (!file.has() || file->empty()) {
    base::consoleError("usage: npm run replay -- <file.log.jsonl>");
    return 1;
  }
  const auto log = parseLog(base::readTextFile(*file));
  const auto content = loadContent(log->header["map"].asString(), log->header["mode"].asString());
  const double started = base::nowMs();
  const auto r = replayMatch(content, log);
  const double seconds = (base::nowMs() - started) / (1e9 / 1e6);
  base::consoleLog(base::cat(log->header["map"], " ", log->header["mode"], " seed ", log->header["seed"], ": replayed ", r->windowsChecked, " of ",
                             log->windows.length(), " windows in ", base::toFixed(seconds, 2), " s"));
  if (r->ok) {
    base::consoleLog(base::cat("  identical: every window hash matches, final tick ", r->finalTick, ", final hash ", r->finalHash, ", winner ",
                               base::toJson(r->winner)));
    return 0;
  }
  for (const auto& p : r->problems) base::consoleLog(base::cat("  DIVERGED: ", p));
  if (r->firstMismatch.isNull() || r->firstMismatch.isBool() || base::toNumber(base::str(r->firstMismatch)) >= 0)
    base::consoleLog(base::cat("  expected ", r->expected, ", got ", r->actual));
  return 3;
}

}  // namespace cl::league
