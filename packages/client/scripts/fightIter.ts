// Fast single-camera capture script for District 05-team-fight iterations, quality tiers,
// 10-figure FPS benchmark, rest-of-District regression check, and audio-backed motion film.
//
// Usage (on the build machine):
//   ITER_OUT=tmp/remote-out/iter node packages/client/scripts/fightIter.ts
//   ITER_TIERS=1       also capture medium and low quality tiers of 05-team-fight
//   ITER_BENCH=1       run exact 10-figure + 7-drone FPS/GPU benchmark at 1600x900
//   ITER_DIST_CHECK=1  also capture 03-base, 04-lane, 06-camp, 07-relay on District
//   ITER_SPOTS=a:x:y,b:x:y   with ITER_DIST_CHECK: further held cameras at these map coordinates (spot-<name>.png)
//   ITER_FILM=1        record two films (<=40 s, <=8 MB each) with the game's sound: the fight with ten figures in
//                      the held camera, and the Operative running the whole bottom lane
//   ITER_TEN=1         also capture the fight with a row of all ten figures (readability proof)
//   ITER_TELEGRAPH=1   also capture the fight with Program holograms in play (readability proof)
//   ITER_LANE=1        one still per stop along the whole bottom lane, gate to gate
//   ITER_STRIP=1       24 consecutive frames of a camera travelling along the lane (from x = ITER_STRIP_X, default 104)
//   ITER_BUILD=0       reuse existing LOOK_DIST
import type { ChildProcess } from "node:child_process";
import { spawn, spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, rmSync, statSync, unlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { WebSocket } from "ws";
import type { Entity } from "@cyberlane/sim";
import { createDrone, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import type { Tab } from "./cdp.ts";
import type { StageMatch } from "./lookHud.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder } from "./soundCapture.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const outDir = process.env.ITER_OUT ?? join(repo, "tmp", "remote-out", "iter");
const DIST = process.env.LOOK_DIST ?? join(repo, "tmp", "look-dist");
const RUN_TIERS = process.env.ITER_TIERS === "1";
const RUN_BENCH = process.env.ITER_BENCH === "1";
const RUN_DIST_CHECK = process.env.ITER_DIST_CHECK === "1";
const RUN_FILM = process.env.ITER_FILM === "1";
const RUN_TEN = process.env.ITER_TEN === "1";
const RUN_TELEGRAPH = process.env.ITER_TELEGRAPH === "1";
const RUN_STRIP = process.env.ITER_STRIP === "1";
const RUN_LANE = process.env.ITER_LANE === "1";
/** District's bottom lane between the two gates: its centre line (content/maps/district.json) and the survey stops. */
const LANE_LINE: readonly (readonly [number, number])[] = [[48, 117], [90, 123.8], [120, 125], [150, 123.8], [192, 117]];
const LANE_STOPS = [54, 72, 90, 106, 134, 150, 168, 186];
/** How evenly frames follow each other: the gaps between time stamps (ms), and how many exceed `late`. */
function pacing(stamps: readonly number[], late: number): { frames: number; medianMs: number; p99Ms: number; maxMs: number; late: number } {
  const gaps = stamps.slice(1).map((t, i) => t - stamps[i]).sort((a, b) => a - b);
  const at = (q: number): number => (gaps.length ? Number(gaps[Math.min(gaps.length - 1, Math.floor(gaps.length * q))].toFixed(1)) : 0);
  return { frames: stamps.length, medianMs: at(0.5), p99Ms: at(0.99), maxMs: at(1), late: gaps.filter(g => g > late).length };
}
function laneY(x: number): number {
  for (let i = 1; i < LANE_LINE.length; i++) {
    const [ax, ay] = LANE_LINE[i - 1];
    const [bx, by] = LANE_LINE[i];
    if (x <= bx) return ay + ((by - ay) * (x - ax)) / (bx - ax);
  }
  return LANE_LINE[LANE_LINE.length - 1][1];
}
const GPU = process.env.LOOK_GPU !== "0";
const W = Number(process.env.ITER_WIDTH ?? 1600);
const H = Number(process.env.ITER_HEIGHT ?? 900);
const sleep = (ms: number): Promise<void> => new Promise(r => setTimeout(r, ms));

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let standing: ((m: StageMatch) => void) | null = null;
const hook = (_room: unknown, match: StageMatch): void => {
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
  on(fn: (method: string, params: Record<string, unknown>) => void): void { this.listeners.push(fn); }
  static async open(url: string): Promise<Cdp> {
    const ws = new WebSocket(url, { perMessageDeflate: false, maxPayload: 256 * 1024 * 1024 });
    await new Promise<void>((res, rej) => { ws.once("open", () => res()); ws.once("error", rej); });
    const c = new Cdp(ws);
    const { targetId } = await c.send<{ targetId: string }>("Target.createTarget", { url: "about:blank" });
    const { sessionId } = await c.send<{ sessionId: string }>("Target.attachToTarget", { targetId, flatten: true });
    c.session = sessionId;
    return c;
  }
  async close(): Promise<void> {
    try { await this.send("Target.closeTarget", { targetId: "" }).catch(() => {}); } catch { /* ignore */ }
    this.ws.close();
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
    await sleep(250);
  }
  async mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
    await this.send("Input.dispatchMouseEvent", { type, x, y, button, buttons: button === "left" ? 1 : button === "right" ? 2 : 0, clickCount: type === "mouseMoved" ? 0 : 1 });
  }
  async click(x: number, y: number, button: "left" | "right" = "left"): Promise<void> {
    await this.mouse("mouseMoved", x, y);
    await this.mouse("mousePressed", x, y, button);
    await this.mouse("mouseReleased", x, y, button);
  }
  async clickEl(selector: string): Promise<boolean> {
    const p = await this.eval<{ x: number; y: number } | null>(`(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) return null; e.scrollIntoView({ block: "center" }); const b = e.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()`);
    if (!p) return false;
    await this.click(p.x, p.y);
    await sleep(100);
    return true;
  }
  async key(code: string, key: string, keyCode: number, type: "keyDown" | "keyUp" | "press" = "press"): Promise<void> {
    const ev = { code, key, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
    if (type !== "keyUp") await this.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
    if (type === "press") await sleep(60);
    if (type !== "keyDown") await this.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
  }
}

/** Re-encodes a film that is over the limit of 8 MB at a bitrate that fits; returns its size in bytes. */
function capFilm(mp4Path: string, seconds: number): number {
  let bytes = statSync(mp4Path).size;
  if (bytes <= 7.5 * 1024 * 1024) return bytes;
  const tmpOut = mp4Path + ".reenc.mp4";
  const maxK = Math.min(1800, Math.floor(((7.0 * 8192) / Math.max(1, seconds)) - 140));
  const r = spawnSync("ffmpeg", [
    "-y", "-loglevel", "error", "-i", mp4Path,
    "-c:v", "libx264", "-preset", "slow", "-b:v", `${maxK}k`,
    "-maxrate", `${maxK}k`, "-bufsize", `${maxK * 2}k`,
    "-pix_fmt", "yuv420p", "-c:a", "copy", "-movflags", "+faststart", tmpOut,
  ], { encoding: "utf8" });
  if (r.status === 0 && existsSync(tmpOut)) {
    rmSync(mp4Path, { force: true });
    cpSync(tmpOut, mp4Path);
    rmSync(tmpOut, { force: true });
    bytes = statSync(mp4Path).size;
  }
  return bytes;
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

async function waitFrames(page: Cdp, ms = 1000): Promise<void> {
  await sleep(ms);
  await page.eval("new Promise(r => requestAnimationFrame(() => requestAnimationFrame(() => requestAnimationFrame(r))))");
}

async function runSession(
  server: RunningServer,
  wsUrl: string,
  quality: "high" | "medium" | "low",
  opts: { primary: boolean; bench: boolean; distCheck: boolean; film: boolean },
  report: Record<string, unknown>,
): Promise<void> {
  const page = await Cdp.open(wsUrl);
  await page.send("Runtime.enable");
  await page.send("Page.enable");
  await page.send("Emulation.setFocusEmulationEnabled", { enabled: true });
  if (opts.film) {
    await page.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
  }
  // The staged Operative is placed, never walked: the first-steps prompt would stay in every frame. A player who has
  // walked once does not see it again, and that is the state these captures show.
  await page.send("Page.addScriptToEvaluateOnNewDocument", {
    source: "try { localStorage.setItem('cyberlane.guide.move.v1', '1'); } catch {}",
  });
  await page.size(W, H);

  const extra = process.env.ITER_QUERY ? `&${process.env.ITER_QUERY}` : "";
  const muteParam = opts.film ? "" : "mute=1&";
  await page.navigate(`${server.httpUrl}?${muteParam}quality=${quality}${extra}`);
  await page.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", 20000, "lobby");
  await page.click(200, 120);
  await page.eval(`(() => {
    const n = document.querySelector('.lobby-name'); n.value = 'Kite'; n.dispatchEvent(new Event('input'));
    const m = document.querySelector('.lobby-mode'); m.value = '4v4'; m.dispatchEvent(new Event('change'));
    const p = document.querySelector('.lobby-map'); p.value = 'district'; p.dispatchEvent(new Event('change'));
  })()`);
  await sleep(200);
  await page.clickEl(".menu-tile-settings summary");
  await page.eval("(() => { const c = document.querySelector('.menu-tile-settings input'); if (c && c.checked) c.click(); })()");
  await page.clickEl(".menu-tile-settings summary");
  await page.eval("document.querySelector('.lobby-create').click()");
  await page.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", 8000, "room");
  await page.waitFor("document.querySelectorAll('.figure-tile').length === 10", 15000, "figures");
  await page.clickEl('.figure-tile[data-figure="hush"]');
  await sleep(150);
  await page.eval("document.querySelector('.lobby-start').click()");
  const g = "window.__cyber.game()";
  await page.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 10`, 20000, "match");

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
  await sleep(900);

  const cam = (x: number, y: number, d: number | null = null) => page.eval<void>(`${g}.debugCamera(${x}, ${y}, ${d === null ? "null" : d})`);
  const shot = async (name: string) => {
    const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
    const file = join(outDir, `${name}.png`);
    writeFileSync(file, Buffer.from(r.data, "base64"));
    console.log(`  ${name}.png`);
  };
  // What a readability measurement needs beside a still: the walkable ground per screen cell and where units stand
  // (the showcase figures, which are not entities, come with the walk grid).
  const dumpScene = async (name: string) => {
    const scene = await page.eval<Record<string, unknown>>(`(() => { const d = ${g}.debug(); return { walk: ${g}.debugWalkGrid ? ${g}.debugWalkGrid(4) : null, units: d.entities.filter(e => e.onScreen && (e.kind === 'operative' || e.kind === 'drone' || e.kind === 'neutral')).map(e => ({ sx: e.sx, sy: e.sy, kind: e.kind, team: e.team })) }; })()`);
    writeFileSync(join(outDir, `${name}.json`), JSON.stringify(scene));
  };
  const attackNearest = async () => {
    const t = await page.eval<{ sx: number; sy: number } | null>(`(() => { const d = ${g}.debug(); const es = d.entities.filter(e => (e.kind === 'drone' || e.kind === 'operative' || e.kind === 'neutral') && e.team !== d.team && e.onScreen && e.sy > 90 && e.sy < ${H - 260}); es.sort((a, b) => Math.hypot(a.x - d.predicted.x, a.y - d.predicted.y) - Math.hypot(b.x - d.predicted.x, b.y - d.predicted.y)); return es[0] ? { sx: es[0].sx, sy: es[0].sy } : null; })()`);
    if (!t) return;
    await page.mouse("mouseMoved", t.sx, t.sy);
    await sleep(100);
    await page.click(t.sx, t.sy, "right");
    await page.key("KeyQ", "q", 81, "keyDown");
    await sleep(90);
    await page.key("KeyQ", "q", 81, "keyUp");
    await sleep(50);
    await page.mouse("mouseMoved", 300, 500);
  };

  // Buy Needle on Q (exact look.ts setup)
  await page.key("KeyP", "p", 80);
  await page.waitFor("document.querySelector('.shop') && !document.querySelector('.shop').classList.contains('hidden')", 4000, "shop");
  await page.clickEl('[data-focus="empty-0-up"]');
  await page.waitFor("document.querySelector('[data-offer=needle]:not(:disabled)')", 4000, "needle");
  await page.clickEl('[data-offer="needle"]');
  await page.waitFor(`${g}.programDebug().build.includes('needle')`, 5000, "needle bought");
  await page.key("KeyP", "p", 80);
  await sleep(250);

  // ---- Exact 05-team-fight staging (matches packages/client/scripts/look.ts lines 711-752)
  const mid = { x: 120, y: 125 };
  await stage("team fight", m => {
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
  await waitFrames(page, 2200);
  await attackNearest();
  await sleep(1100);
  await attackNearest();
  await sleep(400);
  await cam(mid.x, mid.y + 0.5);
  await waitFrames(page, 250);

  if (opts.primary) {
    await shot("fight-hud");
    // Hide all UI overlays cleanly (leaving pure 3D WebGL canvas) for exact no-HUD metrics
    await page.eval(`(() => {
      const c = document.querySelector('canvas');
      if (!c || !c.parentElement) return;
      for (const ch of c.parentElement.children) {
        if (ch !== c) ch.style.visibility = 'hidden';
      }
    })()`);
    await waitFrames(page, 80);
    await shot("fight-nohud");
    await dumpScene("fight-nohud");
    await page.eval(`(() => {
      const c = document.querySelector('canvas');
      if (!c || !c.parentElement) return;
      for (const ch of c.parentElement.children) {
        if (ch !== c) ch.style.visibility = '';
      }
    })()`);
    if (RUN_TEN) {
      // Readability verification shot: all 10 unique Operative figures across the reflective wet lane
      // (spread cleanly over bright golden, cyan, and obsidian road columns so each can be spotted at once).
      const allTen = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"];
      await page.eval<number>(`Promise.all(${JSON.stringify(allTen)}.map(id => window.__cyber.figures.request(id))).then(ms => ms.filter(Boolean).length)`);
      await page.eval(`${g}.debugShowcase(${JSON.stringify(allTen)}, ${mid.x}, ${mid.y + 3.4}, 2.35, false)`);
      await cam(mid.x, mid.y + 0.5);
      await waitFrames(page, 600);
      await shot("fight-ten");
      await dumpScene("fight-ten");
      await page.eval(`${g}.debugShowcase(null)`);
    }
    if (RUN_TELEGRAPH) {
      // Readability proof: the fight while at least two Program holograms (zones, telegraphs, shots) are in play.
      const until = Date.now() + 15000;
      let most = 0;
      while (Date.now() < until) {
        const n = await page.eval<number>(`${g}.programDebug().holograms`);
        if (n >= 2 && n >= most) {
          most = n;
          await shot("fight-telegraph");
          await dumpScene("fight-telegraph");
          if (n >= 3) break;
        }
        if (Date.now() % 1100 < 130) await attackNearest();
        await sleep(120);
      }
      report.telegraphHolograms = most;
    }
    if (RUN_LANE) {
      // The whole bottom lane, one still per stop from gate to gate, with the player's Operative standing there (so
      // that the stretch is in vision and its reflection and shadow can be judged).
      const fight = standing;
      standing = m => { const e = self(m); if (e && e.alive) e.hp = e.maxHp; };
      for (const x of LANE_STOPS) {
        const y = laneY(x);
        await stage(`lane ${x}`, m => { put(self(m), x - 3, y - 2.5); });
        await cam(x, y + 0.5);
        await waitFrames(page, 1300);
        await shot(`lane-${String(x).padStart(3, "0")}`);
      }
      await stage("back to the fight", m => { put(self(m), mid.x - 5, mid.y); });
      standing = fight;
      await cam(mid.x, mid.y + 0.5);
      await waitFrames(page, 400);
    }
    if (RUN_STRIP) {
      // Motion evidence without a film: consecutive frames of a camera travelling along the lane at the speed of the
      // film (3.6 m/s at 60 frames a second), one still per frame. A motion check looks for crawl and shimmer in them.
      const stripDir = join(outDir, "strip");
      mkdirSync(stripDir, { recursive: true });
      const from = Number(process.env.ITER_STRIP_X ?? "104");
      for (let i = 0; i < 24; i++) {
        await cam(from + i * 0.06, mid.y + 0.5);
        await page.eval("new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)))");
        const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
        writeFileSync(join(stripDir, `${String(i).padStart(2, "0")}.png`), Buffer.from(r.data, "base64"));
      }
      console.log("  strip/00..23.png");
      await cam(mid.x, mid.y + 0.5);
    }
  } else {
    await shot(`tier-${quality}`);
  }

  // ---- Optional film with the game's sound: the player's Operative runs the whole bottom lane from gate to gate,
  // through the fight, and the camera follows it. The camera is driven inside the page once per animation frame (a
  // camera stepped from this script at 9 Hz was the judder of the earlier film), and the pacing of the game's frames
  // and of the screencast's frames is measured separately, so that a hitch in the film can be told from one in the game.
  if (opts.film) {
    const filmsDir = join(outDir, "films");
    mkdirSync(filmsDir, { recursive: true });
    const cast: number[] = [];
    let filming = false;
    page.on((method, params) => {
      if (filming && method === "Page.screencastFrame") cast.push(((params.metadata as { timestamp?: number } | undefined)?.timestamp ?? 0) * 1000);
    });
    const recorder = new SceneRecorder(page as unknown as Tab, tmp ?? filmsDir, filmsDir, W, H, { width: 1280, height: 720, fps: 30 });
    await page.eval("window.__cyber?.audio?.unlock?.()");

    // The playability film: the staged fight in the held 05-team-fight camera. Only what plays is in it: the match
    // seats eight Operatives, so the film shows eight and their Drones (the ten-figure row is a still).
    {
      await cam(mid.x, mid.y + 0.5);
      await waitFrames(page, 600);
      await recorder.begin("fight-ten");
      const began = Date.now();
      for (let n = 0; Date.now() - began < 18000; n++) {
        await attackNearest();
        if (n % 3 === 1) await page.click(W / 2 + (n % 2 === 0 ? -90 : 90), H / 2 - 40 + (n % 4) * 30, "right");
        await sleep(650);
      }
      const ten = await recorder.finish("fight-ten", "fight-ten", undefined, 19);
      const tenOgg = join(filmsDir, ten.ogg);
      if (existsSync(tenOgg)) unlinkSync(tenOgg);
      report.fightFilm = {
        file: ten.mp4, frames: ten.frames, seconds: Number(ten.loudness.durationSec.toFixed(1)),
        bytes: capFilm(join(filmsDir, ten.mp4), ten.loudness.durationSec), loudness: ten.loudness,
      };
      console.log(`  fight film: ${JSON.stringify(report.fightFilm)}`);
    }
    const fight = standing;
    standing = m => {
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        if (r.seat !== info.seat && Math.hypot(e.x - mid.x, e.y - mid.y) > 11) put(e, mid.x + (r.team === "A" ? -5 : 5), mid.y + ((r.seat % 4) - 1.5) * 2.4);
        if (e.hp < e.maxHp * 0.6) e.hp = e.maxHp * 0.6;
      }
    };
    const start = LANE_STOPS[0];
    const end = LANE_STOPS[LANE_STOPS.length - 1];
    await stage("to the west gate", m => { put(self(m), start, laneY(start) + 1.2); });
    await page.eval(`(() => {
      const g = ${g};
      const line = ${JSON.stringify(LANE_LINE)};
      const laneY = x => { for (let i = 1; i < line.length; i++) { const [ax, ay] = line[i - 1], [bx, by] = line[i]; if (x <= bx) return ay + (by - ay) * (x - ax) / (bx - ax); } return line[line.length - 1][1]; };
      const film = window.__film = { on: true, frames: [], xs: [] };
      const tick = now => {
        if (!film.on) return;
        const p = g.debug().predicted;
        g.debugCamera(p.x + 1.5, laneY(p.x + 1.5) + 0.5, null, true);
        film.frames.push(now);
        film.xs.push(p.x);
        requestAnimationFrame(tick);
      };
      requestAnimationFrame(tick);
    })()`);
    await waitFrames(page, 1200);
    await page.eval("window.__film.frames.length = 0; window.__film.xs.length = 0");
    await recorder.begin("district-lane-travel");
    filming = true;
    const t0 = Date.now();
    while (Date.now() - t0 < 36000) {
      // Whatever of the other side stands on screen: a right-click on it would be an attack order, and the run would
      // stop there until it is dead.
      const at = await page.eval<{ x: number; y: number; foes: { sx: number; sy: number }[] }>(`(() => { const d = ${g}.debug(); const p = d.predicted; return { x: p.x, y: p.y, foes: d.entities.filter(e => e.team !== d.team && e.onScreen).map(e => ({ sx: e.sx, sy: e.sy })) }; })()`);
      if (at.x >= end - 5) break;
      // A right-click on the lane some metres ahead keeps the Operative running along it (61 px per metre across the
      // screen at its centre, 40 px per metre up and down it).
      const ahead = Math.min(end + 2, at.x + 8);
      // Structures stand on the lane's centre line and the waves walk it: the run keeps to the lane's south side, and
      // a click that would still land on a foe moves along the lane, never down into the interface.
      let clickX = W / 2 + (ahead - at.x - 1.5) * 61;
      const clickY = H / 2 + (laneY(ahead) + 2.6 - laneY(at.x + 1.5) - 0.5) * 40;
      for (let tries = 0; tries < 5 && at.foes.some(f => Math.hypot(f.sx - clickX, f.sy - clickY) < 60); tries++) clickX -= 70;
      await page.click(Math.max(W / 2 + 60, clickX), clickY, "right");
      await page.mouse("mouseMoved", 300, 500);
      await sleep(450);
    }
    await sleep(800);
    filming = false;
    const res = await recorder.finish("district-lane-travel", "district-lane-travel", undefined, 39);
    const { frames, xs } = await page.eval<{ frames: number[]; xs: number[] }>("(() => { window.__film.on = false; return { frames: window.__film.frames, xs: window.__film.xs }; })()");
    // Where along the lane the game itself was late with a frame (seconds into the film, the Operative's x, the gap).
    const lateAt = frames.slice(1).flatMap((t, i) => (t - frames[i] > 25 ? [{ sec: Number(((t - frames[0]) / 1000).toFixed(2)), x: Number(xs[i + 1].toFixed(1)), ms: Number((t - frames[i]).toFixed(1)) }] : []));
    standing = fight;
    await page.eval(`${g}.debugCamera(null, 0, null)`);
    const mp4Path = join(filmsDir, res.mp4);
    const oggPath = join(filmsDir, res.ogg);
    if (existsSync(oggPath)) unlinkSync(oggPath);

    const bytes = capFilm(mp4Path, res.loudness.durationSec);
    report.film = {
      file: res.mp4,
      frames: res.frames,
      seconds: Number(res.loudness.durationSec.toFixed(1)),
      bytes,
      loudness: res.loudness,
      gamePacing: pacing(frames, 25),
      gameLateAt: lateAt,
      screencastPacing: pacing(cast, 50),
    };
    console.log(`  film: ${JSON.stringify(report.film)}`);
  }

  // ---- Optional 10-figure + 7-drone FPS benchmark (exact look.ts benchmark)
  if (opts.bench) {
    const node = { x: side(88), y: 26.2 };
    const figures = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"];
    const models = await page.eval<number>(`Promise.all(${JSON.stringify(figures)}.map(id => window.__cyber.figures.request(id))).then(ms => ms.filter(Boolean).length)`);
    if (models !== figures.length) throw new Error(`bench models ${models}/${figures.length}`);
    await cam(mid.x, mid.y + 0.5);
    const wave = await stage("bench wave on bottom fight", m => {
      const drones = (["melee", "ranged", "siege"] as const).flatMap((type, rank) =>
        Array.from({ length: rank === 2 ? 1 : 3 }, (_, i) => {
          const x = mid.x + fwd * (4 - rank * 2.2);
          const y = mid.y - (rank === 2 ? 2.2 : i * 1.9);
          return { drone: createDrone(m.ctx, m.world, myTeam, 1, type, x, y), x, y };
        }));
      standing = _match => {
        for (const { drone, x, y } of drones) { drone.hp = drone.maxHp; put(drone, x, y); }
      };
      return drones.map(d => d.drone);
    });
    void node;
    await page.eval(`${g}.debugGpuTimer(true)`);
    await page.eval(`${g}.debugShowcase(${JSON.stringify(figures)}, ${mid.x}, ${mid.y + 3.2}, 1.5, true)`);
    // Two full rounds of the showcase figures (run, attack, cast, idle) before measuring: what compiles or loads on
    // first use is not part of the steady frame rate.
    await sleep(14000);
    // Frames and time are read in the page in one step (a clock on this side would add the round trip to the
    // window), and every animation frame's time stamp is kept: the pacing tells late frames from a slow average.
    const perf = () => page.eval<Record<string, number>>(`({ ...${g}.perf, at: performance.now() })`);
    await page.eval("(() => { const b = window.__bench = { on: true, stamps: [] }; const tick = t => { if (!b.on) return; b.stamps.push(t); requestAnimationFrame(tick); }; requestAnimationFrame(tick); })()");
    const a = await perf();
    await sleep(10000);
    const b = await perf();
    const stamps = await page.eval<number[]>("(() => { window.__bench.on = false; return window.__bench.stamps; })()");
    const elapsed = (b.at - a.at) / 1000;
    const n = Math.max(1, b.frames - a.frames);
    const gf = b.gpuFrames - a.gpuFrames;
    report.benchmark = {
      quality,
      fps: Number((n / elapsed).toFixed(1)),
      models,
      drones: wave.length,
      jsMsPerFrame: Number(((b.frameMs - a.frameMs) / n).toFixed(2)),
      renderCallMs: Number(((b.renderMs - a.renderMs) / n).toFixed(2)),
      gpuMsPerFrame: gf > 0 ? Number(((b.gpuMs - a.gpuMs) / gf).toFixed(2)) : null,
      drawCalls: Math.round((b.calls - a.calls) / n),
      triangles: Math.round((b.triangles - a.triangles) / n),
      pacing: pacing(stamps, 25),
    };
    console.log(`  benchmark (${quality}): ${JSON.stringify(report.benchmark)}`);
    await page.eval(`${g}.debugShowcase(null)`);
    await page.eval(`${g}.debugGpuTimer(false)`);
    standing = null;
  }

  // ---- Optional check that the rest of District did not break
  if (opts.distCheck) {
    standing = m => { const e = self(m); if (e && e.alive && e.hp < e.maxHp * 0.7) e.hp = e.maxHp * 0.7; };
    // 03-base
    await stage("base", m => { put(self(m), side(13.5), 73.5); });
    await cam(side(19), 70.5);
    await waitFrames(page, 2200);
    await shot("check-03-base");
    // 04-lane
    const node = { x: side(88), y: 26.2 };
    await stage("top lane", m => {
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "melee", node.x + fwd * 7.5, node.y - 2.4 + i * 2.4);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, myTeam, 0, "melee", node.x + fwd * 3.5, node.y - 2.4 + i * 2.4);
      put(self(m), node.x + fwd * 1.5, node.y + 3.6);
    });
    await cam(node.x + fwd * 4, node.y + 1.5);
    await waitFrames(page, 2200);
    await shot("check-04-lane");
    // 06-camp
    const camp = { x: side(73.5), y: 60 };
    await stage("camp", m => { put(self(m), camp.x - fwd * 3.2, camp.y + 2.8); });
    await cam(camp.x, camp.y + 1);
    await waitFrames(page, 2000);
    await shot("check-06-camp");
    // 07-relay
    const relay = { x: 120, y: 47 };
    await stage("relay", m => { put(self(m), relay.x - fwd * 3.2, relay.y + 2.2); });
    await cam(relay.x, relay.y + 0.5);
    await waitFrames(page, 2000);
    await shot("check-07-relay");
    // Extra held cameras for evidence: ITER_SPOTS=name:x:y,name:x:y (map coordinates of the camera's focus).
    for (const spot of (process.env.ITER_SPOTS ?? "").split(",").filter(Boolean)) {
      const [name, x, y] = spot.split(":");
      await stage(name, m => { put(self(m), Number(x) + 1.5, Number(y) + 1); });
      await cam(Number(x), Number(y));
      await waitFrames(page, 2200);
      await shot("spot-" + name);
    }
    standing = null;
  }

  if (page.errors.length) {
    (report.errors as string[]).push(...page.errors);
    console.log(`  errors (${quality}): ${page.errors.slice(0, 3).join(" | ")}`);
  }
  await page.close();
}

async function run(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmp = mkdtempSync(join(tmpdir(), "fight-iter-"));
  const report: Record<string, unknown> = { errors: [] as string[] };
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    if (process.env.ITER_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    const contentDir = join(tmp, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({
      port: 0, speed: 1, staticDir: DIST, logDir: join(tmp, "logs"),
      log: m => { if (m.includes("internal error")) console.error(m); },
      contentDir, hooks: { boundary: hook as never },
    });
    const gpuArgs = GPU ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"] : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
    chrome = spawn(findChrome(), [
      "--headless=new", "--remote-debugging-port=0", `--user-data-dir=${join(tmp, "profile")}`,
      "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--mute-audio",
      "--hide-scrollbars", "--disable-background-timer-throttling", "--disable-renderer-backgrounding",
      "--disable-backgrounding-occluded-windows", `--window-size=${W},${H}`, ...gpuArgs, "about:blank",
    ], { stdio: ["ignore", "ignore", "pipe"], detached: true });
    chromePid = chrome.pid;
    const wsUrl = await new Promise<string>((resolve, reject) => {
      let buf = "";
      const t = setTimeout(() => reject(new Error("Chromium DevTools timeout")), 30000);
      chrome?.stderr?.on("data", (d: Buffer) => {
        buf += String(d);
        const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf);
        if (m) { clearTimeout(t); resolve(m[1]); }
      });
      chrome?.once("exit", code => reject(new Error(`Chromium exited early (${code})`)));
    });

    await runSession(server, wsUrl, "high", { primary: true, bench: RUN_BENCH, distCheck: RUN_DIST_CHECK, film: RUN_FILM }, report);
    if (RUN_TIERS) {
      await runSession(server, wsUrl, "medium", { primary: false, bench: false, distCheck: false, film: false }, report);
      await runSession(server, wsUrl, "low", { primary: false, bench: false, distCheck: false, film: false }, report);
    }
    writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
    return (report.errors as string[]).length ? 1 : 0;
  } finally {
    await server?.close().catch(() => {});
    cleanup();
    void chrome;
  }
}

run().then(c => process.exit(c), e => { console.error(e); cleanup(); process.exit(1); });
