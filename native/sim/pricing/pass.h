// Per-Program pricing pass and per-operation memo cache (`PriceBuildCache`).
#pragma once

#include "base/base.h"
#include "sim/pricing/stats.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"

namespace cl::sim {

struct ProgramPass;
struct CachedPass1;
struct Standing;
// Not exported by pass.ts, but the type of `PriceBuildCache.pass1`, whose `val` pricing/price.ts reads: declared here
// by hand, so that price.cpp sees its fields.
struct CachedPass1Slot {
  base::Ref<Standing> stats;
  double activeCount;
  double activeUses;
  double activeG;
  double directHitG;
  base::Ref<CachedPass1> val;
};
CL_FIELDS(CachedPass1Slot, stats, activeCount, activeUses, activeG, directHitG, val);
struct CachedPass2Slot {
  base::Ref<Standing> stats;
  base::Ref<Standing> baseStats;
  base::Ref<Standing> standingOnly;
  double activeCount;
  double activeUses;
  double activeG;
  double directHitG;
  base::Ref<ProgramPass> val;
};
CL_FIELDS(CachedPass2Slot, stats, baseStats, standingOnly, activeCount, activeUses, activeG, directHitG, val);
struct CachedRateSlot {
  base::Ref<Standing> stats;
  double uses;
  double g;
  bool directHit;
};
CL_FIELDS(CachedRateSlot, stats, uses, g, directHit);

/** Snapshot of a base build's pricing state for O(1) single-Program delta pricing in `buildCatalogue`. */
struct PriceBaseSnapshot {
  base::Array<base::Ref<CompiledProgram>> programs;
  base::Ref<Standing> stats;
  base::Ref<Standing> fightStats;
  base::Array<double> heldValueOfProg;
  base::Array<base::Ref<ProgramPass>> passes;
  base::Array<base::Ref<ProgramPass>> workPasses;
  double augmentCredits;
  base::Array<double> programCredits;
  double programTotal;
  double total;
  bool hasSelfSilence;
  bool needsActiveSummary;
  double activeCount;
  double activeUses;
  double activeG;
  double directHitG;
};
CL_FIELDS(PriceBaseSnapshot, programs, stats, fightStats, heldValueOfProg, passes, workPasses, augmentCredits, programCredits, programTotal, total,
          hasSelfSilence, needsActiveSummary, activeCount, activeUses, activeG, directHitG);

/** Per-operation memo cache for repeated `priceBuild` calls over related builds (e.g. `buildCatalogue`). */
struct PriceBuildCache {
  bool recording;
  base::Opt<base::Record<double>> baseAugments = base::none;
  base::Opt<base::Ref<Standing>> basePurchased = base::none;
  base::Opt<base::Ref<PriceBaseSnapshot>> baseSnapshot = base::none;
  base::Map<base::Ref<CompiledProgram>, base::Ref<CachedPass1Slot>> pass1;
  base::Map<base::Ref<CompiledProgram>, base::Ref<CachedPass2Slot>> pass2;
  base::Map<base::Ref<CompiledProgram>, base::Ref<CachedRateSlot>> activeRate;
};
CL_FIELDS(PriceBuildCache, recording, baseAugments, basePurchased, baseSnapshot, pass1, pass2, activeRate);

struct CachedPass1StandingAdds {
  std::string stat;
  double amount;
};
CL_FIELDS(CachedPass1StandingAdds, stat, amount);

struct CachedPass1TimedAdds {
  std::string stat;
  double amount;
  double uptime;
};
CL_FIELDS(CachedPass1TimedAdds, stat, amount, uptime);

struct CachedPass1 {
  base::Array<base::Ref<CachedPass1StandingAdds>> standingAdds;
  base::Array<base::Ref<CachedPass1TimedAdds>> timedAdds;
};
CL_FIELDS(CachedPass1, standingAdds, timedAdds);

base::Ref<PriceBuildCache> createPriceCache();

struct RawLine {
  std::string path;
  std::string block;
  std::string term;
  /** Value units: per use, or per minute if `flat`. */
  double units;
  bool flat;
};
CL_FIELDS(RawLine, path, block, term, units, flat);

struct ProgramPassLosses {
  double gate;
  double units;
  bool damage;
};
CL_FIELDS(ProgramPassLosses, gate, units, damage);

struct ProgramPassControls {
  double gate;
  double weight;
};
CL_FIELDS(ProgramPassControls, gate, weight);

struct ProgramPassBoosts {
  std::string path;
  std::string scope;
  double secs;
  double fill;
  double applications;
  bool flat;
  bool needsTarget;
};
CL_FIELDS(ProgramPassBoosts, path, scope, secs, fill, applications, flat, needsTarget);

/** `held`: held without end by the Program's always-on part (not inside a zone), which speeds accelerators too. */
struct ProgramPassRechargeBoosts {
  std::string path;
  double pct;
  double seconds;
  bool sustained;
  bool held;
  double weight;
};
CL_FIELDS(ProgramPassRechargeBoosts, path, pct, seconds, sustained, held, weight);

struct ProgramPassLifesteals {
  std::string path;
  double pct;
  base::Array<std::string> sources;
  double uptime;
};
CL_FIELDS(ProgramPassLifesteals, path, pct, sources, uptime);

struct ProgramPassEchos {
  std::string path;
  double pct;
  double window;
  double arrives;
  double w;
  bool flat;
};
CL_FIELDS(ProgramPassEchos, path, pct, window, arrives, w, flat);

struct ProgramPassUptime {
  double immune;
  double stealth;
  double revive;
  double summon;
};
CL_FIELDS(ProgramPassUptime, immune, stealth, revive, summon);

struct ProgramPassUptimeFlat {
  double immune;
  double stealth;
  double revive;
  double summon;
};
CL_FIELDS(ProgramPassUptimeFlat, immune, stealth, revive, summon);

struct ProgramPassSelfSilence {
  std::string path;
  std::string block;
  double seconds;
};
CL_FIELDS(ProgramPassSelfSilence, path, block, seconds);

struct ProgramPass {
  base::Ref<CompiledProgram> prog;
  bool retained;
  double uses;
  double g;
  double g1;
  double perUse;
  double wavePerUse;
  double flat;
  double drawbackPerUse;
  double drawbackFlat;
  double hits;
  base::Array<base::Ref<RawLine>> lines;
  base::Array<base::Ref<ProgramPassLosses>> losses;
  base::Array<base::Ref<ProgramPassControls>> controls;
  base::Array<base::Ref<ProgramPassBoosts>> boosts;
  base::Array<base::Ref<ProgramPassRechargeBoosts>> rechargeBoosts;
  base::Array<base::Ref<ProgramPassLifesteals>> lifesteals;
  base::Array<base::Ref<ProgramPassEchos>> echos;
  double holdPerUse;
  double holdFlat;
  double damagePerUse;
  double damageFlat;
  double nonEchoDmgPerUse;
  double nonEchoDmgFlat;
  double directDmgPerUse;
  double directDmgFlat;
  double dotDmgPerUse;
  double dotDmgFlat;
  base::Ref<ProgramPassUptime> uptime;
  base::Ref<ProgramPassUptimeFlat> uptimeFlat;
  base::Array<base::Ref<ProgramPassSelfSilence>> selfSilence;
  double busy;
  double computePotential;
  double scalePotential;
};
CL_FIELDS(ProgramPass, prog, retained, uses, g, g1, perUse, wavePerUse, flat, drawbackPerUse, drawbackFlat, hits, lines, losses, controls, boosts,
          rechargeBoosts, lifesteals, echos, holdPerUse, holdFlat, damagePerUse, damageFlat, nonEchoDmgPerUse, nonEchoDmgFlat, directDmgPerUse,
          directDmgFlat, dotDmgPerUse, dotDmgFlat, uptime, uptimeFlat, selfSilence, busy, computePotential, scalePotential);

bool usesActiveSummary(base::Ref<CompiledProgram> prog);

struct ComputeActiveRateResult {
  double uses;
  double g;
  bool directHit;
};
CL_FIELDS(ComputeActiveRateResult, uses, g, directHit);

/** Computes a single active Program's contribution to the build-wide active cast/hit summary. */
base::Ref<ComputeActiveRateResult> computeActiveRate(base::Ref<PriceContext> pc, base::Ref<Standing> stats, base::Ref<Standing> baseStats,
                                                     base::Ref<CompiledProgram> p);

struct ActiveSummary {
  bool needs;
  double count;
  double uses;
  double g;
  double directHitG;
};
CL_FIELDS(ActiveSummary, needs, count, uses, g, directHitG);

base::Array<base::Ref<ProgramPass>> passBuild(base::Ref<PriceContext> pc, base::Ref<Standing> stats, base::Ref<Standing> baseStats,
                                              base::Ref<Standing> standingOnly, base::Array<base::Ref<CompiledProgram>> programs, double retainedFrom,
                                              base::Null<base::Ref<Standing>> collectStanding, base::Null<base::Record<double>> collectTimed,
                                              base::Null<base::Array<double>> heldValueOut, base::Opt<base::Ref<PriceBuildCache>> cache = base::none,
                                              bool collectLines = true, base::Opt<base::Ref<ActiveSummary>> activeSummaryIn = base::none,
                                              base::Opt<base::Ref<CachedPass1>> pass1Out = base::none,
                                              base::Opt<base::Ref<ActiveSummary>> activeSummaryOut = base::none);

}  // namespace cl::sim
