// node packages/league/src/cli/orders.ts --out <directory> [--map backstreet --mode 1v1] [--scripts needle,mire]
//      [--passes 1] [--generations 5] [--variants 20] [--seed 1] [--confirm-seeds 1-6] [--margin 0.03]
//      [--jobs 8] [--no-confirm] [--write]
//
// Purchase orders that follow the prices: run it after every change to content/pricing.json.
//
// For every example script (its kit and its tactics stay) it searches the order of purchases, the Augment cycle
// and the moment of each upgrade that wins most against the other scripts with their present orders. The search
// plays with the fast TypeScript tactic (meta/orders.ts). Then the script itself plays its present order, the
// order it was written with and the three best orders of the search against the other scripts, and the best of
// them in script play is taken if it beats the present order by the margin; otherwise the present order stays.
// Scripts are done one after the other, and each meets the orders the ones before it have just taken.
//
// --write puts the result into content/scripts/orders.json and content/scripts/common/orders.lua, which the
// scripts read (per team size: the 1v1 and the 4v4 have orders of their own). Without it the run only reports.
// Every match is in a journal in --out: the same command again continues an interrupted run.
// At most twelve matches at once (--jobs, default eight). Exit code: 0 done, 1 error.
#include "league/cli/orders.h"
#include "base/host.h"
#include "league/args.h"
#include "league/content.h"
#include "league/host.h"
#include "league/meta/luaPool.h"
#include "league/meta/matrix.h"
#include "league/meta/orders.h"
#include "league/meta/playstyles.h"
#include "league/scriptLeague.h"
#include "league/scripts.h"
#include "league/search/pool.h"
#include "sim/math/prng.h"
#include "sim/programs/types.h"

