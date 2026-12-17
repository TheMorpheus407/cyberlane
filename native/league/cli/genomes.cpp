// node packages/league/src/cli/genomes.ts [--seed 1] [--count 10] [--validate 500]
// Prints random builds of the search's generator with their prices, or (with --validate) draws many Programs and
// reports how many are legal and why the others are not. A tool for working on the generator.
#include "league/cli/genomes.h"

#include "base/host.h"
#include "league/args.h"
#include "league/search/genome.h"
#include "league/search/setup.h"
#include "sim/math/prng.h"

namespace cl::league {

double genomesMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto rng = sim::createPrng(intOption(args, "seed", 1));
  const auto preview = previewFor(args->options.get("map").orElse("backstreet"), args->options.get("mode").orElse("1v1"));
  if (args->options.has("validate")) {
    const double n = intOption(args, "validate", 500);
    double legal = 0;
    const base::Record<double> reasons;
    const base::Record<double> kinds;
    for (double i = 0; i < n; i++) {
      const auto def = randomProgram(rng, "p1");
      const auto r = preview->validate(base::toJson(def));
      if (r->program) {
        legal++;
        const std::string root = def->root["block"].asString();
        kinds.set(root, kinds.get(root).orElse(0) + 1);
      } else {
        const std::string why = base::slice(base::RegExp("[0-9.]+", "g").replace(r->errors.get(0).orElse(""), "#"), 0, 150);
        reasons.set(why, reasons.get(why).orElse(0) + 1);
      }
    }
    base::consoleLog(base::cat(legal, " of ", n, " random Programs are legal; by activation: ", base::stringify(kinds)));
    for (const auto& why : reasons.keys().sort([&](std::string a, std::string b) { return reasons[b] - reasons[a]; })) {
      base::consoleLog(base::cat(base::padStart(base::str(reasons[why]), 5), "  ", why));
    }
    return 0;
  }
  const double count = intOption(args, "count", 10);
  const double budget = intOption(args, "budget", 4500);
  for (double i = 0; i < count; i++) {
    const auto g = randomLegalGenome(rng, preview);
    const auto at = buildAt(g, budget, preview);
    base::consoleLog(base::cat("build ", i + 1, ": P(E) ", at->price, " at ", budget, " Credits, ", at->programs.length(), " Programs, Augments ",
                               base::stringify(at->augments)));
    base::consoleLog(describeGenome(g));
    for (const auto& p : at->programs) {
      base::consoleLog(base::cat("    ", p->id, ": ",
                                 preview->price(base::JsonObject{{"augments", base::JsonObject{}}, {"programs", base::JsonArray{base::toJson(p)}}}),
                                 " Credits alone"));
    }
  }
  return 0;
}

}  // namespace cl::league
