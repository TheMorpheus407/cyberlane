// Pure pooled Uplink lifecycle tracker (channel progress, anticipation, break, departure, arrival).
// No DOM, no three.js, zero per-frame pool allocations; tested directly in node:test.
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

inline constexpr double MAX_UPLINK_CHANNELS = 10;
inline constexpr double MAX_UPLINK_BURSTS = 24;

inline constexpr double UPLINK_BREAK_LIFE_S = 0.44;
inline constexpr double UPLINK_DEPART_LIFE_S = 0.56;
inline constexpr double UPLINK_ARRIVE_LIFE_S = 0.74;
/** Final anticipation window before departure snap, capped as a share of short custom channels. */
inline constexpr double UPLINK_ANTICIPATION_MAX_S = 0.45;

struct UplinkUnitSample {
  double id;
  base::Null<std::string> figureId;
  double teamColor;
  bool enemy;
  bool own;
  bool alive;
  double x;
  double y;
  bool channeling;
  /** True when the own Operative's channel was explicitly cut/interrupted this frame. */
  base::Opt<bool> broken = base::none;
  /** Exact channel length in seconds from the rules' Program definition. */
  double totalSeconds;
  /** Remaining channel seconds from the rules (interpolated smoothly). */
  double remainingSeconds;
};
CL_FIELDS(UplinkUnitSample, id, figureId, teamColor, enemy, own, alive, x, y, channeling, broken, totalSeconds, remainingSeconds);

struct ActiveUplinkChannel {
  bool active;
  double unitId;
  base::Null<std::string> figureId;
  double teamColor;
  bool enemy;
  bool own;
  double x;
  double y;
  double totalSeconds;
  double remainingSeconds;
  /** 0..1 channel completion derived from the rules' channel duration. */
  double progress;
  /** 0..1 ramp during the final anticipation lock-in just before teleport. */
  double anticipation;
  double startedAt;
};
CL_FIELDS(ActiveUplinkChannel, active, unitId, figureId, teamColor, enemy, own, x, y, totalSeconds, remainingSeconds, progress, anticipation,
          startedAt);

CL_ENUM_NAMED(UplinkBurstKind, (break_, "break"), (depart, "depart"), (arrive, "arrive"));

struct UplinkBurst {
  bool active;
  UplinkBurstKind kind;
  double unitId;
  base::Null<std::string> figureId;
  double teamColor;
  bool enemy;
  bool own;
  double x;
  double y;
  double born;
  double life;
  /** Channel progress at the moment of break (used to fracture the ring at its exact fill). */
  double progressAtEnd;
};
CL_FIELDS(UplinkBurst, active, kind, unitId, figureId, teamColor, enemy, own, x, y, born, life, progressAtEnd);

CL_ENUM_NAMED(UplinkTransitionKind, (start, "start"), (break_, "break"), (depart, "depart"), (arrive, "arrive"));

struct UplinkTransition {
  UplinkTransitionKind kind;
  double unitId;
  base::Null<std::string> figureId;
  double teamColor;
  bool enemy;
  bool own;
  double x;
  double y;
};
CL_FIELDS(UplinkTransition, kind, unitId, figureId, teamColor, enemy, own, x, y);

struct TrackedUnit {
  double unitId;
  base::Null<std::string> figureId;
  double teamColor;
  bool enemy;
  bool own;
  double x;
  double y;
  double progress;
  double remainingSeconds;
  double totalSeconds;
  double startedAt;
  double seenStamp;
};
CL_FIELDS(TrackedUnit, unitId, figureId, teamColor, enemy, own, x, y, progress, remainingSeconds, totalSeconds, startedAt, seenStamp);

/** Computes the anticipation window length in seconds for a channel of `totalSeconds`. */
double uplinkAnticipationWindow(double totalSeconds);

struct UplinkTrackerStats {
  double starts;
  double breaks;
  double departs;
  double arrives;
};
CL_FIELDS(UplinkTrackerStats, starts, breaks, departs, arrives);

class UplinkTracker {
 public:
  const base::Array<base::Ref<ActiveUplinkChannel>> channels;
  const base::Array<base::Ref<UplinkBurst>> bursts;
  const base::Array<base::Ref<UplinkTransition>> transitions = {};

 private:
  const base::Map<double, base::Ref<TrackedUnit>> tracked = {};
  const base::Set<double> deadThisFrame = {};
  double burstCursor = 0;
  double stamp = 0;

 public:
  const base::Ref<UplinkTrackerStats> stats = base::make<UplinkTrackerStats>({.starts = 0, .breaks = 0, .departs = 0, .arrives = 0});

  UplinkTracker();

  /** Notes a confirmed unit death so a mid-channel disappearance reads as a break rather than fog exit. */
  void noteDeath(double unitId);

 private:
  void spawnBurst(UplinkBurstKind kind, double now, double unitId, base::Null<std::string> figureId, double teamColor, bool enemy, bool own, double x,
                  double y, double progressAtEnd);
  void emit(UplinkTransitionKind kind, double unitId, base::Null<std::string> figureId, double teamColor, bool enemy, bool own, double x, double y);

 public:
  /**
   * Updates active Uplink channels, expires completed bursts, and emits any start/break/depart/arrive transitions
   * observed this frame. Returns `this.transitions` (reused array; read before the next `update`).
   */
  base::Array<base::Ref<UplinkTransition>> update(double now, base::Array<base::Ref<UplinkUnitSample>> samples);
};

}  // namespace cl::client
