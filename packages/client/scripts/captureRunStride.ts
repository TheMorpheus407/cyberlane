// Does a figure's run fit its ground speed? Measured and filmed at the match camera for the speeds it can have.
//
// The figure runs back and forth on its base's ground at each speed of STRIDE_SPEEDS (metres per second). For each
// speed the page records, per drawn frame, where the unit and the balls of both feet are; from that this script
// derives, on the straight stretches only: how far a foot slides on the ground while it carries weight, the length of
// a step, and the steps per minute. The compositor's own frames of one stretch are kept as a film strip source
// (`<speed>/frame_<ms>.jpg` with the figure's screen position in `stride.json`), at the full frame rate.
//
// Usage:
//   STRIDE_FIGURE=hush STRIDE_SPEEDS=2.5,5,6.5 STRIDE_OUT=tmp/remote-out/stride npx tsx packages/client/scripts/captureRunStride.ts
import type { ChildProcess } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { getEntity, submitCommand } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { strideOf } from "./strideMeasure.ts";
import type { StrideFrame } from "./strideMeasure.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const FIGURE = process.env.STRIDE_FIGURE ?? "hush";
const SPEEDS = (process.env.STRIDE_SPEEDS ?? "2.5,5,6.5").split(",").map(Number);
const OUT = process.env.STRIDE_OUT ?? join(repo, "tmp", "remote-out", "stride");
const DIST = join(repo, "tmp", "stride-dist");
const CAMERA_M = Number(process.env.STRIDE_CAMERA ?? 24);
/** Half the length of the stretch he runs back and forth on. */
const REACH_M = 7;
const MEASURE_MS = 12000;
const FILM_MS = 2400;
const W = 1600;
const H = 900;

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let standing: ((m: StageMatch) => void) | null = null;
const hook = (_room: unknown, match: StageMatch): void => {
  standing?.(match);
  for (const j of jobs.splice(0)) {
    try {
      j.resolve(j.fn(match));
    } catch (e) {
      j.reject(e);
    }
  }
};

function stage<T>(what: string, fn: (m: StageMatch) => T): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const t = setTimeout(() => reject(new Error(`stage timeout (${what})`)), 20000);
    jobs.push({ fn, resolve: (v) => (clearTimeout(t), resolve(v as T)), reject: (e) => (clearTimeout(t), reject(e)) });
  });
}

function hold(e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path.length = 0;
  e.pathIdx = 0;
}

