// Coefficients set together (meta/fit.ts), on a league that is made up: the panel's results follow from two
// hidden "right" values, and the coordinate search has to find them from where it starts, stay inside its span,
// and leave alone a coefficient the panel says nothing about.
#include "league/meta/fit.h"
#include "base/inexact.h"
#include "base/test.h"
#include "bots/builds.h"
#include "league/host.h"
#include "league/meta/luaPool.h"
#include "league/scriptLeague.h"
#include "league/search/jobs.h"
#include "league/search/pool.h"

namespace cl::league {

static double coin(std::string text) {
  double h = 2166136261;
  for (double i = 0; i < base::length(text); ++i) {
    h = base::imul(base::bitXor(h, base::charCodeAt(text, i)), 16777619);
  }
  return base::mod(base::ushr(h, 0), 100000) / 100000;
}

/**
 * A league in which "poke" is too strong while `alpha` is below 400 and "zone" is too weak while `beta` is above
 * 2: each member's strength is the logarithm of the distance of its coefficient from the right value. `gamma`
 * changes nothing.
 */
namespace {
class MadeUpPoolObject : public Pool {
 public:
  double played = 0;

  base::Array<base::Ref<MatchOutcome>> run(base::Array<base::Ref<MatchJob>> jobs, base::Opt<base::Fn<void(double, double)>>) override {
    const auto strength = [](std::string name, base::Record<double> c) -> double {
      if (name == "poke") return 1.5 * base::inexact::log(400 / c["alpha"]);
      if (name == "zone") return -1.5 * base::inexact::log(c["beta"] / 2);
      return 0;
    };
    played += jobs.length();
    return jobs.map([&](base::Ref<MatchJob> j) {
      const auto c = *j->coefficients;
      const double p = 1 / (1 + base::inexact::exp(strength(j->b->name, c) - strength(j->a->name, c)));
      const auto side = base::make<TeamOutcome>({.price = {}, .kills = 0, .deaths = 0, .casts = 0, .lastHits = 0, .earned = 0, .finalPrice = 0});
      // The coin depends on the pairing and the seed only: two vectors are compared on the same matches.
      return base::make<MatchOutcome>(
          {.winner = coin(base::cat(j->a->name, "|", j->b->name, "|", j->seed)) < p ? MatchOutcomeWinner::A : MatchOutcomeWinner::B,
           .minutes = 10,
           .a = side,
           .b = side,
           .wallSeconds = 0});
    });
  }
  void close() override {}
};
}  // namespace

static base::Ref<Pool> madeUpPool() {
  return base::create<MadeUpPoolObject>();
}

static base::Array<base::Ref<PanelMember>> PANEL() {
  static thread_local const auto value = base::Array<std::string>{"poke", "zone", "tank", "onhit", "augments", "dodger"}.map(
      [](std::string name) { return base::make<PanelMember>({.name = name, .build = bots::BUILDS()[name], .weight = 1}); });
  return value;
}

static base::Ref<FitOptions> options(base::Record<double> start) {
  return base::make<FitOptions>({.map = "backstreet",
                                 .mode = "1v1",
                                 .seeds = base::Array<double>::filled(30, 0).map([](double, double i) { return i + 1; }),
                                 .maxMinutes = 40,
                                 .start = start,
                                 .span = 8,
                                 .step = 2,
                                 .sweeps = 4,
                                 .anchor = 0.0005});
}

CL_TEST("tidy: three significant digits") {
  test::equal(tidy(1600), 1600);
  test::equal(tidy(1131.37), 1130);
  test::equal(tidy(0.212132), 0.212);
  test::equal(tidy(42.4264), 42.4);
  test::equal(tidy(0), 0);
}

CL_TEST("panel: rates against the rest, the spread from one half, and the charge for leaving the start") {
  const auto pool = madeUpPool();
  const auto o = options({{"alpha", 100}, {"beta", 8}, {"gamma", 5}});
  const auto at = evaluatePanel(pool, PANEL(), {{"alpha", 100}, {"beta", 8}, {"gamma", 5}}, o);
  test::equal(at->matches, 15 * 30 * 2);
  test::ok(at->rates[0] > 0.8, base::cat("poke is too strong at the start: ", at->rates[0]));
  test::ok(at->rates[1] < 0.2, base::cat("zone is too weak at the start: ", at->rates[1]));
  test::ok(base::abs(at->score - at->spread) < 1e-12, "at the starting values nothing is charged");
  const auto moved = evaluatePanel(pool, PANEL(), {{"alpha", 400}, {"beta", 2}, {"gamma", 5}}, o);
  test::ok(moved->spread < at->spread / 4, "at the right values the panel is level");
  test::ok(moved->score > moved->spread, "and the distance from the start is charged");
}

CL_TEST("fit: finds both hidden values together, leaves the idle coefficient alone, and stays inside its span") {
  const auto pool = madeUpPool();
  const auto o = options({{"alpha", 100}, {"beta", 8}, {"gamma", 5}});
  const base::Array<std::string> steps;
  const auto r = fitCoefficients(pool, PANEL(), o, [&](base::Ref<FitTrace> t, base::Ref<Evaluation>) { steps.push(t->coefficient); });
  test::ok(r->best->values["alpha"] >= 280 && r->best->values["alpha"] <= 570, base::cat("alpha near 400: ", r->best->values["alpha"]));
  test::ok(r->best->values["beta"] >= 1.4 && r->best->values["beta"] <= 2.9, base::cat("beta near 2: ", r->best->values["beta"]));
  test::equal(r->best->values["gamma"], 5, "a coefficient that changes no match is not moved: moving it only costs");
  test::ok(r->best->spread < r->start->spread / 4);
  test::equal(steps.length(), 4 * 3);
  test::equal(r->trace.length(), 12);
  for (const auto& t : r->trace) {
    for (const auto& x : t->tried) {
      test::ok(x->value >= o->start[t->coefficient] / o->span - 1e-9 && x->value <= o->start[t->coefficient] * o->span + 1e-9);
    }
  }
  // The same run again plays nothing new in a pool with a memory, and gives the same answer.
  const auto again = fitCoefficients(madeUpPool(), PANEL(), o);
  test::deepEqual(again->best->values, r->best->values);
  const auto text = formatFit(r, PANEL());
  test::match(text, R"(alpha\s+100\s+\d+)");
  test::match(text, "Trace");
  // A span of one factor of two cannot reach a value four times away.
  const auto tightOptions = base::make<FitOptions>(*o);
  tightOptions->span = 2;
  const auto tight = fitCoefficients(madeUpPool(), PANEL(), tightOptions);
  test::ok(tight->best->values["alpha"] <= 200 && tight->best->values["beta"] >= 4);
}

namespace {
class OpenObject : public LuaPool {
 public:
  OpenObject(base::Array<std::string> seen, base::Cell<double> closed) : seen(seen), closed(closed) {}

