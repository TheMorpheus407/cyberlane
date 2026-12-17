// What the browser draws the game with, told from the renderer string WebGL reports. Pure: the probe that asks
// the browser is rendererProbe.ts, the panel that shows it menu/graphicsPanel.ts.
//
// The classes are the ones a name states reliably. A software rasteriser shades every pixel on the processor;
// integrated and mobile chips share memory with the processor; everything else that names itself is taken as a
// graphics card. No table of models and no benchmark: a player who knows better sets the quality by hand.
import type { QualityPreference, WorldQuality } from "./quality.ts";

export type RendererKind = "none" | "software" | "mobile" | "integrated" | "dedicated" | "hardware";

export interface RendererClass {
  kind: RendererKind;
  /** True when a graphics chip draws the picture. */
  hardware: boolean;
  /** The tier a match starts in when the player left the quality on automatic. */
  tier: WorldQuality;
}

const SOFTWARE = /swiftshader|llvmpipe|softpipe|lavapipe|software|basic render|\bwarp\b/i;
const MOBILE = /\bmali\b|adreno|powervr|apple a\d+/i;
const DEDICATED = /nvidia|geforce|quadro|\b[rg]tx\b|radeon (rx|pro)|\barc\b|firepro|\btitan\b/i;
const INTEGRATED = /intel|radeon.*graphics|radeon.*vega|\buhd\b|\biris\b|hd graphics/i;

export function classifyRenderer(renderer: string): RendererClass {
  const name = renderer.trim();
  if (name === "") return { kind: "none", hardware: false, tier: "low" };
  if (SOFTWARE.test(name)) return { kind: "software", hardware: false, tier: "low" };
  if (MOBILE.test(name)) return { kind: "mobile", hardware: true, tier: "medium" };
  if (DEDICATED.test(name)) return { kind: "dedicated", hardware: true, tier: "high" };
  if (INTEGRATED.test(name)) return { kind: "integrated", hardware: true, tier: "medium" };
  // A chip that names itself otherwise (Apple M-series, a card this list does not know): trusted with the full picture.
  return { kind: "hardware", hardware: true, tier: "high" };
}

const KIND_TEXT: Record<RendererKind, string> = {
  none: "No WebGL: nothing can be drawn",
  software: "Software renderer: drawn on the CPU",
  mobile: "GPU (mobile chip)",
  integrated: "GPU (integrated graphics)",
  dedicated: "GPU (graphics card)",
  hardware: "GPU",
};

const TIER_TEXT: Record<WorldQuality, string> = { low: "Low", medium: "Medium", high: "High" };

/** The name a player reads: without the ANGLE wrapper and the shader-model tail the browser adds. */
export function rendererLabel(renderer: string): string {
  const inner = /^ANGLE \((.*)\)$/.exec(renderer.trim());
  if (!inner) return renderer.trim();
  const parts = inner[1].split(",").map((p) => p.trim());
  const model = parts.length >= 2 ? parts[1] : parts[0];
  const bare = model.replace(/^ANGLE Metal Renderer:\s*/i, "").replace(/\s*\(0x[0-9a-f]+\)/gi, "");
  // On Vulkan the chip stands in brackets behind the API version, with the vendor's name twice.
  const vulkan = /^Vulkan [\d.]+ \((.*)\)$/i.exec(bare);
  const name = vulkan ? vulkan[1].replace(/^(\w+) \1\b/, "$1") : bare.replace(/\s+(Direct3D|OpenGL|Vulkan|Metal).*$/i, "");
  return name.trim() || renderer.trim();
}

export interface FrameFigure {
  /** Milliseconds from one drawn frame to the next. */
  average: number;
  /** The frame time 95 of 100 frames stay under. */
  p95: number;
}

export interface GraphicsStatus {
  renderer: string;
  drawnBy: string;
  hardware: boolean;
  quality: string;
  /** Null when no match has measured one yet. */
  frame: string | null;
}

export function frameText(f: FrameFigure | null): string | null {
  if (!f || !(f.average > 0)) return null;
  return `${f.average.toFixed(1)} ms (${Math.round(1000 / f.average)} FPS), 95 % under ${f.p95.toFixed(1)} ms`;
}

/**
 * The lines of the settings. `inForce` is the tier the running match draws at; without a match it is the tier
 * the next one starts in.
 */
export function graphicsStatus(renderer: string, preference: QualityPreference, inForce: WorldQuality | null, frame: FrameFigure | null): GraphicsStatus {
  const c = classifyRenderer(renderer);
  const tier = inForce ?? (preference === "auto" ? c.tier : preference);
  const chosen = inForce !== null && preference !== "auto" && preference !== inForce
    ? `set to ${TIER_TEXT[preference]} for the next match`
    : preference === "auto" ? "chosen automatically for this renderer" : "set by you";
  return {
    renderer: c.kind === "none" ? "none" : rendererLabel(renderer),
    drawnBy: KIND_TEXT[c.kind],
    hardware: c.hardware,
    quality: `${TIER_TEXT[tier]} (${chosen})`,
    frame: frameText(frame),
  };
}

/** The one-time notice for a picture drawn on the CPU; null when a graphics chip draws it. */
export function softwareNotice(renderer: string, seen: string | null): { key: string; title: string; steps: string[] } | null {
  const c = classifyRenderer(renderer);
  if (c.hardware) return null;
  const key = c.kind === "none" ? "none" : renderer.trim();
  if (seen === key) return null;
  return {
    key,
    title: c.kind === "none"
      ? "This browser offers no WebGL, so the match cannot be drawn."
      : `The game is drawn on the CPU (${rendererLabel(renderer)}), not on a graphics chip. It runs, at low quality and a low frame rate.`,
    steps: [
      "Turn on hardware acceleration in the browser's settings (Chrome and Edge: System, \"Use graphics acceleration when available\"; Firefox: General, Performance) and restart the browser.",
      "Open chrome://gpu (Firefox: about:support) and look at what it says about WebGL; a blocked or missing graphics driver shows there.",
      "Install or update the graphics driver. On a laptop with two graphics chips, let the browser use the dedicated one (system graphics settings).",
    ],
  };
}

/** Frame times of the last frames, for the figure in the settings. */
export class FrameMeter {
  private readonly times: Float32Array;
  private count = 0;
  private next = 0;
  private last: number | null = null;

  constructor(size = 240) {
    this.times = new Float32Array(size);
  }

  /** Called once per drawn frame with the frame's timestamp in milliseconds. */
  tick(now: number): void {
    const dt = this.last === null ? 0 : now - this.last;
    this.last = now;
    // A pause (a hidden tab, a breakpoint) is no frame time.
    if (dt <= 0 || dt > 1000) return;
    this.times[this.next] = dt;
    this.next = (this.next + 1) % this.times.length;
    if (this.count < this.times.length) this.count++;
  }

  figure(): FrameFigure | null {
    if (this.count < 10) return null;
    const sorted = Array.from(this.times.subarray(0, this.count)).sort((a, b) => a - b);
    let sum = 0;
    for (const t of sorted) sum += t;
    return { average: sum / sorted.length, p95: sorted[Math.min(sorted.length - 1, Math.floor(sorted.length * 0.95))] };
  }
}
