// How a match starts as the player sees it, in every mode the menu offers: from "match found" (the start click) to
// the first view, to the world drawn completely (kit, structures, Drone models, every figure of the roster), to
// "playing" (the loading screen and the countdown gone, the controls live), the match time at each, the longest
// frame gap in the first seconds of play, and when the first Drone wave is seen. Headless Chromium, nothing visible.
//
//   node packages/client/scripts/measureMatchStart.ts [out.json]
//   MEASURE_GPU=0       SwiftShader instead of the GPU
//   MEASURE_MODES=a,b   only these modes (default: every mode of the menu)
//   MEASURE_BUILD=0     serve the build in MEASURE_DIST without building again
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const DIST = process.env.MEASURE_DIST ?? join(tmpdir(), "cyberlane-measure-dist");
const OUT = process.argv[2] ?? join(clientDir, "..", "..", "tmp", "remote-out", "match-start.json");
const GPU = process.env.MEASURE_GPU !== "0";
const GPU_ARGS = GPU ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"] : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];

// Runs in the page from the start click on, once per animation frame. "Complete" reads the game's own state: the kit
// settled, nothing of the world or the figure library still loading, no Operative drawn as a placeholder.
const PROBE = `(() => {
  const m = (window.__ms = { t0: performance.now(), marks: {}, gap: 0, last: 0, drone: null, lastStreaming: null });
  const mark = (name, g) => {
    if (m.marks[name]) return;
    const v = g && g.latest;
    m.marks[name] = { ms: Math.round(performance.now() - m.t0), viewTick: v ? v.tick : null, clockTick: g && v ? Math.round(g.timeline.now(performance.now())) : null };
  };
  const shown = (sel) => { const e = document.querySelector(sel); return !!e && !e.classList.contains('hidden') && e.getClientRects().length > 0; };
  const loop = (t) => {
    const c = window.__cyber;
    const g = c.game && c.game();
    if (g) {
      mark('game', g);
      if (g.latest) mark('firstView', g);
      const lib = g.assetDebug().library || {};
      const world = c.world ? Object.values(c.world.report()) : [];
      const figures = g.assetDebug().figures;
      const complete = g.latest && g.worldSettled && world.length > 0 && world.every((e) => e.state !== 'loading')
        && Object.keys(lib).length > 0 && Object.values(lib).every((f) => f.state !== 'loading') && figures.length > 0 && figures.every((f) => !f.placeholder);
      if (complete) mark('complete', g);
      const l = c.loading && c.loading();
      if (l && l.drawing) mark('drawing', g);
      if (l && l.warming) mark('warming', g);
      if (l && l.streaming && !l.ready) m.lastStreaming = Math.round(performance.now() - m.t0);
      if (l && l.ready) mark('ready', g);
      const playing = g.latest && !shown('.match-loading') && !shown('.match-countdown');
      if (playing && !m.marks.playing) { mark('playing', g); m.last = t; }
      else if (m.marks.playing && performance.now() - m.t0 - m.marks.playing.ms < 6000) { m.gap = Math.max(m.gap, t - m.last); m.last = t; }
      const wave = g.latest && m.drone === null ? g.timeline.views.find((v) => v.entities.some((e) => e.kind === 'drone' && e.team === g.match.team)) : null;
      if (wave) m.drone = { tick: wave.tick, ms: Math.round(performance.now() - m.t0) };
    }
    requestAnimationFrame(loop);
  };
  requestAnimationFrame(loop);
})()`;

interface Marks {
  marks: Record<string, { ms: number; viewTick: number | null; clockTick: number | null }>;
  gap: number;
  drone: { tick: number; ms: number } | null;
  wireBytes: number;
  keptBytes: number;
}

/** MEASURE_SHOTS=dir: a still of the loading screen past a third, of the countdown, and of the first second of play. */
const SHOTS = process.env.MEASURE_SHOTS ?? null;
const SHOT_STATE = `(() => {
  const l = window.__cyber.loading ? window.__cyber.loading() : null;
  const c = document.querySelector('.match-countdown');
  return { loading: !!l && l.visible && l.progress >= 0.3, countdown: !!c && !c.classList.contains('hidden'), playing: window.__ms.marks.playing ? window.__ms.marks.playing.ms : null, at: Math.round(performance.now() - window.__ms.t0) };
})()`;

