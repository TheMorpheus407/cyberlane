// Standing-stat pricing terms, price context, and shared pricing math helpers.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"

namespace cl::sim {

struct CompiledProgram;
struct Standing;
struct StatTerms;

struct PriceContext {
  base::Ref<Rules> rules;
  base::Record<double> coefficients;
  /** Reference reaction time in seconds: reactionWindows command windows of this mode. */
  double reaction;
  /**
   * Allies per player in this mode (team size minus one). Control is worth what it enables, and in a team that
   * includes what the allies land on a held target; without a team size the price is that of a duel.
   */
  double allies;
  /** Cached stat terms of the unaugmented regulation Operative. */
  base::Opt<base::Ref<StatTerms>> baseTerms = base::none;
};
CL_FIELDS(PriceContext, rules, coefficients, reaction, allies, baseTerms);

struct PriceLine {
  /** Program id, or "" for lines of the build as a whole. */
  std::string program;
  /** Place in the Program's tree (root.do[0].onHit[1]), or the name of a build-level term. */
  std::string path;
  std::string block;
  std::string term;
  double credits;
};
CL_FIELDS(PriceLine, program, path, block, term, credits);

struct ProgramPrice {
  std::string id;
  std::string name;
  /** Kept only because a sustained effect of it is still alive (v2 section 6). */
  bool retained;
  double credits;
  /** Highest recharge rate reachable in play, uses per minute, and the uses per minute that matter. */
  double usesPerMinute;
  double g;
  base::Array<base::Ref<PriceLine>> lines;
};
CL_FIELDS(ProgramPrice, id, name, retained, credits, usesPerMinute, g, lines);

struct PriceBreakdown {
  /** P(E) in whole Credits. */
  double total;
  /** Share of the Augments and always-on stat bonuses. */
  double augments;
  base::Array<base::Ref<ProgramPrice>> programs;
  /** Build-level lines: the stat terms and the synergies. */
  base::Array<base::Ref<PriceLine>> lines;
  base::Ref<Standing> standing;
};
CL_FIELDS(PriceBreakdown, total, augments, programs, lines, standing);

struct StatTerms {
  double attack;
  double siege;
  double attackRange;
  double projectileSpeed;
  double lifesteal;
  double penetration;
  double defence;
  double chassis;
  double resilience;
  double healPower;
  double mobility;
  double vision;
  double compute;
  double resources;
  double rechargeHaste;
  double regeneration;
  /**
   * What attack and effective Integrity are worth together beyond their sum: an even exchange is decided by
   * their product, so a body that raises both gains more than the two terms say (balance round 3).
   */
  double exchange;
};
CL_FIELDS(StatTerms, attack, siege, attackRange, projectileSpeed, lifesteal, penetration, defence, chassis, resilience, healPower, mobility, vision,
          compute, resources, rechargeHaste, regeneration, exchange);

base::Array<std::string> STAT_TERMS();

base::Record<double> TIMED_STAT_CAP();

/** Sorted list of coefficient names marked `"provisional": true` in `pricing`, for balancing tools to inspect. */
base::Array<std::string> provisionalCoefficients(base::Ref<PricingData> pricing);

base::Ref<PriceContext> createPriceContext(base::Ref<Rules> rules, base::Ref<PricingData> pricing, double windowTicks, double teamSize = 1);

double coefficient(base::Ref<PriceContext> pc, std::string name);

bool sameStanding(base::Ref<Standing> a, base::Ref<Standing> b);

/** Stats of the regulation Operative plus the given Augment levels. */
base::Ref<Standing> standingStats(base::Ref<Rules> rules, base::Record<double> augments);

void addStat(base::Ref<Standing> s, std::string stat, double amount);

double statOf(base::Ref<Standing> s, std::string stat);

CL_ENUM(StatValueAtPart, fight, siege);

double statValueAt(base::Ref<PriceContext> pc, base::Ref<Standing> base_, std::string stat, double delta,
                   base::Opt<StatValueAtPart> part = base::none);

double gOf(double uses, double maxCharges, double F, double fightShare);

/** Value of a set of standing stats in value units per minute, term by term. */
base::Ref<StatTerms> statTerms(base::Ref<PriceContext> pc, base::Ref<Standing> s);

double sumTerms(base::Ref<StatTerms> t);

/** Smooth harmonic minimum `a * b / (a + b)`: strictly increasing in both arguments without a flat cliff. */
double softMin(double a, double b);

/** C¹-smooth bounded discount: exact `asked` up to 65% of `cap`, then strictly increasing asymptotically toward `cap`. */
double boundedDiscount(double asked, double cap);

double timeSeconds(base::Ref<CompiledProgram> prog);

}  // namespace cl::sim
