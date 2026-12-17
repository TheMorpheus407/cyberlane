// Fixtures for Program tests: equipping builds, casting, and reading what happened.
#pragma once

#include <string>

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/pricing/stats.h"
#include "sim/programs/types.h"
#include "sim/systems/events.h"
#include "sim/types.h"
#include "tests/sim/helpers.h"

namespace cl::sim {

/** Recharge that plays no part in a test: one charge per ten seconds (tests refill charges by hand). */
base::Json QUICK();

/** An active Program with the given children, on a quick recharge. */
base::Ref<ProgramDef> active(std::string id, base::Array<base::Json> children, base::Record<base::Json> extra = {});

/** A targeted Program with the given effects. */
base::Ref<ProgramDef> targeted(std::string id, base::Array<base::Json> effects, double range = 10, base::Record<base::Json> extra = {});

base::Json HIT_50();

/** Compiles a definition and fails the test with the reasons if it is not valid. */
base::Ref<CompiledProgram> compiled(base::Json def);

/** The reasons for which a definition is rejected (empty if it is valid). */
base::Array<std::string> errorsOf(base::Json def);

/**
 * Buys a build for a seat with plenty of Credits and, unless told otherwise, fills every charge: a newly bought
 * Program starts empty, which most tests do not want to wait for.
 */
void equip(base::Ref<Scene> s, double seat, base::Array<base::Ref<ProgramDef>> programs, base::Record<double> augments = {}, bool fill = true,
           double credits = 1'000'000);

void recharge(base::Ref<Scene> s, double seat);

base::Ref<ProgramState> programState(base::Ref<Scene> s, double seat, std::string id);

struct CastOptions {
  base::Opt<base::Ref<Entity>> target = base::none;
  base::Opt<double> x = base::none;
  base::Opt<double> y = base::none;
};
CL_FIELDS(CastOptions, target, x, y);

struct CastResult {
  /** Why the cast was refused, or null. */
  base::Null<std::string> reason;
  /** Authoritative events from the command until `after` ticks past the tick in which it was applied. */
  base::Array<SimEvent> log;
};
CL_FIELDS(CastResult, reason, log);

/**
 * Sends a cast command, runs until it has been applied, and then `after` more ticks. The tick in which the
 * command is applied is simulated in full, so an instant effect has landed when this returns.
 */
base::Ref<CastResult> cast(base::Ref<Scene> s, double seat, std::string program, base::Ref<CastOptions> o = base::make<CastOptions>({}),
                           double after = 0);

/** Runs ticks and returns every authoritative event of that time (the per-window list is cleared as it goes). */
base::Array<SimEvent> runLog(base::Ref<Scene> s, double ticks);

struct DamageToResult {
  double amount;
  base::Ref<DamageInstance> instance;
};
CL_FIELDS(DamageToResult, amount, instance);

base::Array<base::Ref<DamageToResult>> damageTo(base::Array<SimEvent> log, base::Ref<Entity> target);

double totalDamage(base::Array<SimEvent> log, base::Ref<Entity> target);

/** Block chains of all damage a unit took, for lineage assertions. */
base::Array<std::string> chains(base::Array<SimEvent> log, base::Ref<Entity> target);

// ---- prices -----------------------------------------------------------------------------------------------------

struct PriceOptions {
  /** Team size of the mode the price is for; without it the price is that of a duel (team size 1). */
  base::Opt<double> teamSize = base::none;
  /** Patch on top of balance.json for the rules the price reads (the wave rules, for example). */
  base::Opt<base::Record<base::Json>> balance = base::none;
  /** Coefficients that replace the shipped ones, by name (to switch on a mechanism that ships switched off). */
  base::Opt<base::Record<double>> coefficients = base::none;
};
CL_FIELDS(PriceOptions, teamSize, balance, coefficients);

/** The shipped pricing data with some coefficients replaced. Unknown names are refused, to catch typos. */
base::Ref<PricingData> withCoefficients(base::Record<double> values);

/** P(E) of a build with the shipped pricing data in the scripted mode (3-tick windows). */
base::Ref<PriceBreakdown> price(base::Array<base::Json> programs, base::Record<double> augments = {},
                                base::Ref<PriceOptions> o = base::make<PriceOptions>({}));

double total(base::Array<base::Json> programs, base::Record<double> augments = {}, base::Ref<PriceOptions> o = base::make<PriceOptions>({}));

/** Term of the burst lines: Program damage on Operatives per fight, squared, across the build. */
inline const std::string BURST = "burst: Program damage per fight, squared";

/** Credits of every line of a breakdown whose term is `term`. */
double termCredits(base::Ref<PriceBreakdown> b, std::string term);

/**
 * P(E) without the burst term and before rounding: the stat terms plus every line of every Program except the
 * burst lines. The burst term is convex in the build's damage, so statements of the kind "twice the damage, twice
 * the price" hold for this figure only.
 */
double withoutBurst(base::Array<base::Json> programs, base::Record<double> augments = {}, base::Ref<PriceOptions> o = base::make<PriceOptions>({}));

/** Credits booked on one block of one Program, summed over its lines (looked up by a part of the path). */
double lineCredits(base::Ref<PriceBreakdown> b, std::string program, std::string block);

/**
 * Two Operatives facing each other on the lane of the test map: seat 0 (team A) at (36, 17), seat 2 (team B)
 * `gap` metres to its right. The other two stand in their bases. Clear of structures and of the cover patch.
 */
base::Ref<Scene> duel(double gap = 8, base::Ref<SceneOptions> options = base::make<SceneOptions>({}));

inline constexpr double A = 0;

inline constexpr double B = 2;

}  // namespace cl::sim
