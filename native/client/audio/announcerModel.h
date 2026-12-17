// MERIDIAN match announcer rules, priority queue, expiry, compound tags, sponsor cap and match-event tracker (pure).

#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

CL_ENUM(AnnouncerEvent, match_start, first_wave, kill_you, kill_ally, death_ally, death_you, multi2_own, multi3_own, multi4_own, multi2_enemy,
        multi3_enemy, multi4_enemy, streak3_you, streak5_you, streak3_enemy, streak5_enemy, shutdown_own, shutdown_enemy, node_lost_own,
        node_destroyed_enemy, gate_down_own, gate_down_enemy, gate_restored_own, gate_restored_enemy, core_exposed_own, core_exposed_enemy,
        core_sealed_own, core_sealed_enemy, core_under_fire_own, core_destroyed_own, core_destroyed_enemy, lane_top, lane_bottom, relay_open,
        relay_captured_own, relay_captured_enemy, relay_contested_own, wrecker_spawned, wrecker_taken_own, wrecker_taken_enemy, victory, defeat,
        draw);

struct AnnouncerVariant {
  /** Base filename without extension in art/audio/announcer/<voice>/ */
  std::string file;
  std::string text;
  base::Opt<bool> sponsor = base::none;
};
CL_FIELDS(AnnouncerVariant, file, text, sponsor);

struct AnnouncerEventSpec {
  double priority;
  /** Maximum seconds a queued item may wait before dropping (Infinity for match end / Core destroyed). */
  double ttl;
  /** Minimum cooldown between triggers of this event, seconds. */
  double cooldown;
  base::Array<base::Ref<AnnouncerVariant>> variants;
};
CL_FIELDS(AnnouncerEventSpec, priority, ttl, cooldown, variants);

/** Full catalog matching docs/audio/announcer-lines.md (53 lines across 43 events). */
base::Record<base::Ref<AnnouncerEventSpec>, AnnouncerEvent> ANNOUNCER_EVENTS();

struct AnnouncerPlayFollowups {
  AnnouncerEvent event;
  std::string file;
  std::string text;
  double delay;
};
CL_FIELDS(AnnouncerPlayFollowups, event, file, text, delay);

struct AnnouncerPlay {
  AnnouncerEvent event;
  std::string file;
  std::string text;
  double priority;
  /** Optional compound follow-ups (e.g. lane tag after 0.25 s, Core exposed after 0.30 s). */
  base::Array<base::Ref<AnnouncerPlayFollowups>> followups;
};
CL_FIELDS(AnnouncerPlay, event, file, text, priority, followups);

struct QueuedCall {
  base::Ref<AnnouncerPlay> call;
  double enqueuedAt;
  double expiresAt;
  double seq;
};
CL_FIELDS(QueuedCall, call, enqueuedAt, expiresAt, seq);

struct AnnouncerQueueStats {
  double queued;
  double played;
  double expired;
  double cooldown;
  double throttled;
};
CL_FIELDS(AnnouncerQueueStats, queued, played, expired, cooldown, throttled);

CL_ENUM(EnqueueOptsLane, top, bottom);
CL_ENUM(EnqueueOptsCoreFollowup, core_exposed_own, core_exposed_enemy);

struct EnqueueOpts {
  base::Opt<base::Null<EnqueueOptsLane>> lane = base::none;
  base::Opt<base::Null<EnqueueOptsCoreFollowup>> coreFollowup = base::none;
};
CL_FIELDS(EnqueueOpts, lane, coreFollowup);

class AnnouncerQueue {
 private:
  base::Array<base::Ref<QueuedCall>> items;
  base::Map<AnnouncerEvent, double> lastTrigger;
  base::Map<AnnouncerEvent, double> variantTurn;
  bool sponsorUsed = false;
  double wreckerSpawns = 0;
  double busyUntil = 0;
  bool channelLocked = false;
  double seq = 1;

 public:
  const base::Ref<AnnouncerQueueStats> stats =
      base::make<AnnouncerQueueStats>({.queued = 0, .played = 0, .expired = 0, .cooldown = 0, .throttled = 0});

  void reset();

 private:
  base::Ref<AnnouncerVariant> pickVariant(AnnouncerEvent ev);

 public:
  /**
   * Queues an announcer event with optional compound follow-up tags (lane tag, Core exposed).
   * Routine ally kills/deaths are throttled if the queue already holds a higher-priority call.
   */
  bool enqueue(double now, AnnouncerEvent event, base::Opt<base::Ref<EnqueueOpts>> opts = base::none);

  /** Drops the waiting calls the predicate names (at the match's end, everything but the end's own calls). */
  void dropWhere(base::Fn<bool(AnnouncerEvent event)> drop);

  /** Drops the calls that have waited past their time and returns them. */
  base::Array<base::Ref<AnnouncerPlay>> expire(double now);

  /** Pops the highest-priority unexpired call when the announcer channel is free (or null). */
  base::Null<base::Ref<AnnouncerPlay>> next(double now);

  /** Explicitly locks or releases the active playback channel so long compound lines can never overlap. */
  void setChannelLocked(bool locked);

  /** Marks the announcer channel busy until `until` (seconds, including compound follow-ups + breath). */
  void markBusy(double until);

  bool isBusy(double now);
  double pendingCount();
};

struct KillStreakTrackerMulti {
  double count;
  double lastAt;
};
CL_FIELDS(KillStreakTrackerMulti, count, lastAt);

/** Tracks per-seat kill streaks and 10 s multi-takedown windows from public kill events (pure). */
class KillStreakTracker {
 private:
  base::Map<double, double> streak;
  base::Map<double, base::Ref<KillStreakTrackerMulti>> multi;

 public:
  void reset();

  /**
   * Records a public kill event at match time `now` (seconds) and returns the announcer events to queue
   * (primary kill/multi/shutdown call + optional streak follow-up).
   */
  base::Array<AnnouncerEvent> onKill(double now, double killerSeat, double victimSeat, double mySeat, std::string myTeam,
                                     base::Fn<base::Opt<std::string>(double seat)> teamOf);
};

}  // namespace cl::client
