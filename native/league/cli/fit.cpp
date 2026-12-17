// node packages/league/src/cli/fit.ts --out <directory> --coef burstIntegrity,regenPerPoint,... [--panel a.json,b.json]
//      [--map backstreet --mode 1v1] [--seeds 1-2] [--sweeps 3] [--step 2] [--span 4] [--anchor 0.001] [--jobs 8]
//      [--scan name=v1,v2,v3] [--set name=value,...]
//
// Sets several coefficients of the price function together (meta/fit.ts): the panel plays a round robin with
// the TypeScript tactic under a vector of coefficients, and a coordinate search moves the vector until no
// member wins or loses much against the rest. The panel is the ten example scripts with their purchase orders
// for the prices in force, plus the builds of --panel (a search's top.json, the finds.json of `npm run meta`, a
// list of { name, build } or { name: build }); builds of one family share the weight of one member.
//
// --scan plays the panel at each of the given values of one coefficient, everything else as it is (or as --set
// says), and prints every member's rate: the dose-response curve of that coefficient on this panel.
//
// Nothing is written into content/: the output is fit.txt and fit.json in --out, and a line to paste into
// CYBERLANE_PRICING. A fitted vector is a proposal; see the note at the end of the report.
// At most twelve matches at once. Exit code: 0 done, 1 error.
#include "league/cli/fit.h"

#include "bots/builds.h"
#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "league/meta/fit.h"
#include "league/meta/loop.h"
#include "league/meta/luaPool.h"
#include "league/meta/playstyles.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"
#include "league/search/pool.h"
#include "league/search/setup.h"

