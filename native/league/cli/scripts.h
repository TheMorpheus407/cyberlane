// The command `scripts` of the league (packages/league/src/cli/scripts.ts): the league of the script packages.
// Designed for the port (port/design/port-league.md, "cli/scripts.ts"): the matches it spread over child processes
// run on a Runner (league/runner.h), and what it printed is also a result, because `search` and `yardstick`, which
// started it as a process and read its output, call it here.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::league {

/** A run of the command: its exit code (0 fine, 2 a match did not end, a script was halted or a replay diverged) and what it writes to standard output. */
struct ScriptsRun {
  double code;
  std::string text;
};
CL_FIELDS(ScriptsRun, code, text);

/** Runs the command without printing its report; progress still goes to standard error. Errors are thrown. */
base::Ref<ScriptsRun> runScripts(base::Array<std::string> argv);

/** Runs the command and prints its report; the result is the exit code of the program. */
double scriptsMain(base::Array<std::string> argv);

}  // namespace cl::league
