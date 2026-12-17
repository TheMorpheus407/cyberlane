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
#pragma once

#include <string>

#include "base/base.h"
#include "bots/builds.h"
#include "league/meta/playstyles.h"
#include "league/search/pool.h"
#include "league/search/stats.h"
#include "sim/math/prng.h"
#include "sim/programs/types.h"

namespace cl::league {

struct OrderSpaceUpgrades {
  std::string from;
  std::string to;
};
CL_FIELDS(OrderSpaceUpgrades, from, to);

/** What an order of a script may be made of. */
struct OrderSpace {
  /** Programs every order buys, once each. */
  base::Array<std::string> programs;
  /** Upgrades an order may contain: one Program swapped for another. */
  base::Array<base::Ref<OrderSpaceUpgrades>> upgrades;
  base::Array<std::string> augments;
};
CL_FIELDS(OrderSpace, programs, upgrades, augments);

inline constexpr double MAX_OPENING_AUGMENTS = 12;
inline constexpr double MIN_CYCLE = 3;
inline constexpr double MAX_CYCLE = 7;
/** Worth of build and purse together at which an upgrade may be set. */
base::Array<double> UPGRADE_AT();

/** The space of a script's orders: the Programs and upgrades of its hand-written order, and every Augment its style allows. */
base::Ref<OrderSpace> spaceOf(std::string name, base::Array<std::string> augments);

std::string orderKey(base::Ref<Order> order);

/**
 * Brings an order back into its space: every Program of the kit exactly once, an upgrade at most once and after
 * the Program it replaces, known Augments only, the opening and the cycle within their lengths.
 */
base::Ref<Order> repairOrder(base::Ref<Order> order, base::Ref<OrderSpace> space);

/** One change to an order. The result is repaired, so it is always a legal order of the space. */
base::Ref<Order> mutateOrder(base::Ref<sim::Prng> rng, base::Ref<Order> order, base::Ref<OrderSpace> space);

/** A variant some changes away. */
base::Ref<Order> varyOrder(base::Ref<sim::Prng> rng, base::Ref<Order> order, base::Ref<OrderSpace> space, double changes);

// ---- measuring ----------------------------------------------------------------------------------------------

/** An opponent of the field with its weight (weights need not add up to one). */
struct Opponent {
  std::string name;
  base::Ref<bots::BuildSpec> build;
  double weight;
};
CL_FIELDS(Opponent, name, build, weight);

struct Tally {
  /** Wins (draws as halves) and games per opponent, in the order of the field. */
  base::Array<double> wins;
  base::Array<double> games;
};
CL_FIELDS(Tally, wins, games);

base::Ref<Tally> emptyTally(double n);

struct WeightedRateResult : Interval {
  double rate;
  double games;
};
CL_FIELDS_EXTENDS(WeightedRateResult, Interval, rate, games);

/**
 * The win rate against a weighted field with its 95 % interval: the weighted mean of the rates against each
 * opponent, with the variance of a stratified sample. Opponents without a game are left out (and the weights
 * of the others scaled up); half a game is added to each side of every opponent for the variance, so that
 * 0 of 4 does not pass for certainty.
 */
base::Ref<WeightedRateResult> weightedRate(base::Ref<Tally> tally, base::Array<double> weights, double z = 1.96);

struct Measured {
  std::string name;
  base::Ref<bots::BuildSpec> build;
  base::Ref<Tally> tally;
  double rounds;
};
CL_FIELDS(Measured, name, build, tally, rounds);

/** Plays one more seed (both sides) of every candidate against every opponent and adds the results. */
void playRound(base::Ref<Pool> pool, std::string map, std::string mode, double seed, base::Array<base::Ref<Measured>> candidates,
               base::Array<base::Ref<Opponent>> field, double maxMinutes);

struct OrderSearchOptions {
  std::string map;
  std::string mode;
  double seed;
  double generations;
  /** New variants per generation. */
  double variants;
  /** How many of a generation get the second stage of seeds, and how many the third. */
  double second;
  double third;
  /** Seeds after the first, second and third stage. */
  base::Array<double> rounds;
  double seedBase;
  double maxMinutes;
};
CL_FIELDS(OrderSearchOptions, map, mode, seed, generations, variants, second, third, rounds, seedBase, maxMinutes);

base::Ref<OrderSearchOptions> orderSearchDefaults(std::string map, std::string mode);

struct OrderResult {
  base::Ref<Order> order;
  double rate;
  double low;
  double high;
  double games;
};
CL_FIELDS(OrderResult, order, rate, low, high, games);

struct SearchOrdersResult {
  base::Array<base::Ref<OrderResult>> ranked;
  base::Array<base::Ref<OrderResult>> start;
};
CL_FIELDS(SearchOrdersResult, ranked, start);

/**
 * Searches the orders of one script. `start` are the orders to begin from (the present one first); `field`
 * is what it plays against. Returns everything that reached the last stage, best first, and the starting
 * orders with what they scored.
 */
base::Ref<SearchOrdersResult> searchOrders(
    base::Ref<Pool> pool, base::Ref<sim::Prng> rng, std::string name, base::Record<base::Ref<sim::ProgramDef>> kit, base::Ref<OrderSpace> space,
    base::Array<base::Ref<Order>> start, base::Array<base::Ref<Opponent>> field, base::Ref<OrderSearchOptions> o,
    base::Opt<base::Fn<void(double generation, base::Ref<OrderResult> best, double measured)>> onGeneration = base::none);

}  // namespace cl::league
