// Pure camera focus rule for discontinuous own-Operative relocations (Uplink, respawn, teleports, swaps, portals,
// rewinds). Zero DOM or three.js imports so node:test verifies the threshold, speed guard, easing, and handoff back
// to the player's own camera control directly.

/** Minimum discontinuous server displacement (metres) that triggers an eased camera focus move. */
export const CAMERA_RELOCATE_THRESHOLD_M = 8;

/** Upper bound on continuous rule travel speed (m/s; above max 60 m/s leaps so delayed packets never false-trigger). */
export const CAMERA_MAX_CONTINUOUS_SPEED_MPS = 65;

/** Duration bounds (seconds) of the quick eased focus move after a discontinuous relocation. */
export const CAMERA_GLIDE_MIN_S = 0.20;
export const CAMERA_GLIDE_MAX_S = 0.34;

/** Own Operative sample from a server view. */
export interface OwnMotionSample {
  tick: number;
  x: number;
  y: number;
  alive: boolean;
}

/** Detected discontinuous relocation of the own Operative by the rules. */
export interface OwnRelocation {
  fromX: number;
  fromY: number;
  toX: number;
  toY: number;
  distance: number;
}

/**
 * Single rule for all discontinuous relocations of the own Operative: returns the relocation whenever the rules move
 * the live Operative by more than `CAMERA_RELOCATE_THRESHOLD_M` metres faster than continuous movement allows (or
 * across an offline-to-alive respawn transition).
 */
export function detectOwnRelocation(
  prev: OwnMotionSample | null,
  next: OwnMotionSample,
  tickRate: number,
): OwnRelocation | null {
  if (!prev || !next.alive) return null;
  const distance = Math.hypot(next.x - prev.x, next.y - prev.y);
  if (distance <= CAMERA_RELOCATE_THRESHOLD_M) return null;
  const rate = Math.max(1, tickRate);
  const dt = Math.max(1 / rate, (next.tick - prev.tick) / rate);
  const maxContinuous = prev.alive ? CAMERA_MAX_CONTINUOUS_SPEED_MPS * dt : 0;
  if (distance <= maxContinuous) return null;
  return { fromX: prev.x, fromY: prev.y, toX: next.x, toY: next.y, distance };
}

/** Duration in seconds for an eased camera focus move across `distance` metres. */
export function glideDurationFor(distance: number): number {
  return Math.max(CAMERA_GLIDE_MIN_S, Math.min(CAMERA_GLIDE_MAX_S, 0.18 + distance * 0.0022));
}

export interface GlideSample {
  x: number;
  y: number;
  /** True on the final frame that lands on the destination, after which player camera control resumes. */
  done: boolean;
}

/** One-shot eased focus glide from the camera's current focus to a relocation landing spot. */
export class CameraFocusGlide {
  private _active = false;
  private startX = 0;
  private startY = 0;
  private targetX = 0;
  private targetY = 0;
  private elapsed = 0;
  private duration = CAMERA_GLIDE_MIN_S;

  get active(): boolean {
    return this._active;
  }

  /** Starts an eased glide toward `(toX, toY)`, or resolves immediately if already centred there. */
  start(fromX: number, fromY: number, toX: number, toY: number): boolean {
    const dist = Math.hypot(toX - fromX, toY - fromY);
    this.startX = fromX;
    this.startY = fromY;
    this.targetX = toX;
    this.targetY = toY;
    this.elapsed = 0;
    if (dist < 0.25) {
      this._active = false;
      return false;
    }
    this.duration = glideDurationFor(dist);
    this._active = true;
    return true;
  }

  /** Cancels any glide in progress (e.g. an explicit minimap jump). */
  cancel(): void {
    this._active = false;
  }

  /**
   * Advances the glide by `dt` seconds. While `follow` is provided (locked camera or centre key held), tracks the
   * live Operative smoothly into arrival; returns null once the glide is inactive so player control resumes.
   */
  step(dt: number, follow: { x: number; y: number } | null): GlideSample | null {
    if (!this._active) return null;
    if (follow) {
      this.targetX = follow.x;
      this.targetY = follow.y;
    }
    this.elapsed += Math.max(0, dt);
    const u = Math.min(1, this.elapsed / this.duration);
    // Smoothstep avoids both a jarring initial snap and a hard stop on the arrival pad.
    const e = u * u * (3 - 2 * u);
    if (u >= 1) {
      this._active = false;
      return { x: this.targetX, y: this.targetY, done: true };
    }
    return {
      x: this.startX + (this.targetX - this.startX) * e,
      y: this.startY + (this.targetY - this.startY) * e,
      done: false,
    };
  }
}
