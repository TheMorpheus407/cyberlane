// MERIDIAN match announcer rules, priority queue, expiry, compound tags, sponsor cap and match-event tracker (pure).

export type AnnouncerEvent =
  | "match_start"
  | "first_wave"
  | "kill_you"
  | "kill_ally"
  | "death_ally"
  | "death_you"
  | "multi2_own"
  | "multi3_own"
  | "multi4_own"
  | "multi2_enemy"
  | "multi3_enemy"
  | "multi4_enemy"
  | "streak3_you"
  | "streak5_you"
  | "streak3_enemy"
  | "streak5_enemy"
  | "shutdown_own"
  | "shutdown_enemy"
  | "node_lost_own"
  | "node_destroyed_enemy"
  | "gate_down_own"
  | "gate_down_enemy"
  | "gate_restored_own"
  | "gate_restored_enemy"
  | "core_exposed_own"
  | "core_exposed_enemy"
  | "core_sealed_own"
  | "core_sealed_enemy"
  | "core_under_fire_own"
  | "core_destroyed_own"
  | "core_destroyed_enemy"
  | "lane_top"
  | "lane_bottom"
  | "relay_open"
  | "relay_captured_own"
  | "relay_captured_enemy"
  | "relay_contested_own"
  | "wrecker_spawned"
  | "wrecker_taken_own"
  | "wrecker_taken_enemy"
  | "victory"
  | "defeat"
  | "draw";

export interface AnnouncerVariant {
  /** Base filename without extension in art/audio/announcer/<voice>/ */
  file: string;
  text: string;
  sponsor?: boolean;
}

export interface AnnouncerEventSpec {
  priority: number;
  /** Maximum seconds a queued item may wait before dropping (Infinity for match end / Core destroyed). */
  ttl: number;
  /** Minimum cooldown between triggers of this event, seconds. */
  cooldown: number;
  variants: readonly AnnouncerVariant[];
}

const V = (file: string, text: string, sponsor = false): AnnouncerVariant => (sponsor ? { file, text, sponsor } : { file, text });

