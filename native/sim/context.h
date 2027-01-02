// The immutable side of a match: map, compiled rules, navigation grid and Drone routes. One context can serve many
// matches, also side by side: the server builds it once per mode and map (server/basis.h). Nothing may write to it
// after createContext, and what belongs to one match goes into its World.
#pragma once

#include "base/base.h"
#include "sim/content/data.h"
#include "sim/content/rules.h"
#include "sim/world/grid.h"

namespace cl::sim {

struct PriceContext;
struct CompiledProgram;

base::Record<double, StructureKind> TIER();

struct BaseInfoSpawns {
  double x;
  double y;
};
CL_FIELDS(BaseInfoSpawns, x, y);

struct BaseInfo {
  double x;
  double y;
  double r;
  base::Array<base::Ref<BaseInfoSpawns>> spawns;
};
CL_FIELDS(BaseInfo, x, y, r, spawns);

struct MatchContext {
  base::Ref<MapData> map;
  // Balance in effect for this match: balance.json with the mode's overrides applied.
  base::Ref<BalanceData> balance;
  base::Ref<ModeData> mode;
  base::Ref<Rules> rules;
  base::Ref<Grid> grid;
  double teamSize;
  double seats;
  double windowTicks;
  base::Array<std::string> laneIds;
  /** Bases by team index. */
  base::Array<base::Ref<BaseInfo>> bases;
  /** Drone routes as flat x, y polylines: routes[team][lane]. */
  base::Array<base::Array<base::Array<double>>> routes;
  /** Coefficients of the price function P(E), fixed for the match (v2 section 7, pricing contract). */
  base::Ref<PriceContext> pricing;
  /** The pricing data the coefficients came from, for clients and bots (it is public content). */
  base::Ref<PricingData> pricingData;
  // ---- Objectives (M5)
  /** The Programs each implemented buff grants its holder, compiled from `balance.buffs` with the rule blocks. */
  base::Record<base::Array<base::Ref<CompiledProgram>>> buffPrograms;
  /** The map's walkable shapes the holder of the Relay sees (shapes with one of the Relay's vision tags). */
  base::Array<WalkShape> relayArea;
  /** The largest vision radius any source can have: the reach of the vision search. */
  double visionReach;
};
CL_FIELDS(MatchContext, map, balance, mode, rules, grid, teamSize, seats, windowTicks, laneIds, bases, routes, pricing, pricingData, buffPrograms,
          relayArea, visionReach);

/** content/pricing.json as shipped. A match uses it unless the caller hands in other pricing data. */
base::Ref<PricingData> DEFAULT_PRICING();

double teamIndex(TeamName name);

TeamName teamName(double team);

base::Ref<MatchContext> createContext(base::Ref<MapData> map, base::Ref<BalanceData> baseBalance, base::Ref<ModeData> mode,
                                      base::Ref<PricingData> pricing = DEFAULT_PRICING());

}  // namespace cl::sim
