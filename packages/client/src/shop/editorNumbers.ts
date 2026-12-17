import { type NumberDomain } from "./editorPrimitives.ts";

function decimals(step: number): number {
  const s = String(step);
  const dot = s.indexOf(".");
  return dot < 0 ? 0 : s.length - dot - 1;
}

/** Step of a number field: 1 for whole numbers, otherwise from the width of the range. */
export function stepFor(d: NumberDomain): number {
  if (d.step !== undefined) return d.step;
  if (d.integer) return 1;
  const span = d.max - d.min;
  if (span <= 0.5) return 0.01;
  if (span <= 1.5) return 0.05;
  if (span <= 20) return 0.1;
  if (span <= 400) return 1;
  return 5;
}

/** Removes floating point noise: 0.30000000000000004 -> 0.3. */
export function tidy(v: number): number {
  return Number(v.toFixed(6));
}

export function clampNumber(d: NumberDomain, v: number): number {
  let x = Math.min(d.max, Math.max(d.min, v));
  if (d.integer) x = Math.min(d.max, Math.max(d.min, Math.round(x)));
  return tidy(x);
}

export type Scale = "lin" | "log" | "sqrt";
/** Positions of a non-linear slider (an arrow key moves one position, about 3.6 % on a log scale of 1:1200). */
export const SLIDER_STEPS = 200;

/**
 * Wide ranges get a non-linear slider so that small values stay reachable (a recharge of 0.5 to 600 seconds):
 * logarithmic if the range starts above 0, square root if it starts at 0.
 */
export function sliderScale(d: NumberDomain): Scale {
  if (d.min > 0 && d.max / d.min >= 50) return "log";
  if (d.min <= 0 && d.max - d.min >= 100) return "sqrt";
  return "lin";
}

/** Rounds a value of a non-linear slider to two meaningful digits or so. */
function snapNice(v: number): number {
  const a = Math.abs(v);
  const q = a < 1 ? 0.05 : a < 10 ? 0.1 : a < 100 ? 1 : a < 1000 ? 5 : 10;
  return Math.round(v / q) * q;
}

/**
 * Highest slider position; sliders run over whole positions 0..sliderMax. Linear sliders have one position per
 * step from the minimum, and the last one is the maximum even if the range is not a whole number of steps.
 */
export function sliderMax(d: NumberDomain): number {
  if (sliderScale(d) !== "lin") return SLIDER_STEPS;
  return Math.max(1, Math.ceil((d.max - d.min) / stepFor(d) - 1e-9));
}

/** Slider position of a value. */
export function toSlider(d: NumberDomain, v: number): number {
  const x = Math.min(d.max, Math.max(d.min, v));
  const scale = sliderScale(d);
  if (scale === "lin") return Math.min(sliderMax(d), Math.round((x - d.min) / stepFor(d)));
  let t: number;
  if (scale === "log") t = Math.log(x / d.min) / Math.log(d.max / d.min);
  else t = Math.sqrt((x - d.min) / (d.max - d.min));
  return Math.round(t * SLIDER_STEPS);
}

/** Value of a slider position, snapped and inside the domain. */
export function fromSlider(d: NumberDomain, pos: number): number {
  const scale = sliderScale(d);
  if (scale === "lin") {
    const step = stepFor(d);
    const i = Math.min(sliderMax(d), Math.max(0, Math.round(pos)));
    const places = Math.max(decimals(step), decimals(d.min));
    return clampNumber(d, Number((d.min + i * step).toFixed(places)));
  }
  const t = Math.min(1, Math.max(0, pos / SLIDER_STEPS));
  if (t <= 0) return d.min;
  if (t >= 1) return d.max;
  const raw = scale === "log" ? d.min * Math.pow(d.max / d.min, t) : d.min + (d.max - d.min) * t * t;
  return clampNumber(d, snapNice(raw));
}

/** A starting value inside a range: the geometric middle for ranges above 0, a quarter for ranges from 0. */
export function sensibleNumber(d: NumberDomain): number {
  const raw = d.min > 0 ? Math.sqrt(d.min * d.max) : d.min + (d.max - d.min) / 4;
  return clampNumber(d, snapNice(raw));
}
