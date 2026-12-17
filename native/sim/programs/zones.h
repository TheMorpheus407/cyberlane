// World zones, telegraphs, traps, barriers, portals, walls, pickups, smoke, brush, and summon/zone caps.
#pragma once

#include "base/base.h"
#include "sim/programs/blocking.h"
#include "sim/programs/runtimeTypes.h"
#include "sim/programs/types.h"
#include "sim/types.h"

namespace cl::sim {

/** Per-seat entity caps preventing unbounded entity-count DoS while allowing generous legitimate combos. */
inline constexpr double MAX_ZONES_PER_SEAT = 36;
inline constexpr double MAX_SUMMONS_PER_SEAT = 8;

/** Enforces both a per-node summon cap and the global per-seat summon cap, evicting oldest first. */
void enforceSummonCap(base::Ref<Rt> rt, double seat, std::string progId, double node, double maxPerNode);

/** Enforces a per-node cap on live zones created by `(seat, progId, node)`, evicting oldest first. */
void enforceZoneCap(base::Ref<Rt> rt, double seat, std::string progId, double node, double maxKeep);

/**
 * Prevents a multi-target delivery (e.g. `del.circle[wld.zone]` or `del.line(hit.pierce)[wld.zone]`) from
 * fanning out N stacked world objects or summons from a single activation.
 */
bool claimSingleSpawn(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c);

CL_ENUM(ZoneOptionsMode, zone, telegraph, trap, barrier, portal, wall, pickup, smoke, brush, time_stop);
CL_ENUM(ZoneOptionsPickupWho, self, ally, any);

struct ZoneOptions {
  ZoneOptionsMode mode;
  double radius;
  /** Ticks it lives. */
  double ticks;
  /** Ticks until the first pulse (zone), the hit (telegraph) or until it is armed (trap). */
  double first;
  /** Ticks between pulses of a zone. */
  double interval;
  double followId;
  double revealRange;
  /** Barriers: projectile damage capacity. Destructible walls/traps: Integrity HP (0 = indestructible). */
  base::Opt<double> hp = base::none;
  /** Portals: linked destination coordinates and whether both teams can enter. */
  base::Opt<double> destX = base::none;
  base::Opt<double> destY = base::none;
  base::Opt<bool> bothTeams = base::none;
  /** Pickups: who may collect ("self" | "ally" | "any"). */
  base::Opt<ZoneOptionsPickupWho> pickupWho = base::none;
  /** Walls: whose movement and whose projectiles the object stops. */
  base::Opt<Stops> stopsMove = base::none;
  base::Opt<Stops> stopsShots = base::none;
};
CL_FIELDS(ZoneOptions, mode, radius, ticks, first, interval, followId, revealRange, hp, destX, destY, bothTeams, pickupWho, stopsMove, stopsShots);

base::Ref<Entity> spawnZone(base::Ref<Rt> rt, base::Ref<Exec> x, base::Ref<CNode> n, base::Ref<FxCtx> c, base::Ref<ZoneOptions> o);

/** Zones of an execution (to end a toggle or an always-on passive). */
void removeZonesOf(base::Ref<Rt> rt, base::Ref<Exec> x);

/** Number of live zones created by a node of a Program of a player, oldest first. */
base::Array<base::Ref<Entity>> zonesOfNode(base::Ref<Rt> rt, double seat, std::string programId, double node);

/** One step for every zone, in id order. */
void tickZones(base::Ref<Rt> rt);

}  // namespace cl::sim