/** Full catalog matching docs/audio/announcer-lines.md (53 lines across 43 events). */
export const ANNOUNCER_EVENTS: Record<AnnouncerEvent, AnnouncerEventSpec> = {
  match_start: { priority: 20, ttl: 4.0, cooldown: 1e9, variants: [V("match_start", "Live from the district."), V("match_start_2", "District sealed. We're live."), V("match_start_3", "One district. One night.", true)] },
  first_wave: { priority: 22, ttl: 6.0, cooldown: 1e9, variants: [V("first_wave", "Drones deployed."), V("first_wave_2", "First wave deployed.")] },
  kill_you: { priority: 36, ttl: 1.8, cooldown: 1.5, variants: [V("kill_you", "Takedown.")] },
  kill_ally: { priority: 25, ttl: 1.5, cooldown: 4.5, variants: [V("kill_ally", "Enemy down.")] },
  death_ally: { priority: 24, ttl: 1.5, cooldown: 4.5, variants: [V("death_ally", "Teammate lost.")] },
  death_you: { priority: 38, ttl: 1.9, cooldown: 2.0, variants: [V("death_you", "You're out.")] },
  multi2_own: { priority: 52, ttl: 1.9, cooldown: 1.0, variants: [V("multi2_own", "Double takedown.")] },
  multi3_own: { priority: 56, ttl: 2.2, cooldown: 1.0, variants: [V("multi3_own", "Triple takedown.")] },
  multi4_own: { priority: 60, ttl: 2.5, cooldown: 1.0, variants: [V("multi4_own", "Four takedowns.")] },
  multi2_enemy: { priority: 50, ttl: 1.9, cooldown: 1.0, variants: [V("multi2_enemy", "They took two.")] },
  multi3_enemy: { priority: 54, ttl: 2.2, cooldown: 1.0, variants: [V("multi3_enemy", "They took three.")] },
  multi4_enemy: { priority: 58, ttl: 2.5, cooldown: 1.0, variants: [V("multi4_enemy", "They took four.")] },
  streak3_you: { priority: 44, ttl: 2.0, cooldown: 10.0, variants: [V("streak3_you", "You're trending.")] },
  streak5_you: { priority: 48, ttl: 2.2, cooldown: 10.0, variants: [V("streak5_you", "You're the headline.")] },
  streak3_enemy: { priority: 42, ttl: 1.9, cooldown: 10.0, variants: [V("streak3_enemy", "Enemy is trending.")] },
  streak5_enemy: { priority: 46, ttl: 2.0, cooldown: 10.0, variants: [V("streak5_enemy", "Enemy makes headlines.")] },
  shutdown_own: { priority: 55, ttl: 2.0, cooldown: 1.5, variants: [V("shutdown_own", "Streak cancelled.")] },
  shutdown_enemy: { priority: 53, ttl: 2.0, cooldown: 1.5, variants: [V("shutdown_enemy", "Your streak is over.")] },
  node_lost_own: { priority: 70, ttl: 2.2, cooldown: 1.0, variants: [V("node_lost_own", "Your Node has fallen."), V("node_lost_own_2", "Node lost. Replacement invoiced.", true)] },
  node_destroyed_enemy: { priority: 70, ttl: 2.2, cooldown: 1.0, variants: [V("node_destroyed_enemy", "Enemy Node destroyed."), V("node_destroyed_enemy_2", "Enemy Node scrapped.")] },
  gate_down_own: { priority: 78, ttl: 2.5, cooldown: 1.0, variants: [V("gate_down_own", "Your Gate is down.")] },
  gate_down_enemy: { priority: 78, ttl: 2.5, cooldown: 1.0, variants: [V("gate_down_enemy", "Enemy Gate breached.")] },
  gate_restored_own: { priority: 72, ttl: 2.0, cooldown: 1.0, variants: [V("gate_restored_own", "Your Gate is back online.")] },
  gate_restored_enemy: { priority: 71, ttl: 2.0, cooldown: 1.0, variants: [V("gate_restored_enemy", "Enemy Gate back online.")] },
  core_exposed_own: { priority: 82, ttl: 3.0, cooldown: 1.0, variants: [V("core_exposed_own", "Your Core is exposed.")] },
  core_exposed_enemy: { priority: 82, ttl: 3.0, cooldown: 1.0, variants: [V("core_exposed_enemy", "Enemy Core is open.")] },
  core_sealed_own: { priority: 76, ttl: 2.2, cooldown: 1.0, variants: [V("core_sealed_own", "Your Core is protected.")] },
  core_sealed_enemy: { priority: 75, ttl: 2.2, cooldown: 1.0, variants: [V("core_sealed_enemy", "Enemy Core sealed again.")] },
  core_under_fire_own: { priority: 88, ttl: 2.0, cooldown: 20.0, variants: [V("core_under_fire_own", "Your Core is under fire.")] },
  core_destroyed_own: { priority: 95, ttl: Infinity, cooldown: 1e9, variants: [V("core_destroyed_own", "Your Core is gone.")] },
  core_destroyed_enemy: { priority: 95, ttl: Infinity, cooldown: 1e9, variants: [V("core_destroyed_enemy", "Enemy Core collapses.")] },
  lane_top: { priority: 70, ttl: 2.0, cooldown: 0, variants: [V("lane_top", "Top lane."), V("lane_top_2", "Top lane."), V("lane_top_3", "Top lane.")] },
  lane_bottom: { priority: 70, ttl: 2.0, cooldown: 0, variants: [V("lane_bottom", "Bottom lane."), V("lane_bottom_2", "Bottom lane."), V("lane_bottom_3", "Bottom lane.")] },
  relay_open: { priority: 64, ttl: 2.2, cooldown: 1e9, variants: [V("relay_open", "Relay is live."), V("relay_open_2", "Relay open for capture.")] },
  relay_captured_own: { priority: 66, ttl: 2.2, cooldown: 1.0, variants: [V("relay_captured_own", "Relay secured.")] },
  relay_captured_enemy: { priority: 66, ttl: 2.2, cooldown: 1.0, variants: [V("relay_captured_enemy", "Enemy took the Relay.")] },
  relay_contested_own: { priority: 68, ttl: 1.9, cooldown: 20.0, variants: [V("relay_contested_own", "Relay contested."), V("relay_contested_own_2", "Your Relay is contested.")] },
  wrecker_spawned: { priority: 65, ttl: 2.4, cooldown: 5.0, variants: [V("wrecker_spawned", "Wrecker in the pit."), V("wrecker_spawned_2", "Wrecker returns.")] },
  wrecker_taken_own: { priority: 69, ttl: 2.5, cooldown: 1.0, variants: [V("wrecker_taken_own", "Wrecker joins you.")] },
  wrecker_taken_enemy: { priority: 69, ttl: 2.5, cooldown: 1.0, variants: [V("wrecker_taken_enemy", "Enemy claims the Wrecker.")] },
  victory: { priority: 100, ttl: Infinity, cooldown: 1e9, variants: [V("victory", "Victory."), V("victory_2", "Victory. You saw it here.", true)] },
  defeat: { priority: 100, ttl: Infinity, cooldown: 1e9, variants: [V("defeat", "Defeat."), V("defeat_2", "Defeat. That's the night.")] },
  draw: { priority: 100, ttl: Infinity, cooldown: 1e9, variants: [V("draw", "Draw. Both Cores fell.")] },
};

