// The search against a mixture: which build beats the field as it stands?
//
// The search of chapter 9 (search/search.ts) looks for builds that win more than their price lets expect, against
// a fixed group. This one asks the question the balance target asks: the field is the stable mixture of a
// population, every opponent weighs what the mixture gives it, and a candidate's score is its win rate against
// that. It plays with the fast TypeScript tactic; what it finds counts only once the generic script has
// confirmed it against the same mixture (meta/loop.ts).

#include "league/meta/search.h"

#include "league/search/search.h"

namespace cl::league {

base::Ref<MixtureSearchOptions> mixtureSearchDefaults(std::string map, std::string mode) {
  const bool district = map == "district";
  return base::make<MixtureSearchOptions>({
      .map = map,
      .mode = mode,
      .generations = district ? 3.0 : 6.0,
      .population = district ? 16.0 : 40.0,
      .elites = district ? 6.0 : 10.0,
      .fresh = 0.25,
      .rounds = district ? base::Array<double>{1, 1, 2} : base::Array<double>{1, 2, 5},
      .finalists = district ? 6.0 : 12.0,
      .seedBase = 301,
      .maxMinutes = district ? 60.0 : 40.0,
  });
}

/** A build of a population as a genome the search can start from: its purchases without upgrades, its first cycle. */
base::Ref<Genome> genomeOfSpec(base::Ref<bots::BuildSpec> spec) {
  const auto steps = spec->opening.filter([&](bots::Step s) { return !s.is<bots::StepReplace>(); });
  return base::make<Genome>(
      {.steps = base::deepClone(steps), .plan = spec->plans.at(0).orElse(base::Array<std::string>{"weapon", "integrity"}).slice()});
}

}  // namespace cl::league

namespace {
struct Entry {
  std::string id;
  std::string origin;
  cl::base::Ref<cl::league::Genome> genome;
  cl::base::Ref<cl::league::Measured> m;
};
CL_FIELDS(Entry, id, origin, genome, m);
}  // namespace

