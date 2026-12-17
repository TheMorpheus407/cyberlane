// Purchase orders that follow the prices.
//
// A player who sees new prices rewrites the order in which a script buys. The league does that here: for one
// way to play (a script's kit and tactic stay) it searches the order of purchases, the Augment cycle and the
// moment of each upgrade that wins most against a field, with the fast TypeScript tactic. What it finds is
// then confirmed with the script itself (cli/orders.ts); only that confirmation decides.
//
// The search is a small evolution with racing: many variants get one seed against the field, the better ones
// more, and the best of what was measured breed the next variants. Every candidate plays the same seeds, so
// two candidates are compared on the same matches.
#include "league/meta/orders.h"
#include "league/search/jobs.h"

namespace cl::league {

static base::Ref<Order> cloneOrder(base::Ref<Order> order);
template <typename T>
static T pick(base::Ref<sim::Prng> rng, base::Array<T> list);
static std::string someAugment(base::Ref<sim::Prng> rng, base::Ref<Order> order, base::Ref<OrderSpace> space);

/** Worth of build and purse together at which an upgrade may be set. */
base::Array<double> UPGRADE_AT() {
  static thread_local const base::Array<double> value = {2500, 3500, 5000, 6000, 7000, 9000, 12000};
  return value;
}

/** The space of a script's orders: the Programs and upgrades of its hand-written order, and every Augment its style allows. */
base::Ref<OrderSpace> spaceOf(std::string name, base::Array<std::string> augments) {
  const auto hand = HAND_ORDERS().get(name);
  if (!hand) throw base::Error(base::cat("no script \"", name, "\""));
  const base::Array<std::string> programs;
  const base::Array<base::Ref<OrderSpaceUpgrades>> upgrades;
  for (const auto& step : (*hand)->opening) {
    if (const auto replace = step.tryAs<OrderStepReplace>())
      upgrades.push(base::make<OrderSpaceUpgrades>({.from = replace->replace, .to = replace->program}));
    else if (const auto program = step.tryAs<OrderStepProgram>())
      programs.push(program->program);
  }
  const auto own = AUGMENTS_OF().get(name);
  return base::make<OrderSpace>(
      {.programs = programs, .upgrades = upgrades, .augments = augments.filter([&](std::string id) { return !own || (*own).includes(id); }).sort()});
}

std::string orderKey(base::Ref<Order> order) {
  return base::stringify(base::Array<base::Json>{base::toJson(order->opening), base::toJson(order->cycle)});
}

static base::Ref<Order> cloneOrder(base::Ref<Order> order) {
  return base::make<Order>({.opening = order->opening.map([&](OrderStep s) {
                              return s.visit([]<typename T>(base::Ref<T> step) -> OrderStep { return base::make<T>(*step); });
                            }),
                            .cycle = order->cycle.slice()});
}

/**
 * Brings an order back into its space: every Program of the kit exactly once, an upgrade at most once and after
 * the Program it replaces, known Augments only, the opening and the cycle within their lengths.
 */
base::Ref<Order> repairOrder(base::Ref<Order> order, base::Ref<OrderSpace> space) {
  const base::Array<OrderStep> opening;
  const base::Set<std::string> bought;
  const base::Set<std::string> upgraded;
  double levels = 0;
  for (const auto& step : order->opening) {
    if (const auto augment = step.tryAs<OrderStepAugment>()) {
      if (space->augments.includes(augment->augment) && levels < MAX_OPENING_AUGMENTS) {
        opening.push(base::make<OrderStepAugment>({.augment = augment->augment}));
        levels++;
      }
    } else if (const auto replace = step.tryAs<OrderStepReplace>()) {
      const bool known =
          space->upgrades.some([&](base::Ref<OrderSpaceUpgrades> u) { return u->from == replace->replace && u->to == replace->program; });
      if (known && !upgraded.has(replace->replace)) {
        opening.push(base::make<OrderStepReplace>({.replace = replace->replace, .program = replace->program, .at = replace->at}));
        upgraded.add(replace->replace);
      }
    } else if (const auto program = step.as<OrderStepProgram>(); space->programs.includes(program->program) && !bought.has(program->program)) {
      opening.push(base::make<OrderStepProgram>({.program = program->program}));
      bought.add(program->program);
    }
  }
  for (const auto& id : space->programs)
    if (!bought.has(id)) opening.push(base::make<OrderStepProgram>({.program = id}));
  // An upgrade stands after the purchase of what it replaces.
  for (double i = 0; i < opening.length(); i++) {
    const auto step = opening[i];
    if (!step.is<OrderStepReplace>()) continue;
    const double from = opening.findIndex([&](OrderStep s) {
      return !s.is<OrderStepReplace>() && s.is<OrderStepProgram>() && s.as<OrderStepProgram>()->program == step.as<OrderStepReplace>()->replace;
    });
    if (from > i) {
      opening.splice(i, 1);
      opening.splice(from, 0, {step});
      i--;
    }
  }
  auto cycle = order->cycle.filter([&](std::string id) { return space->augments.includes(id); }).slice(0, MAX_CYCLE);
  if (cycle.length() == 0)
    cycle = base::Array<std::string>{"weapon", "integrity", "plating"}.filter([&](std::string id) { return space->augments.includes(id); });
  while (cycle.length() < MIN_CYCLE) {
    const auto id = cycle.get(base::mod(cycle.length(), base::max(1, cycle.length())));
    cycle.push(id.has() ? *id : space->augments[0]);
  }
  return base::make<Order>({.opening = opening, .cycle = cycle});
}

template <typename T>
static T pick(base::Ref<sim::Prng> rng, base::Array<T> list) {
  return list[rng->int_(list.length())];
}

/** An Augment for a new step: mostly one the order already buys, sometimes any. */
static std::string someAugment(base::Ref<sim::Prng> rng, base::Ref<Order> order, base::Ref<OrderSpace> space) {
  const auto used = order->cycle.concat(order->opening.flatMap([&](OrderStep s) {
    return s.is<OrderStepAugment>() ? base::Array<std::string>{s.as<OrderStepAugment>()->augment} : base::Array<std::string>{};
  }));
  if (used.length() > 0 && rng->next() < 0.6) return pick(rng, used);
  return pick(rng, space->augments);
}

/** One change to an order. The result is repaired, so it is always a legal order of the space. */
base::Ref<Order> mutateOrder(base::Ref<sim::Prng> rng, base::Ref<Order> order, base::Ref<OrderSpace> space) {
  const auto o = cloneOrder(order);
  const auto n = o->opening.length();
  const auto kind = rng->int_(11);
  if (kind == 0 && n >= 2) {
    const auto i = rng->int_(n - 1);
    const auto step = o->opening[i];
    o->opening.set(i, o->opening[i + 1]);
    o->opening.set(i + 1, step);
  } else if (kind == 1 && n >= 2) {
    const auto step = o->opening.splice(rng->int_(n), 1)[0];
    o->opening.splice(rng->int_(n), 0, {step});
  } else if (kind == 2) {
    const double i = rng->int_(n + 1);
    o->opening.splice(i, 0, {base::make<OrderStepAugment>({.augment = someAugment(rng, o, space)})});
  } else if (kind == 3) {
    const auto at = o->opening.map([&](OrderStep s, double i) { return s.is<OrderStepAugment>() ? i : -1; }).filter([&](double i) { return i >= 0; });
    if (at.length() > 0) o->opening.splice(pick(rng, at), 1);
  } else if (kind == 4) {
    const auto at = o->opening.map([&](OrderStep s, double i) { return s.is<OrderStepAugment>() ? i : -1; }).filter([&](double i) { return i >= 0; });
    if (at.length() > 0) {
      const double i = pick(rng, at);
      o->opening.set(i, base::make<OrderStepAugment>({.augment = pick(rng, space->augments)}));
    }
  } else if (kind == 5) {
    const double i = rng->int_(o->cycle.length());
    o->cycle.set(i, pick(rng, space->augments));
  } else if (kind == 6 && o->cycle.length() < MAX_CYCLE) {
    const double i = rng->int_(o->cycle.length() + 1);
    o->cycle.splice(i, 0, {someAugment(rng, o, space)});
  } else if (kind == 7 && o->cycle.length() > MIN_CYCLE) {
    o->cycle.splice(rng->int_(o->cycle.length()), 1);
  } else if (kind == 8 && o->cycle.length() >= 2) {
    const auto i = rng->int_(o->cycle.length());
    const auto j = rng->int_(o->cycle.length());
    const auto id = o->cycle[i];
    o->cycle.set(i, o->cycle[j]);
    o->cycle.set(j, id);
  } else if (kind == 9 && space->upgrades.length() > 0) {
    const auto u = pick(rng, space->upgrades);
    const double at = o->opening.findIndex([&](OrderStep s) { return s.is<OrderStepReplace>() && s.as<OrderStepReplace>()->replace == u->from; });
    if (at >= 0 && rng->next() < 0.4)
      o->opening.splice(at, 1);
    else if (at >= 0)
      o->opening.set(at, base::make<OrderStepReplace>({.replace = u->from, .program = u->to, .at = pick(rng, UPGRADE_AT())}));
    else
      o->opening.push(base::make<OrderStepReplace>({.replace = u->from, .program = u->to, .at = pick(rng, UPGRADE_AT())}));
  } else {
    // A Program later or earlier by a few places: when a Program is bought is the largest single choice.
    const auto at =
        o->opening.map([&](OrderStep s, double i) { return !s.is<OrderStepAugment>() && !s.is<OrderStepReplace>() ? i : -1; }).filter([&](double i) {
          return i >= 0;
        });
    if (at.length() > 0) {
      const auto i = pick(rng, at);
      const auto step = o->opening.splice(i, 1)[0];
      const double direction = rng->next() < 0.5 ? -1 : 1;
      const double to = base::max(0, base::min(o->opening.length(), i + direction * (1 + rng->int_(3))));
      o->opening.splice(to, 0, {step});
    }
  }
  return repairOrder(o, space);
}

/** A variant some changes away. */
base::Ref<Order> varyOrder(base::Ref<sim::Prng> rng, base::Ref<Order> order, base::Ref<OrderSpace> space, double changes) {
  auto o = order;
  for (double i = 0; i < changes; i++) o = mutateOrder(rng, o, space);
  return o;
}

// ---- measuring ----------------------------------------------------------------------------------------------

base::Ref<Tally> emptyTally(double n) {
  return base::make<Tally>({.wins = base::Array<double>::filled(n, 0), .games = base::Array<double>::filled(n, 0)});
}

/**
 * The win rate against a weighted field with its 95 % interval: the weighted mean of the rates against each
 * opponent, with the variance of a stratified sample. Opponents without a game are left out (and the weights
 * of the others scaled up); half a game is added to each side of every opponent for the variance, so that
 * 0 of 4 does not pass for certainty.
 */
base::Ref<WeightedRateResult> weightedRate(base::Ref<Tally> tally, base::Array<double> weights, double z) {
  double total = 0;
  for (double j = 0; j < weights.length(); j++)
    if (tally->games[j] > 0) total += weights[j];
  if (!(total > 0)) return base::make<WeightedRateResult>({{.low = 0, .high = 1}, 0.5, 0});
  double rate = 0;
  double variance = 0;
  double games = 0;
  for (double j = 0; j < weights.length(); j++) {
    const auto n = tally->games[j];
    if (n <= 0) continue;
    const auto w = weights[j] / total;
    rate += (w * tally->wins[j]) / n;
    const auto smoothed = (tally->wins[j] + 0.5) / (n + 1);
    variance += (w * w * smoothed * (1 - smoothed)) / n;
    games += n;
  }
  const auto half = z * base::sqrt(variance);
  return base::make<WeightedRateResult>({{.low = base::max(0, rate - half), .high = base::min(1, rate + half)}, rate, games});
}

namespace {
struct PlayRoundMeta {
  base::Ref<Measured> c;
  double j;
  MatchOutcomeWinner side;
};
CL_FIELDS(PlayRoundMeta, c, j, side);
}  // namespace

/** Plays one more seed (both sides) of every candidate against every opponent and adds the results. */
void playRound(base::Ref<Pool> pool, std::string map, std::string mode, double seed, base::Array<base::Ref<Measured>> candidates,
               base::Array<base::Ref<Opponent>> field, double maxMinutes) {
  const base::Array<base::Ref<MatchJob>> jobs;
  const base::Array<base::Ref<PlayRoundMeta>> meta;
  for (const auto& c : candidates) {
    for (double j = 0; j < field.length(); j++) {
      for (const auto& side : base::Array<MatchOutcomeWinner>{MatchOutcomeWinner::A, MatchOutcomeWinner::B}) {
        const auto mine = base::make<TeamSpec>({.name = c->name, .build = c->build});
        const auto theirs = base::make<TeamSpec>({.name = field[j]->name, .build = field[j]->build});
        jobs.push(base::make<MatchJob>({.map = map,
                                        .mode = mode,
                                        .seed = seed,
                                        .a = side == MatchOutcomeWinner::A ? mine : theirs,
                                        .b = side == MatchOutcomeWinner::A ? theirs : mine,
                                        .sampleMinutes = {},
                                        .maxMinutes = maxMinutes}));
        meta.push(base::make<PlayRoundMeta>({.c = c, .j = j, .side = side}));
      }
    }
  }
  const auto outcomes = pool->run(jobs);
  for (double k = 0; k < jobs.length(); k++) {
    const auto c = meta[k]->c;
    const double j = meta[k]->j;
    const auto side = meta[k]->side;
    const auto w = outcomes[k]->winner;
    c->tally->games.set(j, c->tally->games[j] + 1);
    c->tally->wins.set(j, c->tally->wins[j] + (w == side ? 1 : w == MatchOutcomeWinner::draw || w == MatchOutcomeWinner::none ? 0.5 : 0));
  }
  for (const auto& c : candidates) c->rounds++;
}

base::Ref<OrderSearchOptions> orderSearchDefaults(std::string map, std::string mode) {
  const auto district = map == "district";
  return base::make<OrderSearchOptions>({.map = map,
                                         .mode = mode,
                                         .seed = 1,
                                         .generations = district ? 3.0 : 4.0,
                                         .variants = district ? 10.0 : 20.0,
                                         .second = district ? 4.0 : 8.0,
                                         .third = district ? 2.0 : 3.0,
                                         .rounds = district ? base::Array<double>{1, 2, 3} : base::Array<double>{1, 3, 6},
                                         .seedBase = 201,
                                         .maxMinutes = district ? 60.0 : 40.0});
}

namespace {
struct SearchOrdersEntry {
  base::Ref<Order> order;
  base::Ref<Measured> m;
};
CL_FIELDS(SearchOrdersEntry, order, m);
}  // namespace

/**
 * Searches the orders of one script. `start` are the orders to begin from (the present one first); `field`
 * is what it plays against. Returns everything that reached the last stage, best first, and the starting
 * orders with what they scored.
 */
base::Ref<SearchOrdersResult> searchOrders(base::Ref<Pool> pool, base::Ref<sim::Prng> rng, std::string name,
                                           base::Record<base::Ref<sim::ProgramDef>> kit, base::Ref<OrderSpace> space,
                                           base::Array<base::Ref<Order>> start, base::Array<base::Ref<Opponent>> field,
                                           base::Ref<OrderSearchOptions> o,
                                           base::Opt<base::Fn<void(double generation, base::Ref<OrderResult> best, double measured)>> onGeneration) {
  const auto weights = field.map([&](base::Ref<Opponent> f) { return f->weight; });
  const base::Map<std::string, base::Ref<SearchOrdersEntry>> all;
  const auto entry = [&](base::Ref<Order> order) -> base::Null<base::Ref<SearchOrdersEntry>> {
    const auto fixed = repairOrder(order, space);
    const auto key = orderKey(fixed);
    if (all.has(key)) return base::none;
    const auto e = base::make<SearchOrdersEntry>({.order = fixed,
                                                  .m = base::make<Measured>({.name = base::cat(name, "#", all.size() + 1),
                                                                             .build = specOf(base::cat(name, "#", all.size() + 1), fixed, kit),
                                                                             .tally = emptyTally(field.length()),
                                                                             .rounds = 0})});
    all.set(key, e);
    return e;
  };
  const auto rate = [&](base::Ref<SearchOrdersEntry> e) {
    return weightedRate(e->m->tally, weights)->rate;
  };
  const auto upTo = [&](base::Array<base::Ref<SearchOrdersEntry>> list, double rounds) {
    for (double r = 0; r < rounds; r++) {
      const auto need =
          list.filter([&](base::Ref<SearchOrdersEntry> e) { return e->m->rounds <= r; }).map([&](base::Ref<SearchOrdersEntry> e) { return e->m; });
      // Every candidate plays the same seeds in the same order: seed r is the r-th seed of each.
      if (need.length() > 0) playRound(pool, o->map, o->mode, o->seedBase + r, need, field, o->maxMinutes);
    }
  };
  const auto starters = start.map([&](base::Ref<Order> s) { return entry(s); })
                            .filter([&](base::Null<base::Ref<SearchOrdersEntry>> e) { return e != base::none; })
                            .map([&](base::Null<base::Ref<SearchOrdersEntry>> e) { return *e; });
  // The starting orders are measured in full: they are what every variant has to beat.
  upTo(starters, o->rounds[2]);
  const auto finished = [&]() {
    return all.values()
        .toArray()
        .filter([&](base::Ref<SearchOrdersEntry> e) { return e->m->rounds >= o->rounds[2]; })
        .sort([&](base::Ref<SearchOrdersEntry> a, base::Ref<SearchOrdersEntry> b) {
          return base::truthyOr(rate(b) - rate(a), base::less(a->m->name, b->m->name) ? -1 : 1);
        });
  };
  for (double gen = 0; gen < o->generations; gen++) {
    const auto parents = finished().slice(0, 4);
    const base::Array<base::Ref<SearchOrdersEntry>> fresh;
    for (double tries = 0; fresh.length() < o->variants && tries < o->variants * 30; tries++) {
      // The best parent breeds most; early generations change more at once.
      const double first = rng->next();
      const auto parent = parents[base::min(parents.length() - 1, base::floor(first * rng->next() * parents.length()))];
      const auto e = entry(varyOrder(rng, parent->order, space, 1 + rng->int_(gen == 0 ? 4 : 2)));
      if (e) fresh.push(*e);
    }
    upTo(fresh, o->rounds[0]);
    const auto byRate = [&](base::Array<base::Ref<SearchOrdersEntry>> list) {
      return list.slice().sort([&](base::Ref<SearchOrdersEntry> a, base::Ref<SearchOrdersEntry> b) {
        return base::truthyOr(rate(b) - rate(a), base::less(a->m->name, b->m->name) ? -1 : 1);
      });
    };
    const auto second = byRate(fresh).slice(0, o->second);
    upTo(second, o->rounds[1]);
    const auto third = byRate(second).slice(0, o->third);
    upTo(third, o->rounds[2]);
    if (onGeneration) {
      const auto best = finished()[0];
      const auto r = weightedRate(best->m->tally, weights);
      (*onGeneration)(gen, base::make<OrderResult>({.order = best->order, .rate = r->rate, .low = r->low, .high = r->high, .games = r->games}),
                      all.size());
    }
  }
  const auto result = [&](base::Ref<SearchOrdersEntry> e) {
    const auto r = weightedRate(e->m->tally, weights);
    return base::make<OrderResult>({.order = e->order, .rate = r->rate, .low = r->low, .high = r->high, .games = r->games});
  };
  return base::make<SearchOrdersResult>({.ranked = finished().map(result), .start = starters.map(result)});
}

}  // namespace cl::league