export interface AnnouncerPlay {
  event: AnnouncerEvent;
  file: string;
  text: string;
  priority: number;
  /** Optional compound follow-ups (e.g. lane tag after 0.25 s, Core exposed after 0.30 s). */
  followups: { event: AnnouncerEvent; file: string; text: string; delay: number }[];
}

interface QueuedCall {
  call: AnnouncerPlay;
  enqueuedAt: number;
  expiresAt: number;
  seq: number;
}

export class AnnouncerQueue {
  private readonly items: QueuedCall[] = [];
  private readonly lastTrigger = new Map<AnnouncerEvent, number>();
  private readonly variantTurn = new Map<AnnouncerEvent, number>();
  private sponsorUsed = false;
  private wreckerSpawns = 0;
  private busyUntil = 0;
  private channelLocked = false;
  private seq = 1;
  readonly stats = { queued: 0, played: 0, expired: 0, cooldown: 0, throttled: 0 };

  reset(): void {
    this.items.length = 0;
    this.lastTrigger.clear();
    this.variantTurn.clear();
    this.sponsorUsed = false;
    this.wreckerSpawns = 0;
    this.busyUntil = 0;
    this.channelLocked = false;
    this.seq = 1;
  }

  private pickVariant(ev: AnnouncerEvent): AnnouncerVariant {
    const spec = ANNOUNCER_EVENTS[ev];
    if (ev === "wrecker_spawned") {
      const idx = this.wreckerSpawns++ === 0 ? 0 : Math.min(1, spec.variants.length - 1);
      return spec.variants[idx];
    }
    const turn = this.variantTurn.get(ev) ?? 0;
    this.variantTurn.set(ev, turn + 1);
    const eligible = spec.variants.filter((v) => !v.sponsor || !this.sponsorUsed);
    const pool = eligible.length > 0 ? eligible : spec.variants;
    const chosen = pool[turn % pool.length];
    if (chosen.sponsor) this.sponsorUsed = true;
    return chosen;
  }

  /**
   * Queues an announcer event with optional compound follow-up tags (lane tag, Core exposed).
   * Routine ally kills/deaths are throttled if the queue already holds a higher-priority call.
   */
  enqueue(
    now: number,
    event: AnnouncerEvent,
    opts?: { lane?: "top" | "bottom" | null; coreFollowup?: "core_exposed_own" | "core_exposed_enemy" | null },
  ): boolean {
    const spec = ANNOUNCER_EVENTS[event];
    const last = this.lastTrigger.get(event);
    if (last !== undefined && now - last < spec.cooldown) {
      this.stats.cooldown++;
      return false;
    }
    // Anti-chatter: drop routine kill_ally / death_ally if higher-priority calls are already waiting.
    if ((event === "kill_ally" || event === "death_ally") && this.items.some((q) => q.call.priority > spec.priority)) {
      this.stats.throttled++;
      return false;
    }
    const v = this.pickVariant(event);
    const followups: AnnouncerPlay["followups"] = [];
    if (opts?.lane === "top" || opts?.lane === "bottom") {
      const tagEv: AnnouncerEvent = opts.lane === "top" ? "lane_top" : "lane_bottom";
      const tv = this.pickVariant(tagEv);
      // Tight 100 ms breath keeps structure + lane call reading as one cohesive broadcast phrase.
      followups.push({ event: tagEv, file: tv.file, text: tv.text, delay: 0.10 });
    }
    if (opts?.coreFollowup) {
      const cv = ANNOUNCER_EVENTS[opts.coreFollowup].variants[0];
      followups.push({ event: opts.coreFollowup, file: cv.file, text: cv.text, delay: 0.30 });
    }
    // Match end clears stale lower-priority chatter so Victory/Defeat sounds immediately after Core explosion.
    if (spec.priority >= 95) {
      for (let i = this.items.length - 1; i >= 0; i--) {
        if (this.items[i].call.priority < 95) this.items.splice(i, 1);
      }
    }
    this.items.push({
      call: { event, file: v.file, text: v.text, priority: spec.priority, followups },
      enqueuedAt: now,
      expiresAt: Number.isFinite(spec.ttl) ? now + spec.ttl : Infinity,
      seq: this.seq++,
    });
    this.lastTrigger.set(event, now);
    this.stats.queued++;
    return true;
  }

