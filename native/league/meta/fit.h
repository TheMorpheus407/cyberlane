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
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/meta/luaPool.h"
#include "league/scripts.h"
#include "league/search/pool.h"

namespace cl::league {

struct PanelMember {
  std::string name;
  base::Ref<bots::BuildSpec> build;
  /** Weight in the measure (a family with five variants should not count five times). */
  double weight;
};
CL_FIELDS(PanelMember, name, build, weight);

struct FitOptions {
  std::string map;
  std::string mode;
  base::Array<double> seeds;
  double maxMinutes;
  /** Coefficients to move, with the value they start from. */
  base::Record<double> start;
  /** Largest factor by which a coefficient may leave its starting value, either way. */
  double span;
  /** Factor of the first step; it shrinks to its square root with every sweep. */
  double step;
  double sweeps;
  /** Charge per squared natural logarithm of (value / start), in units of squared rate. */
  double anchor;
};
CL_FIELDS(FitOptions, map, mode, seeds, maxMinutes, start, span, step, sweeps, anchor);

struct Evaluation {
  base::Record<double> values;
  /** Rate of every member against the rest of the panel. */
  base::Array<double> rates;
  /** Weighted mean squared distance of the rates from one half. */
  double spread;
  /** spread plus the charge for the distance from the starting values. */
  double score;
  double matches;
};
CL_FIELDS(Evaluation, values, rates, spread, score, matches);

struct FitTraceTried {
  double value;
  double spread;
  double score;
};
CL_FIELDS(FitTraceTried, value, spread, score);

struct FitTrace {
  double sweep;
  std::string coefficient;
  base::Array<base::Ref<FitTraceTried>> tried;
  double kept;
};
CL_FIELDS(FitTrace, sweep, coefficient, tried, kept);

struct FitResult {
  base::Ref<FitOptions> options;
  base::Array<std::string> members;
  base::Ref<Evaluation> start;
  base::Ref<Evaluation> best;
  base::Array<base::Ref<FitTrace>> trace;
  double evaluations;
};
CL_FIELDS(FitResult, options, members, start, best, trace, evaluations);

/** A value with three significant digits: coefficients are written into a content file by hand. */
double tidy(double v);

/** The panel's round robin under a vector of coefficients: every pair, every seed, both sides. */
base::Ref<Evaluation> evaluatePanel(base::Ref<Pool> pool, base::Array<base::Ref<PanelMember>> panel, base::Record<double> values,
                                    base::Ref<FitOptions> o);

/** A panel member as the script league plays it: a bot type (`lua:bot-x`, `gen:<build>`) and its weight. */
struct ScriptMember {
  std::string name;
  std::string type;
  double weight;
};
CL_FIELDS(ScriptMember, name, type, weight);

/**
 * The same round robin in script play: the real yardstick, about fifteen times slower. The coefficients reach
 * the matches through CYBERLANE_PRICING, which the worker processes read when they start, so every vector gets
 * a pool of its own; the journal is shared and keeps the vectors apart by the content fingerprint.
 */
base::Ref<Evaluation> evaluatePanelInScriptPlay(base::Fn<base::Ref<LuaPool>()> open, base::Array<base::Ref<ScriptMember>> panel, BuildBook book,
                                                base::Record<double> values, base::Ref<FitOptions> o);

/** The coordinate search. `onStep` is told every decision. `evaluate` replaces the TypeScript league (script play). */
base::Ref<FitResult> fitCoefficients(base::Null<base::Ref<Pool>> pool, base::Array<base::Ref<PanelMember>> panel, base::Ref<FitOptions> o,
                                     base::Opt<base::Fn<void(base::Ref<FitTrace> t, base::Ref<Evaluation> best)>> onStep = base::none,
                                     base::Opt<base::Fn<base::Ref<Evaluation>(base::Record<double> values)>> evaluate = base::none);

std::string formatFit(base::Ref<FitResult> r, base::Array<base::Ref<PanelMember>> panel);

}  // namespace cl::league