namespace cl::league {

/**
 * Evolves builds against a weighted field. `seeds` are builds to start from (the population's own, and what
 * earlier passes found). Returns the finalists, best first, each with its rate against the field.
 */
base::Array<base::Ref<Found>> searchAgainst(
    base::Ref<Pool> pool, base::Ref<sim::Preview> preview, base::Ref<sim::Prng> rng, std::string prefix, base::Array<base::Ref<Opponent>> field,
    base::Array<base::Ref<SearchAgainstSeeds>> seeds, base::Ref<MixtureSearchOptions> o,
    base::Opt<base::Fn<void(double generation, double measured, base::Array<base::Ref<SearchAgainstOnGenerationBest>> best)>> onGeneration) {
  const auto weights = field.map([&](base::Ref<Opponent> f) { return f->weight; });
  const base::Array<base::Ref<::Entry>> all{};
  const base::Set<std::string> seen{};
  const auto add = [&](base::Array<base::Ref<::Entry>> list, std::string origin, base::Ref<Genome> genome) {
    const auto key = genomeKey(genome);
    if (seen.has(key)) return false;
    seen.add(key);
    const auto id = base::cat(prefix, "-", all.length() + list.length() + 1);
    list.push(base::make<::Entry>(
        {.id = id,
         .origin = origin,
         .genome = genome,
         .m = base::make<Measured>({.name = id, .build = toBuildSpec(genome, id), .tally = emptyTally(field.length()), .rounds = 0})}));
    return true;
  };
  const auto rate = [&](base::Ref<::Entry> e) {
    return weightedRate(e->m->tally, weights)->rate;
  };
  const auto lower = [&](base::Ref<::Entry> e) {
    return weightedRate(e->m->tally, weights, 1)->low;
  };
  const auto byRate = [&](base::Array<base::Ref<::Entry>> list) {
    return list.slice().sort(
        [&](base::Ref<::Entry> a, base::Ref<::Entry> b) { return base::truthyOr(rate(b) - rate(a), base::less(a->id, b->id) ? -1 : 1); });
  };
  const auto upTo = [&](base::Array<base::Ref<::Entry>> list, double rounds) {
    for (double r = 0; r < rounds; r++) {
      const auto need = list.filter([&](base::Ref<::Entry> e) { return e->m->rounds <= r; }).map([&](base::Ref<::Entry> e) { return e->m; });
      if (need.length() > 0) playRound(pool, o->map, o->mode, o->seedBase + r, need, field, o->maxMinutes);
    }
  };
  for (double gen = 0; gen < o->generations; gen++) {
    const base::Array<base::Ref<::Entry>> fresh{};
    if (gen == 0) {
      for (const auto& s : seeds) add(fresh, s->origin, s->genome);
      CONTROL_PLANS().forEach(
          [&](base::Array<std::string> plan, double i) { return add(fresh, base::cat("control ", i + 1, " (Augments only)"), augmentGenome(plan)); });
      for (double tries = 0; fresh.length() < o->population + seeds.length() && tries < o->population * 20; tries++)
        add(fresh, "random", randomLegalGenome(rng, preview));
    } else {
      // Parents: the builds whose rate is most surely high (one standard deviation below their rate).
      const auto parents = all.slice()
                               .sort([&](base::Ref<::Entry> a, base::Ref<::Entry> b) {
                                 return base::truthyOr(lower(b) - lower(a), base::less(a->id, b->id) ? -1 : 1);
                               })
                               .slice(0, o->elites);
      const auto pickParent = [&]() {
        return parents[base::min(rng->int_(parents.length()), rng->int_(parents.length()))];
      };
      const double bred = base::round(o->population * (1 - o->fresh));
      for (double tries = 0; fresh.length() < bred && tries < bred * 20 && parents.length() > 0; tries++) {
        if (rng->next() < 0.7) {
          const auto p = pickParent();
          add(fresh, base::cat("mutation of ", p->id), mutate(rng, p->genome, preview));
        } else {
          const auto p = pickParent();
          const auto q = pickParent();
          if (p == q) continue;
          auto child = crossover(rng, p->genome, q->genome, preview);
          if (rng->next() < 0.3) child = mutate(rng, child, preview);
          add(fresh, base::cat("cross of ", p->id, " and ", q->id), child);
        }
      }
      for (double tries = 0; fresh.length() < o->population && tries < o->population * 20; tries++)
        add(fresh, "random", randomLegalGenome(rng, preview));
    }
    upTo(fresh, o->rounds[0]);
    upTo(byRate(fresh).slice(0, base::ceil(fresh.length() / 2)), o->rounds[1]);
    for (const auto& e : fresh) all.push(e);
    if (onGeneration)
      (*onGeneration)(
          gen, all.length(),
          byRate(all.filter([&](base::Ref<::Entry> e) { return e->m->rounds >= o->rounds[1]; })).slice(0, 3).map([&](base::Ref<::Entry> e) {
            return base::make<SearchAgainstOnGenerationBest>({.id = e->id, .rate = rate(e)});
          }));
  }
  // The best of everything get the last stage: the rate of a build picked as the best of hundreds is too high
  // by selection, and more matches on the same build take most of that away.
  const auto finalists =
      all.slice()
          .sort([&](base::Ref<::Entry> a, base::Ref<::Entry> b) { return base::truthyOr(lower(b) - lower(a), base::less(a->id, b->id) ? -1 : 1); })
          .slice(0, o->finalists);
  upTo(finalists, o->rounds[2]);
  return byRate(finalists).map([&](base::Ref<::Entry> e) {
    const auto r = weightedRate(e->m->tally, weights);
    return base::make<Found>({.id = e->id,
                              .origin = e->origin,
                              .genome = e->genome,
                              .build = e->m->build,
                              .rate = r->rate,
                              .low = r->low,
                              .high = r->high,
                              .games = r->games});
  });
}

}  // namespace cl::league