  /** Drops the waiting calls the predicate names (at the match's end, everything but the end's own calls). */
  dropWhere(drop: (event: AnnouncerEvent) => boolean): void {
    for (let i = this.items.length - 1; i >= 0; i--) if (drop(this.items[i].call.event)) this.items.splice(i, 1);
  }

  /** Drops the calls that have waited past their time and returns them. */
  expire(now: number): AnnouncerPlay[] {
    const gone: AnnouncerPlay[] = [];
    for (let i = this.items.length - 1; i >= 0; i--) {
      if (this.items[i].expiresAt < now) {
        gone.push(this.items[i].call);
        this.items.splice(i, 1);
        this.stats.expired++;
      }
    }
    return gone;
  }

  /** Pops the highest-priority unexpired call when the announcer channel is free (or null). */
  next(now: number): AnnouncerPlay | null {
    this.expire(now);
    if (this.channelLocked || now < this.busyUntil || this.items.length === 0) return null;
    this.items.sort((a, b) => b.call.priority - a.call.priority || a.seq - b.seq);
    const popped = this.items.shift()!;
    if (popped.call.event === "victory" || popped.call.event === "defeat" || popped.call.event === "draw") {
      this.items.length = 0;
    }
    this.stats.played++;
    return popped.call;
  }

  /** Explicitly locks or releases the active playback channel so long compound lines can never overlap. */
  setChannelLocked(locked: boolean): void {
    this.channelLocked = locked;
  }

  /** Marks the announcer channel busy until `until` (seconds, including compound follow-ups + breath). */
  markBusy(until: number): void {
    this.busyUntil = Math.max(this.busyUntil, until);
  }

  isBusy(now: number): boolean {
    return this.channelLocked || now < this.busyUntil;
  }

  pendingCount(): number {
    return this.items.length;
  }
}

/** Tracks per-seat kill streaks and 10 s multi-takedown windows from public kill events (pure). */
export class KillStreakTracker {
  private readonly streak = new Map<number, number>();
  private readonly multi = new Map<number, { count: number; lastAt: number }>();

  reset(): void {
    this.streak.clear();
    this.multi.clear();
  }

  /**
   * Records a public kill event at match time `now` (seconds) and returns the announcer events to queue
   * (primary kill/multi/shutdown call + optional streak follow-up).
   */
  onKill(
    now: number,
    killerSeat: number,
    victimSeat: number,
    mySeat: number,
    myTeam: string,
    teamOf: (seat: number) => string | undefined,
  ): AnnouncerEvent[] {
    const out: AnnouncerEvent[] = [];
    const victimStreak = this.streak.get(victimSeat) ?? 0;
    this.streak.set(victimSeat, 0);
    const victimTeam = teamOf(victimSeat);
    const ownVictim = victimTeam === myTeam;
    const killerTeam = killerSeat >= 0 ? teamOf(killerSeat) : undefined;
    const ownKillTeam = killerTeam === myTeam;

    let multiCount = 0;
    let newStreak = 0;
    if (killerSeat >= 0 && killerTeam && killerTeam !== victimTeam) {
      newStreak = (this.streak.get(killerSeat) ?? 0) + 1;
      this.streak.set(killerSeat, newStreak);
      const prev = this.multi.get(killerSeat);
      multiCount = prev && now - prev.lastAt <= 10.0 ? prev.count + 1 : 1;
      this.multi.set(killerSeat, { count: multiCount, lastAt: now });
    }

    // Priority replacement: multi-takedown >= 2 or shutdown >= 3 replaces the plain kill/death line.
    if (multiCount >= 2 && killerTeam) {
      const m = Math.min(4, multiCount);
      out.push((ownKillTeam ? `multi${m}_own` : `multi${m}_enemy`) as AnnouncerEvent);
    } else if (victimStreak >= 3) {
      out.push(ownVictim ? "shutdown_enemy" : "shutdown_own");
    } else if (victimSeat === mySeat) {
      out.push("death_you");
    } else if (ownVictim) {
      out.push("death_ally");
    } else if (killerSeat === mySeat) {
      out.push("kill_you");
    } else {
      out.push("kill_ally");
    }

    // Streak call follows the kill call at 3 and 5 kills without dying.
    if (newStreak === 3 || newStreak === 5) {
      if (killerSeat === mySeat) out.push(newStreak === 5 ? "streak5_you" : "streak3_you");
      else if (!ownKillTeam && killerSeat >= 0) out.push(newStreak === 5 ? "streak5_enemy" : "streak3_enemy");
    }
    return out;
  }
}
