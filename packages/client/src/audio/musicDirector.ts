// Adaptive match music state machine: safe-base sanctuary -> calm lane groove -> objective tension -> Core climax (pure).

export type MatchMusicIntensity = "base" | "calm" | "objective" | "core";

export interface MusicSignals {
  /** Any Core is currently vulnerable/exposed or own Core took damage recently. */
  coreExposed: boolean;
  /** Relay is being actively captured/contested, Wrecker is up or being fought, or a Wrecker mech is marching. */
  objectiveActive: boolean;
  /** High-density operative teamfight happening near the camera (3+ operatives trading damage). */
  heavyFight: boolean;
  /** Local player is alive inside safe home base (own Core unexposed): immediately yields to calm base bed. */
  inSafeBase?: boolean;
  /** Local player is dead: immediately pulls back combat percussion instead of pounding through death screen. */
  dead?: boolean;
}

/** Match loop bar length (dark cyberpunk score is strictly 120.00 BPM -> 2.000 s per bar). */
export const MATCH_BAR_SECONDS = 2.0;
/** Hold elevated states for 10 s after the trigger ends so music never ping-pongs. */
export const EXIT_HOLD_SECONDS = 10.0;

export class MusicDirector {
  private current: MatchMusicIntensity = "calm";
  private lastCoreAt = -1e9;
  private lastObjectiveAt = -1e9;
  readonly history: { state: MatchMusicIntensity; at: number }[] = [];

  get state(): MatchMusicIntensity {
    return this.current;
  }

  reset(): void {
    this.current = "calm";
    this.lastCoreAt = -1e9;
    this.lastObjectiveAt = -1e9;
    this.history.length = 0;
  }

  /** Immediately switches to the calm safe-base bed and clears lane combat hold timers (e.g. on respawn or safe Uplink). */
  resetToBase(now?: number): void {
    this.lastObjectiveAt = -1e9;
    if (this.current !== "base") {
      this.current = "base";
      if (now !== undefined) {
        this.history.push({ state: "base", at: Math.round(now * 100) / 100 });
        if (this.history.length > 40) this.history.shift();
      }
    }
  }

  /** Evaluates the desired match intensity at time `now` (seconds); returns new state if changed, else null. */
  update(now: number, sig: MusicSignals): MatchMusicIntensity | null {
    if (sig.coreExposed) this.lastCoreAt = now;
    if (!sig.inSafeBase && !sig.dead && (sig.objectiveActive || sig.heavyFight)) {
      this.lastObjectiveAt = now;
    }

    let want: MatchMusicIntensity = "calm";
    if (sig.inSafeBase || sig.dead) {
      // Safe-base sanctuary relief and death pullback hold even while a Core is exposed; leaving base ramps straight back to core.
      this.lastObjectiveAt = -1e9;
      want = "base";
    } else if (sig.coreExposed || now - this.lastCoreAt < EXIT_HOLD_SECONDS) {
      want = "core";
    } else if (sig.objectiveActive || sig.heavyFight || now - this.lastObjectiveAt < EXIT_HOLD_SECONDS) {
      want = "objective";
    }
    if (want === this.current) return null;
    this.current = want;
    this.history.push({ state: want, at: Math.round(now * 100) / 100 });
    if (this.history.length > 40) this.history.shift();
    return want;
  }
}

/** Next bar boundary at or slightly after `now` given the synchronized stem start time `origin`. */
export function nextBarTime(now: number, origin: number, barSec = MATCH_BAR_SECONDS): number {
  if (now <= origin) return origin;
  const bars = Math.ceil((now - origin + 0.04) / barSec);
  return origin + bars * barSec;
}
