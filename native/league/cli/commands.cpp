#include "league/cli/commands.h"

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
static base::Record<std::string> USAGES();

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

/** The commands that do not print a longer usage of their own (`scripts` and `hunt` do). */
static base::Record<std::string> USAGES() {
  static thread_local const base::Record<std::string> value = {
      {"match",
       R"(usage: cl-league match [--map district] [--mode 4v4] [--seed 1] [--a <bot>] [--b <bot>] [--in <builds.json>]
      [--out <dir>] [--max-minutes 90] [--no-log]

Plays one match and writes its log and summary to native/out/league/matches, or to --out. Bot types are those of
`cl-league scripts --help`.)"},
      {"replay",
       R"(usage: cl-league replay <file.log.jsonl>

Plays the log of a match again without bots and compares the state hash at every window boundary.)"},
      {"batch",
       R"(usage: cl-league batch [--map district] [--mode 4v4] [--seeds 1-10] [--a <bot>] [--b <bot>]
      [--min 15 --max 35] [--verify]

Plays one match per seed and prints a table. --verify plays every log again and compares all hashes.)"},
      {"compare",
       R"(usage: cl-league compare [--map backstreet] [--mode 1v1] [--seeds 1-10] [--builds <name>,...] [--dodging]
      [--samples 3,6,9,12] [--jobs 8] [--journal <file.jsonl>] [--out <file.json>] [--markdown]
      [--set <coefficient>=<value>,...] [--field <file.json>]

Plays every build against every other, sides swapped, and prints the win rates and the prices. With --dodging the
builds step out of what they can, as prices assume.)"},
      {"recipes",
       R"(usage: cl-league recipes [--verbose]

Checks the example Programs in content/programs/examples and prints their prices.)"},
      {"reference",
       R"(usage: cl-league reference [--check]

Writes docs/design/programs-reference.md from code and data; --check only says whether it is up to date.)"},
      {"objectives",
       R"(usage: cl-league objectives --in <records.json>[,<records.json>...]

Prints what the records of `cl-league scripts <task> --out <file.json>` say about the neutral objectives. Several files
are read as one run.)"},
      {"dose",
       R"(usage: cl-league dose --objective relay|wrecker|BITE|OVERCLOCK|ESCORT --factor <number> [--alone]
   or: cl-league dose --off

Prints a patch for CYBERLANE_BALANCE that scales the effect of one neutral objective, or switches all of them off.)"},
      {"yardstick",
       R"(usage: cl-league yardstick --out <dir> [--jobs 8] [--seeds-backstreet 1-20] [--seeds-district 1-4]
      [--in <builds.json> [--which strong|weak] [--top 20] [--confirm-backstreet 1-3] [--confirm-district 1]]

The yardstick of a balance round: the table of the example scripts on both maps, and builds confirmed against them.)"},
      {"anatomy",
       R"(usage: cl-league anatomy --a <bot> --b <bot> [--map backstreet] [--mode 1v1] [--seeds 1-5]
      [--in <builds.json>] [--out <file.json>]

Shows where a lead comes from: damage to structures, kills, last hits, Credits and deaths of two bot types. Bot types
are those of `cl-league scripts --help`.)"},
      {"search",
       R"(usage: cl-league search --out <dir> [--map backstreet] [--mode 1v1] [--seed 1] [--generations 6] [--population 40]
      [--elites 12] [--fresh 0.25] [--rounds <from>-<to>] [--focus none|credits|drawbacks] [--budget 4500] [--top 20]
      [--jobs 8] [--set <coefficient>=<value>,...] [--confirm-seeds 1-3] [--no-confirm]

Searches the space of builds for those whose win rate does not fit their price.)"},
      {"orders",
       R"(usage: cl-league orders --out <dir> [--map backstreet] [--mode 1v1] [--scripts <name>,...] [--passes 1]
      [--generations 4] [--variants 20] [--seed 1] [--confirm-seeds 1-6] [--margin 0.03] [--jobs 8] [--no-confirm]
      [--write]

Searches the order of purchases that wins most for every example script. --write puts the result into content/scripts.)"},
      {"meta",
       R"(usage: cl-league meta --out <dir> [--map backstreet] [--mode 1v1] [--passes 5] [--jobs 8] [--seeds 1-20]
      [--confirm-seeds 1-5] [--verify-seeds 21-30] [--join 0.55] [--candidates 5] [--add <builds.json>,...]
      [--generations <n>] [--population <n>] [--search-seed 1] [--budget 4500] [--variant <words>] [--table-only]

Computes the stable mixture of a population of ways to play and searches for builds that beat it.)"},
      {"fit",
       R"(usage: cl-league fit --out <dir> --coef <coefficient>,... [--map backstreet] [--mode 1v1] [--panel <builds.json>,...]
      [--seeds 1-2] [--sweeps 3] [--step 2] [--span 4] [--anchor 0.001] [--budget 4500] [--jobs 8]
      [--set <coefficient>=<value>,...] [--script-play]
   or: cl-league fit --out <dir> --scan <coefficient>=<value>,<value>,...

Sets several coefficients of the price function together, or prints the rates along one of them (--scan).)"},
      {"feel",
       R"(usage: cl-league feel --out <dir> [--map backstreet] [--mode 1v1] [--seeds 1-3] [--opponents 2] [--bots <name>,...]
      [--jobs 2] [--max-minutes 60]

Reports what matches of the example scripts feel like: first purchase, Credits, kills, deaths, time without events.)"},
      {"calibrate",
       R"(usage: cl-league calibrate --coef <coefficient> --values <value>,... [--family control]
      [--map backstreet] [--mode 1v1] [--rounds 3] [--set <coefficient>=<value>,...] [--jobs 8]
      [--journal <file.jsonl>]

Prints how often a family of builds wins at each value of one coefficient.)"},
      {"evaluate",
       R"(usage: cl-league evaluate --in <top.json> [--which strong|weak] [--map backstreet] [--mode 1v1] [--rounds 3]
      [--jobs 8] [--journal <file.jsonl>] [--set <coefficient>=<value>,...] [--markdown] [--verbose]
      [--out <file.json>]

Measures the builds of a search again against the reference group.)"},
      {"explain",
       R"(usage: cl-league explain [--build burst] [--budget 4500] [--map backstreet] [--mode 1v1]
      [--set <coefficient>=<value>,...] [--augments]

Prints what a registered build owns at a budget and every line of its price.)"},
      {"genomes",
       R"(usage: cl-league genomes [--seed 1] [--count 10] [--budget 4500] [--map backstreet] [--mode 1v1]
   or: cl-league genomes --validate <count> [--seed 1]

Prints random builds of the search's generator, or checks how many of that many Programs are legal.)"},
      {"rates",
       R"(usage: cl-league rates [--map backstreet] [--mode 1v1] [--seeds 1-4] [--builds <name>,...] [--field <file.json>]
      [--set <coefficient>=<value>,...] [--jobs 8] [--journal <file.jsonl>] [--out <file.json>]

Prints what players reach per minute: attacks landed, Program hits, last hits, metres walked, Integrity lost.)"},
      {"hunt-calibrate",
       R"(usage: cl-league hunt-calibrate

Measures the reference builds and the known outliers against the whole reference field on Backstreet 1v1.)"},
  };
  return value;
}

base::Array<std::string> leagueCommands() {
  return COMMANDS().keys();
}

std::string leagueUsage(std::string command) {
  const auto usage = USAGES().get(command).orElse("");
  if (!base::includes(usage, "[--map ")) return usage;
  return base::cat(usage, "\nWhat an option in brackets shows is its default on that map; the other map has a mode and numbers of its own.");
}

double runLeague(base::Array<std::string> arguments) {
  const auto command = arguments.length() > 0 ? COMMANDS().get(arguments[0]) : base::none;
  if (!command.has()) {
    const std::string usage = base::cat("usage: cl-league <command> [arguments]; commands: ", leagueCommands().join(", "),
                                        "\ncl-league <command> --help says how one is used");
    const bool asked = arguments.length() > 0 && base::Array<std::string>{"--help", "-h", "help"}.includes(arguments[0]);
    if (asked)
      base::consoleLog(usage);
    else
      base::consoleError(usage);
    return asked ? 0 : 1;
  }
  const auto rest = arguments.slice(1);
  const auto usage = leagueUsage(arguments[0]);
  if (!usage.empty() && (rest.includes("--help") || rest.includes("-h"))) {
    base::consoleLog(usage);
    return 0;
  }
  try {
    return (*command)(rest);
  } catch (const base::Error& err) {
    base::consoleError(base::cat(err.message(), "\n(cl-league ", arguments[0], " --help says how it is used)"));
    return 1;
  }
}

}  // namespace cl::league
