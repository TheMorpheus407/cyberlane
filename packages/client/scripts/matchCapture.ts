// Fast headless capture, benchmark, ablation, mockup, and travelling-film script for matching the target frames
// on both District and Backstreet across high, medium, and low quality tiers.
//
// Usage (run on the build machine):
//   MATCH_OUT=tmp/remote-out/pass1 node packages/client/scripts/matchCapture.ts
//   MATCH_MAPS=district,backstreet   (default: district,backstreet)
//   MATCH_QUALITY=high|medium|low    (default: high)
//   MATCH_BENCH=1                    (run 10-figure + 7-drone FPS/GPU benchmark on District)
//   MATCH_MOCKUP=1                   (also capture alternative camera-pitch mockups without modifying game camera)
//   MATCH_FILMS=1                    (record the 4 short travelling films on District: lane, base, camp, relay)
//   MATCH_QUERY=extra=1              (extra URL query params)
//   MATCH_BUILD=0                    (reuse existing LOOK_DIST)
import type { ChildProcess } from "node:child_process";
import { spawn, spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, unlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { WebSocket } from "ws";
import type { Entity } from "@cyberlane/sim";
import { createDrone, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import type { Tab } from "./cdp.ts";
import type { StageMatch } from "./lookHud.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder, type LoudnessMetrics } from "./soundCapture.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const outDir = process.env.MATCH_OUT ?? join(repo, "tmp", "remote-out", "match");
const DIST = process.env.LOOK_DIST ?? join(repo, "tmp", "look-dist");
const MAPS = (process.env.MATCH_MAPS ?? "district,backstreet").split(",").map(s => s.trim()).filter(Boolean);
const QUALITY = process.env.MATCH_QUALITY ?? "high";
const RUN_BENCH = process.env.MATCH_BENCH === "1";
const RUN_MOCKUP = process.env.MATCH_MOCKUP === "1";
const RUN_FILMS = process.env.MATCH_FILMS === "1" || process.env.MATCH_FILMS === "base";
const BASE_FILMS_ONLY = process.env.MATCH_FILMS === "base";
const RUN_OCCLUSION = process.env.MATCH_OCCLUSION === "1";
const GPU = process.env.LOOK_GPU !== "0";
const W = 1600;
const H = 900;
const sleep = (ms: number): Promise<void> => new Promise(r => setTimeout(r, ms));

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let standing: ((m: StageMatch) => void) | null = null;
let activeMapId = "";
const hook = (_room: unknown, match: StageMatch): void => {
  if (activeMapId && match.ctx.map.id !== activeMapId) return;
  if (standing) standing(match);
  for (const j of jobs.splice(0)) {
    try { j.resolve(j.fn(match)); } catch (e) { j.reject(e); }
  }
};
function stage<T>(what: string, fn: (m: StageMatch) => T): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const t = setTimeout(() => reject(new Error(`stage timeout: ${what}`)), 10000);
    jobs.push({ fn, resolve: v => (clearTimeout(t), resolve(v as T)), reject: e => (clearTimeout(t), reject(e)) });
  });
}
function put(e: Entity, x: number, y: number): void {
  e.x = x; e.y = y; e.prevX = x; e.prevY = y; e.path.length = 0; e.pathIdx = 0;
}

class Cdp {
  private id = 0;
  private readonly pending = new Map<number, { resolve: (v: unknown) => void; reject: (e: Error) => void }>();
  private readonly listeners: ((method: string, params: Record<string, unknown>) => void)[] = [];
  readonly errors: string[] = [];
  private loaded = false;
  session = "";
  private readonly ws: WebSocket;
  private constructor(ws: WebSocket) {
    this.ws = ws;
    ws.once("close", () => {
      for (const p of this.pending.values()) p.reject(new Error("Chromium disconnected"));
      this.pending.clear();
    });
    ws.on("message", data => {
      const msg = JSON.parse(String(data)) as { id?: number; result?: unknown; error?: { message: string }; method?: string; params?: Record<string, unknown> };
      if (msg.id !== undefined) {
        const p = this.pending.get(msg.id);
        if (!p) return;
        this.pending.delete(msg.id);
        if (msg.error) p.reject(new Error(msg.error.message));
        else p.resolve(msg.result);
      } else if (msg.method) {
        const params = msg.params ?? {};
        for (const fn of this.listeners) fn(msg.method, params);
        if (msg.method === "Page.loadEventFired") this.loaded = true;
        if (msg.method === "Runtime.exceptionThrown") this.errors.push(JSON.stringify(params).slice(0, 400));
        if (msg.method === "Runtime.consoleAPICalled" && params.type === "error") {
          this.errors.push((params.args as { value?: unknown; description?: string }[]).map(a => a.value ?? a.description ?? "").join(" ").slice(0, 400));
        }
      }
    });
  }
  on(fn: (method: string, params: Record<string, unknown>) => void): void {
    this.listeners.push(fn);
  }
  static async open(url: string): Promise<Cdp> {
    const ws = new WebSocket(url, { perMessageDeflate: false, maxPayload: 256 * 1024 * 1024 });
    await new Promise<void>((res, rej) => { ws.once("open", () => res()); ws.once("error", rej); });
    const c = new Cdp(ws);
    const { targetId } = await c.send<{ targetId: string }>("Target.createTarget", { url: "about:blank" });
    const { sessionId } = await c.send<{ sessionId: string }>("Target.attachToTarget", { targetId, flatten: true });
    c.session = sessionId;
    return c;
  }
  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}): Promise<T> {
    if (this.ws.readyState !== WebSocket.OPEN) return Promise.reject(new Error("Chromium disconnected"));
    const id = ++this.id;
    const msg: Record<string, unknown> = { id, method, params };
    if (this.session) msg.sessionId = this.session;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      this.ws.send(JSON.stringify(msg));
    });
  }
  async navigate(url: string): Promise<void> {
    this.loaded = false;
    await this.send("Page.navigate", { url });
    const until = Date.now() + 30000;
    while (!this.loaded) {
      if (Date.now() > until) throw new Error("page did not load");
      await sleep(50);
    }
  }
  async eval<T>(expression: string): Promise<T> {
    const r = await this.send<{ result: { value?: T }; exceptionDetails?: { text: string; exception?: { description?: string } } }>(
      "Runtime.evaluate", { expression, returnByValue: true, awaitPromise: true, userGesture: true },
    );
    if (r.exceptionDetails) throw new Error(`page: ${r.exceptionDetails.exception?.description ?? r.exceptionDetails.text}`);
    return r.result.value as T;
  }
  async waitFor(expression: string, ms: number, what: string): Promise<boolean> {
    const until = Date.now() + ms;
    for (;;) {
      if (await this.eval<boolean>(`(() => { try { return !!(${expression}); } catch { return false; } })()`)) return true;
      if (Date.now() > until) { console.log(`  (timeout: ${what})`); return false; }
      await sleep(100);
    }
  }
  async size(w: number, h: number): Promise<void> {
    await this.send("Emulation.setDeviceMetricsOverride", { width: w, height: h, deviceScaleFactor: 1, mobile: false });
    await this.eval("window.dispatchEvent(new Event('resize'))");
    await sleep(300);
  }
  async click(x: number, y: number, button: "left" | "right" = "left"): Promise<void> {
    await this.send("Input.dispatchMouseEvent", { type: "mouseMoved", x, y, button: "none", buttons: 0, clickCount: 0 });
    await this.send("Input.dispatchMouseEvent", { type: "mousePressed", x, y, button, buttons: button === "left" ? 1 : 2, clickCount: 1 });
    await this.send("Input.dispatchMouseEvent", { type: "mouseReleased", x, y, button, buttons: 0, clickCount: 1 });
  }
  async clickEl(selector: string): Promise<boolean> {
    const p = await this.eval<{ x: number; y: number } | null>(`(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) return null; e.scrollIntoView({ block: "center" }); const b = e.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()`);
    if (!p) return false;
    await this.click(p.x, p.y);
    await sleep(100);
    return true;
  }
  async key(code: string, key: string, keyCode: number): Promise<void> {
    const ev = { code, key, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
    await this.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
    await sleep(60);
    await this.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
  }
}

