// What the client costs, measured the way it is played locally (`npm run dev`: Vite and the match server in one process,
// the page in a browser on the GPU): the menu at rest, a quiet lane and a ten-figure fight on District, the tab in the
// background. Per sample: main-thread time per frame by kind (perfProbePage.ts), frame gaps, draw calls, triangles,
// GPU memory, the CPU of every browser process and of the Node process; in Chromium also a CPU profile (garbage
// collection, hot functions) and the allocations. Headless, no window, no sound.
//   PERF_BROWSER=chromium|firefox   PERF_TAG=before   PERF_SECONDS=8   PERF_OUT=tmp/remote-out/perf
//   PERF_QUERY=figures=0            more address parameters of the page
//   PERF_AB=skeletons|lights|occlusion|matrices   one moment of the fight drawn as it is and in the other state (same-frame-*.png)
// Headless Firefox on Linux gets WebGL only with a display to talk to (DISPLAY, XAUTHORITY); it still opens no window.
import type { ChildProcess } from "node:child_process";
import { spawn } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { createServer } from "vite";
import { WebSocket } from "ws";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { createDrone, getEntity, submitCommand } from "@cyberlane/sim";
import { startServer } from "@cyberlane/server";
import { freePort, launchChrome, sleep, Tab } from "./cdp.ts";
import { BUCKETS, FULL_MATRIX_WALK, LIGHTS_ON_DEFAULT_LAYER, MATRIX_AUDIT, OCCLUSION_WALKS_BODIES, PRELOAD, PROGRAM_CHURN, RENDER_STATS, SKELETON_PER_PART, WORK_COUNTS, sameFrame } from "./perfProbePage.ts";
import { summariseAllocations, summariseProfile, summariseTrace, treeCpu } from "./perfProbeCpu.ts";
import type { HeapProfile, Profile } from "./perfProbeCpu.ts";

const here = dirname(fileURLToPath(import.meta.url));
const repo = join(here, "..", "..", "..");
const BROWSER = process.env.PERF_BROWSER ?? "chromium";
const TAG = process.env.PERF_TAG ?? "now";
const SECONDS = Number(process.env.PERF_SECONDS ?? 8);
const OUT = join(process.env.PERF_OUT ?? join(repo, "tmp", "remote-out", "perf"), `${TAG}-${BROWSER}`);

interface Page {
  pid: number;
  eval<T>(expression: string): Promise<T>;
  shot(name: string): Promise<void>;
  /** Puts another tab in front, so that this one is in the background; returns to it with the function returned. */
  background(): Promise<() => Promise<void>>;
  close(): void;
}

async function chromium(dir: string): Promise<Page & { tab: Tab }> {
  const { chrome, devtools } = await launchChrome(join(dir, "profile"), "1600,900", ["--hide-scrollbars", "--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]);
  const tab = await Tab.open(devtools);
  await tab.send("Page.enable");
  await tab.send("Emulation.setDeviceMetricsOverride", { width: 1600, height: 900, deviceScaleFactor: 1, mobile: false });
  await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: PRELOAD });
  return {
    tab,
    pid: chrome.pid ?? 0,
    eval: (e) => tab.eval(e),
    shot: (name) => tab.screenshot(join(OUT, `${name}.png`)),
    background: async () => {
      const other = await Tab.open(devtools);
      await other.send("Page.bringToFront");
      return async () => { await tab.send("Page.bringToFront"); other.close(); };
    },
    close: () => { try { process.kill(-(chrome.pid ?? 0), "SIGKILL"); } catch { /* already gone */ } },
  };
}