namespace cl::league {

static base::Array<base::Json> readBuilds(std::string file);

static base::Array<base::Json> readBuilds(std::string file) {
  const auto raw = base::Json::parse(base::readTextFile(file));
  if (raw.isArray()) return raw.asArray();
  const auto o = raw;
  if (o["strong"].isArray()) return o["strong"].asArray();
  return o.asObject().keys().filter([&](std::string name) { return name != "note" && o[name].typeOf() == "object"; }).map([&](std::string name) {
    return base::Json(base::JsonObject{{"name", name}, {"build", o[name]}});
  });
}

namespace {
struct Added {
  std::string name;
  base::Ref<bots::BuildSpec> build;
  std::string family;
};
CL_FIELDS(Added, name, build, family);

struct Rows {
  double value;
  base::Array<double> rates;
  double spread;
};
CL_FIELDS(Rows, value, rates, spread);
}  // namespace

double fitMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto out = args->options.get("out").orElse("");
  if (out.empty()) throw base::Error("--out <directory> is required");
  makeDirectory(out);
  const auto mapId = args->options.get("map").orElse("backstreet");
  const auto modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto content = loadContent(mapId, modeId);
  const auto preview = previewFor(mapId, modeId);
  const double budget = intOption(args, "budget", mapId == "district" ? 2500 : 4500);
  const auto kits = loadKits();
  const auto file = readOrderFile();
  const auto panel = PLAYSTYLES().map([&](std::string name) {
    const auto build = base::make<bots::BuildSpec>(*specOf(name, orderFor(file, content->mode->teamSize, name), kits[name]));
    build->dodge = true;
    return base::make<PanelMember>({.name = name, .build = build, .weight = 1});
  });
  const base::Array<base::Ref<Added>> added;
  for (const auto& path : base::split(args->options.get("panel").orElse(""), ",").filter([](std::string p) { return base::length(p) > 0; })) {
    for (const auto& t : readBuilds(path)) {
      if (!t["build"].truthy() || panel.some([&](base::Ref<PanelMember> m) { return m->name == t["name"]; }) ||
          added.some([&](base::Ref<Added> m) { return m->name == t["name"]; }))
        continue;
      const auto build = t["build"].asObject().clone();
      build.set("name", t["name"]);
      build.set("dodge", true);
      const auto spec = base::castJson<base::Ref<bots::BuildSpec>>(build);
      added.push(base::make<Added>({.name = t["name"].asString(), .build = spec, .family = familyAt(preview, spec, budget)->key}));
    }
  }
  // Builds of one family share one member's weight.
  for (const auto& a : added)
    panel.push(base::make<PanelMember>(
        {.name = a->name, .build = a->build, .weight = 1 / added.filter([&](base::Ref<Added> x) { return x->family == a->family; }).length()}));
  const auto fixed = coefficientOverrides(args->options.get("set")).orElse({});
  const auto o = base::make<FitOptions>({
      .map = mapId,
      .mode = modeId,
      .seeds = seedList(args->options.get("seeds").orElse(mapId == "district" ? "1" : "1-2")),
      .maxMinutes = mapId == "district" ? 60.0 : 40.0,
      .start = {},
      .span = !args->options.get("span").orElse("").empty() ? base::toNumber(args->options["span"]) : 4,
      .step = !args->options.get("step").orElse("").empty() ? base::toNumber(args->options["step"]) : 2,
      .sweeps = intOption(args, "sweeps", 3),
      .anchor = !args->options.get("anchor").orElse("").empty() ? base::toNumber(args->options["anchor"]) : 0.001,
  });
  // --script-play: the round robin is played by the scripts themselves (the example scripts with their orders
  // from content/scripts/common/orders.lua, the builds of --panel by the generic script). Slower by a factor of
  // about fifteen, and the real yardstick: the TypeScript tactic plays some builds worse than their scripts do.
  const bool scriptPlay = args->options.has("script-play");
  const double jobs = base::max(1, base::min(12, intOption(args, "jobs", 8)));
  const base::Null<base::Ref<Pool>> pool =
      scriptPlay ? base::Null<base::Ref<Pool>>(base::none)
                 : createPool(base::make<PoolOptions>(
                       {.workers = jobs,
                        .journal = joinPath(out, base::cat("fit-", mapId, ".ts-", base::slice(codeFingerprint(), 0, 10), ".journal.jsonl"))}));
  const auto members = panel.map([&](base::Ref<PanelMember> m) {
    return base::make<ScriptMember>(
        {.name = m->name, .type = PLAYSTYLES().includes(m->name) ? scriptType(m->name) : GENERIC_PREFIX + m->name, .weight = m->weight});
  });
  const BuildBook book;
  for (const auto& a : added) book.set(a->name, a->build);
  const auto luaJournal = joinPath(out, base::cat("fit-", mapId, ".lua.journal.jsonl"));
  const auto evaluate = [=](base::Record<double> values, base::Ref<FitOptions> options) {
    return pool ? evaluatePanel(*pool, panel, values, options)
                : evaluatePanelInScriptPlay(
                      [=] {
                        return createLuaPool(
                            base::make<LuaPoolOptions>({.processes = jobs, .journal = luaJournal, .maxMinutes = options->maxMinutes}));
                      },
                      members, book, values, options);
  };
  const std::string how = scriptPlay ? "script play" : "TypeScript tactic";
  const double started = base::nowMs() / 1000;
  const auto pct = [](double x) {
    return base::padStart(base::toFixed(x * 100, 0), 3) + " %";
  };
  if (!args->options.get("scan").orElse("").empty()) {
    const double eq = base::indexOf(args->options["scan"], "=");
    const auto name = base::slice(args->options["scan"], 0, eq);
    const auto values = base::split(base::slice(args->options["scan"], eq + 1), ",").map([](std::string v) { return base::toNumber(v); });
    const double now = preview->coefficient(name);
    const base::Array<base::Ref<Rows>> rows;
    for (const auto& v : values) {
      const auto coefficients = fixed.clone();
      coefficients.set(name, v);
      const auto options = base::make<FitOptions>(*o);
      options->start = fixed.clone();
      options->start.set(name, v);
      const auto e = evaluate(coefficients, options);
      rows.push(base::make<Rows>({.value = v, .rates = e->rates, .spread = e->spread}));
      writeStderr(base::cat(name, " = ", v, ": distance from one half ", base::toFixed(base::sqrt(e->spread) * 100, 1), " points\n"));
    }
    if (pool) pool->close();
    const base::Array<std::string> lines{base::cat(mapId, " ", modeId, ": the panel's rates by ", name, " (in content: ", now, "); ", how, ", seeds ",
                                                   o->seeds.join(", "), " with swapped sides",
                                                   fixed.keys().length() > 0 ? base::cat("; set: ", base::stringify(fixed)) : "")};
    lines.push(
        base::Array<std::string>{base::padEnd("member", 22)}.concat(values.map([](double v) { return base::padStart(base::str(v), 8); })).join(" "));
    panel.forEach([&](base::Ref<PanelMember> m, double i) {
      lines.push(base::Array<std::string>{base::padEnd(m->name, 22)}
                     .concat(rows.map([&](base::Ref<Rows> r) { return base::padStart(pct(r->rates[i]), 8); }))
                     .join(" "));
    });
    lines.push(base::Array<std::string>{base::padEnd("distance (points)", 22)}
                   .concat(rows.map([](base::Ref<Rows> r) { return base::padStart(base::toFixed(base::sqrt(r->spread) * 100, 1), 8); }))
                   .join(" "));
    const auto text = lines.join("\n");
    base::consoleLog(text);
    base::writeTextFile(joinPath(out, base::cat("scan-", name, "-", mapId, ".txt")), text + "\n");
    return 0;
  }
  const auto names = base::split(args->options.get("coef").orElse(""), ",").filter([](std::string n) { return base::length(n) > 0; });
  if (names.length() == 0) throw base::Error("--coef name[,name...] is required (or --scan name=v1,v2)");
  for (const auto& name : names) {
    const auto value = fixed.get(name);
    o->start.set(name, value.has() ? *value : preview->coefficient(name));
  }
  const auto result = fitCoefficients(
      pool, panel, o,
      [=](base::Ref<FitTrace> t, base::Ref<Evaluation> best) {
        writeStderr(base::cat(
            "[", base::toFixed(base::nowMs() / 1000 - started, 0), " s] sweep ", t->sweep + 1, " ", t->coefficient, ": ",
            t->tried.map([](base::Ref<FitTraceTried> x) { return base::cat(x->value, " -> ", base::toFixed(base::sqrt(x->spread) * 100, 1)); })
                .join(", "),
            "; kept ", t->kept, "; distance now ", base::toFixed(base::sqrt(best->spread) * 100, 1), "\n"));
      },
      scriptPlay ? base::Opt<base::Fn<base::Ref<Evaluation>(base::Record<double>)>>([=](base::Record<double> values) { return evaluate(values, o); })
                 : base::none);
  if (pool) pool->close();
  const double elapsed = base::nowMs() / 1000 - started;
  const base::Record<double> changed;
  for (const auto& name : names)
    if (result->best->values[name] != o->start[name]) changed.set(name, result->best->values[name]);
  const auto text = base::replace(formatFit(result, panel), "round robin with the TypeScript tactic", base::cat("round robin, ", how)) +
                    base::cat("\n\nCYBERLANE_PRICING='", base::stringify(changed), "'\n", result->evaluations, " vectors of ", result->start->matches,
                              " matches, ", base::toFixed(elapsed, 0), " s.");
  base::consoleLog(text);
  base::writeTextFile(joinPath(out, base::cat("fit-", mapId, ".txt")), text + "\n");
  base::writeTextFile(joinPath(out, base::cat("fit-", mapId, ".json")), base::stringify(result, 1) + "\n");
  return 0;
}

}  // namespace cl::league