  base::Array<base::Ref<MatchRecord>> run(base::Array<base::Ref<LuaJob>> jobs, BuildBook, base::Opt<base::Fn<void(double, double)>>) override {
    const auto c = base::parse<base::Record<double>>(getEnv("CYBERLANE_PRICING").orElse("{}"));
    seen.push(getEnv("CYBERLANE_PRICING").orElse(""));
    const auto strength = [&](std::string type) {
      return type == "lua:bot-needle" ? 1.5 * base::inexact::log(400 / c["alpha"]) : 0;
    };
    return jobs.map([&](base::Ref<LuaJob> j) {
      const double p = 1 / (1 + base::inexact::exp(strength(j->b) - strength(j->a)));
      const auto record = base::make<MatchRecord>({});
      record->a = j->a;
      record->b = j->b;
      record->seed = j->seed;
      record->map = j->map;
      record->mode = j->mode;
      record->finished = true;
      record->winner = coin(base::cat(j->a, "|", j->b, "|", j->seed)) < p ? "A" : "B";
      record->minutes = 12;
      record->halts = {};
      record->replayIdentical = base::none;
      record->wallSeconds = 0;
      record->packSeconds = 0;
      record->luaSeconds = 0;
      record->scripts = 2;
      record->windows = 0;
      record->instructionsPeak = 0;
      record->instructionsMean = 0;
      record->memoryPeakBytes = 0;
      record->kills = {0, 0};
      record->lastHits = {0, 0};
      record->denies = {0, 0};
      record->casts = {0, 0};
      return record;
    });
  }
  void close() override { closed.set(closed.get() + 1); }

 private:
  base::Array<std::string> seen;
  base::Cell<double> closed;
};
}  // namespace

CL_TEST("fit in script play: every vector reaches its matches through the environment, and the environment is put back") {
  static_assert(requires { evaluatePanelInScriptPlay; }, "../src/meta/fit.ts");
  const base::Array<std::string> seen;
  const base::Cell<double> closed(0);
  // A script league that is made up: "lua:bot-needle" is too strong while alpha is below 400.
  const auto open = [&]() -> base::Ref<LuaPool> {
    return base::create<OpenObject>(seen, closed);
  };
  const auto members = base::Array<std::string>{"needle", "mire", "ghost", "ram"}.map(
      [](std::string name) { return base::make<ScriptMember>({.name = name, .type = "lua:bot-" + name, .weight = 1}); });
  const auto o = options({{"alpha", 100}, {"beta", 3}});
  setEnv("CYBERLANE_PRICING", R"({"kept":1})");
  const auto start = evaluatePanelInScriptPlay(open, members, {}, {{"alpha", 100}, {"beta", 3}}, o);
  const auto right = evaluatePanelInScriptPlay(open, members, {}, {{"beta", 3}, {"alpha", 400}}, o);
  test::equal(getEnv("CYBERLANE_PRICING"), R"({"kept":1})", "the caller's patch is back in place");
  deleteEnv("CYBERLANE_PRICING");
  test::deepEqual(seen, base::Array<std::string>{R"({"alpha":100,"beta":3})", R"({"alpha":400,"beta":3})"},
                  "every coefficient of the run is in the patch, in a fixed order");
  test::equal(closed.get(), 2, "a pool per vector, closed after it");
  test::equal(start->matches, 6 * 30 * 2);
  test::ok(start->rates[0] > 0.8 && right->rates[0] > 0.35 && right->rates[0] < 0.65,
           base::cat("needle ", start->rates[0], " then ", right->rates[0]));
  test::ok(right->spread < start->spread / 4);
  // The coordinate search with that evaluation in place of the TypeScript league.
  const auto r = fitCoefficients(base::none, members.map([](base::Ref<ScriptMember> m) {
    return base::make<PanelMember>({.name = m->name, .build = bots::BUILDS()["poke"], .weight = 1});
  }),
                                 o, base::none, [&](base::Record<double> values) { return evaluatePanelInScriptPlay(open, members, {}, values, o); });
  test::ok(r->best->values["alpha"] >= 280 && r->best->values["alpha"] <= 570, base::cat("alpha near 400: ", r->best->values["alpha"]));
  test::equal(r->best->values["beta"], 3);
  test::equal(getEnv("CYBERLANE_PRICING"), base::none);
}

}  // namespace cl::league