async function firefox(dir: string): Promise<Page> {
  const profile = join(dir, "ff");
  mkdirSync(profile, { recursive: true });
  writeFileSync(join(profile, "user.js"), ['browser.shell.checkDefaultBrowser", false', 'datareporting.policy.dataSubmissionEnabled", false', 'app.update.disabledForTesting", true', 'webgl.force-enabled", true', 'media.autoplay.default", 5'].map((p) => `user_pref("${p});`).join("\n"));
  const ff: ChildProcess = spawn("firefox", ["--headless", "--no-remote", "--new-instance", "--profile", profile, "--remote-debugging-port=0", "--window-size=1600,900", "about:blank"], { stdio: ["ignore", "pipe", "pipe"], detached: true, env: { ...process.env, MOZ_HEADLESS: "1" } });
  const url = await new Promise<string>((resolve, reject) => {
    let buf = "";
    const take = (d: Buffer): void => { buf += String(d); const m = /WebDriver BiDi listening on (ws:\/\/\S+)/.exec(buf); if (m) resolve(m[1]); };
    ff.stderr?.on("data", take);
    ff.stdout?.on("data", take);
    setTimeout(() => reject(new Error(`no BiDi address: ${buf.slice(-300)}`)), 30000);
  });
  const ws = new WebSocket(`${url.replace(/\/$/, "")}/session`, { maxPayload: 256 * 1024 * 1024 });
  await new Promise((r) => ws.once("open", r));
  let id = 0;
  const pending = new Map<number, (m: { type: string; result: unknown; message?: string }) => void>();
  ws.on("message", (d) => { const m = JSON.parse(String(d)) as { id?: number; type: string; result: unknown }; if (m.id !== undefined) pending.get(m.id)?.(m); });
  const send = <T>(method: string, params: Record<string, unknown>): Promise<T> => new Promise((resolve, reject) => {
    pending.set(++id, (m) => (m.type === "error" ? reject(new Error(`${method}: ${m.message}`)) : resolve(m.result as T)));
    ws.send(JSON.stringify({ id, method, params }));
  });
  await send("session.new", { capabilities: {} });
  const context = (await send<{ contexts: { context: string }[] }>("browsingContext.getTree", {})).contexts[0].context;
  await send("browsingContext.setViewport", { context, viewport: { width: 1600, height: 900 }, devicePixelRatio: 1 });
  await send("script.addPreloadScript", { functionDeclaration: `() => { ${PRELOAD}; }` });
  return {
    pid: ff.pid ?? 0,
    eval: async <T>(expression: string): Promise<T> => {
      const r = await send<{ type: string; result?: { value?: string }; exceptionDetails?: { text: string } }>("script.evaluate", { expression: `(async () => JSON.stringify(await (${expression})))()`, target: { context }, awaitPromise: true });
      if (r.type === "exception") throw new Error(`page: ${r.exceptionDetails?.text}`);
      return (r.result?.value === undefined ? undefined : JSON.parse(r.result.value)) as T;
    },
    shot: async (name) => writeFileSync(join(OUT, `${name}.png`), Buffer.from((await send<{ data: string }>("browsingContext.captureScreenshot", { context })).data, "base64")),
    background: async () => {
      const other = (await send<{ context: string }>("browsingContext.create", { type: "tab" })).context;
      await send("browsingContext.activate", { context: other });
      return async () => { await send("browsingContext.activate", { context }); await send("browsingContext.close", { context: other }); };
    },
    close: () => { try { process.kill(-(ff.pid ?? 0), "SIGKILL"); } catch { /* already gone */ } },
  };
}

