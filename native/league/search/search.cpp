// The search for price errors: an evolutionary loop over builds. Every generation is measured against the
// reference group; the builds that win most above what their price lets expect become parents of the next one
// (mutation and crossover), and a share of each generation is drawn fresh so that the search keeps looking
// elsewhere too. Everything that was measured is kept: the report is made from all of it, not from the winners.
//
// The loop is deterministic: the generator is seeded and matches are deterministic. Together with the pool's
// journal that makes a search interruptible: started again with the same options it replays the matches it has
// from the journal and continues.
#include "league/search/search.h"

#include "sim/math/prng.h"

namespace cl::league {

base::Array<base::Array<std::string>> CONTROL_PLANS() {
  static thread_local const base::Array<base::Array<std::string>> value = {
      {"weapon", "integrity", "weapon", "fireRate", "plating"},
      {"weapon", "weapon", "fireRate", "integrity", "plating"},
      {"integrity", "weapon", "plating", "weapon", "fireRate", "mobility"},
      {"integrity", "plating", "integrity", "firewall", "weapon"},
  };
  return value;
}

/**
 * The reference group: the registered builds, all of them dodging. Prices assume an opponent who plays and
 * counters perfectly, so a candidate is measured against opponents that step out of what can be dodged.
 */
base::Array<base::Ref<TeamSpec>> referenceGroup(base::Array<std::string> names) {
  return names.map([&](std::string n) {
    const auto build = base::make<bots::BuildSpec>(*bots::BUILDS()[n]);
    build->name = base::cat("ref-", n);
    build->dodge = true;
    return base::make<TeamSpec>({.name = base::cat("ref-", n), .build = build});
  });
}

base::Ref<TeamSpec> searchTeamOf(std::string id, base::Ref<Genome> g) {
  return base::make<TeamSpec>({.name = id, .build = toBuildSpec(g, id)});
}

namespace {
struct RunSearchFresh {
  std::string id;
  std::string origin;
  base::Ref<Genome> genome;
};
CL_FIELDS(RunSearchFresh, id, origin, genome);
}  // namespace

base::Array<base::Ref<Entry>> runSearch(base::Ref<Pool> pool, base::Ref<sim::Preview> preview, base::Ref<SearchOptions> o,
                                        base::Opt<base::Fn<void(base::Ref<SearchProgress> p, base::Array<base::Ref<Entry>> entries)>> onGeneration) {
  const auto rng = sim::createPrng(o->seed);
  setFocus(o->focus.orElse(Focus::none));
  const base::Array<base::Ref<Entry>> entries{};
  const base::Set<std::string> seen{};
  for (double gen = 0; gen < o->generations; gen++) {
    const base::Array<base::Ref<RunSearchFresh>> fresh{};
    const auto add = [&](std::string origin, base::Ref<Genome> genome) {
      const auto key = genomeKey(genome);
      if (seen.has(key)) return false;
      seen.add(key);
      fresh.push(base::make<RunSearchFresh>({.id = base::cat("g", gen, "-", fresh.length() + 1), .origin = origin, .genome = genome}));
      return true;
    };
    if (gen == 0) {
      CONTROL_PLANS().forEach(
          [&](base::Array<std::string> plan, double i) { return add(base::cat("control ", i + 1, " (Augments only)"), augmentGenome(plan)); });
      for (const auto& name : bots::BUILD_NAMES()) {
        if (bots::BUILDS()[name]->opening.length() > 0) add(base::cat("registered build ", name), fromBuildSpec(bots::BUILDS()[name]));
      }
      for (double tries = 0; fresh.length() < o->population && tries < o->population * 20; tries++) add("random", randomLegalGenome(rng, preview));
    } else {
      // Parents: the builds whose whole interval lies highest above their expectation.
      const auto report =
          analyseEntries(entries, preview, base::make<AnalyseOptions>({.budget = o->budget, .margin = o->margin, .z = o->evaluation->z}));
      const auto ranked =
          report->findings.filter([&](base::Ref<Finding> f) { return f->blocks.length() > 0; }).sort([&](base::Ref<Finding> a, base::Ref<Finding> b) {
            return base::truthyOr(b->excessLow - a->excessLow, base::less(a->id, b->id) ? -1 : 1);
          });
      const auto parents =
          ranked.slice(0, o->elites).map([&](base::Ref<Finding> f) { return *entries.find([&](base::Ref<Entry> e) { return e->id == f->id; }); });
      const auto pickParent = [&]() {
        // A small tournament: the better of two random parents.
        const auto a = rng->int_(parents.length());
        const auto b = rng->int_(parents.length());
        return parents[base::min(a, b)];
      };
      const auto bred = base::round(o->population * (1 - o->fresh));
      for (double tries = 0; fresh.length() < bred && tries < bred * 20 && parents.length() > 0; tries++) {
        if (rng->next() < 0.7) {
          const auto p = pickParent();
          add(base::cat("mutation of ", p->id), mutate(rng, p->genome, preview));
        } else {
          const auto p = pickParent();
          const auto q = pickParent();
          if (p == q) continue;
          auto child = crossover(rng, p->genome, q->genome, preview);
          if (rng->next() < 0.3) child = mutate(rng, child, preview);
          add(base::cat("cross of ", p->id, " and ", q->id), child);
        }
      }
      for (double tries = 0; fresh.length() < o->population && tries < o->population * 20; tries++) add("random", randomLegalGenome(rng, preview));
    }
    const auto evals = evaluateMany(pool, fresh.map([&](base::Ref<RunSearchFresh> f) { return searchTeamOf(f->id, f->genome); }), o->evaluation);
    fresh.forEach([&](base::Ref<RunSearchFresh> f, double i) {
      entries.push(base::make<Entry>({.id = f->id, .generation = gen, .origin = f->origin, .genome = f->genome, .evaluation = evals[i]}));
    });
    if (onGeneration) {
      const auto report =
          analyseEntries(entries, preview, base::make<AnalyseOptions>({.budget = o->budget, .margin = o->margin, .z = o->evaluation->z}));
      (*onGeneration)(base::make<SearchProgress>({
                          .generation = gen,
                          .evaluated = entries.length(),
                          .best = report->findings.slice(0, 3).map([&](base::Ref<Finding> f) {
                            return base::make<SearchProgressBest>({.id = f->id, .excess = f->excess, .rate = f->rate});
                          }),
                      }),
                      entries);
    }
  }
  return entries;
}

}  // namespace cl::league
