// node packages/league/src/cli/reference.ts [--check]
// Writes docs/design/programs-reference.md (block register, parameters, price coefficients) from code and data.
// With --check it writes nothing and reports whether the file is up to date. Exit code: 0 ok, 2 out of date.
#include "league/cli/reference.h"

#include "base/host.h"
#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "league/reference.h"

namespace cl::league {

double referenceMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const std::string file = joinPath(CONTENT_DIR(), "..", "docs", "design", "programs-reference.md");
  const std::string text = programsReference(loadContent("district", "4v4")->pricing);
  if (args->options.has("check")) {
    const bool same = base::readTextFile(file) == text;
    base::consoleLog(same ? "programs-reference.md is up to date" : "programs-reference.md is out of date: run this command without --check");
    return same ? 0 : 2;
  }
  base::writeTextFile(file, text);
  base::consoleLog(base::cat("wrote ", file));
  return 0;
}

}  // namespace cl::league
