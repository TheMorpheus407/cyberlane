// The smoke run's checks of the match start (a loading screen, and Drones that wait at the start):
// the loading screen shows while the match loads and the server's clock stands at tick 0 behind it, a countdown
// follows, then the clock runs; the first wave leaves `firstWaveSeconds` of match time after that start.

export interface LoadingPage {
  eval<T>(expression: string): Promise<T>;
  waitFor(expression: string, ms: number, what: string): Promise<void>;
  shot(name: string): Promise<string>;
}

interface Probe {
  screen: number | null;
  countdown: number | null;
  playing: number | null;
  /** The largest server tick seen in a view while the screen or the countdown was up. */
  tickBehind: number;
  progress: number[];
  drone: { tick: number; ms: number } | null;
}

/** Installed in the page right before the start click; samples every animation frame from then on. */
export const LOADING_PROBE = `(() => {
  const p = (window.__start = { t0: performance.now(), screen: null, countdown: null, playing: null, tickBehind: 0, progress: [], drone: null });
  const shown = (sel) => { const e = document.querySelector(sel); return !!e && !e.classList.contains('hidden'); };
  const loop = () => {
    const c = window.__cyber;
    const g = c.game && c.game();
    const ms = Math.round(performance.now() - p.t0);
    const screen = shown('.match-loading');
    const countdown = shown('.match-countdown');
    if (screen && p.screen === null) p.screen = ms;
    if (countdown && p.countdown === null) p.countdown = ms;
    const l = c.loading && c.loading();
    if (screen && l && p.progress[p.progress.length - 1] !== l.progress) p.progress.push(l.progress);
    if (g && g.latest) {
      if ((screen || countdown) && p.playing === null) p.tickBehind = Math.max(p.tickBehind, g.latest.tick);
      if (!screen && !countdown && p.playing === null && p.screen !== null) p.playing = ms;
      // A slow frame can let two views arrive between samples: the earliest buffered view with an own Drone counts.
      const wave = p.drone === null ? g.timeline.views.find((v) => v.entities.some((e) => e.kind === 'drone' && e.team === g.match.team)) : null;
      if (wave) p.drone = { tick: wave.tick, ms };
    }
    requestAnimationFrame(loop);
  };
  requestAnimationFrame(loop);
})()`;

const read = (page: LoadingPage): Promise<Probe> => page.eval<Probe>("JSON.parse(JSON.stringify(window.__start))");

/** The connection drops once while the match loads and once in the countdown; the match must start all the same. */
export async function reconnectDuringStart(page: LoadingPage, report: Record<string, unknown>): Promise<void> {
  const done: string[] = [];
  await page.waitFor("window.__start.screen !== null", 60000, "the loading screen");
  await page.eval("window.__cyber.net.reconnect()");
  done.push("loading");
  await page.waitFor("window.__start.countdown !== null || window.__start.playing !== null", 120000, "the countdown");
  if (await page.eval<boolean>("window.__start.playing === null")) {
    await page.eval("window.__cyber.net.reconnect()");
    done.push("countdown");
  }
  report.reconnectsDuringStart = done;
}

/** Right after the match started: the screen, the clock standing behind it, the countdown. */
export async function checkLoading(page: LoadingPage, report: Record<string, unknown>, failures: string[]): Promise<void> {
  const p = await read(page);
  report.matchStart = { screenAtMs: p.screen, countdownAtMs: p.countdown, playingAtMs: p.playing, tickBehindScreen: p.tickBehind, progressSteps: p.progress.length, progress: p.progress.slice(0, 40) };
  if (p.screen === null) failures.push("no loading screen between the start click and the match");
  if (p.countdown === null) failures.push("no countdown before the match clock");
  if (p.tickBehind !== 0) failures.push(`the match clock ran behind the loading screen (tick ${p.tickBehind})`);
  if (p.progress.length < 3) failures.push(`the loading screen showed ${p.progress.length} progress steps (expected real progress)`);
}

/** At the end of the run: the first wave left `firstWaveSeconds` after the clock started, not counting the loading. */
export async function checkFirstWave(page: LoadingPage, report: Record<string, unknown>, failures: string[]): Promise<void> {
  await page.waitFor("window.__start.drone !== null", 60000, "the first Drone wave").catch(() => undefined);
  const p = await read(page);
  const seconds = await page.eval<number>("window.__cyber.game().match.balance.drones.firstWaveSeconds");
  // The wave leaves in the step from that tick; the view of the window it falls in is the first to show it.
  const expected = seconds * 30 + 3;
  report.firstWave = { firstWaveSeconds: seconds, firstDroneViewTick: p.drone?.tick ?? null, secondsAfterPlaying: p.drone && p.playing !== null ? (p.drone.ms - p.playing) / 1000 : null };
  if (!p.drone) failures.push("no Drone seen within a minute of the match start");
  else if (p.drone.tick !== expected) failures.push(`the first Drone wave was seen at tick ${p.drone.tick}, expected ${expected} (${seconds} s)`);
  // A loaded machine can only make the wave come later in real time (the server drops ticks it cannot catch up).
  else if (p.playing !== null && (p.drone.ms - p.playing) / 1000 < seconds - 1) failures.push(`the first wave came ${((p.drone.ms - p.playing) / 1000).toFixed(1)} s after the player could play, expected ${seconds} s`);
}
