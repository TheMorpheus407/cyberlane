// Frame pacing as the page sees it: the longest gap between two animation frames in a span of time.
// The capture scripts use it for two things: to wait until the match has finished streaming in its world
// (kit parts and unit models are prepared on the main thread in the first seconds of a match and stall frames for
// 0.1 to 0.2 seconds each; an ability filmed then seems to freeze), and to report a stall inside a recorded burst.
import { sleep } from "./cdp.ts";
import type { Tab } from "./cdp.ts";

export interface FrameGap {
  /** Longest gap between two frames, in ms. */
  max: number;
  /** When it happened, in ms after the probe started. */
  at: number;
}

export async function startGapProbe(tab: Tab): Promise<void> {
  await tab.eval(`(() => {
    const g = (window.__fxGap = { max: 0, at: 0, last: performance.now(), t0: performance.now(), on: true });
    const loop = (t) => { const d = t - g.last; if (d > g.max) { g.max = d; g.at = t - g.t0; } g.last = t; if (g.on) requestAnimationFrame(loop); };
    requestAnimationFrame(loop);
  })()`);
}

export function stopGapProbe(tab: Tab): Promise<FrameGap> {
  return tab.eval<FrameGap>("(() => { const g = window.__fxGap; g.on = false; return { max: Math.round(g.max), at: Math.round(g.at) }; })()");
}

/** Resolves once three windows of 1.2 s in a row had no frame gap above `limitMs`, or after `timeoutMs`. */
export async function waitForQuietFrames(tab: Tab, limitMs = 40, timeoutMs = 45000): Promise<boolean> {
  const until = performance.now() + timeoutMs;
  let quiet = 0;
  while (performance.now() < until) {
    await startGapProbe(tab);
    await sleep(1200);
    const gap = await stopGapProbe(tab);
    quiet = gap.max <= limitMs ? quiet + 1 : 0;
    if (quiet >= 3) return true;
  }
  return false;
}