namespace cl::league {

static std::string describe(base::Ref<Order> order);
static std::string pct(double x);

namespace {

struct Tried {
  std::string label;
  base::Ref<Order> order;
  /** Rate against the field with the TypeScript tactic, if the search measured this order. */
  base::Null<double> search;
  /** Rate against the other scripts in script play, with its 95 % interval. */
  double rate;
  double low;
  double high;
  double games;
};
CL_FIELDS(Tried, label, order, search, rate, low, high, games);

namespace orders {

struct ScriptReport {
  std::string name;
  double pass;
  double searched;
  /** Rate of the present order and of the best order in the search (TypeScript tactic). */
  double searchStart;
  double searchBest;
  base::Array<base::Ref<Tried>> tried;
  std::string chosen;
  bool changed;
  base::Ref<Order> order;
};
CL_FIELDS(ScriptReport, name, pass, searched, searchStart, searchBest, tried, chosen, changed, order);

}  // namespace orders

}  // namespace

static std::string describe(base::Ref<Order> order) {
  const auto steps = order->opening.map([&](OrderStep s) {
    if (const auto a = s.tryAs<OrderStepAugment>()) return a->augment;
    if (const auto r = s.tryAs<OrderStepReplace>()) return base::cat(r->replace, ">", r->program, "@", r->at);
    return base::toUpperCase(s.as<OrderStepProgram>()->program);
  });
  return base::cat(steps.join(" "), " | ", order->cycle.join(" "));
}

static std::string pct(double x) {
  return base::toFixed(x * 100, 0) + " %";
}

namespace {

struct OrdersMainCandidates {
  std::string label;
  base::Ref<Order> order;
  base::Null<double> search;
};
CL_FIELDS(OrdersMainCandidates, label, order, search);

struct AddR {
  base::Ref<Order> order;
  base::Null<double> rate;
};
CL_FIELDS(AddR, order, rate);

}  // namespace

double ordersMain(base::Array<std::string> argv) {
  const auto args = parseArgs(argv);
  const auto out = args->options.get("out").orElse("");
  if (out.empty()) throw base::Error("--out <directory> is required: the journals there make the run resumable");
  makeDirectory(out);
  const auto mapId = args->options.get("map").orElse("backstreet");
  const auto modeId = args->options.get("mode").orElse(mapId == "district" ? "4v4" : "1v1");
  const auto content = loadContent(mapId, modeId);
  const auto size = base::str(content->mode->teamSize);
  const double jobs = base::max(1, base::min(12, intOption(args, "jobs", 8)));
  const auto scripts = !args->options.get("scripts").orElse("").empty() ? base::split(args->options["scripts"], ",") : PLAYSTYLES();
  for (const auto& s : scripts) {
    if (!PLAYSTYLES().includes(s)) throw base::Error(base::cat("unknown script \"", s, "\" (known: ", PLAYSTYLES().join(", "), ")"));
  }
  const auto o = orderSearchDefaults(mapId, modeId);
  o->seed = intOption(args, "seed", 1);
  o->generations = intOption(args, "generations", o->generations);
  o->variants = intOption(args, "variants", o->variants);
  const double passes = intOption(args, "passes", 1);
  const bool confirm = !args->options.has("no-confirm");
  const auto confirmSeeds = seedList(args->options.get("confirm-seeds").orElse(mapId == "district" ? "1-2" : "1-6"));
  const double margin = !args->options.get("margin").orElse("").empty() ? base::toNumber(args->options["margin"]) : 0.03;
  const auto kits = loadKits();
  const auto augments = content->balance->augments.keys();
  const auto file = readOrderFile();
  const base::Record<base::Ref<Order>> current{};
  for (const auto& name : PLAYSTYLES()) {
    const base::Record<base::Ref<sim::ProgramDef>> kit = kits[name];
    current.set(name, repairOrder(orderFor(file, content->mode->teamSize, name), spaceOf(name, augments)));
    const auto bad = orderProblems(current[name], kit, augments);
    if (bad.length() > 0) throw base::Error(base::cat("order of ", name, ": ", bad.join("; ")));
  }
  // The TypeScript league's journal does not know the code it was played with; the file name does.
  const auto ts = createPool(base::make<PoolOptions>(
      {.workers = jobs, .journal = joinPath(out, base::cat("orders-", mapId, ".ts-", base::slice(codeFingerprint(), 0, 10), ".journal.jsonl"))}));
  const auto lua = createLuaPool(base::make<LuaPoolOptions>(
      {.processes = confirm ? jobs : 0, .journal = joinPath(out, base::cat("orders-", mapId, ".lua.journal.jsonl")), .maxMinutes = o->maxMinutes}));
  const double started = base::nowMs() / 1000;
  const base::Array<base::Ref<orders::ScriptReport>> reports{};
  const base::Array<std::string> lines{};
  const auto say = [&](std::string line) {
    lines.push(line);
    writeStderr(line + "\n");
  };
  say(base::cat(
      mapId, " ", modeId, ": purchase orders for ", scripts.join(", "), "; ", passes, " pass", passes == 1 ? "" : "es", ", ", o->generations,
      " generations of ", o->variants, " variants, seeds ", o->rounds.join("/"), " per stage; confirmation ",
      confirm ? base::cat("with seeds ", confirmSeeds[0], " to ", confirmSeeds[confirmSeeds.length() - 1], ", margin ", pct(margin)) : "off"));
  for (double pass = 1; pass <= passes; pass++) {
    for (const auto& name : scripts) {
      const auto kit = kits[name];
      const auto space = spaceOf(name, augments);
      const auto others = PLAYSTYLES().filter([&](std::string n) { return n != name; });
      const auto field = others.map([&](std::string n) {
        return base::make<Opponent>({.name = "field-" + n, .build = specOf("field-" + n, current[n], kits[n]), .weight = 1});
      });
      const auto hand = repairOrder(HAND_ORDERS()[name], space);
      const auto rng = sim::createPrng(base::ushr(o->seed * 7919 + PLAYSTYLES().indexOf(name) * 104729 + pass * 31, 0));
      const auto found = searchOrders(ts, rng, name, kit, space, {current[name], hand}, field, o);
      const auto best = found->ranked.get(0);
      const double searchStart = found->start[0]->rate;
      // What goes to script play: the present order, the hand-written one, the search's three best.
      const base::Array<base::Ref<OrdersMainCandidates>> candidates{
          base::make<OrdersMainCandidates>({.label = "present", .order = current[name], .search = searchStart})};
      const base::Set<std::string> seen{orderKey(current[name])};
      const auto add = [&](std::string label, base::Ref<AddR> r) {
        const auto key = orderKey(r->order);
        if (seen.has(key)) return;
        seen.add(key);
        candidates.push(base::make<OrdersMainCandidates>({.label = label, .order = r->order, .search = r->rate}));
      };
      const auto asWritten = found->start.get(1);
      add("as written",
          asWritten ? base::make<AddR>({.order = asWritten->order, .rate = asWritten->rate}) : base::make<AddR>({.order = hand, .rate = base::none}));
      double n = 0;
      for (const auto& r : found->ranked) {
        if (n >= 3) break;
        if (seen.has(orderKey(r->order))) continue;
        add(base::cat("search ", ++n), base::make<AddR>({.order = r->order, .rate = r->rate}));
      }
      base::Array<base::Ref<Tried>> tried;
      if (confirm) {
        const BuildBook book{};
        for (const auto& other : others) book.set("cur-" + other, specOf("cur-" + other, current[other], kits[other]));
        const auto types = candidates.map([&](base::Ref<OrdersMainCandidates> c, double i) {
          const auto key = base::cat("try-", name, "-", pass, "-", i);
          book.set(key, specOf(key, c->order, kit));
          return base::cat(ORDER_PREFIX, name, ":", key);
        });
        const auto opponents = others.map([&](std::string other) { return base::cat(ORDER_PREFIX, other, ":cur-", other); });
        const base::Array<base::Ref<LuaJob>> list{};
        for (const auto& type : types) {
          for (const auto& opp : opponents) {
            for (const auto& seed : confirmSeeds) {
              list.push(base::make<LuaJob>({{.a = type, .b = opp, .seed = seed}, mapId, modeId}));
              list.push(base::make<LuaJob>({{.a = opp, .b = type, .seed = seed}, mapId, modeId}));
            }
          }
        }
        const auto records = lua->run(list, book);
        tried = candidates.map([&](base::Ref<OrdersMainCandidates> c, double i) {
          const auto mine = records.filter([&](base::Ref<MatchRecord> r) { return r->a == types[i] || r->b == types[i]; });
          const auto row = tableOf(base::Array<std::string>{types[i]}.concat(opponents), mine)[0].slice(1);
          const auto r = rateAgainstMixture(row, opponents.map([&](std::string) { return 1.0; }));
          return base::make<Tried>(
              {.label = c->label, .order = c->order, .search = c->search, .rate = r->rate, .low = r->low, .high = r->high, .games = r->games});
        });
      } else {
        tried = candidates.map([&](base::Ref<OrdersMainCandidates> c) {
          return base::make<Tried>(
              {.label = c->label, .order = c->order, .search = c->search, .rate = c->search.orElse(0), .low = 0, .high = 1, .games = 0});
        });
      }
      // The best in script play is taken if it beats the present order by the margin.
      auto pick = tried[0];
      for (const auto& t : tried.slice(1))
        if (t->rate > pick->rate) pick = t;
      if (pick != tried[0] && pick->rate < tried[0]->rate + margin) pick = tried[0];
      const bool changed = pick != tried[0];
      current.set(name, pick->order);
      reports.push(base::make<orders::ScriptReport>({.name = name,
                                                     .pass = pass,
                                                     .searched = found->ranked.length(),
                                                     .searchStart = searchStart,
                                                     .searchBest = best ? best->rate : searchStart,
                                                     .tried = tried,
                                                     .chosen = pick->label,
                                                     .changed = changed,
                                                     .order = pick->order}));
      say("");
      say(base::cat(name, " (pass ", pass, "): the search took the present order from ", pct(searchStart), " to ",
                    pct(best ? best->rate : searchStart), " against the field (TypeScript tactic)"));
      say(base::Array<std::string>{base::padEnd("  order", 14), base::padStart("search", 7), base::padStart("script", 7),
                                   base::padStart("95 % interval", 14), base::padStart("matches", 8), "  purchases | cycle"}
              .join(" "));
      for (const auto& t : tried) {
        say(base::Array<std::string>{
            base::padEnd("  " + t->label, 14), base::padStart(t->search == base::none ? "" : pct(*t->search), 7),
            base::padStart(t->games > 0 ? pct(t->rate) : "", 7),
            base::padStart(t->games > 0 ? base::cat(base::toFixed(t->low * 100, 0), " to ", base::toFixed(t->high * 100, 0), " %") : "", 14),
            base::padStart(base::str(t->games), 8), "  " + describe(t->order)}
                .join(" "));
      }
      say(base::cat("  taken: ", pick->label, changed ? "" : " (nothing beat it by the margin)"));
    }
  }
  ts->close();
  lua->close();
  const double elapsed = base::nowMs() / 1000 - started;
  say("");
  say(base::cat(ts->stats->played, " matches with the TypeScript tactic and ", lua->stats->played, " in script play in this run (",
                ts->stats->fromJournal, " and ", lua->stats->fromJournal, " from the journals), ", base::toFixed(elapsed, 0), " s on ", jobs,
                " workers"));
  base::writeTextFile(joinPath(out, base::cat("orders-", mapId, ".txt")), lines.join("\n") + "\n");
  base::writeTextFile(joinPath(out, base::cat("orders-", mapId, ".json")),
                      base::stringify(base::JsonObject{{"map", mapId},
                                                       {"mode", modeId},
                                                       {"options", base::toJson(o)},
                                                       {"confirmSeeds", base::toJson(confirmSeeds)},
                                                       {"margin", margin},
                                                       {"reports", base::toJson(reports)},
                                                       {"orders", base::toJson(current)}},
                                      1) +
                          "\n");
  if (args->options.has("write")) {
    file->note =
        "Purchase orders of the example scripts by team size, written by `npm run orders -- --write`. The scripts read common/orders.lua, which is "
        "made from this file.";
    file->madeFor.set(size, content->fingerprint->pricing + content->fingerprint->balance);
    file->orders.set(size, {});
    for (const auto& name : PLAYSTYLES()) file->orders[size].set(name, current[name]);
    base::writeTextFile(ORDER_FILE(), base::stringify(file, 1) + "\n");
    base::writeTextFile(joinPath(CONTENT_DIR(), "scripts", "common", "orders.lua"), ordersLua(file));
    say(base::cat("written: content/scripts/orders.json and content/scripts/common/orders.lua (team size ", size, ")"));
  }
  return 0;
}

}  // namespace cl::league
