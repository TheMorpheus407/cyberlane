// MERIDIAN match announcer rules, priority queue, expiry, compound tags, sponsor cap and match-event tracker (pure).

#include "client/audio/announcerModel.h"

namespace cl::client {

static base::Ref<AnnouncerVariant> V(std::string file, std::string text, bool sponsor = false);

static base::Ref<AnnouncerVariant> V(std::string file, std::string text, bool sponsor) {
  return sponsor ? base::make<AnnouncerVariant>({.file = file, .text = text, .sponsor = sponsor})
                 : base::make<AnnouncerVariant>({.file = file, .text = text});
}

base::Record<base::Ref<AnnouncerEventSpec>, AnnouncerEvent> ANNOUNCER_EVENTS() {
  static thread_local const base::Record<base::Ref<AnnouncerEventSpec>, AnnouncerEvent> value = {
      {AnnouncerEvent::match_start,
       base::make<AnnouncerEventSpec>({.priority = 20,
                                       .ttl = 4.0,
                                       .cooldown = 1e9,
                                       .variants = {V("match_start", "Live from the district."), V("match_start_2", "District sealed. We're live."),
                                                    V("match_start_3", "One district. One night.", true)}})},
      {AnnouncerEvent::first_wave,
       base::make<AnnouncerEventSpec>({.priority = 22,
                                       .ttl = 6.0,
                                       .cooldown = 1e9,
                                       .variants = {V("first_wave", "Drones deployed."), V("first_wave_2", "First wave deployed.")}})},
      {AnnouncerEvent::kill_you,
       base::make<AnnouncerEventSpec>({.priority = 36, .ttl = 1.8, .cooldown = 1.5, .variants = {V("kill_you", "Takedown.")}})},
      {AnnouncerEvent::kill_ally,
       base::make<AnnouncerEventSpec>({.priority = 25, .ttl = 1.5, .cooldown = 4.5, .variants = {V("kill_ally", "Enemy down.")}})},
      {AnnouncerEvent::death_ally,
       base::make<AnnouncerEventSpec>({.priority = 24, .ttl = 1.5, .cooldown = 4.5, .variants = {V("death_ally", "Teammate lost.")}})},
      {AnnouncerEvent::death_you,
       base::make<AnnouncerEventSpec>({.priority = 38, .ttl = 1.9, .cooldown = 2.0, .variants = {V("death_you", "You're out.")}})},
      {AnnouncerEvent::multi2_own,
       base::make<AnnouncerEventSpec>({.priority = 52, .ttl = 1.9, .cooldown = 1.0, .variants = {V("multi2_own", "Double takedown.")}})},
      {AnnouncerEvent::multi3_own,
       base::make<AnnouncerEventSpec>({.priority = 56, .ttl = 2.2, .cooldown = 1.0, .variants = {V("multi3_own", "Triple takedown.")}})},
      {AnnouncerEvent::multi4_own,
       base::make<AnnouncerEventSpec>({.priority = 60, .ttl = 2.5, .cooldown = 1.0, .variants = {V("multi4_own", "Four takedowns.")}})},
      {AnnouncerEvent::multi2_enemy,
       base::make<AnnouncerEventSpec>({.priority = 50, .ttl = 1.9, .cooldown = 1.0, .variants = {V("multi2_enemy", "They took two.")}})},
      {AnnouncerEvent::multi3_enemy,
       base::make<AnnouncerEventSpec>({.priority = 54, .ttl = 2.2, .cooldown = 1.0, .variants = {V("multi3_enemy", "They took three.")}})},
      {AnnouncerEvent::multi4_enemy,
       base::make<AnnouncerEventSpec>({.priority = 58, .ttl = 2.5, .cooldown = 1.0, .variants = {V("multi4_enemy", "They took four.")}})},
      {AnnouncerEvent::streak3_you,
       base::make<AnnouncerEventSpec>({.priority = 44, .ttl = 2.0, .cooldown = 10.0, .variants = {V("streak3_you", "You're trending.")}})},
      {AnnouncerEvent::streak5_you,
       base::make<AnnouncerEventSpec>({.priority = 48, .ttl = 2.2, .cooldown = 10.0, .variants = {V("streak5_you", "You're the headline.")}})},
      {AnnouncerEvent::streak3_enemy,
       base::make<AnnouncerEventSpec>({.priority = 42, .ttl = 1.9, .cooldown = 10.0, .variants = {V("streak3_enemy", "Enemy is trending.")}})},
      {AnnouncerEvent::streak5_enemy,
       base::make<AnnouncerEventSpec>({.priority = 46, .ttl = 2.0, .cooldown = 10.0, .variants = {V("streak5_enemy", "Enemy makes headlines.")}})},
      {AnnouncerEvent::shutdown_own,
       base::make<AnnouncerEventSpec>({.priority = 55, .ttl = 2.0, .cooldown = 1.5, .variants = {V("shutdown_own", "Streak cancelled.")}})},
      {AnnouncerEvent::shutdown_enemy,
       base::make<AnnouncerEventSpec>({.priority = 53, .ttl = 2.0, .cooldown = 1.5, .variants = {V("shutdown_enemy", "Your streak is over.")}})},
      {AnnouncerEvent::node_lost_own, base::make<AnnouncerEventSpec>({.priority = 70,
                                                                      .ttl = 2.2,
                                                                      .cooldown = 1.0,
                                                                      .variants = {V("node_lost_own", "Your Node has fallen."),
                                                                                   V("node_lost_own_2", "Node lost. Replacement invoiced.", true)}})},
      {AnnouncerEvent::node_destroyed_enemy, base::make<AnnouncerEventSpec>({.priority = 70,
                                                                             .ttl = 2.2,
                                                                             .cooldown = 1.0,
                                                                             .variants = {V("node_destroyed_enemy", "Enemy Node destroyed."),
                                                                                          V("node_destroyed_enemy_2", "Enemy Node scrapped.")}})},
      {AnnouncerEvent::gate_down_own,
       base::make<AnnouncerEventSpec>({.priority = 78, .ttl = 2.5, .cooldown = 1.0, .variants = {V("gate_down_own", "Your Gate is down.")}})},
      {AnnouncerEvent::gate_down_enemy,
       base::make<AnnouncerEventSpec>({.priority = 78, .ttl = 2.5, .cooldown = 1.0, .variants = {V("gate_down_enemy", "Enemy Gate breached.")}})},
      {AnnouncerEvent::gate_restored_own,
       base::make<AnnouncerEventSpec>(
           {.priority = 72, .ttl = 2.0, .cooldown = 1.0, .variants = {V("gate_restored_own", "Your Gate is back online.")}})},
      {AnnouncerEvent::gate_restored_enemy,
       base::make<AnnouncerEventSpec>(
           {.priority = 71, .ttl = 2.0, .cooldown = 1.0, .variants = {V("gate_restored_enemy", "Enemy Gate back online.")}})},
      {AnnouncerEvent::core_exposed_own,
       base::make<AnnouncerEventSpec>({.priority = 82, .ttl = 3.0, .cooldown = 1.0, .variants = {V("core_exposed_own", "Your Core is exposed.")}})},
      {AnnouncerEvent::core_exposed_enemy,
       base::make<AnnouncerEventSpec>({.priority = 82, .ttl = 3.0, .cooldown = 1.0, .variants = {V("core_exposed_enemy", "Enemy Core is open.")}})},
      {AnnouncerEvent::core_sealed_own,
       base::make<AnnouncerEventSpec>({.priority = 76, .ttl = 2.2, .cooldown = 1.0, .variants = {V("core_sealed_own", "Your Core is protected.")}})},
      {AnnouncerEvent::core_sealed_enemy,
       base::make<AnnouncerEventSpec>(
           {.priority = 75, .ttl = 2.2, .cooldown = 1.0, .variants = {V("core_sealed_enemy", "Enemy Core sealed again.")}})},
      {AnnouncerEvent::core_under_fire_own,
       base::make<AnnouncerEventSpec>(
           {.priority = 88, .ttl = 2.0, .cooldown = 20.0, .variants = {V("core_under_fire_own", "Your Core is under fire.")}})},
      {AnnouncerEvent::core_destroyed_own,
       base::make<AnnouncerEventSpec>(
           {.priority = 95, .ttl = base::Infinity, .cooldown = 1e9, .variants = {V("core_destroyed_own", "Your Core is gone.")}})},
      {AnnouncerEvent::core_destroyed_enemy,
       base::make<AnnouncerEventSpec>(
           {.priority = 95, .ttl = base::Infinity, .cooldown = 1e9, .variants = {V("core_destroyed_enemy", "Enemy Core collapses.")}})},
      {AnnouncerEvent::lane_top,
       base::make<AnnouncerEventSpec>({.priority = 70,
                                       .ttl = 2.0,
                                       .cooldown = 0,
                                       .variants = {V("lane_top", "Top lane."), V("lane_top_2", "Top lane."), V("lane_top_3", "Top lane.")}})},
      {AnnouncerEvent::lane_bottom, base::make<AnnouncerEventSpec>({.priority = 70,
                                                                    .ttl = 2.0,
                                                                    .cooldown = 0,
                                                                    .variants = {V("lane_bottom", "Bottom lane."), V("lane_bottom_2", "Bottom lane."),
                                                                                 V("lane_bottom_3", "Bottom lane.")}})},
      {AnnouncerEvent::relay_open,
       base::make<AnnouncerEventSpec>({.priority = 64,
                                       .ttl = 2.2,
                                       .cooldown = 1e9,
                                       .variants = {V("relay_open", "Relay is live."), V("relay_open_2", "Relay open for capture.")}})},
      {AnnouncerEvent::relay_captured_own,
       base::make<AnnouncerEventSpec>({.priority = 66, .ttl = 2.2, .cooldown = 1.0, .variants = {V("relay_captured_own", "Relay secured.")}})},
      {AnnouncerEvent::relay_captured_enemy,
       base::make<AnnouncerEventSpec>(
           {.priority = 66, .ttl = 2.2, .cooldown = 1.0, .variants = {V("relay_captured_enemy", "Enemy took the Relay.")}})},
      {AnnouncerEvent::relay_contested_own, base::make<AnnouncerEventSpec>({.priority = 68,
                                                                            .ttl = 1.9,
                                                                            .cooldown = 20.0,
                                                                            .variants = {V("relay_contested_own", "Relay contested."),
                                                                                         V("relay_contested_own_2", "Your Relay is contested.")}})},
      {AnnouncerEvent::wrecker_spawned,
       base::make<AnnouncerEventSpec>({.priority = 65,
                                       .ttl = 2.4,
                                       .cooldown = 5.0,
                                       .variants = {V("wrecker_spawned", "Wrecker in the pit."), V("wrecker_spawned_2", "Wrecker returns.")}})},
      {AnnouncerEvent::wrecker_taken_own,
       base::make<AnnouncerEventSpec>({.priority = 69, .ttl = 2.5, .cooldown = 1.0, .variants = {V("wrecker_taken_own", "Wrecker joins you.")}})},
      {AnnouncerEvent::wrecker_taken_enemy,
       base::make<AnnouncerEventSpec>(
           {.priority = 69, .ttl = 2.5, .cooldown = 1.0, .variants = {V("wrecker_taken_enemy", "Enemy claims the Wrecker.")}})},
      {AnnouncerEvent::victory,
       base::make<AnnouncerEventSpec>({.priority = 100,
                                       .ttl = base::Infinity,
                                       .cooldown = 1e9,
                                       .variants = {V("victory", "Victory."), V("victory_2", "Victory. You saw it here.", true)}})},
      {AnnouncerEvent::defeat, base::make<AnnouncerEventSpec>({.priority = 100,
                                                               .ttl = base::Infinity,
                                                               .cooldown = 1e9,
                                                               .variants = {V("defeat", "Defeat."), V("defeat_2", "Defeat. That's the night.")}})},
      {AnnouncerEvent::draw,
       base::make<AnnouncerEventSpec>({.priority = 100, .ttl = base::Infinity, .cooldown = 1e9, .variants = {V("draw", "Draw. Both Cores fell.")}})},
  };
  return value;
}

void AnnouncerQueue::reset() {
  items.setLength(0);
  lastTrigger.clear();
  variantTurn.clear();
  sponsorUsed = false;
  wreckerSpawns = 0;
  busyUntil = 0;
  channelLocked = false;
  seq = 1;
}

base::Ref<AnnouncerVariant> AnnouncerQueue::pickVariant(AnnouncerEvent ev) {
  const auto spec = ANNOUNCER_EVENTS()[ev];
  if (ev == AnnouncerEvent::wrecker_spawned) {
    const auto idx = wreckerSpawns++ == 0 ? 0 : base::min(1, spec->variants.length() - 1);
    return spec->variants[idx];
  }
  const auto turn = variantTurn.get(ev).orElse(0);
  variantTurn.set(ev, turn + 1);
  const auto eligible = spec->variants.filter([&](base::Ref<AnnouncerVariant> v) { return !v->sponsor.orElse(false) || !sponsorUsed; });
  const auto pool = eligible.length() > 0 ? eligible : spec->variants;
  const auto chosen = pool[base::mod(turn, pool.length())];
  if (chosen->sponsor.orElse(false)) sponsorUsed = true;
  return chosen;
}

/**
 * Queues an announcer event with optional compound follow-up tags (lane tag, Core exposed).
 * Routine ally kills/deaths are throttled if the queue already holds a higher-priority call.
 */
bool AnnouncerQueue::enqueue(double now, AnnouncerEvent event, base::Opt<base::Ref<EnqueueOpts>> opts) {
  const auto spec = ANNOUNCER_EVENTS()[event];
  const auto last = lastTrigger.get(event);
  if (last.has() && now - *last < spec->cooldown) {
    stats->cooldown++;
    return false;
  }
  // Anti-chatter: drop routine kill_ally / death_ally if higher-priority calls are already waiting.
  if ((event == AnnouncerEvent::kill_ally || event == AnnouncerEvent::death_ally) &&
      items.some([&](base::Ref<QueuedCall> q) { return q->call->priority > spec->priority; })) {
    stats->throttled++;
    return false;
  }
  const auto v = pickVariant(event);
  const base::Array<base::Ref<AnnouncerPlayFollowups>> followups = {};
  if (opts && opts->lane.has() && opts->lane->has() && (**opts->lane == EnqueueOptsLane::top || **opts->lane == EnqueueOptsLane::bottom)) {
    const AnnouncerEvent tagEv = **opts->lane == EnqueueOptsLane::top ? AnnouncerEvent::lane_top : AnnouncerEvent::lane_bottom;
    const auto tv = pickVariant(tagEv);
    // Tight 100 ms breath keeps structure + lane call reading as one cohesive broadcast phrase.
    followups.push(base::make<AnnouncerPlayFollowups>({.event = tagEv, .file = tv->file, .text = tv->text, .delay = 0.10}));
  }
  if (opts && opts->coreFollowup.has() && opts->coreFollowup->has()) {
    const auto cv = ANNOUNCER_EVENTS()[*base::enumFrom<AnnouncerEvent>(base::str(**opts->coreFollowup))]->variants[0];
    followups.push(base::make<AnnouncerPlayFollowups>(
        {.event = *base::enumFrom<AnnouncerEvent>(base::str(**opts->coreFollowup)), .file = cv->file, .text = cv->text, .delay = 0.30}));
  }
  // Match end clears stale lower-priority chatter so Victory/Defeat sounds immediately after Core explosion.
  if (spec->priority >= 95) {
    for (double i = items.length() - 1; i >= 0; i--) {
      if (items[i]->call->priority < 95) items.splice(i, 1);
    }
  }
  items.push(base::make<QueuedCall>({
      .call = base::make<AnnouncerPlay>({.event = event, .file = v->file, .text = v->text, .priority = spec->priority, .followups = followups}),
      .enqueuedAt = now,
      .expiresAt = base::isFinite(spec->ttl) ? now + spec->ttl : base::Infinity,
      .seq = seq++,
  }));
  lastTrigger.set(event, now);
  stats->queued++;
  return true;
}

/** Drops the waiting calls the predicate names (at the match's end, everything but the end's own calls). */
void AnnouncerQueue::dropWhere(base::Fn<bool(AnnouncerEvent event)> drop) {
  for (double i = items.length() - 1; i >= 0; i--)
    if (drop(items[i]->call->event)) items.splice(i, 1);
}

/** Drops the calls that have waited past their time and returns them. */
base::Array<base::Ref<AnnouncerPlay>> AnnouncerQueue::expire(double now) {
  const base::Array<base::Ref<AnnouncerPlay>> gone = {};
  for (double i = items.length() - 1; i >= 0; i--) {
    if (items[i]->expiresAt < now) {
      gone.push(items[i]->call);
      items.splice(i, 1);
      stats->expired++;
    }
  }
  return gone;
}

/** Pops the highest-priority unexpired call when the announcer channel is free (or null). */
base::Null<base::Ref<AnnouncerPlay>> AnnouncerQueue::next(double now) {
  expire(now);
  if (channelLocked || now < busyUntil || items.length() == 0) return base::none;
  items.sort(
      [&](base::Ref<QueuedCall> a, base::Ref<QueuedCall> b) { return base::truthyOr(b->call->priority - a->call->priority, a->seq - b->seq); });
  const auto popped = *items.shift();
  if (popped->call->event == AnnouncerEvent::victory || popped->call->event == AnnouncerEvent::defeat ||
      popped->call->event == AnnouncerEvent::draw) {
    items.setLength(0);
  }
  stats->played++;
  return popped->call;
}

/** Explicitly locks or releases the active playback channel so long compound lines can never overlap. */
void AnnouncerQueue::setChannelLocked(bool locked) {
  channelLocked = locked;
}

/** Marks the announcer channel busy until `until` (seconds, including compound follow-ups + breath). */
void AnnouncerQueue::markBusy(double until) {
  busyUntil = base::max(busyUntil, until);
}

bool AnnouncerQueue::isBusy(double now) {
  return channelLocked || now < busyUntil;
}

double AnnouncerQueue::pendingCount() {
  return items.length();
}

void KillStreakTracker::reset() {
  streak.clear();
  multi.clear();
}

/**
 * Records a public kill event at match time `now` (seconds) and returns the announcer events to queue
 * (primary kill/multi/shutdown call + optional streak follow-up).
 */
base::Array<AnnouncerEvent> KillStreakTracker::onKill(double now, double killerSeat, double victimSeat, double mySeat, std::string myTeam,
                                                      base::Fn<base::Opt<std::string>(double seat)> teamOf) {
  const base::Array<AnnouncerEvent> out = {};
  const auto victimStreak = streak.get(victimSeat).orElse(0);
  streak.set(victimSeat, 0);
  const auto victimTeam = teamOf(victimSeat);
  const auto ownVictim = victimTeam.has() && *victimTeam == myTeam;
  const auto killerTeam = killerSeat >= 0 ? teamOf(killerSeat) : base::none;
  const auto ownKillTeam = killerTeam.has() && *killerTeam == myTeam;

  double multiCount = 0;
  double newStreak = 0;
  if (killerSeat >= 0 && killerTeam.has() && !killerTeam->empty() && (!victimTeam.has() || *killerTeam != *victimTeam)) {
    newStreak = (streak.get(killerSeat).orElse(0)) + 1;
    streak.set(killerSeat, newStreak);
    const auto prev = multi.get(killerSeat);
    multiCount = prev && now - prev->lastAt <= 10.0 ? prev->count + 1 : 1;
    multi.set(killerSeat, base::make<KillStreakTrackerMulti>({.count = multiCount, .lastAt = now}));
  }

  // Priority replacement: multi-takedown >= 2 or shutdown >= 3 replaces the plain kill/death line.
  if (multiCount >= 2 && killerTeam.has() && !killerTeam->empty()) {
    const auto m = base::min(4, multiCount);
    out.push(*base::enumFrom<AnnouncerEvent>(ownKillTeam ? base::cat("multi", m, "_own") : base::cat("multi", m, "_enemy")));
  } else if (victimStreak >= 3) {
    out.push(ownVictim ? AnnouncerEvent::shutdown_enemy : AnnouncerEvent::shutdown_own);
  } else if (victimSeat == mySeat) {
    out.push(AnnouncerEvent::death_you);
  } else if (ownVictim) {
    out.push(AnnouncerEvent::death_ally);
  } else if (killerSeat == mySeat) {
    out.push(AnnouncerEvent::kill_you);
  } else {
    out.push(AnnouncerEvent::kill_ally);
  }

  // Streak call follows the kill call at 3 and 5 kills without dying.
  if (newStreak == 3 || newStreak == 5) {
    if (killerSeat == mySeat)
      out.push(newStreak == 5 ? AnnouncerEvent::streak5_you : AnnouncerEvent::streak3_you);
    else if (!ownKillTeam && killerSeat >= 0)
      out.push(newStreak == 5 ? AnnouncerEvent::streak5_enemy : AnnouncerEvent::streak3_enemy);
  }
  return out;
}

}  // namespace cl::client
