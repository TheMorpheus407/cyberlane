// node packages/league/src/cli/meta.ts --out <directory> [--map backstreet --mode 1v1] [--passes 5] [--jobs 8]
//      [--seeds 1-20] [--confirm-seeds 1-5] [--join 0.55] [--candidates 5] [--add <builds.json>]
//      [--generations 6] [--population 40] [--search-seed 1] [--budget 4500] [--variant <words>] [--table-only]
//
// The yardstick of a balance round: a population of ways to play, its table in
// script play, the stable mixture of that table (the equilibrium of the symmetric zero-sum game), and a search
// that tries to beat the mixture. What the search finds and the generic script confirms joins the population,
// and the mixture is computed again, until nothing beats it clearly or --passes is reached (meta/loop.ts).
//
// The population starts with the ten example scripts, each with its purchase order for the prices in force
// (`npm run orders`), and with the builds of --add (a search's top.json, a list of { name, build } or
// { name: build }), played by the generic script. --variant gives every example script that variant
// (handorder: the orders as written; olddodge: the dodger before it read classes).
//
// Writes into the output directory: report.txt (also printed), result.json (every pass: members, table,
// mixture, confirmations), finds.json (the builds that joined, for --add of a later run), and two journals;
// the same command again continues an interrupted run and, once done, prints the same report from the journals.
// At most twelve matches at once (--jobs, default eight). Exit code: 0 done, 2 a match did not end or a script was halted, 1 error.
#include "league/cli/meta.h"

#include "bots/builds.h"
#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "league/meta/loop.h"
#include "league/meta/luaPool.h"
#include "league/meta/playstyles.h"
#include "league/meta/search.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"
#include "league/search/pool.h"
#include "league/search/setup.h"

namespace cl::league {

static base::Array<base::Json> readBuilds(std::string file);

/** Builds of a file: a search's top.json ({ strong }), a list of { name, build }, or { name: build }. */
static base::Array<base::Json> readBuilds(std::string file) {
  const auto raw = base::Json::parse(base::readTextFile(file));
  if (raw.isArray()) return raw.asArray();
  const auto o = raw.asObject();
  if (o.get("strong").orElse(base::Json{}).isArray()) return o["strong"].asArray();
  return o.keys().map([&](std::string name) { return base::Json(base::JsonObject{{"name", name}, {"build", o[name]}}); });
}

double metaMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto out = args->options.get("out").orElse("");
  if (out.empty()) throw base::Error("--out <directory> is required: the journals there make the run resumable");
  makeDirectory(out);
  const auto mapId = args->options.get("map").orElse("backstreet");
  const auto modeId = args->options.get("mode").orElse((mapId == "district" ? "4v4" : "1v1"));
  const auto content = loadContent(mapId, modeId);
  const auto preview = previewFor(mapId, modeId);
  const auto jobs = base::max(1, base::min(12, intOption(args, "jobs", 8)));
  const auto search = mixtureSearchDefaults(mapId, modeId);
  search->generations = intOption(args, "generations", search->generations);
  search->population = intOption(args, "population", search->population);
  const auto o = metaDefaults(mapId, modeId, search);
  if (!args->options.get("seeds").orElse("").empty()) o->seeds = seedList(args->options["seeds"]);
  if (!args->options.get("confirm-seeds").orElse("").empty()) o->confirmSeeds = seedList(args->options["confirm-seeds"]);
  if (!args->options.get("verify-seeds").orElse("").empty()) o->verifySeeds = seedList(args->options["verify-seeds"]);
  o->passes = intOption(args, "passes", o->passes);
  o->candidates = intOption(args, "candidates", o->candidates);
  o->budget = intOption(args, "budget", o->budget);
  o->searchSeed = intOption(args, "search-seed", o->searchSeed);
  if (!args->options.get("join").orElse("").empty()) o->join = base::toNumber(args->options["join"]);
  if (args->options.has("table-only")) o->tableOnly = true;
  const auto variant = args->options.get("variant");
  const auto hand = variant.has() && base::split(*variant, "+").includes("handorder");

