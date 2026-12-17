// node packages/league/src/cli/explain.ts --build burst [--budget 4500] [--map backstreet --mode 1v1]
//      [--set name=value,...] [--augments]
// Prints what a registered build owns at a budget and every line of its price. With --augments it prints the
// price of the first level of every Augment instead. A tool for reading the price function.
#include "league/cli/explain.h"

#include "base/host.h"
#include "bots/builds.h"
#include "league/args.h"
#include "league/search/genome.h"
#include "league/search/setup.h"
#include "sim/pricing/preview.h"
#include "sim/pricing/stats.h"
#include "sim/systems/transaction.h"

namespace cl::league {

double explainMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto preview = previewFor(args->options.get("map").orElse("backstreet"), args->options.get("mode").orElse("1v1"),
                                  coefficientOverrides(args->options.get("set")));
  if (args->options.has("augments")) {
    for (const auto& id :
         base::Array<std::string>{"weapon", "fireRate", "integrity", "plating", "firewall", "mobility", "compute", "bandwidth", "energy"}) {
      const double first = preview->price(base::JsonObject{{"augments", base::JsonObject{{id, 1}}}, {"programs", base::JsonArray{}}});
      const double fifth = preview->price(base::JsonObject{{"augments", base::JsonObject{{id, 5}}}, {"programs", base::JsonArray{}}});
      const double fourth = preview->price(base::JsonObject{{"augments", base::JsonObject{{id, 4}}}, {"programs", base::JsonArray{}}});
      base::consoleLog(base::cat(base::padEnd(id, 10), " first level ", base::padStart(base::str(first), 5), ", fifth level ",
                                 base::padStart(base::str(fifth - fourth), 5)));
    }
    return 0;
  }
  const auto names = base::split(args->options.get("build").orElse("burst"), ",");
  const double budget = intOption(args, "budget", 4500);
  for (const auto& name : names) {
    const auto spec = bots::BUILDS().get(name);
    if (!spec) throw base::Error(base::cat("unknown build \"", name, "\""));
    const auto at = buildAt(fromBuildSpec(*spec), budget, preview);
    const auto b = preview->explain(base::JsonObject{{"augments", base::toJson(at->augments)}, {"programs", base::toJson(at->programs)}});
    if (const auto bProblem = b.tryAs<sim::BuildProblem>()) throw base::Error(bProblem->reason);
    const auto bBreakdown = b.as<sim::PriceBreakdown>();
    base::consoleLog(base::cat(name, ": P(E) ", bBreakdown->total, " at a budget of ", budget, "; Augments ", base::stringify(at->augments)));
    for (const auto& l : bBreakdown->lines) {
      if (l->program == "") base::consoleLog(base::cat("    ", base::padEnd(l->term, 52), " ", base::padStart(base::toFixed(l->credits, 0), 6)));
    }
    for (const auto& p : bBreakdown->programs) {
      base::consoleLog(base::cat("  ", p->id, ": ", base::toFixed(p->credits, 0), " Credits, ", base::toFixed(p->usesPerMinute, 1),
                                 " uses per minute, g ", base::toFixed(p->g, 2)));
      for (const auto& l : p->lines) {
        base::consoleLog(
            base::cat("    ", base::slice(base::padEnd(l->block + ": " + l->term, 52), 0, 70), " ", base::padStart(base::toFixed(l->credits, 0), 6)));
      }
    }
  }
  return 0;
}

}  // namespace cl::league
