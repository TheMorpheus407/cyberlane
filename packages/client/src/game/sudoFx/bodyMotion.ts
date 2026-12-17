// Body motion driven from the effect layer: short pushes on a unit's drawn body (a slide, a lift, a tilt) that
// read as lunge, recoil and hop on top of whatever animation clip the figure plays. Nothing here touches the
// simulation: the unit's position stays the server's; only the drawn body leaves it for a fraction of a second
// and comes back exactly. Pure logic (no three.js), tested in `packages/client/test/sudoFx.test.ts`.

export interface BodyPush {
  /** Direction on the ground the body slides and tilts toward (need not be normalised). */
  dirX: number;
  dirZ: number;
  /** Slide at the peak, metres. */
  slide?: number;
  /** Lift off the ground at the peak, metres. */
  lift?: number;
  /** Tilt of the body's top toward the direction at the peak, radians. */
  tilt?: number;
  /** Whole length, seconds. */
  life: number;
  /** Share of the life after which the peak is reached; the rest eases back. */
  attack?: number;
}

/** Where a body is drawn relative to its unit: slide on the ground, lift, and tilt (top moves toward +x / +z). */
export interface BodyOffset {
  x: number;
  z: number;
  lift: number;
  tiltX: number;
  tiltZ: number;
}

interface ActivePush {
  unitId: number;
  born: number;
  life: number;
  attack: number;
  dirX: number;
  dirZ: number;
  slide: number;
  lift: number;
  tilt: number;
}

const MAX_PUSHES = 32;
/** No single body is drawn further than this from its unit, however many pushes overlap. */
export const MAX_BODY_SLIDE = 0.6;
export const MAX_BODY_TILT = 0.5;

/** 0 at the start, 1 at the peak, back to 0 at the end; fast out, slow back. */
export function pushEnvelope(age: number, life: number, attack: number): number {
  if (age <= 0 || age >= life) return 0;
  const t = age / life;
  if (t < attack) {
    const u = t / attack;
    return 1 - (1 - u) * (1 - u);
  }
  const u = (t - attack) / (1 - attack);
  return (1 - u) * (1 - u) * (1 - u);
}

/**
 * A push that starts now and is furthest out `lead` seconds from now (the server's release or hit), then takes
 * `back` seconds to return: the body arrives with the hit instead of following it.
 */
export function pushPeakingIn(lead: number, back: number, push: Omit<BodyPush, "life" | "attack">): BodyPush {
  const rise = Math.max(0.02, lead);
  return { ...push, life: rise + back, attack: rise / (rise + back) };
}

export class BodyMotion {
  private readonly pushes: ActivePush[] = Array.from({ length: MAX_PUSHES }, () => ({ unitId: -1, born: 0, life: 0, attack: 0.25, dirX: 0, dirZ: 1, slide: 0, lift: 0, tilt: 0 }));
  private cursor = 0;

  /** Starts a push on a unit's body at `at` (may lie a little in the future, for a cast's release). */
  push(unitId: number, at: number, p: BodyPush): void {
    const len = Math.hypot(p.dirX, p.dirZ);
    const slot = this.pushes[this.cursor++ % MAX_PUSHES];
    slot.unitId = unitId;
    slot.born = at;
    slot.life = Math.max(0.03, p.life);
    slot.attack = Math.min(0.9, Math.max(0.05, p.attack ?? 0.25));
    slot.dirX = len > 1e-6 ? p.dirX / len : 0;
    slot.dirZ = len > 1e-6 ? p.dirZ / len : 0;
    slot.slide = p.slide ?? 0;
    slot.lift = p.lift ?? 0;
    slot.tilt = p.tilt ?? 0;
  }

  /** Fills `out` with the unit's body offset at `now`; false (and zeros) when nothing moves it. */
  sample(unitId: number, now: number, out: BodyOffset): boolean {
    out.x = out.z = out.lift = out.tiltX = out.tiltZ = 0;
    let moving = false;
    for (const p of this.pushes) {
      if (p.unitId !== unitId) continue;
      const k = pushEnvelope(now - p.born, p.life, p.attack);
      if (k <= 0) continue;
      moving = true;
      out.x += p.dirX * p.slide * k;
      out.z += p.dirZ * p.slide * k;
      out.lift += p.lift * k;
      out.tiltX += p.dirX * p.tilt * k;
      out.tiltZ += p.dirZ * p.tilt * k;
    }
    if (!moving) return false;
    const slide = Math.hypot(out.x, out.z);
    if (slide > MAX_BODY_SLIDE) {
      out.x *= MAX_BODY_SLIDE / slide;
      out.z *= MAX_BODY_SLIDE / slide;
    }
    const tilt = Math.hypot(out.tiltX, out.tiltZ);
    if (tilt > MAX_BODY_TILT) {
      out.tiltX *= MAX_BODY_TILT / tilt;
      out.tiltZ *= MAX_BODY_TILT / tilt;
    }
    out.lift = Math.max(0, out.lift);
    return true;
  }

  clear(): void {
    for (const p of this.pushes) p.unitId = -1;
  }
}