/** Page side: per drawn frame the unit, the balls of its feet and where it is on screen. */
const PROBE = `((seat) => {
  const game = window.__cyber.game();
  const vis = [...game.units.visuals.values()].find(v => v.key === 'operative' && v.e.seat === seat);
  const V = game.rig.camera.position.constructor;
  const l = new V(), r = new V(), p = new V();
  const frames = [];
  window.__stride = { frames, on: false };
  const tick = () => {
    if (window.__stride.on && game.units.boneWorld(vis.e.id, 'leftToes', l) && game.units.boneWorld(vis.e.id, 'rightToes', r)) {
      p.set(vis.x, 1.1, vis.y).project(game.rig.camera);
      frames.push({ t: Date.now(), x: vis.x, y: vis.y, left: [l.x, l.y, l.z], right: [r.x, r.y, r.z],
        sx: (p.x * 0.5 + 0.5) * innerWidth, sy: (0.5 - p.y * 0.5) * innerHeight });
    }
    requestAnimationFrame(tick);
  };
  requestAnimationFrame(tick);
})`;

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  await build({ root: clientDir, base: "./", logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  const tmpDir = mkdtempSync(join(tmpdir(), "stride-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({ port: 0, speed: 1, staticDir: DIST, logDir: join(tmpDir, "logs"), log: () => {}, contentDir, hooks: { boundary: hook } });
    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars", "--run-all-compositor-stages-before-draw", "--disable-gpu-compositing", "--enable-gpu",
      "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist",
    ]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0&quality=high&mute=1` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 120000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = '${FIGURE.toUpperCase()}'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 60000);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="${FIGURE}"]')?.click()`);
    await sleep(600);
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 120000);
    await tab.waitFor(`(() => {
      const me = ${g}.assetDebug().figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === '${FIGURE}' && !me.placeholder;
    })()`, "the figure", 240000);
    const info = await tab.eval<{ seat: number; others: number[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, others: m.roster.filter(r => r.seat !== m.seat).map(r => r.seat) }; })()`,
    );
    const spot = await stage("home", (m) => {
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      return { x: me.x, y: me.y };
    });
    await sleep(7000);

    // Everybody else is kept far away; he runs between the two ends of the stretch at the speed under test.
    let speed = SPEEDS[0];
    let heading = 1;
    standing = (m) => {
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      me.hp = me.maxHp;
      me.speed = speed / m.ctx.rules.tickRate;
      const goal = spot.x + heading * REACH_M;
      if (Math.abs(me.x - goal) < 0.8) heading = -heading;
      if (me.path.length === 0 || Math.abs(me.x - goal) < 0.8) submitCommand(m.ctx, m.world, info.seat, { type: "move", x: spot.x + heading * REACH_M, y: spot.y });
      info.others.forEach((seat, i) => {
        const other = getEntity(m.world, m.world.players[seat].entityId);
        if (other) hold(other, 120 + (i % 2 === 0 ? -30 : 30), 60 + i * 3);
      });
    };
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, ${CAMERA_M}, false)`);
    await tab.eval(`(${PROBE})(${info.seat})`);

    const shots: { at: number; data: string }[] = [];
    let filming = false;
    tab.on((method, params) => {
      if (method !== "Page.screencastFrame") return;
      const meta = params.metadata as { timestamp?: number } | undefined;
      if (filming) shots.push({ at: (meta?.timestamp ?? 0) * 1000, data: params.data as string });
      void tab.send("Page.screencastFrameAck", { sessionId: params.sessionId });
    });

    const report: Record<string, unknown> = {};
    for (const v of SPEEDS) {
      speed = v;
      await sleep(3000);
      // Measured first, without the film running: recording the compositor's frames slows the drawing down.
      await tab.eval(`window.__stride.frames.length = 0; window.__stride.on = true; 0`);
      await sleep(MEASURE_MS);
      const measured = await tab.eval<StrideFrame[]>(`window.__stride.frames.slice()`);
      await tab.eval(`window.__stride.frames.length = 0; 0`);
      shots.length = 0;
      filming = true;
      await tab.send("Page.startScreencast", { format: "jpeg", quality: 88, everyNthFrame: 1 });
      await sleep(FILM_MS);
      filming = false;
      await tab.send("Page.stopScreencast");
      const frames = await tab.eval<StrideFrame[]>(`(() => { window.__stride.on = false; return window.__stride.frames; })()`);
      const dir = join(OUT, String(v));
      mkdirSync(dir, { recursive: true });
      writeFileSync(join(dir, "probe.json"), JSON.stringify(measured));
      shots.sort((a, b) => a.at - b.at);
      const film = shots.map((s) => {
        // The figure's place on screen at a film frame: from the probe frame nearest in time.
        const near = frames.reduce((a, b) => (Math.abs(b.t - s.at) < Math.abs(a.t - s.at) ? b : a), frames[0]);
        const name = `frame_${String(Math.round(s.at - shots[0].at)).padStart(5, "0")}.jpg`;
        writeFileSync(join(dir, name), Buffer.from(s.data, "base64"));
        return { file: name, ms: Math.round(s.at - shots[0].at), sx: Math.round(near.sx), sy: Math.round(near.sy) };
      });
      const stride = { ...strideOf(measured, v), drawnFramesPerSecond: Math.round(measured.length / (MEASURE_MS / 1000)) };
      report[String(v)] = { ...stride, film };
      console.log(`speed ${v} m/s:`, JSON.stringify(stride));
    }
    writeFileSync(join(OUT, "stride.json"), JSON.stringify({ figure: FIGURE, camera_m: CAMERA_M, speeds: report }, null, 1));
  } finally {
    if (chrome) chrome.kill("SIGTERM");
    if (server) await server.close();
    rmSync(tmpDir, { recursive: true, force: true, maxRetries: 8, retryDelay: 250 });
  }
}

main().catch((e) => {
  console.error(e);
  process.exit(1);
});
