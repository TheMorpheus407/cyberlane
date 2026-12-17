// Coefficients set together, against a panel.
//
// A coefficient of the price function that is set from one family of builds fits that family and overshoots for
// the others (docs/design/programs.md, 9.8). This file sets several at once: a
// panel of builds (the example scripts with their orders, what the searches found, whatever else should stay
// playable) plays a round robin with the fast TypeScript tactic under a vector of coefficients, and the vector is
// moved until no member of the panel wins or loses much against the rest. The measure is the mean squared
// distance of the members' rates from one half, plus a small charge for moving a coefficient far from where it
// stood, so that a coefficient the panel says nothing about stays where it is.
//
// Every vector plays the same seeds, so two vectors are compared on the same matches. The search is a
// coordinate search in the logarithm of each coefficient: sweep by sweep, each coefficient tries a step down
// and a step up and keeps the best; the step halves from sweep to sweep. It is slow and plain on purpose: every
// value it tried is in the trace, and the trace is the dose-response curve of each coefficient on this panel.
//
// What comes out is a proposal. The panel's orders are fixed while it runs, so a member that keeps buying what
// just got dearer looks weaker than a player would be; the orders are searched again afterwards
// (cli/orders.ts) and the result is measured in script play (cli/meta.ts).
#include "league/meta/fit.h"

#include <tuple>

#include "base/inexact.h"
#include "league/host.h"
#include "league/search/jobs.h"

