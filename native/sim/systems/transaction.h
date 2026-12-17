// The shop. A transaction replaces the whole build (Augments and Programs together): it is checked as a unit
// and booked as a unit, and it costs max(0, P(E_new) - P(E_old)) (v2 sections 6 and 7). P is the price function
// in pricing/price.ts.
//
// E is the equipped build plus every Program and cast-time Augment level that still funds an unresolved effect
// (reservations):
// - Every effect that outlives its cast reserves its Program and snapshotted Augments until all descendants have
//   resolved: queued/delayed events, projectiles and homing shots in flight, finite zones/traps/telegraphs/walls/
//   barriers/portals/smokes/brushes/time-stop domes, remote wards, summons, and finite statuses (including finite
//   effects spawned by a standing zone, and Programs within `credits.usedProgramLockSeconds`).
// - Always-on standing statuses (until >= FOREVER), standing zones (until >= FOREVER), and orbiting Sensors end
//   immediately on sell and do not reserve once stopped.
// - A Program that is still equipped unchanged is not counted twice.
// - Releasing a reservation pays nothing; the smaller E is simply the new baseline.
// - Purchases only inside the own base or while dead.
// - A rebuild does not wash away spent charges (programs/runtime.ts, equipPrograms).
// - Changing a maximum does not refill: current Integrity, Bandwidth and Energy keep their absolute value and
//   are clamped to a lower maximum (v2 section 6). This replaces the M1 decision 21.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/rules.h"
#include "sim/systems/sellLock.h"

namespace cl::sim {

struct MatchContext;
struct PriceBreakdown;
struct CompiledProgram;
struct Build;
struct Entity;
struct Player;
struct World;

struct Quote {
  bool ok;
  /** Credits the transaction costs; 0 if the build itself is invalid or cheaper. */
  double cost;
  /** Credits paid back when the new build is cheaper than the current one; 0 otherwise. */
  double refund;
  /** Why it would be refused, or null. */
  base::Null<std::string> reason;
  /** P(E_new) in Credits, reservations included. 0 if the build is invalid. */
  double price;
  /** The player's build revision this quote was made for. A commit can demand that it still holds. */
  double revision;
  /** For an invalid build: every reason, each naming the Program and the place in its tree. */
  base::Array<std::string> errors;
};
CL_FIELDS(Quote, ok, cost, refund, reason, price, revision, errors);

/** What a commit may say about the quote it relies on. */
struct QuoteRef {
  double revision;
  double cost;
  base::Opt<double> refund = base::none;
};
CL_FIELDS(QuoteRef, revision, cost, refund);

struct NormalisedBuild {
  base::Record<double> augments;
  base::Array<base::Ref<CompiledProgram>> programs;
};
CL_FIELDS(NormalisedBuild, augments, programs);

struct BuildProblem {
  std::string reason;
  base::Array<std::string> errors;
};
CL_FIELDS(BuildProblem, reason, errors);

/** Returns a complete, canonical, compiled copy of the build, or the reasons why it is not a legal build. */
base::Union<NormalisedBuild, BuildProblem> normaliseBuild(base::Ref<Rules> rules, base::Json build);

/**
 * The Programs every Operative holds without buying them (content/balance.json, `innateUplink`), compiled once
 * per set of rules and marked `innate`: the price function leaves them out, and `normaliseBuild` puts them
 * into every build. Empty when the switch is off.
 */
base::Array<base::Ref<CompiledProgram>> innatePrograms(base::Ref<Rules> rules);

/** Purchases only inside the own base or while dead (spec v3 section 6). */
bool canShop(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Player> player);

/**
 * Programs of a player that are not part of `equipped` but still fund unresolved effects,
 * each once, in deterministic order.
 */
base::Array<base::Ref<CompiledProgram>> retainedPrograms(base::Ref<World> world, double seat, base::Array<base::Ref<CompiledProgram>> equipped);

/**
 * Effective Augment levels of a player including snapshotted Augment levels reserved by unresolved executions
 * AND active post-use Program locks (`usedLocks[i].augments`), taken coordinate-wise maximum so selling
 * stats while cast descendants live or a scaling Program is locked cannot extract synergy refunds.
 */
base::Record<double> reservedAugments(base::Ref<World> world, double seat, base::Record<double> base_);

/** P(E) of what the player holds right now, reservations included, with its breakdown. */
base::Ref<PriceBreakdown> currentPrice(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat);

/** P(E) of a build on its own, without any reservations: what a preview or a bot's plan works with. */
double buildPrice(base::Ref<MatchContext> ctx, base::Json build);

/** The breakdown of a build on its own, or the reasons why it is not a legal build. */
base::Union<PriceBreakdown, BuildProblem> explainBuild(base::Ref<MatchContext> ctx, base::Json build);

/** Checks a transaction against the current state without changing anything. */
base::Ref<Quote> quoteBuild(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json build);

/**
 * Validates the transaction again and books it atomically: either Credits and build both change, or nothing does.
 * A build that is worth less than the current one pays back `sellRefund * (P(old) - P(new))`.
 *
 * With `expect` the commit is bound to a quote: it is refused if the player's build has changed since
 * (`staleQuote`) or if the price is no longer the one quoted (`priceChanged`, for example because a
 * reservation ended or began). It is never silently charged at a different price (v2 section 48).
 */
base::Ref<Quote> commitBuild(base::Ref<MatchContext> ctx, base::Ref<World> world, double seat, base::Json build,
                             base::Opt<base::Ref<QuoteRef>> expect = base::none);

/**
 * Derives an Operative's base stats from the regulation Operative and its Augments, then its current stats
 * from those and its statuses. Current pools keep their absolute value and are clamped to a lower maximum.
 */
void applyBuild(base::Ref<MatchContext> ctx, base::Ref<World> world, base::Ref<Entity> e, base::Ref<Build> build);

}  // namespace cl::sim
