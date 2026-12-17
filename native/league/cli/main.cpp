// The league's program: `cl-league <command> [arguments]`. Written for the port. In TypeScript every command was a
// file started with node (`node packages/league/src/cli/search.ts ...`, `npm run search -- ...`); here they are one
// program, and what each file's last statement did (start `main`, print an error, set the exit code) is done once.
// The command names are those of package.json, plus the files of cli/ that had no script there.
#include <string>

#include "base/base.h"
#include "league/cli/anatomy.h"
#include "league/cli/batch.h"
#include "league/cli/calibrate.h"
#include "league/cli/compare.h"
#include "league/cli/dose.h"
#include "league/cli/evaluate.h"
#include "league/cli/explain.h"
#include "league/cli/feel.h"
#include "league/cli/fit.h"
#include "league/cli/genomes.h"
#include "league/cli/match.h"
#include "league/cli/meta.h"
#include "league/cli/objectives.h"
#include "league/cli/orders.h"
#include "league/cli/rates.h"
#include "league/cli/recipes.h"
#include "league/cli/reference.h"
#include "league/cli/replay.h"
#include "league/cli/scripts.h"
#include "league/cli/search.h"
#include "league/cli/yardstick.h"
#include "league/hunt/calibrate.h"
#include "league/hunt/cli.h"

namespace cl::league {

static base::Record<base::Fn<double(base::Array<std::string>)>> COMMANDS();
static double run(base::Array<std::string> arguments);

static base::Record<base::Fn<double(base::Array<std::string>)>> COMMANDS() {
  static thread_local const base::Record<base::Fn<double(base::Array<std::string>)>> value = {
      {"match", matchMain},
      {"replay", replayMain},
      {"batch", batchMain},
      {"compare", compareMain},
      {"recipes", recipesMain},
      {"reference", referenceMain},
      {"scripts", scriptsMain},
      {"objectives", objectivesMain},
      {"dose", doseMain},
      {"yardstick", yardstickMain},
      {"anatomy", anatomyMain},
      {"search", searchMain},
      {"hunt", huntMain},
      {"orders", ordersMain},
      {"meta", metaMain},
      {"fit", fitMain},
      {"feel", feelMain},
      {"calibrate", calibrateMain},
      {"evaluate", evaluateMain},
      {"explain", explainMain},
      {"genomes", genomesMain},
      {"rates", ratesMain},
      {"hunt-calibrate", huntCalibrateMain},
  };
  return value;
}

/** The exit code of the program for these arguments (the command's name first). */
static double run(base::Array<std::string> arguments) {
  const auto command = arguments.length() > 0 ? COMMANDS().get(arguments[0]) : base::none;
  if (!command.has()) {
    base::consoleError(base::cat("usage: cl-league <command> [arguments]; commands: ", COMMANDS().keys().join(", ")));
    return 1;
  }
  try {
    return (*command)(arguments.slice(1));
  } catch (const base::Error& err) {
    base::consoleError(err.message());
    return 1;
  }
}

}  // namespace cl::league

// The one place the program meets the C runtime (exempt from the pattern rules).
int main(int argc, char** argv) {
  const cl::base::Array<std::string> arguments{};
  for (int i = 1; i < argc; i++) arguments.push(std::string(argv[i]));
  return static_cast<int>(cl::league::run(arguments));
}
