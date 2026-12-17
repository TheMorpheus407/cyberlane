// Which clip a Drone or neutral model plays and where in it, from its drawn ground speed and the attack and death
// events at render time. Pure, tested in test/unitAnim.test.ts. Clips and their timing come from
// art/models/units_table.json: idle, move (authored for `speed` m/s: the clip runs faster or slower
// with the unit, so planted feet stay planted), attack (the shot or strike at `hit`), death (once, held at its end).
//
// - standing / walking: `idle` below 0.3 m/s drawn speed, else `move` at speed / authored speed (0.5 to 2.6 times);
// - attack: the event is the moment the shot leaves (or the strike lands), so the clip stands at its `hit` then and
//   plays on; while the unit stands and keeps attacking, the next attack is expected one attack period later and
//   its clip starts early enough for its `hit` to meet the event (the wind-up shows). A unit that walks off does not
//   anticipate;
// - death: `death` from its start, lights off between 30 % and 80 % of it, held at its end;
// - clips blend over 0.12 s (the attack in 0.08 s).

export interface UnitClip {
  duration: number;
  loop: boolean;
  hit?: number;
}

export interface UnitClips {
  /** Ground speed the move clip was authored for (m/s). */
  speed: number;
  clips: Record<string, UnitClip>;
}

export interface UnitPose {
  /** The clip shown and its time; `from` the clip it blends out of (weight 1 - mix). */
  clip: string;
  time: number;
  from: string | null;
  fromTime: number;
  /** Weight of `clip` (1 = only `clip`). */
  mix: number;
  ledPower: number;
}

const MOVE_ABOVE = 0.3;
const BLEND = 0.12;
const ATTACK_BLEND = 0.08;

function smoothstep(x: number, a: number, b: number): number {
  const t = Math.max(0, Math.min(1, (x - a) / (b - a)));
  return t * t * (3 - 2 * t);
}

export class UnitAnimator {
  private readonly spec: UnitClips;
  private base: "idle" | "move" = "idle";
  private movePhase = 0;
  private idleStart: number;
  private attackStart: number | null = null;
  private expectedStart: number | null = null;
  private deathAt: number | null = null;
  private lastNow: number;
  private lastSpeed = 0;
  /** The clip shown last frame and when the current one took over (for the blend). */
  private shown = "idle";
  private shownTime = 0;
  private prev: string | null = null;
  private prevTime = 0;
  private switchAt = -Infinity;

  /** `phase` (seconds) offsets the idle loop, so that a wave does not breathe in step. */
  constructor(spec: UnitClips, now: number, phase = 0) {
    this.spec = spec;
    this.idleStart = now - phase;
    this.movePhase = phase;
    this.lastNow = now;
  }

  private dur(name: string): number {
    return this.spec.clips[name]?.duration ?? 0;
  }

  has(name: string): boolean {
    return name in this.spec.clips;
  }

  /** The shot leaves (or the strike lands) now; `period`: seconds between two attacks of this unit (0: unknown). */
  attack(now: number, period: number): void {
    if (this.deathAt !== null || !this.has("attack")) return;
    const hit = this.spec.clips.attack.hit ?? 0;
    const anticipated = this.attackStart !== null && Math.abs(this.attackStart + hit - now) < 0.12;
    if (!anticipated) this.attackStart = now - hit;
    this.expectedStart = period > 0 ? now + period - hit : null;
  }

  private slamHoldUntil = -Infinity;
  private slamPhase: "none" | "windup" | "approach" = "none";
  private slamTime = 0;
  private slamTargetAt = -Infinity;
  private slamExpectedNext: number | null = null;
  private approachFromTime = 0;
  private approachSpan = 0;

  prepareSlam(now: number, leadSeconds = 0.25): void {
    if (this.deathAt !== null || !this.has("attack") || this.slamPhase !== "none") return;
    // Cross-fade explicitly when restarting the attack clip out of a previous swing's recovery.
    if (this.shown === "attack") {
      this.prev = this.shown;
      this.prevTime = this.shownTime;
      this.switchAt = now;
    }
    const hit = this.spec.clips.attack?.hit ?? 0;
    const lead = Math.max(0.14, leadSeconds);
    this.slamPhase = "windup";
    this.slamTime = Math.max(0.14, Math.min(0.48, hit - lead * 1.35));
    this.slamTargetAt = now + lead;
    this.attackStart = now;
    this.expectedStart = null;
    this.slamHoldUntil = now + 0.55;
  }

  approachSlam(now: number, remaining: number): void {
    // Pace linearly from the current wind-up pose to the confirmed contact frame so the clip's own easing drives the arc.
    if (remaining <= 0 || remaining > 0.30 || this.deathAt !== null || !this.has("attack")) return;
    if (this.slamPhase === "none") this.prepareSlam(now, remaining);
    const hit = this.spec.clips.attack?.hit ?? 0;
    if (this.slamPhase !== "approach") {
      this.slamPhase = "approach";
      this.approachFromTime = Math.min(this.slamTime, Math.max(0, hit - 0.01));
      this.approachSpan = Math.max(remaining, 1 / 60);
      this.slamHoldUntil = -Infinity;
    }
    const p = Math.max(0, Math.min(1, 1 - remaining / this.approachSpan));
    const target = this.approachFromTime + (hit - this.approachFromTime) * p;
    this.slamTime = Math.max(this.slamTime, Math.min(hit - 1e-4, target));
    this.slamTargetAt = now + remaining;
  }

