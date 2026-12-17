// node packages/league/src/cli/recipes.ts [--verbose]
// Checks the example Programs in content/programs/examples and prints their prices; with --verbose every line
// of every breakdown. Exit code: 0 all valid, 2 an example is not valid, 1 error.
#include "league/cli/recipes.h"

#include "base/host.h"
#include "league/args.h"
#include "league/content.h"
#include "league/recipes.h"

namespace cl::league {

double recipesMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto content = loadContent("district", "4v4");
  const auto results = probeRecipes(content->balance, content->pricing, content->mode->windowTicks);
  base::consoleLog(base::cat(formatRecipes(results, args->options.has("verbose"))));
  return results.every([&](base::Ref<RecipeResult> r) { return r->valid; }) ? 0 : 2;
}

}  // namespace cl::league