function findChrome(): string {
  for (const c of [process.env.CHROME, "/run/current-system/sw/bin/chromium", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/google-chrome"]) {
    if (c && existsSync(c)) return c;
  }
  throw new Error("no Chromium found");
}

let chromePid: number | undefined;
let tmp: string | undefined;
function cleanup(): void {
  if (chromePid) { try { process.kill(-chromePid, "SIGKILL"); } catch { /* gone */ } }
  if (tmp) rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

async function waitSettle(page: Cdp, ms = 1400): Promise<void> {
  // Let streamed buildings, optics mirror, and reflections settle cleanly before grabbing the still.
  await sleep(ms);
  await page.eval("new Promise(r => requestAnimationFrame(() => requestAnimationFrame(() => requestAnimationFrame(r))))");
}

interface FilmMeta {
  file: string;
  frames: number;
  seconds: number;
  bytes: number;
  loudness: LoudnessMetrics;
}

/**
 * Records a live 1:1 normal-match-speed travelling film with synchronized Web Audio PCM + AAC audio.
 * Hush genuinely walks between walkable waypoints via real move commands (true stride animation, footsteps,
 * rain ambience, live combat SFX, 1:1 match clock, zero teleports) while the camera smoothly glides along.
 */
async function recordAudioFilm(
  page: Cdp,
  recorder: SceneRecorder,
  sceneId: string,
  selfSeat: number,
  waypoints: [number, number][],
  outDirPath: string,
  opts: {
    zoom?: number;
    maxSeconds?: number;
    onWaypoint?: (idx: number) => Promise<void>;
    cameraOffset?: (x: number, y: number) => [number, number];
  } = {},
): Promise<FilmMeta> {
  const zoom = opts.zoom ?? 24;
  const maxSeconds = opts.maxSeconds ?? 34;
  const g = "window.__cyber.game()";
  const [sx, sy] = waypoints[0];
  // Clear any prior client/server move order cleanly BEFORE priming start position so predictor never pulls Hush away.
  await page.eval(`window.__cyber.net.command({ type: "stop" })`);
  await sleep(120);
  await stage(`prime ${sceneId}`, m => {
    const e = getEntity(m.world, m.world.players[selfSeat].entityId);
    if (e) { e.hp = e.maxHp; e.vulnerable = false; put(e, sx, sy); }
  });
  await sleep(150);
  await stage(`prime2 ${sceneId}`, m => {
    const e = getEntity(m.world, m.world.players[selfSeat].entityId);
    if (e) { put(e, sx, sy); }
  });
  const [cx0, cy0] = opts.cameraOffset ? opts.cameraOffset(sx, sy) : [sx, sy];
  await page.eval(`${g}.debugCamera(${cx0.toFixed(2)}, ${cy0.toFixed(2)}, ${zoom}, false)`);
  await waitSettle(page, 1800);

  // Unlock/resume AudioContext if suspended
  await page.eval("window.__cyber?.audio?.unlock?.()");
  await recorder.begin(sceneId);
  const tStart = Date.now();

  for (let i = 1; i < waypoints.length; i++) {
    if ((Date.now() - tStart) / 1000 >= maxSeconds - 1.5) break;
    const [wx, wy] = waypoints[i];
    await page.eval(`window.__cyber.net.command({ type: "move", x: ${wx.toFixed(2)}, y: ${wy.toFixed(2)} })`);
    const segStart = Date.now();
    let arrived = false;
    while (!arrived) {
      const elapsed = (Date.now() - tStart) / 1000;
      if (elapsed >= maxSeconds - 1.2 || (Date.now() - segStart) > 12000) break;
      const pos = await page.eval<{ x: number; y: number }>(
        `(() => { const p = ${g}.debug().predicted; return { x: p.x, y: p.y }; })()`,
      );
      const [fx, fy] = opts.cameraOffset ? opts.cameraOffset(pos.x, pos.y) : [pos.x, pos.y];
      await page.eval(`${g}.debugCamera(${fx.toFixed(2)}, ${fy.toFixed(2)}, ${zoom}, true)`);
      if (Math.hypot(pos.x - wx, pos.y - wy) < 1.35) {
        arrived = true;
        break;
      }
      await sleep(90);
    }
    if (opts.onWaypoint) await opts.onWaypoint(i);
  }
  await sleep(2600);

  const res = await recorder.finish(sceneId, sceneId, undefined, 38);
  const mp4Path = join(outDirPath, res.mp4);
  const oggPath = join(outDirPath, res.ogg);
  if (existsSync(oggPath)) unlinkSync(oggPath);

  // Hard <= 8 MB guard: if CRF 24 exceeds 7.6 MB, re-encode video cleanly with bitrate ceiling while copying AAC audio.
  let bytes = statSync(mp4Path).size;
  if (bytes > 7.6 * 1024 * 1024) {
    const tmpOut = mp4Path + ".reenc.mp4";
    const dur = Math.max(1, res.loudness.durationSec);
    const maxK = Math.min(2000, Math.floor(((7.3 * 8192) / dur) - 140));
    const r = spawnSync("ffmpeg", [
      "-y", "-loglevel", "error", "-i", mp4Path,
      "-c:v", "libx264", "-preset", "medium", "-crf", "26",
      "-maxrate", `${maxK}k`, "-bufsize", `${maxK * 2}k`,
      "-pix_fmt", "yuv420p", "-c:a", "copy", "-movflags", "+faststart", tmpOut,
    ], { encoding: "utf8" });
    if (r.status === 0 && existsSync(tmpOut)) {
      rmSync(mp4Path, { force: true });
      cpSync(tmpOut, mp4Path);
      rmSync(tmpOut, { force: true });
      bytes = statSync(mp4Path).size;
    }
  }
  console.log(`  film ${sceneId}: ${res.frames} frames, ${res.loudness.durationSec.toFixed(1)}s, ${(bytes / 1e6).toFixed(2)} MB, LUFS=${res.loudness.integratedLufs ?? "n/a"}, peak=${res.loudness.samplePeak}`);
  return { file: mp4Path, frames: res.frames, seconds: res.loudness.durationSec, bytes, loudness: res.loudness };
}

function concatMp4s(parts: string[], outPath: string): { seconds: number; bytes: number } {
  const listFile = outPath + ".concat.txt";
  writeFileSync(listFile, parts.map(p => `file '${resolve(p)}'`).join("\n") + "\n");
  const r = spawnSync("ffmpeg", [
    "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", listFile,
    "-c:v", "libx264", "-preset", "veryfast", "-crf", "24", "-pix_fmt", "yuv420p",
    "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart", outPath,
  ], { encoding: "utf8" });
  rmSync(listFile, { force: true });
  if (r.status !== 0) throw new Error(`concatMp4s failed: ${r.stderr}`);
  for (const p of parts) rmSync(p, { force: true });
  const durOut = spawnSync("ffprobe", ["-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", outPath], { encoding: "utf8" });
  return { seconds: Number((Number(durOut.stdout.trim()) || 0).toFixed(1)), bytes: statSync(outPath).size };
}

async function captureMap(
  mapId: "district" | "backstreet",
  server: RunningServer,
  wsUrl: string,
  report: Record<string, unknown>,
): Promise<void> {
  const page = await Cdp.open(wsUrl);
  await page.send("Runtime.enable");
  await page.send("Page.enable");
  await page.send("Emulation.setFocusEmulationEnabled", { enabled: true });
  const needAudio = RUN_FILMS || RUN_OCCLUSION;
  if (needAudio) {
    await page.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
  }
  await page.size(W, H);

  const extra = process.env.MATCH_QUERY ? `&${process.env.MATCH_QUERY}` : "";
  const muteParam = needAudio ? "" : "mute=1&";
  await page.navigate(`${server.httpUrl}?${muteParam}quality=${QUALITY}${extra}`);
  await page.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", 20000, "lobby");
  await page.click(200, 120);
  const mode = mapId === "backstreet" ? "2v2" : "4v4";
  await page.eval(`(() => {
    const n = document.querySelector('.lobby-name'); n.value = 'Kestrel'; n.dispatchEvent(new Event('input'));
    const m = document.querySelector('.lobby-mode'); m.value = '${mode}'; m.dispatchEvent(new Event('change'));
    const p = document.querySelector('.lobby-map'); p.value = '${mapId}'; p.dispatchEvent(new Event('change'));
  })()`);
  await sleep(250);
  await page.clickEl(".menu-tile-settings summary");
  await page.eval("(() => { const c = document.querySelector('.menu-tile-settings input'); if (c && c.checked) c.click(); })()");
  await page.clickEl(".menu-tile-settings summary");
  await page.eval("document.querySelector('.lobby-create').click()");
  await page.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", 8000, "room");
  await page.waitFor("document.querySelectorAll('.figure-tile').length === 10", 15000, "figures");
  await page.clickEl('.figure-tile[data-figure="hush"]');
  await sleep(200);
  await page.eval("document.querySelector('.lobby-start').click()");
  const g = "window.__cyber.game()";
  await page.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 10`, 120000, "match");

  const info = await page.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B" }[] }>(
    `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team })) }; })()`,
  );
  const mine = info.team;
  const myTeam = (mine === "A" ? 0 : 1) as 0 | 1;
  const enemyTeam = (1 - myTeam) as 0 | 1;
  const side = (x: number) => (mine === "A" ? x : 240 - x);
  const fwd = mine === "A" ? 1 : -1;
  const self = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const op = (m: StageMatch, seat: number): Entity => getEntity(m.world, m.world.players[seat].entityId) as Entity;

  await stage("grant credits", m => { for (const p of m.world.players) grantCredits(m.world, p.seat, 2500, "passive"); });
  await page.waitFor(`(() => { const a = ${g}.assetDebug(); return a.library === null || (Object.keys(a.library).length > 0 && Object.values(a.library).every(f => f.state === 'ready' || f.state === 'failed')); })()`, 90000, "figure models");
  await page.waitFor(`${g}.worldDebug().kit !== null`, 60000, "kit");
  await sleep(1000);

  const cam = (x: number, y: number, d: number | null = null) => page.eval<void>(`${g}.debugCamera(${x}, ${y}, ${d === null ? "null" : d})`);
  const shot = async (name: string) => {
    const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
    const file = join(outDir, `${name}.png`);
    writeFileSync(file, Buffer.from(r.data, "base64"));
    console.log(`  ${name}.png`);
  };
  const attackNearest = async () => {
    const t = await page.eval<{ sx: number; sy: number } | null>(`(() => { const d = ${g}.debug(); const es = d.entities.filter(e => (e.kind === 'drone' || e.kind === 'operative' || e.kind === 'neutral') && e.team !== d.team && e.onScreen && e.sy > 90 && e.sy < ${H - 260}); es.sort((a, b) => Math.hypot(a.x - d.predicted.x, a.y - d.predicted.y) - Math.hypot(b.x - d.predicted.x, b.y - d.predicted.y)); return es[0] ? { sx: es[0].sx, sy: es[0].sy } : null; })()`);
    if (!t) return;
    await page.click(t.sx, t.sy, "right");
    await page.key("KeyQ", "q", 81);
    await page.send("Input.dispatchMouseEvent", { type: "mouseMoved", x: 300, y: 500, button: "none", buttons: 0, clickCount: 0 });
  };

  // Buy Needle on Q so casts look lively
  await page.key("KeyP", "p", 80);
  await page.waitFor("document.querySelector('.shop') && !document.querySelector('.shop').classList.contains('hidden')", 4000, "shop");
  await page.clickEl('[data-focus="empty-0-up"]');
  await page.waitFor("document.querySelector('[data-offer=needle]:not(:disabled)')", 4000, "needle");
  await page.clickEl('[data-offer="needle"]');
  await page.waitFor(`${g}.programDebug().build.includes('needle')`, 5000, "needle bought");
  await page.key("KeyP", "p", 80);
  await sleep(300);

  if (mapId === "district") {
    // 1. Base
    await stage("district base", m => { put(self(m), side(13.5), 73.5); });
    await cam(side(19), 70.5);
    await waitSettle(page, 2200);
    await cam(side(19), 70.5);
    await waitSettle(page, 400);
    await shot("district-base");
    if (RUN_MOCKUP) {
      await page.eval(`${g}.debugPose(44, 38, 22)`);
      await waitSettle(page, 600);
      await shot("mockup-district-base-p44");
      await page.eval(`${g}.debugPose(null)`);
    }

    // 2. Lane fight at top outer Node
    standing = m => { const e = self(m); if (e && e.alive && e.hp < e.maxHp * 0.7) e.hp = e.maxHp * 0.7; };
    const node = { x: side(88), y: 26.2 };
    await stage("district lane node", m => {
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "melee", node.x + fwd * 7.5, node.y - 2.4 + i * 2.4);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "ranged", node.x + fwd * 10.5, node.y - 2.4 + i * 2.4);
      createDrone(m.ctx, m.world, enemyTeam, 0, "siege", node.x + fwd * 12.5, node.y);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, myTeam, 0, "melee", node.x + fwd * 3.5, node.y - 2.4 + i * 2.4);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, myTeam, 0, "ranged", node.x - fwd * 0.5, node.y - 3 + i * 3);
      put(self(m), node.x + fwd * 1.5, node.y + 3.6);
    });
    await cam(node.x + fwd * 4, node.y + 1.5);
    await waitSettle(page, 2000);
    await attackNearest();
    await sleep(500);
    await cam(node.x + fwd * 4, node.y + 1.5);
    await waitSettle(page, 300);
    await shot("district-lane");
    if (RUN_MOCKUP) {
      await page.eval(`${g}.debugPose(44, 38, 22)`);
      await waitSettle(page, 600);
      await shot("mockup-district-lane-p44");
      await page.eval(`${g}.debugPose(null)`);
    }

    // Optional Benchmark (exact look.ts setup: 10 figures + 7 drones, 1600x900)
    if (RUN_BENCH) {
      const figures = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"];
      const models = await page.eval<number>(`Promise.all(${JSON.stringify(figures)}.map(id => window.__cyber.figures.request(id))).then(ms => ms.filter(Boolean).length)`);
      if (models !== figures.length) throw new Error(`bench models ${models}/${figures.length}`);
      const prevStanding = standing;
      const wave = await stage("bench wave", m => {
        const drones = (["melee", "ranged", "siege"] as const).flatMap((type, rank) =>
          Array.from({ length: rank === 2 ? 1 : 3 }, (_, i) => {
            const x = node.x + fwd * (5 - rank * 2.2);
            const y = node.y - (rank === 2 ? 2.2 : i * 1.9);
            return { drone: createDrone(m.ctx, m.world, myTeam, 0, type, x, y), x, y };
          }));
        standing = match => {
          prevStanding?.(match);
          for (const { drone, x, y } of drones) { drone.hp = drone.maxHp; put(drone, x, y); }
        };
        return drones.map(d => d.drone);
      });
      await page.eval(`${g}.debugGpuTimer(true)`);
      await page.eval(`${g}.debugShowcase(${JSON.stringify(figures)}, ${node.x + fwd * 4}, ${node.y + 5.2}, 1.5, true)`);
      await sleep(5500);
      const perf = () => page.eval<Record<string, number>>(`({ ...${g}.perf })`);
      const a = await perf();
      const t0 = Date.now();
      await sleep(6000);
      const b = await perf();
      const elapsed = (Date.now() - t0) / 1000;
      const n = Math.max(1, b.frames - a.frames);
      const gf = b.gpuFrames - a.gpuFrames;
      const bench = {
        quality: QUALITY,
        fps: Number((n / elapsed).toFixed(1)),
        models,
        drones: wave.length,
        jsMsPerFrame: Number(((b.frameMs - a.frameMs) / n).toFixed(2)),
        renderCallMs: Number(((b.renderMs - a.renderMs) / n).toFixed(2)),
        gpuMsPerFrame: gf > 0 ? Number(((b.gpuMs - a.gpuMs) / gf).toFixed(2)) : null,
        drawCalls: Math.round((b.calls - a.calls) / n),
        triangles: Math.round((b.triangles - a.triangles) / n),
      };
      report.benchmark = bench;
      console.log(`  benchmark (${QUALITY}):`, JSON.stringify(bench));
      await page.eval(`${g}.debugShowcase(null)`);
      await page.eval(`${g}.debugGpuTimer(false)`);
      standing = prevStanding;
      if (process.env.MATCH_BENCH_ONLY === "1") {
        standing = null;
        (report.errors as string[]).push(...page.errors);
        return;
      }
    }

    // 3. Team fight in bottom lane mid
    const mid = { x: 120, y: 125 };
    await stage("district fight", m => {
      const count = { A: 0, B: 0 };
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        const i = count[r.team]++;
        const dir = r.team === "A" ? -1 : 1;
        put(e, mid.x + dir * (4.2 + (i % 2) * 3.4), mid.y - 4.2 + i * 2.8);
        e.hp = e.maxHp;
      }
      for (const t of [0, 1] as const) {
        const dir = t === 0 ? -1 : 1;
        for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, t, 1, "melee", mid.x + dir * 1.6, mid.y - 1.6 + i * 2.4);
        for (let i = 0; i < 2; i++) createDrone(m.ctx, m.world, t, 1, "ranged", mid.x + dir * 10.5, mid.y - 1.2 + i * 2.4);
      }
    });
    standing = m => {
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        if (Math.hypot(e.x - mid.x, e.y - mid.y) > 11) put(e, mid.x + (r.team === "A" ? -5 : 5), mid.y + ((r.seat % 4) - 1.5) * 2.4);
        if (e.hp < e.maxHp * 0.6) e.hp = e.maxHp * 0.6;
      }
    };
    await cam(mid.x, mid.y + 0.5);
    await waitSettle(page, 2200);
    await attackNearest();
    await sleep(600);
    await cam(mid.x, mid.y + 0.5);
    await waitSettle(page, 300);
    await shot("district-fight");
    if (RUN_MOCKUP) {
      await page.eval(`${g}.debugPose(44, 38, 22)`);
      await waitSettle(page, 600);
      await shot("mockup-district-fight-p44");
      await page.eval(`${g}.debugPose(null)`);
    }

    // 4. Camp 01 / SPOTLESS (park Hush at camp apron first so fog reveals the camp, then wait for all 3 scrub discs)
    const camp = { x: side(73.5), y: 60 };
    standing = m => { const e = self(m); if (e && e.alive) { e.hp = e.maxHp; if (Math.hypot(e.x - camp.x, e.y - camp.y) > 7.5) put(e, camp.x - fwd * 3.0, camp.y + 2.4); } };
    await stage("district camp", m => { put(self(m), camp.x - fwd * 3.0, camp.y + 2.4); });
    await cam(camp.x, camp.y + 1);
    await page.waitFor(`${g}.debug().entities.some(e => e.kind === 'neutral' && Math.hypot(e.x - ${camp.x}, e.y - ${camp.y}) < 6)`, 60000, "camps spawn");
    await waitSettle(page, 1800);
    await attackNearest();
    await sleep(450);
    await cam(camp.x, camp.y + 1);
    await waitSettle(page, 300);
    await shot("district-camp");

    // 4b. Top lane Ally Node combat stretch (05/06 TOP TRANSIT with Ally Node, Hush, and both teams' waves/operatives matching target_lane_b.jpg)
    const laneB = { x: side(88), y: 26.2 };
    await stage("district lane b", m => {
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive || e.id === self(m).id) continue;
        if (r.team === mine) put(e, laneB.x + fwd * 12.2, laneB.y + 0.6);
        else put(e, laneB.x + fwd * (16.5 + (r.seat % 3) * 1.1), laneB.y + 0.8 + ((r.seat % 2) - 0.5) * 1.4);
        e.hp = e.maxHp;
      }
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "melee", laneB.x + fwd * 7.2, laneB.y - 2.0 + i * 2.0);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "ranged", laneB.x + fwd * 11.0, laneB.y - 2.2 + i * 2.2);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, myTeam, 0, "melee", laneB.x + fwd * 4.0, laneB.y - 2.0 + i * 2.0);
      for (let i = 0; i < 2; i++) createDrone(m.ctx, m.world, myTeam, 0, "ranged", laneB.x + fwd * 1.8, laneB.y + 0.8 + i * 1.4);
      put(self(m), laneB.x + fwd * 1.4, laneB.y + 3.6);
    });
    standing = m => {
      const e = self(m);
      if (e && e.alive) {
        e.hp = e.maxHp;
        if (Math.hypot(e.x - laneB.x, e.y - laneB.y) > 8) put(e, laneB.x + fwd * 1.4, laneB.y + 3.6);
      }
    };
    await cam(laneB.x + fwd * 4.5, laneB.y + 1.5);
    await waitSettle(page, 2200);
    await attackNearest();
    await sleep(450);
    await cam(laneB.x + fwd * 4.5, laneB.y + 1.5);
    await waitSettle(page, 300);
    await shot("district-lane-b");

    // 5. Relay (plus SERVICE 22 approach check for SIRENE through-wall reflection occlusion)
    standing = null;
    const relay = { x: 120, y: 47 };
    await page.waitFor(`${g}.debug().tick > 41 * 30`, 60000, "relay open");
    await stage("district relay approach", m => { put(self(m), 107.5, 45.2); });
    await cam(109.5, 45.2);
    await waitSettle(page, 1800);
    await shot("district-service22");
    await stage("district relay", m => { put(self(m), relay.x - fwd * 3.2, relay.y + 2.2); });
    await cam(relay.x, relay.y + 0.5);
    await waitSettle(page, 2000);
    await shot("district-relay");

    // Optional Occlusion cutaway strip (figure + non-local operative walking behind tall 6.7 m foreground roof, behind Core, and behind Wrecker)
    if (RUN_OCCLUSION) {
      const occDir = join(outDir, "occlusion");
      mkdirSync(occDir, { recursive: true });
      const allySeat = info.roster.find(r => r.team === mine && r.seat !== info.seat)?.seat;
      const enemySeat = info.roster.find(r => r.team !== mine)?.seat;
      const capOcc = async (label: string, fx: number, fy: number, cx: number, cy: number, extra?: [number, number, number, number]) => {
        standing = m => {
          const e = self(m); e.hp = e.maxHp; e.vulnerable = false; put(e, fx, fy);
          if (extra && allySeat !== undefined) {
            const a = op(m, allySeat); if (a && a.alive) { a.hp = a.maxHp; put(a, extra[0], extra[1]); }
          }
          if (extra && enemySeat !== undefined) {
            const en = op(m, enemySeat); if (en && en.alive) { en.hp = en.maxHp; put(en, extra[2], extra[3]); }
          }
        };
        await cam(cx, cy, 22);
        await waitSettle(page, 650);
        const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
        writeFileSync(join(occDir, `${label}.png`), Buffer.from(r.data, "base64"));
        console.log(`  occlusion/${label}.png`);
      };
      // Behind tall 7.4 m foreground building roof (longwave-arcade at x=12.4, y=95.0 south of Base A — 2.8 m full roof overlap,
      // positioning BOTH allied BURST BOT and enemy TANK BOT deeply behind the roof to verify magenta + chartreuse X-ray!)
      await capOcc("roof-1-open", side(12.4), 86.2, side(12.4), 90.2);
      await capOcc("roof-2-behind", side(12.0), 89.8, side(12.4), 90.2, [side(10.4), 89.8, side(13.4), 90.2]);
      await capOcc("roof-3-deep", side(12.0), 91.0, side(12.4), 90.2, [side(10.5), 90.9, side(13.3), 91.1]);
      // Behind Team Core on base pad (walking smoothly north behind the Core pylon, with ally beside Core)
      await capOcc("core-1-front", side(23), 78.2, side(23), 75.0);
      await capOcc("core-2-behind", side(23), 72.8, side(23), 75.0, [side(21.4), 73.2, side(25.2), 77.5]);
      await capOcc("core-3-north", side(23), 71.2, side(23), 75.0, [side(21.4), 72.0, side(25.2), 77.5]);
      // Behind live Wrecker in Wrecker pit (120, 102) — stand at pit entrance first so fog-of-war reveals the pit!
      standing = m => { const e = self(m); e.hp = e.maxHp; e.vulnerable = false; put(e, 120, 105.6); };
      await cam(120, 102.0, 22);
      await page.waitFor(`${g}.debug().entities.some(e => Math.hypot(e.x - 120, e.y - 102) < 6 && e.kind !== 'operative')`, 45000, "wrecker spawn");
      await capOcc("wrecker-1-front", 120, 105.6, 120, 102.0);
      await capOcc("wrecker-2-behind", 120, 99.8, 120, 102.0);

      // Live 1:1 audio occlusion clip walking uninterruptedly behind the tall 7.4 m roof, Team Core, and live Wrecker!
      const filmDir = join(outDir, "films");
      mkdirSync(filmDir, { recursive: true });
      const occRec = new SceneRecorder(page as unknown as Tab, join(tmp as string, "occ-work"), filmDir, W, H, { width: 1280, height: 720, fps: 24 });
      mkdirSync(join(tmp as string, "occ-work"), { recursive: true });
      const keepAlive = () => {
        standing = m => {
          const e = self(m);
          e.vulnerable = false;
          e.hp = e.maxHp;
          for (const s of m.world.structures) if (s.alive) s.hp = s.maxHp;
        };
      };
      // Part 1: Walk behind tall 7.4 m longwave-arcade roof (with ally + rival operatives also passing behind roof)
      standing = m => {
        const e = self(m); e.vulnerable = false; e.hp = e.maxHp;
        if (allySeat !== undefined) { const a = op(m, allySeat); if (a && a.alive) { a.hp = a.maxHp; put(a, side(10.5), 90.6); } }
        if (enemySeat !== undefined) { const en = op(m, enemySeat); if (en && en.alive) { en.hp = en.maxHp; put(en, side(13.3), 90.9); } }
      };
      const occ1 = await recordAudioFilm(page, occRec, "_occ-roof", info.seat, [
        [side(12.4), 86.2], [side(12.4), 90.8], [side(12.4), 86.8],
      ], filmDir, {
        zoom: 22,
        maxSeconds: 9,
        cameraOffset: () => [side(12.4), 90.2],
        onWaypoint: async idx => { if (idx === 1) await sleep(900); },
      });
      // Part 2: Walk smoothly around & directly behind Team Core (waypoints clear of 3.2 m Core collision radius!)
      keepAlive();
      const occ2 = await recordAudioFilm(page, occRec, "_occ-core", info.seat, [
        [side(23), 79.0], [side(18.4), 75.0], [side(21.0), 71.2], [side(23.2), 71.2], [side(26.8), 74.8],
      ], filmDir, {
        zoom: 22,
        maxSeconds: 11,
        cameraOffset: () => [side(23), 75.0],
        onWaypoint: async idx => { if (idx === 3) await sleep(900); },
      });
      // Part 3: Walk smoothly behind the live Wrecker (solid Wrecker + X-ray silhouette + yielding Wrecker HP bar)
      keepAlive();
      const occ3 = await recordAudioFilm(page, occRec, "_occ-wrecker", info.seat, [
        [120, 105.6], [117.6, 102.0], [120, 99.6], [122.4, 102.0],
      ], filmDir, {
        zoom: 22,
        maxSeconds: 9,
        cameraOffset: () => [120, 102.0],
        onWaypoint: async idx => { if (idx === 2) await sleep(900); },
      });
      const occOut = join(filmDir, "clip-occlusion.mp4");
      const occStitched = concatMp4s([occ1.file, occ2.file, occ3.file], occOut);
      console.log(`  film clip-occlusion: ${occStitched.seconds}s, ${(occStitched.bytes / 1e6).toFixed(2)} MB`);
      report.films = {
        ...(report.films as Record<string, unknown> | undefined),
        clipOcclusion: {
          file: occOut,
          seconds: occStitched.seconds,
          bytes: occStitched.bytes,
          loudness: occ2.loudness,
        },
      };
    }

    // Optional 4 District travelling films at 1:1 normal match speed with live game audio (lane, base, camp, relay)
    if (RUN_FILMS) {
      const filmDir = join(outDir, "films");
      mkdirSync(filmDir, { recursive: true });
      const workDir = join(tmp as string, "film-work-district");
      mkdirSync(workDir, { recursive: true });
      const rec = new SceneRecorder(page as unknown as Tab, workDir, filmDir, W, H, { width: 1280, height: 720, fps: 24 });
      standing = m => {
        const e = self(m);
        e.vulnerable = false;
        e.hp = e.maxHp;
        for (const s of m.world.structures) if (s.alive) s.hp = s.maxHp;
      };
      const films: Record<string, unknown> = {};
      if (!BASE_FILMS_ONLY) {
        films.districtLane = await recordAudioFilm(page, rec, "film-district-lane", info.seat, [
          [side(64), 29.0], [side(88), 26.2], [120, 25.0], [side(148), 26.2],
        ], filmDir, { zoom: 24, maxSeconds: 26 });
      }
      // Clean scenic perimeter walk around District Base (SHOP, skyline vista, CREDENCE, grates, dock rings, Core — clear of Core foot!)
      films.districtBase = await recordAudioFilm(page, rec, "film-district-base", info.seat, [
        [side(12.5), 78.0], [side(14.0), 70.0], [side(21.5), 65.5], [side(30.5), 70.0], [side(30.0), 79.5], [side(20.5), 82.0], [side(13.5), 76.0],
      ], filmDir, { zoom: 24, maxSeconds: 26 });
      if (!BASE_FILMS_ONLY) {
        // 100% continuous walkable walk into 01 / SPOTLESS, fight scrub discs, and exit north via the west corridor (ZERO teleports!)
        films.districtCamp = await recordAudioFilm(page, rec, "film-district-camp", info.seat, [
          [side(58), 66], [side(61), 60], [side(72.5), 60], [side(61), 60], [side(64), 52], [side(66), 46], [side(78), 46],
        ], filmDir, {
          zoom: 24,
          maxSeconds: 28,
          onWaypoint: async idx => {
            if (idx === 2) {
              await attackNearest();
              await sleep(1400);
            }
          },
        });
        // Walk smoothly past SERVICE 22 -> LONGWAVE RELAY center -> SERVICE 24
        films.districtRelay = await recordAudioFilm(page, rec, "film-district-relay", info.seat, [
          [105, 45], [114, 47], [120, 47], [127, 47], [134, 45.5],
        ], filmDir, { zoom: 24, maxSeconds: 24 });
      }
      report.films = { ...(report.films as Record<string, unknown> | undefined), ...films };
    }
  } else {
    // Backstreet target cameras
    // 1. Base
    await stage("backstreet base", m => { put(self(m), side(13), 41); });
    await cam(side(18), 39);
    await waitSettle(page, 2200);
    await cam(side(18), 39);
    await waitSettle(page, 400);
    await shot("backstreet-base");

    // 2. Lane fight at outer Node (keep spawned lane wave alive during settle so combat reads clearly)
    const node = { x: side(101), y: 42 };
    const laneWave = await stage("backstreet lane", m => {
      const ds: Entity[] = [];
      for (let i = 0; i < 3; i++) ds.push(createDrone(m.ctx, m.world, enemyTeam, 0, "melee", node.x + fwd * 7.2, node.y - 2.4 + i * 2.4));
      for (let i = 0; i < 3; i++) ds.push(createDrone(m.ctx, m.world, enemyTeam, 0, "ranged", node.x + fwd * 10.2, node.y - 2.4 + i * 2.4));
      ds.push(createDrone(m.ctx, m.world, enemyTeam, 0, "siege", node.x + fwd * 12.0, node.y));
      for (let i = 0; i < 3; i++) ds.push(createDrone(m.ctx, m.world, myTeam, 0, "melee", node.x + fwd * 3.5, node.y - 2.4 + i * 2.4));
      for (let i = 0; i < 2; i++) ds.push(createDrone(m.ctx, m.world, myTeam, 0, "ranged", node.x - fwd * 0.5, node.y - 2.0 + i * 4.0));
      put(self(m), node.x + fwd * 1.5, node.y + 3.4);
      return ds;
    });
    standing = m => {
      const e = self(m);
      if (e && e.alive) {
        if (e.hp < e.maxHp * 0.7) e.hp = e.maxHp * 0.7;
        if (Math.hypot(e.x - node.x, e.y - node.y) > 9) put(e, node.x + fwd * 1.5, node.y + 3.2);
      }
      for (const d of laneWave) if (d.alive && d.hp < d.maxHp * 0.5) d.hp = d.maxHp * 0.5;
    };
    await cam(node.x + fwd * 4, node.y + 1.0);
    await waitSettle(page, 2200);
    await attackNearest();
    await sleep(500);
    await cam(node.x + fwd * 4, node.y + 1.0);
    await waitSettle(page, 300);
    await shot("backstreet-lane");

    // 3. Team fight at mid (keep both teams and lane drones actively clashing inside the viewport!)
    const mid = { x: 120, y: 42 };
    const fightWave = await stage("backstreet fight", m => {
      const count = { A: 0, B: 0 };
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        const i = count[r.team]++;
        const dir = r.team === "A" ? -1 : 1;
        put(e, mid.x + dir * (3.6 + i * 2.4), mid.y - 2.2 + i * 3.2);
        e.hp = e.maxHp;
      }
      const ds: Entity[] = [];
      for (const t of [0, 1] as const) {
        const dir = t === 0 ? -1 : 1;
        for (let i = 0; i < 3; i++) ds.push(createDrone(m.ctx, m.world, t, 0, "melee", mid.x + dir * 1.8, mid.y - 2.0 + i * 2.0));
        for (let i = 0; i < 2; i++) ds.push(createDrone(m.ctx, m.world, t, 0, "ranged", mid.x + dir * 8.5, mid.y - 1.5 + i * 3.0));
      }
      return ds;
    });
    standing = m => {
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        if (Math.hypot(e.x - mid.x, e.y - mid.y) > 9.5) put(e, mid.x + (r.team === "A" ? -4.2 : 4.2), mid.y + ((r.seat % 2) - 0.5) * 3.0);
        if (e.hp < e.maxHp * 0.65) e.hp = e.maxHp * 0.65;
      }
      for (const d of fightWave) if (d.alive && d.hp < d.maxHp * 0.5) d.hp = d.maxHp * 0.5;
    };
    await cam(mid.x, mid.y + 0.5);
    await waitSettle(page, 2200);
    await attackNearest();
    await sleep(500);
    await cam(mid.x, mid.y + 0.5);
    await waitSettle(page, 300);
    await shot("backstreet-fight");
    if (RUN_MOCKUP) {
      await page.eval(`${g}.debugPose(44, 38, 22)`);
      await waitSettle(page, 600);
      await shot("mockup-backstreet-fight-p44");
      await page.eval(`${g}.debugPose(null)`);
    }

    // 4. Side alley (SERVICE 01 — keep local Hush standing cleanly in the wet alley to verify alley readability)
    standing = m => {
      const e = self(m);
      if (e && e.alive) {
        e.hp = e.maxHp;
        if (Math.hypot(e.x - side(79), e.y - 24) > 2.2) put(e, side(79), 24);
      }
    };
    await stage("backstreet alley", m => { put(self(m), side(79), 24); });
    await cam(side(79), 25);
    await waitSettle(page, 2200);
    await cam(side(79), 25);
    await waitSettle(page, 300);
    await shot("backstreet-alley");

    // 4b. Backstreet southern roadside edge inspection (verifies continuous south curb, sidewalk, props, low roofs)
    standing = m => {
      const e = self(m);
      if (e && e.alive) {
        e.hp = e.maxHp;
        if (Math.hypot(e.x - side(104), e.y - 48.0) > 2.2) put(e, side(104), 48.0);
      }
    };
    await stage("backstreet south", m => { put(self(m), side(104), 48.0); });
    await cam(side(104), 46.8);
    await waitSettle(page, 1800);
    await cam(side(104), 46.8);
    await waitSettle(page, 300);
    await shot("backstreet-south");

    // Optional 2 Backstreet travelling films at 1:1 normal match speed with live game audio (lane, base)
    if (RUN_FILMS) {
      const filmDir = join(outDir, "films");
      mkdirSync(filmDir, { recursive: true });
      const workDir = join(tmp as string, "film-work-backstreet");
      mkdirSync(workDir, { recursive: true });
      const rec = new SceneRecorder(page as unknown as Tab, workDir, filmDir, W, H, { width: 1280, height: 720, fps: 24 });
      standing = m => {
        const e = self(m);
        e.vulnerable = false;
        e.hp = e.maxHp;
        for (const s of m.world.structures) if (s.alive) s.hp = s.maxHp;
      };
      const films: Record<string, unknown> = {};
      if (!BASE_FILMS_ONLY) {
        // Drift gently between y=41 and y=46.5 so BOTH the lit north curb AND the newly dressed southern curb/sidewalk show in motion!
        films.backstreetLane = await recordAudioFilm(page, rec, "film-backstreet-lane", info.seat, [
          [side(66), 41.5], [side(96), 44.5], [120, 46.2], [side(146), 42.5], [side(168), 40.5],
        ], filmDir, { zoom: 24, maxSeconds: 26 });
      }
      // Clean scenic perimeter walk around Backstreet Base (SHOP, skyline vista, CREDENCE, grates, dock rings, Core — clear of Core foot!)
      films.backstreetBase = await recordAudioFilm(page, rec, "film-backstreet-base", info.seat, [
        [side(12.5), 45.5], [side(13.8), 37.5], [side(21.0), 33.5], [side(29.5), 37.5], [side(29.5), 46.5], [side(20.5), 49.0], [side(13.5), 44.0],
      ], filmDir, { zoom: 24, maxSeconds: 26 });
      report.films = { ...(report.films as Record<string, unknown> | undefined), ...films };
    }
  }

  standing = null;
  (report.errors as string[]).push(...page.errors);
}

async function run(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmp = mkdtempSync(join(tmpdir(), "match-cap-"));
  const report: Record<string, unknown> = { quality: QUALITY, maps: MAPS, errors: [] as string[] };
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    if (process.env.MATCH_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    const contentDir = join(tmp, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    const balPath = join(contentDir, "balance.json");
    const bal = JSON.parse(readFileSync(balPath, "utf8")) as {
      camps?: Record<string, unknown>;
      objectives: { relay: Record<string, unknown>; wrecker?: Record<string, unknown> };
    };
    if (bal.camps) bal.camps.firstSpawnSeconds = 26;
    bal.objectives.relay.firstSeconds = 36;
    bal.objectives.relay.captureSeconds = 14;
    if (bal.objectives.wrecker) bal.objectives.wrecker.firstSpawnSeconds = 42;
    writeFileSync(balPath, JSON.stringify(bal, null, 2));

    server = await startServer({
      port: 0, speed: 1, staticDir: DIST, logDir: join(tmp, "logs"),
      log: msg => { if (msg.includes("internal error")) console.error(msg); },
      contentDir, hooks: { boundary: hook as never },
    });

    const gpuArgs = GPU
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
    chrome = spawn(
      findChrome(),
      [
        "--headless=new", "--remote-debugging-port=0", `--user-data-dir=${join(tmp, "profile")}`,
        "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--mute-audio", "--hide-scrollbars",
        "--autoplay-policy=no-user-gesture-required",
        "--disable-background-timer-throttling", "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows",
        `--window-size=${W},${H}`, ...gpuArgs, "about:blank",
      ],
      { stdio: ["ignore", "ignore", "pipe"], detached: true },
    );
    chromePid = chrome.pid;
    const wsUrl = await new Promise<string>((resolve, reject) => {
      let buf = "";
      const t = setTimeout(() => reject(new Error("Chrome DevTools timeout")), 30000);
      chrome?.stderr?.on("data", (d: Buffer) => {
        buf += String(d);
        const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf);
        if (m) { clearTimeout(t); resolve(m[1]); }
      });
      chrome?.once("exit", code => reject(new Error(`Chrome exited ${code}`)));
    });

    for (const mapId of MAPS) {
      if (mapId !== "district" && mapId !== "backstreet") throw new Error(`unknown map ${mapId}`);
      activeMapId = mapId;
      console.log(`=== ${mapId} (${QUALITY}) ===`);
      await captureMap(mapId, server, wsUrl, report);
    }

    writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2) + "\n");
    const errs = report.errors as string[];
    if (errs.length) console.log("page errors:", errs.slice(0, 5));
    return errs.length ? 1 : 0;
  } finally {
    await server?.close().catch(() => {});
    cleanup();
  }
}

run().then(code => process.exit(code), err => { console.error(err); cleanup(); process.exit(1); });