async function measure(tab: Tab, url: string, mode: string, map: string, name: string): Promise<Marks> {
  // A new session each time: the token of the last one would put the page back into its running match.
  await tab.eval("(() => { try { sessionStorage.clear(); } catch { /* about:blank */ } })()");
  await tab.send("Page.navigate", { url });
  await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 60000);
  await tab.eval(`(() => { const m = document.querySelector('.lobby-mode'); m.value = ${JSON.stringify(mode)}; m.dispatchEvent(new Event('change')); document.querySelector('.lobby-map').value = ${JSON.stringify(map)}; document.querySelector('.lobby-create').click(); })()`);
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);
  await tab.eval(`(() => { ${PROBE}; document.querySelector('.lobby-start').click(); })()`);
  const taken = new Set<string>();
  const deadline = Date.now() + 150000;
  while (!(await tab.eval<boolean>("window.__ms.drone !== null"))) {
    if (Date.now() > deadline) throw new Error("no Drone wave within 150 s");
    if (SHOTS) {
      const s = await tab.eval<{ loading: boolean; countdown: boolean; playing: number | null; at: number }>(SHOT_STATE);
      const shoot = async (what: string): Promise<void> => {
        taken.add(what);
        await tab.screenshot(join(SHOTS, `${name}-${what}.png`));
      };
      if (s.loading && !taken.has("loading")) await shoot("loading");
      if (s.countdown && !taken.has("countdown")) await shoot("countdown");
      if (s.playing !== null && s.at - s.playing > 1000 && !taken.has("playing")) await shoot("playing");
    }
    await sleep(100);
  }
  await sleep(500);
  // What came over the network and what from the copies kept on this computer (assetCache.ts).
  return tab.eval<Marks>("({ ...JSON.parse(JSON.stringify(window.__ms)), wireBytes: window.__cyber.glbStats.bytesOnWire, keptBytes: window.__cyber.glbStats.bytesKept })");
}

async function main(): Promise<void> {
  if (process.env.MEASURE_BUILD !== "0") await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  const server = await startServer({ port: 0, staticDir: DIST, logDir: null, log: () => {} });
  const tmp = mkdtempSync(join(tmpdir(), "cyberlane-measure-"));
  if (SHOTS) mkdirSync(SHOTS, { recursive: true });
  const results: Record<string, unknown>[] = [];
  try {
    const only = process.env.MEASURE_MODES?.split(",") ?? null;
    // The menu's own list of modes.
    const first = await launchChrome(join(tmp, "menu"), "1600,900", GPU_ARGS);
    const menuTab = await Tab.open(first.devtools);
    await menuTab.send("Page.navigate", { url: server.httpUrl });
    await menuTab.waitFor("document.querySelector('.lobby-mode option')", "mode list", 30000);
    const list = await menuTab.eval<string[]>("[...document.querySelectorAll('.lobby-mode option')].map((o) => o.value)");
    menuTab.close();
    process.kill(-(first.chrome.pid ?? 0), "SIGKILL");
    for (const mode of list) {
      if (only && !only.includes(mode)) continue;
      const map = mode.startsWith("4v4") ? "district" : "backstreet";
      const profile = join(tmp, `profile-${mode}`);
      mkdirSync(profile, { recursive: true });
      const { chrome, devtools } = await launchChrome(profile, "1600,900", [...GPU_ARGS, "--hide-scrollbars", "--disable-background-timer-throttling", "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows"]);
      try {
        const tab = await Tab.open(devtools);
        await tab.send("Page.enable");
        await tab.send("Emulation.setDeviceMetricsOverride", { width: 1600, height: 900, deviceScaleFactor: 1, mobile: false });
        await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
        const url = `${server.httpUrl}?capture=0`;
        for (const cache of ["cold", "warm"]) {
          const r = await measure(tab, url, mode, map, `${mode}-${cache}`);
          results.push({ mode, map, cache, ...r });
          console.log(JSON.stringify({ mode, cache, ...r }));
        }
        tab.close();
      } finally {
        process.kill(-(chrome.pid ?? 0), "SIGKILL");
      }
    }
  } finally {
    await server.close();
    rmSync(tmp, { recursive: true, force: true });
  }
  mkdirSync(dirname(OUT), { recursive: true });
  writeFileSync(OUT, JSON.stringify({ gpu: GPU, at: new Date().toISOString(), results }, null, 2));
  console.log(`written ${OUT}`);
}

await main();