  const auto kits = loadKits();
  const auto file = readOrderFile();
  const auto members = PLAYSTYLES().map([&](std::string name) {
    // What the script buys: its order for this team size, or the order it was written with.
    const auto order = hand ? HAND_ORDERS()[name] : orderFor(file, content->mode->teamSize, name);
    const auto build = specOf(name, order, kits[name]);
    return base::make<Member>({.name = name,
                               .type = scriptType(name) + (variant.has() && !variant->empty() ? ":" + *variant : ""),
                               .build = build,
                               .origin = "example script",
                               .family = familyAt(preview, build, o->budget)});
  });
  if (!args->options.get("add").orElse("").empty()) {
    for (const auto& file : base::split(args->options["add"], ",")) {
      for (const auto& t : readBuilds(file)) {
        if (!t["build"].truthy() || members.some([&](base::Ref<Member> m) { return t["name"] == m->name; })) continue;
        const auto fields = t["build"].asObject().clone();
        fields.set("name", t["name"]);
        const auto build = base::castJson<base::Ref<bots::BuildSpec>>(base::Json(fields));
        members.push(base::make<Member>({.name = t["name"].asString(),
                                         .type = GENERIC_PREFIX + t["name"].asString(),
                                         .build = build,
                                         .origin = base::cat("added from ", file),
                                         .family = familyAt(preview, build, o->budget)}));
      }
    }
  }
  const auto lua = createLuaPool(
      base::make<LuaPoolOptions>({.processes = jobs, .journal = joinPath(out, "lua.journal.jsonl"), .maxMinutes = o->search->maxMinutes}));
  const auto ts = createPool(base::make<PoolOptions>(
      {.workers = jobs, .journal = joinPath(out, base::cat("ts-", base::slice(codeFingerprint(), 0, 10), ".journal.jsonl"))}));
  const double started = base::nowMs() / 1000;
  const auto log = [&](std::string line) {
    writeStderr(base::cat("[", base::toFixed(base::nowMs() / 1000 - started, 0), " s] ", line, "\n"));
  };
  const auto result = runMeta(lua, ts, preview, members, o, log);
  lua->close();
  ts->close();
  const double elapsed = base::nowMs() / 1000 - started;
  const auto text = formatMeta(result) + base::cat("\n\n", lua->stats->played, " matches in script play and ", ts->stats->played,
                                                   " with the TypeScript tactic in this run (", lua->stats->fromJournal, " and ",
                                                   ts->stats->fromJournal, " from the journals); ", base::toFixed(lua->stats->gameMinutes, 0),
                                                   " and ", base::toFixed(ts->stats->gameMinutes, 0), " game minutes; ", base::toFixed(elapsed, 0),
                                                   " s on ", jobs, " workers.");
  base::consoleLog(text);
  base::writeTextFile(joinPath(out, "report.txt"), text + "\n");
  base::writeTextFile(joinPath(out, "result.json"),
                      base::stringify(base::JsonObject{{"options", base::toJson(result->options)},
                                                       {"passes", result->passes.map([&](base::Ref<PassReport> p) {
                                                          const auto pass = base::toJson(p).asObject();
                                                          pass.set("confirmations", p->confirmations.map([&](base::Ref<Confirmation> c) {
                                                            const auto confirmation = base::toJson(c).asObject();
                                                            confirmation.set("build", base::Json{});
                                                            return base::Json(confirmation);
                                                          }));
                                                          return base::Json(pass);
                                                        })}}) +
                          "\n");
  // The builds that joined, and every build that was confirmed, by name: for --add of a later run.
  const auto finds = result->book.clone();
  const base::Record<base::Ref<bots::BuildSpec>> confirmed{};
  for (const auto& p : result->passes)
    for (const auto& c : p->confirmations) confirmed.set(c->id, c->build);
  base::writeTextFile(joinPath(out, "finds.json"), base::stringify(finds, 1) + "\n");
  base::writeTextFile(joinPath(out, "confirmed.json"), base::stringify(confirmed, 1) + "\n");
  if (!base::fileExists(joinPath(out, "report.txt"))) throw base::Error("the report was not written");
  return result->passes.some([&](base::Ref<PassReport> p) { return p->problems.length() > 0; }) ? 2 : 0;
}

}  // namespace cl::league
