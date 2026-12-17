// What a recorded run says about stride and ground speed (pure arithmetic, used by captureRunStride.ts).

export interface StrideFrame {
  /** Milliseconds. */
  t: number;
  /** The unit's drawn ground position. */
  x: number;
  y: number;
  /** The ball of each foot in world space (x, height, z). */
  left: [number, number, number];
  right: [number, number, number];
  sx: number;
  sy: number;
}

export interface Stride {
  /** Ground speed the unit was drawn at on the straight stretches, metres per second. */
  measuredSpeed: number;
  /** How far a foot moved over the ground while it carried weight: the worst contact and the mean, centimetres. */
  slideCmMax: number;
  slideCmMean: number;
  /** Distance between one footfall and the next (the other foot's), metres. */
  stepM: number;
  stepsPerMinute: number;
  contacts: number;
  straightFrames: number;
}

interface Contact {
  start: number;
  x: number;
  z: number;
  slide: number;
}

/** A foot counts as carrying weight while its ball is within this height of the lowest it reaches. */
const GROUND_BAND_M = 0.01;
/** Frames whose drawn speed is within this share of the speed under test are the straight stretches. */
const SPEED_TOLERANCE = 0.15;

function straight(frames: StrideFrame[], speed: number): boolean[] {
  return frames.map((_, i) => {
    const a = frames[Math.max(0, i - 3)];
    const b = frames[Math.min(frames.length - 1, i + 3)];
    const dt = (b.t - a.t) / 1000;
    if (dt <= 0) return false;
    return Math.abs(Math.hypot(b.x - a.x, b.y - a.y) / dt - speed) < speed * SPEED_TOLERANCE;
  });
}

function contactsOf(frames: StrideFrame[], ok: boolean[], foot: "left" | "right"): Contact[] {
  const heights = frames.filter((_, i) => ok[i]).map((f) => f[foot][1]);
  if (heights.length === 0) return [];
  const ground = Math.min(...heights);
  const out: Contact[] = [];
  let run: StrideFrame[] = [];
  const close = (): void => {
    // The first and the last frame of a contact are the foot arriving and leaving: only the frames between them
    // are a foot that stands, so a contact needs at least four frames to say anything.
    if (run.length >= 4) {
      const first = run[1][foot];
      const slide = Math.max(...run.slice(1, -1).map((f) => Math.hypot(f[foot][0] - first[0], f[foot][2] - first[2])));
      out.push({ start: run[0].t, x: first[0], z: first[2], slide });
    }
    run = [];
  };
  frames.forEach((f, i) => {
    if (ok[i] && f[foot][1] < ground + GROUND_BAND_M) run.push(f);
    else close();
  });
  close();
  return out;
}

export function strideOf(frames: StrideFrame[], speed: number): Stride {
  const ok = straight(frames, speed);
  const contacts = [...contactsOf(frames, ok, "left"), ...contactsOf(frames, ok, "right")].sort((a, b) => a.start - b.start);
  const steps: { metres: number; seconds: number }[] = [];
  for (let i = 1; i < contacts.length; i++) {
    const seconds = (contacts[i].start - contacts[i - 1].start) / 1000;
    const metres = Math.hypot(contacts[i].x - contacts[i - 1].x, contacts[i].z - contacts[i - 1].z);
    // Two footfalls of one stretch follow each other closely; across a turn they do not.
    if (seconds > 0 && seconds < 1.5 && metres < speed * 1.5) steps.push({ metres, seconds });
  }
  const mean = (values: number[]): number => (values.length ? values.reduce((a, b) => a + b, 0) / values.length : 0);
  const speeds: number[] = [];
  for (let i = 3; i < frames.length - 3; i++) {
    if (ok[i]) speeds.push(Math.hypot(frames[i + 3].x - frames[i - 3].x, frames[i + 3].y - frames[i - 3].y) / ((frames[i + 3].t - frames[i - 3].t) / 1000));
  }
  const round = (v: number, digits: number): number => Number(v.toFixed(digits));
  const stepSeconds = mean(steps.map((s) => s.seconds));
  return {
    measuredSpeed: round(mean(speeds), 2),
    slideCmMax: round(Math.max(0, ...contacts.map((c) => c.slide)) * 100, 1),
    slideCmMean: round(mean(contacts.map((c) => c.slide)) * 100, 1),
    stepM: round(mean(steps.map((s) => s.metres)), 2),
    stepsPerMinute: stepSeconds > 0 ? Math.round(60 / stepSeconds) : 0,
    contacts: contacts.length,
    straightFrames: ok.filter(Boolean).length,
  };
}