  landSlam(now: number, period = 0): void {
    const hit = this.spec.clips.attack?.hit ?? 0;
    this.slamPhase = "none";
    this.slamTime = hit;
    this.attackStart = now - hit;
    this.slamHoldUntil = -Infinity;
    this.slamExpectedNext = period > 0 ? now + period : null;
  }

  death(now: number): void {
    if (this.deathAt === null) this.deathAt = now;
  }

  get dead(): boolean {
    return this.deathAt !== null;
  }

  /** Seconds the death clip takes (0 without one). */
  get deathSeconds(): number {
    return this.dur("death");
  }

  update(now: number, speed: number): UnitPose {
    const dt = Math.max(0, Math.min(0.1, now - this.lastNow));
    this.lastNow = now;
    this.lastSpeed = speed;
    let want: string;
    let time: number;
    let led = 1;
    if (this.deathAt !== null && this.has("death")) {
      want = "death";
      const t = now - this.deathAt;
      const d = this.dur("death");
      time = Math.min(t, d - 1e-4);
      led = 1 - smoothstep(t, d * 0.3, d * 0.8);
    } else {
      const moving = speed > MOVE_ABOVE && this.has("move");
      this.base = moving ? "move" : "idle";
      if (moving) {
        const scale = Math.max(0.5, Math.min(2.6, speed / Math.max(0.1, this.spec.speed)));
        this.movePhase += dt * scale;
        this.expectedStart = null;
        this.slamExpectedNext = null;
      }
      // Anticipate the next slam while standing so repeated swings wind up continuously out of recovery.
      if (this.slamExpectedNext !== null) {
        if (now > this.slamExpectedNext + 0.35) this.slamExpectedNext = null;
        else if (this.slamPhase === "none" && !moving && now >= this.slamExpectedNext - 0.55) {
          this.prepareSlam(now, this.slamExpectedNext - now);
        }
      }
      // Anticipate the next attack only while standing.
      // The next attack's wind-up replaces the end of the last one.
      if (this.expectedStart !== null && !moving && now >= this.expectedStart && now < this.expectedStart + 0.4 && (this.attackStart === null || this.attackStart < this.expectedStart)) {
        this.attackStart = this.expectedStart;
      }
      if (this.expectedStart !== null && now > this.expectedStart + 0.4) this.expectedStart = null;
      const ad = this.dur("attack");
      if (this.slamPhase === "none" && this.attackStart !== null && now - this.attackStart >= ad) this.attackStart = null;
      if ((this.slamPhase === "windup" && now >= this.slamHoldUntil) || (this.slamPhase === "approach" && now > this.slamTargetAt + 0.25)) {
        this.slamPhase = "none";
        this.attackStart = null;
      }
      if (this.slamPhase !== "none") {
        want = "attack";
        const hit = this.spec.clips.attack.hit ?? 0;
        if (this.slamPhase === "windup") {
          const cap = Math.max(0, hit - 0.09);
          const rem = Math.max(dt, this.slamTargetAt - now + dt);
          const rate = Math.max(0.6, Math.min(3.5, (hit - this.slamTime) / rem));
          this.slamTime = Math.min(cap, this.slamTime + dt * rate);
        }
        time = this.slamTime;
      } else if (this.attackStart !== null && now >= this.attackStart) {
        want = "attack";
        time = now - this.attackStart;
      } else if (this.base === "move") {
        want = "move";
        const d = this.dur("move");
        time = d > 0 ? this.movePhase % d : 0;
      } else {
        want = "idle";
        const d = this.dur("idle");
        time = d > 0 ? (now - this.idleStart) % d : 0;
      }
    }
    const restarted = this.slamPhase === "none" && want === this.shown && want === "attack" && Math.abs(time - this.shownTime) > Math.max(0.14, dt * 3);
    if (want !== this.shown || restarted) {
      this.prev = this.shown;
      this.prevTime = this.shownTime;
      this.switchAt = now;
      this.shown = want;
    }
    this.shownTime = time;
    const blend = want === "attack" ? ATTACK_BLEND : want === "death" ? 0.1 : BLEND;
    const mix = this.prev === null ? 1 : Math.min(1, (now - this.switchAt) / blend);
    if (mix >= 1) this.prev = null;
    // The clip blended out holds the time it had when it was left.
    return { clip: want, time, from: this.prev, fromTime: this.prevTime, mix, ledPower: led };
  }

  /** Drawn speed of the last update (debugging). */
  get speed(): number {
    return this.lastSpeed;
  }
}