type Job = (m: { ctx: MatchContext; world: World }) => void;
const jobs: Job[] = [];
const stage = (job: Job): Promise<void> => new Promise((resolve) => jobs.push((m) => { job(m); resolve(); }));
function put(e: Entity, x: number, y: number): void {
  e.x = e.prevX = x;
  e.y = e.prevY = y;
  e.path.length = 0;
  e.pathIdx = 0;
}

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  const dir = mkdtempSync(join(tmpdir(), "perf-probe-"));
  const contentDir = join(dir, "content");
  cpSync(join(repo, "content"), contentDir, { recursive: true });
  // Five against five, so that all ten figures play (District has five spawns a side).
  const modes = JSON.parse(readFileSync(join(contentDir, "modes.json"), "utf8")) as Record<string, { defaultBots?: object[]; teamSize: number }>;
  modes["5v5"] = { ...modes["4v4"], teamSize: 5, defaultBots: [...(modes["4v4"].defaultBots ?? []), { type: "laner", lane: "top" }] };
  writeFileSync(join(contentDir, "modes.json"), JSON.stringify(modes));
  const server = await startServer({ port: 0, contentDir, logDir: join(dir, "logs"), log: () => {}, hooks: { boundary: (_r, m) => { for (const j of jobs.splice(0)) j(m as unknown as { ctx: MatchContext; world: World }); } } });
  const port = await freePort();
  const vite = await createServer({ configFile: join(here, "..", "vite.config.ts"), logLevel: "warn", server: { port, strictPort: true, proxy: { "/ws": { target: `ws://127.0.0.1:${server.port}`, ws: true } } } });
  await vite.listen();
  const page = BROWSER === "firefox" ? await firefox(dir) : await chromium(dir);
  const tab = "tab" in page ? (page as { tab: Tab }).tab : null;
  const report: Record<string, unknown> = { browser: BROWSER, tag: TAG, seconds: SECONDS, samples: [] as unknown[] };
  const samples = report.samples as unknown[];
  const inMatch = { on: false };
  const sample = async (name: string, seconds = SECONDS): Promise<void> => {
    if (inMatch.on) await page.eval("window.__framesReset()");
    const p0 = await page.eval<Record<string, number>>("({ ...window.__perf, perf: { ...(window.__cyber.game()?.perf ?? {}) } })");
    const c0 = treeCpu(page.pid);
    const n0 = process.cpuUsage();
    const t0 = performance.now();
    await sleep(seconds * 1000);
    const wall = (performance.now() - t0) / 1000;
    const n1 = process.cpuUsage(n0);
    const c1 = treeCpu(page.pid);
    const p1 = await page.eval<Record<string, number>>("({ ...window.__perf, perf: { ...(window.__cyber.game()?.perf ?? {}) } })");
    const rate = (k: string): number => +((p1[k] - p0[k]) / wall).toFixed(1);
    const cpu: Record<string, number> = {};
    for (const [k, v] of Object.entries(c1)) cpu[k] = +(((v - (c0[k] ?? 0)) / wall) * 100).toFixed(1);
    const out: Record<string, unknown> = {
      name,
      browserCpuPercent: cpu,
      nodeCpuPercent: +(((n1.user + n1.system) / 1e6 / wall) * 100).toFixed(1),
      callbacksPerSecond: { raf: rate("raf"), timer: rate("timer"), ws: rate("ws") },
      callbackMsPerSecond: { raf: rate("rafMs"), timer: rate("timerMs"), ws: rate("wsMs") },
      visibility: await page.eval<string>("document.visibilityState"),
    };
    if (inMatch.on) out.figuresOnScreen = await page.eval<number>("window.__cyber.game().assetDebug().figures.filter((f) => f.onScreen).length");
    if (inMatch.on) {
      const f = await page.eval<{ frames: number; ms: number; gaps: number[]; kinds: Record<string, number>; calls: Record<string, number> }>("window.__frames");
      const perf0 = p0.perf as unknown as Record<string, number>;
      const perf1 = p1.perf as unknown as Record<string, number>;
      const n = Math.max(1, f.frames);
      const gaps = f.gaps.slice().sort((a, b) => a - b);
      const q = (x: number): number => +(gaps[Math.min(gaps.length - 1, Math.floor(gaps.length * x))] ?? 0).toFixed(2);
      out.frames = {
        fps: +(f.frames / wall).toFixed(1),
        gapMs: { p50: q(0.5), p95: q(0.95), max: q(1) },
        mainThreadMsPerFrame: +(f.ms / n).toFixed(3),
        byKindMsPerFrame: Object.fromEntries([...Object.entries(f.kinds).map(([k, v]) => [k, +(v / n).toFixed(3)]), ["frame", +((f.ms - Object.values(f.kinds).reduce((a, b) => a + b, 0)) / n).toFixed(3)]]),
        drawCallsPerFrame: +((perf1.calls - perf0.calls) / n).toFixed(1),
        drawCallsByPass: Object.fromEntries(Object.entries(f.calls).map(([k, v]) => [k, +(v / n).toFixed(1)])),
        trianglesPerFrame: Math.round((perf1.triangles - perf0.triangles) / n),
        gpuMsPerFrame: perf1.gpuFrames > perf0.gpuFrames ? +((perf1.gpuMs - perf0.gpuMs) / (perf1.gpuFrames - perf0.gpuFrames)).toFixed(3) : null,
      };
    }
    samples.push(out);
    console.log(JSON.stringify(out));
  };
  // Chromium only: where the main thread's time goes (CPU profile) and what is allocated, in one more window each.
  const profile = async (name: string): Promise<void> => {
    if (!tab) return;
    await tab.send("Profiler.enable");
    await tab.send("Profiler.setSamplingInterval", { interval: 250 });
    await tab.send("Profiler.start");
    await sleep(SECONDS * 1000);
    const { profile: p } = await tab.send<{ profile: Profile }>("Profiler.stop");
    writeFileSync(join(OUT, `${name.replace(/\W+/g, "-")}.cpuprofile`), JSON.stringify(p));
    const events: Parameters<typeof summariseTrace>[0] = [];
    const traced = new Promise<void>((resolve) => tab.on((method, params) => {
      if (method === "Tracing.dataCollected") events.push(...(params.value as typeof events));
      else if (method === "Tracing.tracingComplete") resolve();
    }));
    await tab.send("Tracing.start", { traceConfig: { includedCategories: ["devtools.timeline", "disabled-by-default-devtools.timeline", "v8", "blink", "gpu", "cc"] }, transferMode: "ReportEvents" });
    await sleep(SECONDS * 1000);
    await tab.send("Tracing.end");
    await traced;
    const trace = summariseTrace(events, SECONDS);
    await tab.send("HeapProfiler.enable");
    await tab.send("HeapProfiler.startSampling", { samplingInterval: 8192, includeObjectsCollectedByMajorGC: true, includeObjectsCollectedByMinorGC: true });
    await sleep(SECONDS * 1000);
    const { profile: h } = await tab.send<{ profile: HeapProfile }>("HeapProfiler.stopSampling");
    const out = { name, cpu: summariseProfile(p), mainThreadTraceMsPerSecond: trace, allocations: summariseAllocations(h, SECONDS) };
    samples.push(out);
    console.log(JSON.stringify(out).slice(0, 2000));
  };
  try {
    await page.eval(`(location.href = ${JSON.stringify(`http://127.0.0.1:${port}/?capture=0&mute=1&quality=high${process.env.PERF_QUERY ? `&${process.env.PERF_QUERY}` : ""}`)}, 1)`);
    await sleep(1500);
    for (let i = 0; i < 300 && !(await page.eval<boolean>("!!(window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-mode option'))").catch(() => false)); i++) await sleep(200);
    report.renderer = await page.eval<string>("(() => { const g = document.createElement('canvas').getContext('webgl2'); const d = g && g.getExtension('WEBGL_debug_renderer_info'); return g ? String(d ? g.getParameter(d.UNMASKED_RENDERER_WEBGL) : g.getParameter(g.RENDERER)) : 'no WebGL2'; })()");
    report.userAgent = await page.eval<string>("navigator.userAgent");
    await sleep(3000);
    await sample("menu at rest");
    let back = await page.background();
    await sleep(3000);
    await sample("menu, tab in the background");
    await back();
    await page.shot("menu");
    await page.eval(`(() => {
      const m = document.querySelector('.lobby-mode'); m.value = '5v5'; m.dispatchEvent(new Event('change'));
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create').click(); return 1;
    })()`);
    const until = async (expr: string, what: string, ms = 60000): Promise<void> => {
      const end = Date.now() + ms;
      while (!(await page.eval<boolean>(`!!(${expr})`))) { if (Date.now() > end) throw new Error(`timed out: ${what}`); await sleep(200); }
    };
    await until("window.__cyber.room && document.querySelector('.lobby-start')", "room");
    await page.eval("(document.querySelector('.figure-tile[data-figure=\"sudo\"]')?.click(), 1)");
    await sleep(400);
    await page.eval("(document.querySelector('.lobby-start').click(), 1)");
    const g = "window.__cyber.game()";
    await until(`window.__cyber.inGame && ${g}`, "match");
    await until(`${g}.assetDebug().figures.length === 10 && ${g}.assetDebug().figures.every(f => !f.placeholder)`, "ten figures", 90000);
    report.missingHooks = await page.eval<string[]>(BUCKETS);
    inMatch.on = true;
    const info = await page.eval<{ seat: number; team: string; roster: { seat: number; team: string }[] }>(`(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team })) }; })()`);
    const side = (x: number): number => (info.team === "A" ? x : 240 - x);
    const fwd = info.team === "A" ? 1 : -1;
    const fight = { x: side(114), y: 28.7 };
    const lane = { x: side(100), y: 123.8 };
    const ids = (m: { world: World }, team: string): Entity[] => info.roster.filter((r) => (r.team === info.team) === (team === "own")).map((r) => getEntity(m.world, m.world.players[r.seat].entityId)!);
    // A quiet lane: the own figure alone in the bottom lane, everyone else in the top lane, far out of the picture.
    await stage((m) => {
      const own = getEntity(m.world, m.world.players[info.seat].entityId)!;
      for (const [i, e] of [...ids(m, "own"), ...ids(m, "foe")].entries()) put(e, fight.x + (i % 5) * 1.5, fight.y + Math.floor(i / 5) * 2);
      own.hp = own.maxHp = 60000;
      put(own, lane.x, lane.y);
    });
    await page.eval(`${g}.debugCamera(${lane.x}, ${lane.y}, null, false)`);
    await sleep(3000);
    await sample("quiet lane");
    await page.shot("lane");
    report.laneRender = await page.eval(RENDER_STATS);
    report.laneWorkPerFrame = await page.eval(WORK_COUNTS);
    report.laneMatrixAudit = await page.eval(MATRIX_AUDIT);
    const trials: Record<string, readonly [string, string]> = { skeletons: SKELETON_PER_PART, lights: LIGHTS_ON_DEFAULT_LAYER, occlusion: OCCLUSION_WALKS_BODIES, matrices: FULL_MATRIX_WALK };
    const trial = trials[process.env.PERF_AB ?? ""];
    const inPage = (code: string): string => `(() => { const g = window.__cyber.game(); ${code}; return 1; })()`;
    const sameFrames: Record<string, unknown> = (report.sameFrame = {});
    const compareFrames = async (where: string): Promise<void> => {
      if (!trial) return;
      const ab = await page.eval<{ asIs: string; trial: string } & Record<string, unknown>>(sameFrame(...trial));
      for (const k of ["asIs", "trial"] as const) writeFileSync(join(OUT, `same-frame-${where}-${k}.png`), Buffer.from(ab[k].split(",")[1], "base64"));
      sameFrames[where] = { size: ab.size, control: ab.control, change: ab.change, changeOnly: ab.changeOnly };
      console.log(JSON.stringify(sameFrames[where]));
    };
    // The lane has no fight's effects (trails that sample once per drawing): its frozen moment repeats exactly.
    await compareFrames("lane");
    await profile("quiet lane, profiled");
    // The fight: all ten figures and eight Drones attacking one another in one picture.
    await stage((m) => {
      ids(m, "own").forEach((e, i) => { e.hp = e.maxHp = 60000; put(e, fight.x - fwd * (1.8 + (i % 3) * 1.6), fight.y + (i - 2) * 1.35); });
      ids(m, "foe").forEach((e, i) => { e.hp = e.maxHp = 60000; put(e, fight.x + fwd * (2.2 + (i % 3) * 1.6), fight.y + (i - 2) * 1.35); });
      const mine = m.world.players[info.seat].team === 1 ? 1 : 0;
      for (let i = 0; i < 4; i++) {
        createDrone(m.ctx, m.world, mine, 0, i < 2 ? "melee" : "ranged", fight.x - fwd * (0.4 + i * 0.8), fight.y + (i - 1.5) * 1.1);
        createDrone(m.ctx, m.world, mine === 0 ? 1 : 0, 0, i < 2 ? "melee" : "ranged", fight.x + fwd * (0.8 + i * 0.8), fight.y + (i - 1.5) * 1.1);
      }
      const own = ids(m, "own");
      const foe = ids(m, "foe");
      for (let i = 0; i < 5; i++) {
        submitCommand(m.ctx, m.world, own[i].seat, { type: "attack", targetId: foe[i].id });
        submitCommand(m.ctx, m.world, foe[i].seat, { type: "attack", targetId: own[i].id });
      }
    });
    await page.eval(`${g}.debugCamera(${fight.x}, ${fight.y}, null, false)`);
    await sleep(2500);
    await sample("ten-figure fight");
    await page.shot("fight");
    report.fightRender = await page.eval(RENDER_STATS);
    report.fightWorkPerFrame = await page.eval(WORK_COUNTS);
    report.fightMatrixAudit = await page.eval(MATRIX_AUDIT);
    report.fightProgramLookups = await page.eval(PROGRAM_CHURN);
    if (trial) {
      // The same running fight in both states, alternately, so that load on the machine and the fight's course
      // weigh on both alike.
      const rounds: Record<string, unknown>[] = (report.trialRounds = []);
      for (let i = 0; i < 4; i++) {
        for (const [state, code] of [["trial", trial[0]], ["as is", trial[1]]]) {
          await page.eval(inPage(code));
          await sleep(500);
          await sample(`${state}, round ${i + 1}`, 3);
          rounds.push({ state, work: await page.eval(WORK_COUNTS), lookups: await page.eval(PROGRAM_CHURN) });
        }
      }
      await compareFrames("fight");
    }
    await profile("ten-figure fight, profiled");
    back = await page.background();
    await sleep(3000);
    await sample("match, tab in the background");
    await back();
    // Back in the menu as the end screen's button leaves: nothing of the match may keep running.
    await page.eval("(window.__cyber.game().opts.onLeave(), 1)");
    inMatch.on = false;
    await sleep(3000);
    await sample("menu after the match");
  } finally {
    writeFileSync(join(OUT, "report.json"), JSON.stringify(report, null, 2));
    page.close();
    await vite.close();
    await server.close();
    rmSync(dir, { recursive: true, force: true });
  }
}

main().then(() => process.exit(0), (err) => { console.error(err); process.exit(1); });