namespace cl::league {

static std::string key(base::Record<double> values);
static std::string pct(double x);

static std::string key(base::Record<double> values) {
  return values.keys().sort().map([&](std::string k) { return base::cat(k, "=", values[k]); }).join(",");
}

/** A value with three significant digits: coefficients are written into a content file by hand. */
double tidy(double v) {
  if (v == 0) return 0;
  const auto digits = 3 - base::ceil(base::inexact::log10(base::abs(v)));
  const auto f = base::inexact::pow(10, digits);
  return base::round(v * f) / f;
}

/** The panel's round robin under a vector of coefficients: every pair, every seed, both sides. */
base::Ref<Evaluation> evaluatePanel(base::Ref<Pool> pool, base::Array<base::Ref<PanelMember>> panel, base::Record<double> values,
                                    base::Ref<FitOptions> o) {
  const base::Array<base::Ref<MatchJob>> jobs;
  const base::Array<std::tuple<double, double>> meta;
  for (double i = 0; i < panel.length(); i++) {
    for (double j = i + 1; j < panel.length(); j++) {
      for (const auto& seed : o->seeds) {
        for (const auto& flip : base::Array<bool>{false, true}) {
          const auto a = flip ? panel[j] : panel[i];
          const auto b = flip ? panel[i] : panel[j];
          jobs.push(base::make<MatchJob>({.map = o->map,
                                          .mode = o->mode,
                                          .seed = seed,
                                          .a = base::make<TeamSpec>({.name = a->name, .build = a->build}),
                                          .b = base::make<TeamSpec>({.name = b->name, .build = b->build}),
                                          .sampleMinutes = {},
                                          .maxMinutes = o->maxMinutes,
                                          .coefficients = values}));
          meta.push(flip ? std::tuple{j, i} : std::tuple{i, j});
        }
      }
    }
  }
  const auto outcomes = pool->run(jobs);
  const auto wins = panel.map([&](base::Ref<PanelMember>) { return 0.0; });
  const auto games = panel.map([&](base::Ref<PanelMember>) { return 0.0; });
  for (double k = 0; k < jobs.length(); k++) {
    const auto [i, j] = meta[k];
    const auto w = outcomes[k]->winner;
    const auto a = w == MatchOutcomeWinner::A ? 1 : w == MatchOutcomeWinner::B ? 0 : 0.5;
    wins.set(i, wins[i] + a);
    wins.set(j, wins[j] + (1 - a));
    games.set(i, games[i] + 1);
    games.set(j, games[j] + 1);
  }
  const auto rates = panel.map([&](base::Ref<PanelMember>, double i) { return games[i] > 0 ? wins[i] / games[i] : 0.5; });
  double spread = 0;
  double total = 0;
  panel.forEach([&](base::Ref<PanelMember> m, double i) {
    spread += m->weight * (rates[i] - 0.5) * (rates[i] - 0.5);
    total += m->weight;
  });
  spread = total > 0 ? spread / total : 0;
  double charge = 0;
  for (const auto& name : values.keys()) {
    const auto d = base::inexact::log(values[name] / o->start[name]);
    charge += o->anchor * d * d;
  }
  return base::make<Evaluation>({.values = values.clone(), .rates = rates, .spread = spread, .score = spread + charge, .matches = jobs.length()});
}

/**
 * The same round robin in script play: the real yardstick, about fifteen times slower. The coefficients reach
 * the matches through CYBERLANE_PRICING, which the worker processes read when they start, so every vector gets
 * a pool of its own; the journal is shared and keeps the vectors apart by the content fingerprint.
 */
base::Ref<Evaluation> evaluatePanelInScriptPlay(base::Fn<base::Ref<LuaPool>()> open, base::Array<base::Ref<ScriptMember>> panel, BuildBook book,
                                                base::Record<double> values, base::Ref<FitOptions> o) {
  const auto before = getEnv("CYBERLANE_PRICING");
  // Every coefficient of the run is in the patch, the ones at their starting value too: the fingerprint of a
  // vector must not depend on which of its values happen to differ from the file.
  const base::Record<double> sorted;
  for (const auto& name : values.keys().sort()) sorted.set(name, values[name]);
  setEnv("CYBERLANE_PRICING", base::stringify(sorted));
  const auto pool = open();
  const auto cleanup = [&] {
    pool->close();
    if (!before.has())
      deleteEnv("CYBERLANE_PRICING");
    else
      setEnv("CYBERLANE_PRICING", *before);
  };
  base::Ref<Evaluation> result;
  try {
    const base::Array<base::Ref<LuaJob>> jobs;
    const base::Array<std::tuple<double, double>> meta;
    for (double i = 0; i < panel.length(); i++) {
      for (double j = i + 1; j < panel.length(); j++) {
        for (const auto& seed : o->seeds) {
          jobs.push(base::make<LuaJob>({{.a = panel[i]->type, .b = panel[j]->type, .seed = seed}, o->map, o->mode}));
          meta.push({i, j});
          jobs.push(base::make<LuaJob>({{.a = panel[j]->type, .b = panel[i]->type, .seed = seed}, o->map, o->mode}));
          meta.push({j, i});
        }
      }
    }
    const auto records = pool->run(jobs, book);
    const auto wins = panel.map([&](base::Ref<ScriptMember>) { return 0.0; });
    const auto games = panel.map([&](base::Ref<ScriptMember>) { return 0.0; });
    for (double k = 0; k < jobs.length(); k++) {
      const auto [i, j] = meta[k];
      const auto a = records[k]->winner.orElse("") == "A" ? 1 : records[k]->winner.orElse("") == "B" ? 0 : 0.5;
      wins.set(i, wins[i] + a);
      wins.set(j, wins[j] + (1 - a));
      games.set(i, games[i] + 1);
      games.set(j, games[j] + 1);
    }
    const auto rates = panel.map([&](base::Ref<ScriptMember>, double i) { return games[i] > 0 ? wins[i] / games[i] : 0.5; });
    double spread = 0;
    double total = 0;
    panel.forEach([&](base::Ref<ScriptMember> m, double i) {
      spread += m->weight * (rates[i] - 0.5) * (rates[i] - 0.5);
      total += m->weight;
    });
    spread = total > 0 ? spread / total : 0;
    double charge = 0;
    for (const auto& name : values.keys()) {
      const auto d = base::inexact::log(values[name] / o->start[name]);
      charge += o->anchor * d * d;
    }
    result = base::make<Evaluation>({.values = values.clone(), .rates = rates, .spread = spread, .score = spread + charge, .matches = jobs.length()});
  } catch (...) {
    cleanup();
    throw;
  }
  cleanup();
  return result;
}

/** The coordinate search. `onStep` is told every decision. `evaluate` replaces the TypeScript league (script play). */
base::Ref<FitResult> fitCoefficients(base::Null<base::Ref<Pool>> pool, base::Array<base::Ref<PanelMember>> panel, base::Ref<FitOptions> o,
                                     base::Opt<base::Fn<void(base::Ref<FitTrace>, base::Ref<Evaluation>)>> onStep,
                                     base::Opt<base::Fn<base::Ref<Evaluation>(base::Record<double>)>> evaluate) {
  const auto names = o->start.keys();
  const base::Map<std::string, base::Ref<Evaluation>> seen;
  double evaluations = 0;
  const auto at = [&](base::Record<double> values) {
    const auto k = key(values);
    auto e = seen.get(k);
    if (!e) {
      if (evaluate)
        e = (*evaluate)(values);
      else if (pool)
        e = evaluatePanel(*pool, panel, values, o);
      else
        throw base::Error("fit: neither a pool nor an evaluation was given");
      seen.set(k, *e);
      evaluations++;
    }
    return *e;
  };
  const auto start = at(o->start.clone());
  auto best = start;
  const base::Array<base::Ref<FitTrace>> trace;
  double step = o->step;
  for (double sweep = 0; sweep < o->sweeps; sweep++) {
    for (const auto& name : names) {
      const auto here = best->values[name];
      const auto lo = o->start[name] / o->span;
      const auto hi = o->start[name] * o->span;
      const auto candidates =
          base::Array<double>{here / step, here * step}.map([&](double v) { return tidy(base::max(lo, base::min(hi, v))); }).filter([&](double v) {
            return v != here;
          });
      const base::Array<base::Ref<FitTraceTried>> tried = {base::make<FitTraceTried>({.value = here, .spread = best->spread, .score = best->score})};
      auto next = best;
      for (const auto& v : candidates) {
        const auto values = best->values.clone();
        values.set(name, v);
        const auto e = at(values);
        tried.push(base::make<FitTraceTried>({.value = v, .spread = e->spread, .score = e->score}));
        if (e->score < next->score) next = e;
      }
      best = next;
      const auto t =
          base::make<FitTrace>({.sweep = sweep,
                                .coefficient = name,
                                .tried = tried.sort([&](base::Ref<FitTraceTried> a, base::Ref<FitTraceTried> b) { return a->value - b->value; }),
                                .kept = best->values[name]});
      trace.push(t);
      if (onStep) (*onStep)(t, best);
    }
    step = base::sqrt(step);
  }
  return base::make<FitResult>({.options = o,
                                .members = panel.map([&](base::Ref<PanelMember> m) { return m->name; }),
                                .start = start,
                                .best = best,
                                .trace = trace,
                                .evaluations = evaluations});
}

static std::string pct(double x) {
  return base::padStart(base::toFixed(x * 100, 0), 3) + " %";
}

std::string formatFit(base::Ref<FitResult> r, base::Array<base::Ref<PanelMember>> panel) {
  const base::Array<std::string> lines;
  const auto o = r->options;
  lines.push(base::cat(o->map, " ", o->mode, ": ", panel.length(), " panel members, round robin with the TypeScript tactic, seeds ",
                       o->seeds.join(", "), " with swapped sides (", r->start->matches, " matches per vector), ", r->evaluations, " vectors"));
  lines.push("");
  lines.push(base::Array<std::string>{base::padEnd("coefficient", 24), base::padStart("start", 10), base::padStart("fitted", 10),
                                      base::padStart("factor", 8)}
                 .join(" "));
  for (const auto& name : o->start.keys()) {
    lines.push(base::Array<std::string>{base::padEnd(name, 24), base::padStart(base::str(o->start[name]), 10),
                                        base::padStart(base::str(r->best->values[name]), 10),
                                        base::padStart(base::toFixed(r->best->values[name] / o->start[name], 2), 8)}
                   .join(" "));
  }
  lines.push("");
  const auto rms = [&](base::Ref<Evaluation> e) {
    return base::toFixed(base::sqrt(e->spread) * 100, 1);
  };
  lines.push(base::cat("distance of the members' rates from one half (root mean square, in points): ", rms(r->start), " at the start, ", rms(r->best),
                       " fitted"));
  lines.push("");
  lines.push(
      base::Array<std::string>{base::padEnd("member", 22), base::padStart("weight", 7), base::padStart("start", 7), base::padStart("fitted", 7)}.join(
          " "));
  panel.forEach([&](base::Ref<PanelMember> m, double i) {
    lines.push(base::Array<std::string>{base::padEnd(m->name, 22), base::padStart(base::toFixed(m->weight, 2), 7),
                                        base::padStart(pct(r->start->rates[i]), 7), base::padStart(pct(r->best->rates[i]), 7)}
                   .join(" "));
  });
  lines.push("");
  lines.push("Trace: what each coefficient was tried at, with the distance from one half in points (the value kept is marked):");
  for (const auto& t : r->trace) {
    lines.push(base::cat("  sweep ", t->sweep + 1, " ", base::padEnd(t->coefficient, 22), " ",
                         t->tried
                             .map([&](base::Ref<FitTraceTried> x) {
                               return base::cat(x->value, ": ", base::toFixed(base::sqrt(x->spread) * 100, 1), x->value == t->kept ? " *" : "");
                             })
                             .join("   ")));
  }
  lines.push("");
  lines.push(
      "The panel's purchase orders are fixed in this run: a member that keeps buying what got dearer looks weaker here than a player would be. "
      "Search the orders again and measure in script play before a value is taken.");
  return lines.join("\n");
}

}  // namespace cl::league
