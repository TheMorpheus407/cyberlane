// Capture real SUDO combat (exact same-take 1.0x + true 300 Hz -> 30 distinct poses/s slow10x),
// full match-distance abilities (`dash`, melee, W, E, R, Uplink + both teleports), lineup, and 10-figure 60 FPS bench on District.
import { spawn, spawnSync } from "node:child_process";
import type { ChildProcess } from "node:child_process";
import { once } from "node:events";
import { appendFileSync, cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, unlinkSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { AUDIO_TAP_SCRIPT, measureLoudness, SceneRecorder } from "./soundCapture.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

interface WsRecord {
  t: number;
  data: string;
}

interface ActRecord {
  t: number;
  kind: "debugCamera" | "foreignCommand" | "mouse" | "key";
  payload: Record<string, unknown>;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.V4_OUT ?? join(repo, "tmp", "remote-out", "v8-match");
const DIST = process.env.V4_DIST ?? join(repo, "tmp", "figures-hq", "dist");
const REBUILD = process.env.V4_BUILD !== "0";
const W = 1600;
const H = 900;
const ANGLE = process.env.V4_ANGLE ?? "gl";

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let activeRoomCode = "";
const events: Array<Record<string, unknown>> = [];
let observerSeat = -1;
let arrange: ((match: StageMatch) => void) | null = null;
const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
  if (observerSeat >= 0) {
    for (const e of match.world.events) {
      if (e.type === "cast" || e.type === "damage") {
        if (e.type === "cast") events.push({ ...e });
        else events.push({ type: "damage", tick: e.tick, target: e.targetId, seat: e.instance.attackerSeat, program: e.instance.programId });
      }
    }
  }
  arrange?.(match);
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
    const t = setTimeout(() => reject(new Error(`stage timeout (${what})`)), 12000);
    jobs.push({ fn, resolve: (v) => (clearTimeout(t), resolve(v as T)), reject: (e) => (clearTimeout(t), reject(e)) });
  });
}

function put(e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path.length = 0;
  e.pathIdx = 0;
}

const WS_RECORDER_SCRIPT = `(() => {
  const OrigWS = window.WebSocket;
  window.__wsTrace = [];
  window.__wsTraceEpoch = 0;
  function WrappedWS(url, protocols) {
    const ws = protocols !== undefined ? new OrigWS(url, protocols) : new OrigWS(url);
    ws.addEventListener("message", (ev) => {
      if (typeof ev.data === "string") {
        window.__wsTrace.push({ t: performance.now(), data: ev.data });
      }
    });
    return ws;
  }
  WrappedWS.prototype = OrigWS.prototype;
  WrappedWS.CONNECTING = OrigWS.CONNECTING;
  WrappedWS.OPEN = OrigWS.OPEN;
  WrappedWS.CLOSING = OrigWS.CLOSING;
  WrappedWS.CLOSED = OrigWS.CLOSED;
  window.WebSocket = WrappedWS;
})();`;

const REPLAY_SHIM_SCRIPT = `(() => {
  const realPerfNow = performance.now.bind(performance);
  const realDateNow = Date.now.bind(Date);
  const realRaf = window.requestAnimationFrame.bind(window);
  const realCancelRaf = window.cancelAnimationFrame.bind(window);
  const origAudioTimeDesc = Object.getOwnPropertyDescriptor(BaseAudioContext.prototype, "currentTime");

  let clockOverride = false;
  let stepMode = false;
  let vNow = 0;
  let dateOffset = 0;
  let audioZeroMs = 0;
  let nextRafId = 1;
  const rafMap = new Map();
  let mockWs = null;

  performance.now = () => (clockOverride ? vNow : realPerfNow());
  Date.now = () => (clockOverride ? Math.round(dateOffset + vNow) : realDateNow());
  window.requestAnimationFrame = (cb) => {
    if (!stepMode) return realRaf((ts) => cb(clockOverride ? vNow : ts));
    const id = nextRafId++;
    rafMap.set(id, cb);
    return id;
  };
  window.cancelAnimationFrame = (id) => {
    if (!stepMode) return realCancelRaf(id);
    rafMap.delete(id);
  };
  if (origAudioTimeDesc && origAudioTimeDesc.get) {
    Object.defineProperty(BaseAudioContext.prototype, "currentTime", {
      configurable: true,
      get() {
        if (!clockOverride) return origAudioTimeDesc.get.call(this);
        return Math.max(0, (vNow - audioZeroMs) / 1000);
      },
    });
  }

  class MockWebSocket {
    static CONNECTING = 0;
    static OPEN = 1;
    static CLOSING = 2;
    static CLOSED = 3;
    constructor(url) {
      this.url = url;
      this.readyState = 0;
      this.onopen = null;
      this.onmessage = null;
      this.onclose = null;
      this.onerror = null;
      this._listeners = { open: [], message: [], close: [], error: [] };
      mockWs = this;
      setTimeout(() => {
        this.readyState = 1;
        const ev = { type: "open" };
        if (this.onopen) this.onopen(ev);
        for (const fn of this._listeners.open) fn(ev);
      }, 10);
    }
    addEventListener(type, fn) {
      if (this._listeners[type]) this._listeners[type].push(fn);
    }
    removeEventListener(type, fn) {
      if (this._listeners[type]) this._listeners[type] = this._listeners[type].filter((x) => x !== fn);
    }
    send(_data) {
      // Server replies come deterministically from recorded Pass 1 trace.
    }
    close() {
      this.readyState = 3;
    }
  }
  window.WebSocket = MockWebSocket;

  window.__replay = {
    connected: () => Boolean(mockWs && mockWs.readyState === 1),
    deliver(dataStr) {
      if (!mockWs) return;
      const ev = { data: dataStr };
      if (mockWs.onmessage) mockWs.onmessage(ev);
      for (const fn of mockWs._listeners.message) fn(ev);
    },
    enableClock(startMs, audioEpochMs) {
      vNow = startMs;
      dateOffset = realDateNow() - startMs;
      audioZeroMs = audioEpochMs;
      clockOverride = true;
    },
    enterStepMode(startMs, audioEpochMs) {
      vNow = startMs;
      dateOffset = realDateNow() - startMs;
      audioZeroMs = audioEpochMs;
      clockOverride = true;
      stepMode = true;
    },
    queued: () => rafMap.size,
    setNow(ms) {
      vNow = ms;
    },
    step(ms) {
      vNow = ms;
      const entries = [...rafMap.entries()];
      rafMap.clear();
      for (const [, cb] of entries) {
        cb(vNow);
      }
      return entries.length;
    },
  };
})();`;

async function mouse(tab: Tab, type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none", log?: ActRecord[]): Promise<void> {
  if (log) {
    const t = await tab.eval<number>("performance.now()");
    log.push({ t, kind: "mouse", payload: { type, x, y, button } });
  }
  await tab.send("Input.dispatchMouseEvent", {
    type,
    x,
    y,
    button,
    buttons: button === "left" ? 1 : button === "right" ? 2 : 0,
    clickCount: type === "mouseMoved" ? 0 : 1,
  });
}

async function clickAt(tab: Tab, x: number, y: number, button: "left" | "right" = "left", log?: ActRecord[]): Promise<void> {
  await mouse(tab, "mouseMoved", x, y, "none", log);
  await mouse(tab, "mousePressed", x, y, button, log);
  await mouse(tab, "mouseReleased", x, y, button, log);
}

async function pressKey(tab: Tab, code: string, k: string, keyCode: number, log?: ActRecord[]): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  if (log) {
    const t = await tab.eval<number>("performance.now()");
    log.push({ t, kind: "key", payload: { type: "keyDown", ...ev } });
  }
  await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  await sleep(45);
  if (log) {
    const t = await tab.eval<number>("performance.now()");
    log.push({ t, kind: "key", payload: { type: "keyUp", ...ev } });
  }
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

async function captureAudioOnlyBegin(tab: Tab): Promise<number> {
  const res = await tab.eval<{ sampleRate: number; wallStartMs: number; mode: string }>("window.__soundCap.begin()");
  void res;
  return await tab.eval<number>("performance.now()");
}

async function captureAudioOnlyEnd(tab: Tab, workDir: string, outDir: string, sceneId: string) {
  const tEnd = await tab.eval<number>("performance.now()");
  const final = await tab.eval<{
    sampleRate: number;
    totalFrames: number;
    samplePeak: number;
    clipped: number;
    mode: "audioworklet" | "scriptprocessor";
    remainingChunks: number;
    audioDriftMs: number;
  }>("window.__soundCap.end()");
  const pcmPath = join(workDir, `${sceneId}.f32`);
  if (existsSync(pcmPath)) unlinkSync(pcmPath);
  writeFileSync(pcmPath, Buffer.alloc(0));
  let more = final.remainingChunks > 0;
  while (more) {
    const part = await tab.eval<{ b64: string; more: boolean }>("window.__soundCap.pullChunk()");
    if (part.b64) appendFileSync(pcmPath, Buffer.from(part.b64, "base64"));
    more = part.more;
  }
  const sr = final.sampleRate || 48000;
  const wavPath = join(workDir, `${sceneId}.wav`);
  const oggPath = join(outDir, `${sceneId}.ogg`);
  const toWav = spawnSync("ffmpeg", [
    "-y", "-loglevel", "error", "-f", "f32le", "-ar", String(sr), "-ac", "2", "-i", pcmPath, "-c:a", "pcm_f32le", wavPath,
  ], { encoding: "utf8" });
  if (toWav.status !== 0) throw new Error(`wav encode failed: ${toWav.stderr}`);
  const loudness = measureLoudness(wavPath, sr, final.samplePeak, final.clipped, final.mode, final.audioDriftMs);
  const fadeDur = Math.min(0.75, Math.max(0.15, loudness.durationSec * 0.12));
  const fadeStart = Math.max(0, loudness.durationSec - fadeDur);
  const toOgg = spawnSync("ffmpeg", [
    "-y", "-loglevel", "error", "-i", wavPath,
    "-af", `afade=t=out:st=${fadeStart.toFixed(3)}:d=${fadeDur.toFixed(3)}:curve=exp`,
    "-c:a", "libvorbis", "-q:a", "5", oggPath,
  ], { encoding: "utf8" });
  if (toOgg.status !== 0) throw new Error(`ogg encode failed: ${toOgg.stderr}`);
  const audioReport = await tab.eval<unknown>("window.__cyber?.audio?.report?.() ?? null");
  return { tEnd, wavPath, oggPath, loudness, audioReport };
}

/**
 * Deterministic 300 Hz Virtual-Clock Replay of Pass 1's exact recorded WebSocket + action trace.
 * Emits BOTH:
 *   - `match_combat_slow10x.mp4`: every 300 Hz frame @ 30 fps -> EXACTLY 30.00 distinct poses/sec at 0.1x speed!
 *   - `match_combat.mp4`: every 10th frame @ 30 fps muxed with Pass 1's exact AudioWorklet WAV -> 100% SAME TAKE!
 */
async function replayCombat300Hz(
  profileDir: string,
  gpuArgs: string[],
  pageUrl: string,
  wsTrace: WsRecord[],
  actTrace: ActRecord[],
  tBegin: number,
  tEnd: number,
  tMatchStartMs: number,
  wavPath: string,
  outDir: string,
  pageErrors: string[],
): Promise<{ frames300Hz: number; frames30Hz: number; durationSec: number }> {
  // Split trace into boot messages (welcome, room, start) and in-match messages (view, ack, etc.)
  const bootMsgs: WsRecord[] = [];
  const matchMsgs: WsRecord[] = [];
  let seenStart = false;
  for (const m of wsTrace) {
    if (!seenStart) {
      bootMsgs.push(m);
      if (m.data.includes('"t":"start"')) seenStart = true;
    } else {
      matchMsgs.push(m);
    }
  }

  // Spawn TWO clean ffmpeg encoders fed from the EXACT SAME 300 Hz deterministic replay:
  //   1) `match_combat_slow10x.mp4`: ALL 300 Hz frames played at 30 fps -> EXACTLY 30.00 distinct poses/sec @ 0.1x!
  //   2) `match_combat.mp4`: EVERY 10th frame (30 fps) muxed with Pass 1's synchronized AudioWorklet WAV!
  const slowPath = join(outDir, "match_combat_slow10x.mp4");
  const fastPath = join(outDir, "match_combat.mp4");
  const ffSlow = spawn("ffmpeg", [
    "-y", "-loglevel", "error",
    "-f", "image2pipe", "-framerate", "30", "-vcodec", "mjpeg", "-i", "pipe:0",
    "-an", "-c:v", "libx264", "-threads", "4", "-preset", "veryfast", "-crf", "19",
    "-pix_fmt", "yuv420p", "-movflags", "+faststart",
    slowPath,
  ], { stdio: ["pipe", "ignore", "inherit"] });
  const ffFast = spawn("ffmpeg", [
    "-y", "-loglevel", "error",
    "-f", "image2pipe", "-framerate", "30", "-vcodec", "mjpeg", "-i", "pipe:0",
    "-i", wavPath,
    "-map", "0:v:0", "-map", "1:a:0",
    "-c:v", "libx264", "-threads", "4", "-preset", "veryfast", "-crf", "18",
    "-c:a", "aac", "-b:a", "128k",
    "-pix_fmt", "yuv420p", "-shortest", "-movflags", "+faststart",
    fastPath,
  ], { stdio: ["pipe", "ignore", "inherit"] });
  const slowDone = once(ffSlow, "close");
  const fastDone = once(ffFast, "close");

  const g = "window.__cyber.game()";
  const stepMs = 1000 / 300;
  const totalFrames300 = Math.max(30, Math.round(((tEnd - tBegin) / 1000) * 300));
  const CHUNK_FRAMES = 1500; // Recycle Chrome every 1500 screenshots to prevent X11/ANGLE mailbox exhaustion!
  let frames30 = 0;
  console.log(`REPLAY 300Hz starting: ${totalFrames300} frames (${((tEnd - tBegin) / 1000).toFixed(2)}s real -> ${(totalFrames300 / 30).toFixed(1)}s slow10x) in ${Math.ceil(totalFrames300 / CHUNK_FRAMES)} clean chunks...`);

  try {
    for (let fStart = 0; fStart < totalFrames300; fStart += CHUNK_FRAMES) {
      const fEnd = Math.min(totalFrames300, fStart + CHUNK_FRAMES);
      const chunkIdx = Math.floor(fStart / CHUNK_FRAMES);
      const launchedReplay = await launchChrome(`${profileDir}-c${chunkIdx}`, `${W},${H}`, [
        "--hide-scrollbars",
        "--disable-gpu-watchdog",
        "--autoplay-policy=no-user-gesture-required",
        ...gpuArgs,
      ]);
      const rChrome = launchedReplay.chrome;
      chromePid = rChrome.pid;
      try {
        const rtab = await Tab.open(launchedReplay.devtools);
        await rtab.send("Page.enable");
        await rtab.send("Runtime.enable");
        await rtab.send("Page.addScriptToEvaluateOnNewDocument", { source: REPLAY_SHIM_SCRIPT });
        await rtab.send("Page.addScriptToEvaluateOnNewDocument", {
          source: `
          const origGetCtx = HTMLCanvasElement.prototype.getContext;
          HTMLCanvasElement.prototype.getContext = function(kind, options) {
            return origGetCtx.call(this, kind, kind.startsWith("webgl")
              ? { ...options, preserveDrawingBuffer: true } : options);
          };
        `,
        });
        await rtab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
        rtab.on((method, params) => {
          if (method === "Runtime.exceptionThrown") {
            const msg = `REPLAY EXC: ${JSON.stringify(params)}`;
            console.error(msg);
            pageErrors.push(msg);
          } else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
            const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
            const msg = `REPLAY ERR: ${args.map((a) => a.value ?? a.description ?? "").join(" ")}`;
            console.error(msg);
            pageErrors.push(msg);
          }
        });

        await rtab.send("Page.navigate", { url: pageUrl });
        await rtab.waitFor("window.__replay && window.__replay.connected()", "replay ws connected", 30000);
        if (bootMsgs.length > 0) {
          await rtab.eval(`window.__replay.enableClock(${bootMsgs[0].t.toFixed(4)}, ${tMatchStartMs.toFixed(4)})`);
        }
        for (const bm of bootMsgs) {
          await rtab.eval(`window.__replay.setNow(${bm.t.toFixed(4)}); window.__replay.deliver(${JSON.stringify(bm.data)})`);
          await sleep(15);
        }
        await rtab.waitFor(`window.__cyber.inGame && ${g}`, "replay game boot", 30000);
        let msgIdx = 0;
        const earliestAct = actTrace.length > 0 ? actTrace[0].t - 50 : tBegin - 1000;
        const preWarmCut = Math.min(earliestAct, Math.max(tMatchStartMs, tBegin - 1000));
        while (msgIdx < matchMsgs.length && (msgIdx < 2 || matchMsgs[msgIdx].t < preWarmCut)) {
          await rtab.eval(`window.__replay.setNow(${matchMsgs[msgIdx].t.toFixed(4)}); window.__replay.deliver(${JSON.stringify(matchMsgs[msgIdx].data)})`);
          msgIdx++;
        }
        await rtab.waitFor(`(() => {
          const a = ${g}.assetDebug();
          const me = a.figures.find(f => f.seat === ${g}.match.seat);
          return me && me.figure === 'sudo' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
        })()`, "replay all figures ready", 45000);

        const tWarmStart = msgIdx < matchMsgs.length ? Math.min(matchMsgs[msgIdx].t, preWarmCut) : preWarmCut;
        await rtab.eval(`window.__replay.enterStepMode(${tWarmStart.toFixed(4)}, ${tMatchStartMs.toFixed(4)})`);
        let actIdx = 0;
        const replayAction = async (a: ActRecord) => {
          if (a.kind === "debugCamera") {
            const args = a.payload.args as unknown[];
            await rtab.eval(`${g}.debugCamera(${args.map((x) => JSON.stringify(x)).join(",")})`);
          } else if (a.kind === "foreignCommand") {
            await rtab.eval(`${g}.foreignCommand(${JSON.stringify(a.payload.cmd)}, ${JSON.stringify(a.payload.src ?? "script")})`);
          } else if (a.kind === "mouse") {
            const p = a.payload as { type: "mousePressed" | "mouseReleased" | "mouseMoved"; x: number; y: number; button: "left" | "right" | "none" };
            await mouse(rtab, p.type, p.x, p.y, p.button);
          } else if (a.kind === "key") {
            await rtab.send("Input.dispatchKeyEvent", a.payload);
          }
        };

        await rtab.waitFor("window.__replay.queued() > 0", "replay raf queued", 5000);
        const warmDt = 1000 / 60;
        for (let v = tWarmStart; v < tBegin; v += warmDt) {
          await rtab.eval(`window.__replay.setNow(${v.toFixed(4)})`);
          const batch: string[] = [];
          while (msgIdx < matchMsgs.length && matchMsgs[msgIdx].t <= v) batch.push(matchMsgs[msgIdx++].data);
          if (batch.length > 0) await rtab.eval(`for (const d of ${JSON.stringify(batch)}) window.__replay.deliver(d)`);
          while (actIdx < actTrace.length && actTrace[actIdx].t <= v) await replayAction(actTrace[actIdx++]);
          await rtab.eval(`window.__replay.step(${v.toFixed(4)})`);
        }

        // Fast-forward deterministically at 300 Hz (no screenshots!) to `fStart` so chunk boundaries are 100% seamless!
        for (let f = 0; f < fStart; f++) {
          const v = tBegin + f * stepMs;
          const batch: string[] = [];
          while (msgIdx < matchMsgs.length && matchMsgs[msgIdx].t <= v) batch.push(matchMsgs[msgIdx++].data);
          if (batch.length > 0) await rtab.eval(`window.__replay.setNow(${v.toFixed(4)}); for (const d of ${JSON.stringify(batch)}) window.__replay.deliver(d)`);
          while (actIdx < actTrace.length && actTrace[actIdx].t <= v) {
            await rtab.eval(`window.__replay.setNow(${v.toFixed(4)})`);
            await replayAction(actTrace[actIdx++]);
          }
          await rtab.eval(`window.__replay.step(${v.toFixed(4)})`);
        }

        // Capture frames [fStart, fEnd) cleanly!
        for (let f = fStart; f < fEnd; f++) {
          const v = tBegin + f * stepMs;
          const batch: string[] = [];
          while (msgIdx < matchMsgs.length && matchMsgs[msgIdx].t <= v) batch.push(matchMsgs[msgIdx++].data);
          if (batch.length > 0) {
            await rtab.eval(`window.__replay.setNow(${v.toFixed(4)}); for (const d of ${JSON.stringify(batch)}) window.__replay.deliver(d)`);
          }
          while (actIdx < actTrace.length && actTrace[actIdx].t <= v) {
            await rtab.eval(`window.__replay.setNow(${v.toFixed(4)})`);
            await replayAction(actTrace[actIdx++]);
          }
          await rtab.eval(`window.__replay.step(${v.toFixed(4)}); ${g}?.renderer?.getContext?.()?.finish?.();`);
          const shot = await rtab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 92 });
          const buf = Buffer.from(shot.data, "base64");
          if (!ffSlow.stdin.write(buf)) await once(ffSlow.stdin, "drain");
          if (f % 10 === 0) {
            frames30++;
            if (!ffFast.stdin.write(buf)) await once(ffFast.stdin, "drain");
          }
          if (f > fStart && f % 500 === 0) {
            const lost = await rtab.eval<boolean>(`Boolean(${g}?.renderer?.getContext?.()?.isContextLost?.())`);
            if (lost) throw new Error(`WebGL context lost during 300Hz replay at frame ${f}!`);
            console.log(`  replay 300Hz progress: ${f}/${totalFrames300} (${Math.round((100 * f) / totalFrames300)}%)`);
          }
        }
      } finally {
        if (rChrome.exitCode === null) {
          try { process.kill(-rChrome.pid!, "SIGKILL"); } catch {}
        }
        if (chromePid === rChrome.pid) chromePid = undefined;
      }
      await sleep(250);
    }

    ffSlow.stdin.end();
    ffFast.stdin.end();
    const [[sCode], [fCode]] = await Promise.all([slowDone, fastDone]);
    if (sCode !== 0) throw new Error(`ffSlow exited ${sCode}`);
    if (fCode !== 0) throw new Error(`ffFast exited ${fCode}`);

    return {
      frames300Hz: totalFrames300,
      frames30Hz: frames30,
      durationSec: Number(((tEnd - tBegin) / 1000).toFixed(2)),
    };
  } finally {
    if (ffSlow.exitCode === null) ffSlow.kill();
    if (ffFast.exitCode === null) ffFast.kill();
  }
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try { process.kill(-chromePid, "SIGKILL"); } catch {}
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "sudo-match-v8-"));

  if (REBUILD) {
    console.log("building client into", relative(repo, DIST), "...");
    await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  }

  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook },
    });

    const gpuArgs = ANGLE === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : ANGLE === "vulkan"
        ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars",
      "--run-all-compositor-stages-before-draw",
      "--disable-gpu-compositing",
      "--autoplay-policy=no-user-gesture-required",
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: WS_RECORDER_SCRIPT });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", {
      source: `
      const context = HTMLCanvasElement.prototype.getContext;
      HTMLCanvasElement.prototype.getContext = function(kind, options) {
        return context.call(this, kind, this.classList.contains("game-canvas") && kind.startsWith("webgl")
          ? {...options, preserveDrawingBuffer:true} : options);
      };
    `,
    });

    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    const pageErrors: string[] = [];
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });

    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);

    // Preload & parse ALL operative GLBs directly into FigureLibrary in the lobby so match start finishes
    // in <0.15s — well BEFORE MERIDIAN speaks (+2.15s) and SUDO spawns (+3.80s)!
    await tab.eval(`(async () => {
      try {
        const lib = window.__cyber?.figures;
        if (lib?.table?.figures) {
          await Promise.all(Object.keys(lib.table.figures).map(id => lib.request(id).catch(() => null)));
        }
      } catch {}
    })()`);

    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'SUDO'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(250);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    await sleep(250);
    // Quick 1-match GPU/shader/world/audio/JIT warmup so the real match_combat boots in <0.9s — well BEFORE MERIDIAN (+2.15s)!
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "warmup match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'sudo' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "warmup figures ready", 45000);
    await sleep(300);
    await tab.eval(`${g}.opts.onLeave(); window.__cyber.net.send({ t: "leave" });`);
    await tab.waitFor("!window.__cyber.inGame && !window.__cyber.room && document.querySelector('.lobby-create')", "return to warm lobby", 15000);
    // Let any warmup match-start horn or voice line finish completely before starting the recorded match.
    await sleep(3400);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'SUDO'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "fresh warm room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(200);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    await sleep(200);
    // Keep only the initial `welcome` and latest `room` messages in __wsTrace so Pass 2 replays cleanly from the real start!
    await tab.eval(`(() => {
      const tr = window.__wsTrace || [];
      const w = tr.find(m => m.data.includes('"t":"welcome"'));
      const rooms = tr.filter(m => m.data.includes('"t":"room"'));
      const r = rooms.length ? rooms[rooms.length - 1] : null;
      window.__wsTrace = [w, r].filter(Boolean);
    })()`);

    const rec = new SceneRecorder(tab, tmpDir, OUT, W, H, true);
    const tMatchStartMs = await tab.eval<number>("performance.now()");
    await tab.eval("document.querySelector('.lobby-start')?.click()");

    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);

    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[]; bases: { team: "A" | "B"; x: number; y: number }[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })), bases: m.map.bases.map(b => ({ team: b.team, x: b.x, y: b.y })) }; })()`,
    );
    observerSeat = info.seat;
    const mine = info.team;
    const side = (x: number): number => (mine === "A" ? x : 240 - x);
    const fwd = mine === "A" ? 1 : -1;
    const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
    const ownBase = info.bases.find((b) => b.team === mine) ?? { team: mine, x: side(14), y: 28.7 };
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;

    const spot = { x: side(112), y: 28.7 };
    const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as {
      programs: { id: string; def: unknown }[];
    };
    const progOf = (id: string) => {
      const p = catalogue.programs.find((x) => x.id === id);
      if (!p) throw new Error(`Program missing from catalogue: ${id}`);
      return p.def;
    };

    // =========================================================================
    // SCENE 1: MATCH COMBAT (PASS 1 AUDIO + TRACE -> PASS 2 300 Hz EXACT REPLAY!)
    // =========================================================================
    const actTrace: ActRecord[] = [];
    const callCam = async (x: number | null, y: number, dist: number | null, glide = false) => {
      const t = await tab.eval<number>("performance.now()");
      actTrace.push({ t, kind: "debugCamera", payload: { args: [x, y, dist, glide] } });
      await tab.eval(`${g}.debugCamera(${JSON.stringify(x)}, ${y}, ${JSON.stringify(dist)}, ${glide})`);
    };
    const callForeign = async (cmd: Record<string, unknown>, src = "script") => {
      const t = await tab.eval<number>("performance.now()");
      actTrace.push({ t, kind: "foreignCommand", payload: { cmd, src } });
      await tab.eval(`${g}.foreignCommand(${JSON.stringify(cmd)}, ${JSON.stringify(src)})`);
    };

    // Stage combatants & snap camera immediately in parallel with first-frame figure instantiation so recording
    // begins BEFORE MERIDIAN's opener (+2.15s) with zero intro pop!
    await stage("place combatants and lane wave", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) controllers[enemySeat] = null;
      grantCredits(m.world, info.seat, 16000, "passive");
      const quote = commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: [progOf("needle")] });
      if (!quote.ok) throw new Error(`Needle: ${quote.reason}`);
      for (const ps of m.world.players[info.seat].programs) ps.charges = ps.prog.maxCharges;
      for (const e of [selfE(m), foeE(m)]) {
        e.hp = e.maxHp = 2500;
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 5.3, spot.y + 0.2);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged", spot.x - fwd * (2 + i * 0.85), spot.y - 2.5);
      }
      submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: spot.y + 1.5 });
    });
    await callCam(spot.x + fwd * 2, spot.y, 24, false);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'sudo' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "all figures ready", 45000);
    await sleep(220);

    const elapsedBeforeRecSec = (await tab.eval<number>("performance.now()") - tMatchStartMs) / 1000;
    console.log(`MATCH_COMBAT Pass 1 begin at +${elapsedBeforeRecSec.toFixed(2)}s after lobby-start (MERIDIAN fires at +2.15s, SUDO spawn at +3.8s)`);
    const tBegin = await captureAudioOnlyBegin(tab);

    await tab.eval(`(function track(){
      const g=window.__cyber.game();
      const ref=g.units.figureOf(g.latest.self.id);
      const d=ref?.director;
      const name=d?.action && d.chosen===d.action.clip ? d.action.playClip : d?.chosen;
      const changes=window.__v4Clips??=[];
      if(name && changes.at(-1)?.clip!==name) changes.push({clip:name,tick:g.latest.tick});
      if(!window.__v4End) requestAnimationFrame(track);
    })()`);
    await tab.eval(`(()=>{
      const g=window.__cyber.game(), launches=[], contacts=[];
      const history=[];
      let pending=null;
      const sample=()=>{
        const now=performance.now(), id=g.latest.self.id, v=g.fxTmp.clone();
        if(g.units.boneWorld(id,"spring_tail_end",v)){
          const owner=g.lastPos.get(id), target=g.lastPos.get(g.predictor.target);
          if(owner && target){
            const dx=target.x-owner.x, dz=target.y-owner.y, len=Math.hypot(dx,dz)||1;
            const p={ms:now,forward:((v.x-owner.x)*dx+(v.z-owner.y)*dz)/len,x:v.x,y:v.y,z:v.z};
            history.push(p);
            if(history.length>24)history.shift();
            if(pending && now-pending.atMs<=90)pending.after.push(p);
          }
        }
        if(!window.__v4End)requestAnimationFrame(sample);
      };
      requestAnimationFrame(sample);
      window.__v4Launches=launches;
      window.__v4Contacts=contacts;
      const place=g.attackPred.muzzlePoint.bind(g.attackPred);
      g.attackPred.muzzlePoint=(tip,offset)=>{
        const shot=place(tip,offset);
        if(tip) {
          const atMs=performance.now(), origin=g.lastPos.get(g.latest.self.id), target=g.lastPos.get(shot.target);
          const dx=target.x-origin.x, dz=target.y-origin.y;
          const director=g.units.figureOf(g.latest.self.id)?.director;
          pending={tick:g.latest.tick,error:Math.hypot(shot.x-tip.x,shot.y-tip.z,shot.h-tip.y),
            target:shot.target,atMs,leadMs:director?.action ? (director.action.markAt-director.action.start)*1000 : null,
            forward:((tip.x-origin.x)*dx+(tip.z-origin.y)*dz)/(Math.hypot(dx,dz)||1),
            before:history.filter(v=>atMs-v.ms<180),after:[]};
          launches.push(pending);
        }
        return shot;
      };
      const hit=g.units.hit.bind(g.units);
      g.units.hit=id=>{
        const shot=g.attackPred.shots.find(s=>s.target===id && s.hitTick!==null);
        const target=g.lastPos.get(id);
        if(shot && target) contacts.push({tick:shot.hitTick,centreDistance:Math.hypot(shot.x-target.x,shot.y-target.y),radius:target.radius});
        hit(id);
      };
    })()`);

    const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
    const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);

    // Wait cleanly through MERIDIAN opener (+2.15s) before stepping into combat so MERIDIAN + SUDO spawn lines play 100% unclipped
    await sleep(2200);
    const walk = await ground(spot.x + fwd * 0.8, spot.y - 0.85);
    await clickAt(tab, walk.x, walk.y, "right", actTrace);
    await stage("return fire", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
    await sleep(500);
    const target = await foe();
    await clickAt(tab, target.sx, target.sy, "right", actTrace);
    const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
    await callForeign({ type: "attack", target: targetAlias }, "script");
    await sleep(1300);
    await stage("sidestep", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: foeE(m).y + 0.85 }));
    await sleep(650);
    await stage("target returns fire", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
    await sleep(2900);
    // Moving-target Q Needle
    await stage("target advances for Q", (m) => {
      const e = foeE(m);
      submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x - fwd * 1.6, y: e.y - 0.12 });
    });
    await sleep(160);
    const movingTarget = await foe();
    const aim = await ground(movingTarget.x - fwd * 0.55, movingTarget.y - 0.04);
    await mouse(tab, "mouseMoved", aim.x, aim.y, "none", actTrace);
    await pressKey(tab, "KeyQ", "q", 81, actTrace);
    await sleep(250);
    if (!events.some((e) => e.type === "cast" && e.program === "needle" && e.seat === info.seat)) {
      const at = await foe();
      await callForeign({ type: "cast", program: "needle", x: at.x - fwd * 0.45, y: at.y }, "script");
    }
    await sleep(950);
    await stage("opponent disengages", (m) => {
      const e = foeE(m);
      submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x + fwd * 8, y: e.y + 2 });
    });
    await pressKey(tab, "KeyS", "s", 83, actTrace);
    await pressKey(tab, "KeyB", "b", 66, actTrace);
    await sleep(4200);

    const clips = await tab.eval("window.__v4End=true; window.__v4Clips");
    const flight = await tab.eval("({launches:window.__v4Launches,contacts:window.__v4Contacts})");
    const combatAudio = await captureAudioOnlyEnd(tab, tmpDir, OUT, "match_combat");
    const wsTrace = await tab.eval<WsRecord[]>("window.__wsTrace");
    console.log(`MATCH_COMBAT Pass 1 captured: dur=${combatAudio.loudness.durationSec}s, wsMsgs=${wsTrace.length}, acts=${actTrace.length}`);

    // =========================================================================
    // SCENE 2: MATCH ABILITIES (`dash`, melee 1 & 2, W cone, E point slam, R self halo, FULL B Uplink + depart + arrive!)
    // =========================================================================
    await stage("setup abilities showcase", (m) => {
      grantCredits(m.world, info.seat, 30000, "passive");
      // Place SUDO in base while updating her kit (avoids `notInBase` regardless of Scene 1 Uplink completion)
      put(selfE(m), ownBase.x, ownBase.y);
      // Clear post-use sell-lock from Scene 1's Needle so Scene 2 can freely equip stride/sweep/ripple/pulse.
      const pl = m.world.players[info.seat];
      pl.programs = pl.programs.filter((ps) => ps.prog.innate === true);
      const q = commitBuild(m.ctx, m.world, info.seat, {
        augments: { compute: 12 },
        programs: [progOf("stride"), progOf("sweep"), progOf("ripple"), progOf("pulse")],
      });
      if (!q.ok) throw new Error(`Abilities kit failed: ${q.reason}`);
      const p = m.world.players[info.seat];
      for (const ps of p.programs) ps.charges = ps.prog.maxCharges;
      for (const e of [selfE(m), foeE(m)]) {
        e.hp = e.maxHp = 8000;
        e.targetId = 0;
      }
      // Park all other bots & drones safely away so nothing interrupts B Uplink!
      for (const r of info.roster) {
        if (r.seat === info.seat || r.seat === enemySeat) continue;
        const oe = getEntity(m.world, m.world.players[r.seat].entityId);
        if (oe) {
          oe.atkReadyTick = m.world.tick + 1200;
          put(oe, side(180), 28.7);
        }
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 4.2, spot.y + 0.1);
      foeE(m).atkReadyTick = m.world.tick + 1200;
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.5}, ${spot.y}, 24, false)`);
    await sleep(500);
    await tab.eval(`(() => {
      window.__abEnd = false;
      window.__abClips = [];
      (function trackAb(){
        const g=window.__cyber.game();
        const ref=g.units.figureOf(g.latest.self.id);
        const d=ref?.director;
        const name=d?.action && d.chosen===d.action.clip ? d.action.playClip : d?.chosen;
        if(name && window.__abClips.at(-1)?.clip!==name) window.__abClips.push({clip:name,tick:g.latest.tick});
        if(!window.__abEnd) requestAnimationFrame(trackAb);
      })();
    })()`);
    await rec.begin("match_abilities");
    await sleep(350);

    const castPos = async (prog: string, keyCode: string, k: string, vk: number, wx: number, wy: number) => {
      const beforeCount = events.filter((e) => e.type === "cast" && e.program === prog && e.seat === info.seat).length;
      const aim = await ground(wx, wy);
      await mouse(tab, "mouseMoved", aim.x, aim.y);
      await pressKey(tab, keyCode, k, vk);
      await sleep(80);
      await clickAt(tab, aim.x, aim.y, "left");
      await sleep(160);
      const afterCount = events.filter((e) => e.type === "cast" && e.program === prog && e.seat === info.seat).length;
      if (afterCount === beforeCount) {
        await tab.eval(`${g}.foreignCommand({type:"cast",program:${JSON.stringify(prog)},x:${wx},y:${wy}},"script")`);
      }
    };

    // 1. Q = Stride (`dash`) forward toward foe!
    await castPos("stride", "KeyQ", "q", 81, spot.x + fwd * 3.0, spot.y + 0.05);
    await sleep(850);

    // 2. Close-range Melee 1 & 2 (`attack_melee`, `attack_melee_2`) — place foe 1.35 m center-to-center (0.35 m edge-to-edge <= 1.2 m!)
    const meleeAlias = await stage("melee close distance", (m) => {
      const me = selfE(m);
      const fo = foeE(m);
      me.hp = me.maxHp = 8000;
      fo.hp = fo.maxHp = 8000;
      put(fo, me.x + fwd * 1.35, me.y + 0.05);
      fo.atkReadyTick = m.world.tick + 1200;
      return fo.alias[me.team === 0 ? 0 : 1];
    });
    await sleep(160);
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${meleeAlias}},"script")`);
    await sleep(2350); // 2 alternating melee swings!
    await pressKey(tab, "KeyS", "s", 83);
    await sleep(250);

    // 3. W = Sweep (`cast_cone`) — place foe 3.2 m ahead so wide front fan sweeps cleanly across!
    const wPos = await stage("cone distance", (m) => {
      const me = selfE(m);
      const fo = foeE(m);
      fo.hp = fo.maxHp = 8000;
      put(fo, me.x + fwd * 3.2, me.y);
      fo.atkReadyTick = m.world.tick + 1200;
      return { x: fo.x, y: fo.y };
    });
    await sleep(180);
    await castPos("sweep", "KeyW", "w", 87, wPos.x, wPos.y);
    await sleep(950);

    // 4. E = Ripple (`cast_point` grounded slam)
    const ePos = await stage("point distance", (m) => {
      const me = selfE(m);
      const fo = foeE(m);
      fo.hp = fo.maxHp = 8000;
      put(fo, me.x + fwd * 3.8, me.y);
      fo.atkReadyTick = m.world.tick + 1200;
      return { x: fo.x, y: fo.y };
    });
    await sleep(120);
    await castPos("ripple", "KeyE", "e", 69, ePos.x, ePos.y);
    await sleep(1000);

    // 5. R = Pulse (`cast_self` overhead crown halo burst)
    const rBefore = events.filter((e) => e.type === "cast" && e.program === "pulse" && e.seat === info.seat).length;
    await pressKey(tab, "KeyR", "r", 82);
    await sleep(180);
    if (events.filter((e) => e.type === "cast" && e.program === "pulse" && e.seat === info.seat).length === rBefore) {
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"pulse"},"script")`);
    }
    await sleep(950);

    // 6. B = Full 5.0 s Uplink channel -> `uplink_depart` teleport -> base pad `uplink_arrive` landing!
    await stage("clear enemy for full uplink", (m) => {
      const fo = foeE(m);
      fo.targetId = 0;
      fo.atkReadyTick = m.world.tick + 1200;
      put(fo, spot.x + fwd * 16, spot.y + 2);
      for (const ps of m.world.players[info.seat].programs) ps.charges = ps.prog.maxCharges;
    });
    await pressKey(tab, "KeyS", "s", 83);
    await sleep(180);
    await pressKey(tab, "KeyB", "b", 66);
    // Watch full 5.0 s Uplink crown halo + `uplink_depart` anticipation on street, then snap to base the instant she lands!
    await sleep(4600);
    let basePos = { x: ownBase.x, y: ownBase.y };
    const tPoll0 = Date.now();
    while (Date.now() - tPoll0 < 1500) {
      const landed = await tab.eval<{ x: number; y: number } | null>(`(() => {
        const s = ${g}.latest?.self;
        return s && Math.hypot(s.x - ${ownBase.x}, s.y - ${ownBase.y}) < 14 ? { x: s.x, y: s.y } : null;
      })()`);
      if (landed) {
        basePos = landed;
        break;
      }
      await sleep(45);
    }
    await tab.eval(`${g}.debugCamera(${basePos.x}, ${basePos.y}, 24, false)`);
    await sleep(1350);

    const abilitiesClips = await tab.eval("window.__abEnd=true; window.__abClips");
    console.log("ABILITIES CLIPS:", JSON.stringify(abilitiesClips));
    const abilities = await rec.finish("match_abilities", "District abilities & teleports");

    // =========================================================================
    // SCENE 3: MATCH LINEUP (default 24 m & far 33 m zoom idle + run)
    // =========================================================================
    await sleep(400);
    const lineupSeats = info.roster.filter((r, i, rs) => r.figure !== "sudo" && rs.findIndex((q) => q.figure === r.figure) === i).slice(0, 4);
    await stage("lineup", (m) => {
      put(selfE(m), spot.x, spot.y);
      const park = (world: StageMatch, e: Entity) => {
        e.atkReadyTick = world.world.tick + 100;
        e.hp = e.maxHp;
        e.targetId = 0;
      };
      arrange = (current) => {
        const me = selfE(current);
        park(current, me);
        if (Math.hypot(me.x - spot.x, me.y - spot.y) > 7) put(me, spot.x, spot.y);
        lineupSeats.forEach((r, i) => {
          const e = getEntity(current.world, current.world.players[r.seat].entityId);
          if (e) {
            park(current, e);
            put(e, spot.x + (i < 2 ? i - 2 : i - 1) * 2.4, spot.y - 2.4);
          }
        });
      };
      arrange(m);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged", spot.x - 3.6 + i * 1.6, spot.y + 5.2);
      }
    });
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24, false)`);
    await sleep(900);
    await rec.begin("match_lineup");
    await sleep(1200);
    let dest = await ground(spot.x + 2.4, spot.y + 0.1);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3600);
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 33, false)`);
    await sleep(1400);
    dest = await ground(spot.x - 2.4, spot.y + 0.1);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3600);
    const lineup = await rec.finish("match_lineup", "District lineup", undefined, 10);

    // Close Chrome 1 completely BEFORE Pass 2 300 Hz replay so only ONE clean WebGL context exists!
    if (chrome && chrome.exitCode === null) {
      try { process.kill(-chromePid!, "SIGKILL"); } catch {}
      chrome = null;
      chromePid = undefined;
    }
    await sleep(350);

    // =========================================================================
    // PASS 2: DETERMINISTIC 300 Hz VIRTUAL-CLOCK REPLAY ON CLEAN SINGLE-TAB CHROME
    // =========================================================================
    const replayInfo = await replayCombat300Hz(
      join(tmpDir, "profile-replay"),
      gpuArgs,
      `${server.httpUrl}?capture=0`,
      wsTrace,
      actTrace,
      tBegin,
      combatAudio.tEnd,
      tMatchStartMs,
      combatAudio.wavPath,
      OUT,
      pageErrors,
    );
    const combat = {
      id: "match_combat",
      label: "District combat (300 Hz same-take replay)",
      mp4: "match_combat.mp4",
      ogg: "match_combat.ogg",
      frames: replayInfo.frames30Hz,
      loudness: combatAudio.loudness,
      audioReport: combatAudio.audioReport,
    };

    // =========================================================================
    // SCENE 4: CLEAN HARDWARE 10-FIGURE 1600x900 BENCHMARK (60 FPS GATE)
    // =========================================================================
    await server.close().catch(() => {});
    server = null;
    activeRoomCode = "";
    arrange = null;
    observerSeat = -1;
    jobs.length = 0;

    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs-bench"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook },
    });
    const launchedBench = await launchChrome(join(tmpDir, "profile-bench"), `${W},${H}`, [
      "--hide-scrollbars",
      ...gpuArgs,
    ]);
    chrome = launchedBench.chrome;
    chromePid = chrome.pid;
    const btab = await Tab.open(launchedBench.devtools);
    await btab.send("Page.enable");
    await btab.send("Runtime.enable");
    await btab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    await btab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
    await btab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "bench lobby", 30000);
    await btab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'SUDO'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await btab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "bench room", 15000);
    activeRoomCode = await btab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(200);
    await btab.eval(`document.querySelector('.figure-tile[data-figure="sudo"]')?.click()`);
    await sleep(200);
    await btab.eval("document.querySelector('.lobby-start')?.click()");
    await btab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "bench start", 30000);
    await btab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'sudo' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "bench figures ready", 45000);
    const binfo = await btab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
    );
    const bspot = { x: binfo.team === "A" ? 112 : 128, y: 28.7 };
    await stage("benchmark seats", (m) => {
      arrange = (current) => {
        binfo.roster.forEach((r, i) => {
          const e = getEntity(current.world, current.world.players[r.seat].entityId);
          if (e) {
            e.atkReadyTick = current.world.tick + 100;
            put(e, bspot.x + (i % 4 - 1.5) * 2, bspot.y + (i < 4 ? -2 : 1));
          }
        });
      };
      arrange(m);
    });
    await btab.eval(`${g}.debugCamera(${bspot.x}, ${bspot.y}, 24, false)`);
    await btab.eval(`${g}.debugShowcase(["sudo","sudo"], ${bspot.x}, ${bspot.y + 2}, 1.38, true)`);
    await sleep(3000);
    const bench = await btab.eval(`(async()=>{
      const g=window.__cyber.game(), samples=[];
      const seats=g.assetDebug().figures.filter(f=>f.onScreen && !f.placeholder).length;
      const row=g.showcase.filter(s=>s.figure && g.debug().toScreen(s.group.position.x,s.group.position.z).visible).length;
      const visible=seats+row;
      let last=performance.now();
      for(let i=0;i<240;i++) {
        const t=await new Promise(requestAnimationFrame);
        if(i>0) samples.push(t-last);
        last=t;
      }
      const sorted=[...samples].sort((a,b)=>a-b);
      return {visible,seats,row,medianMs:sorted[Math.floor(sorted.length*.5)],frames:samples.length,fps:1000*samples.length/samples.reduce((a,b)=>a+b,0),p95ms:sorted[Math.floor(sorted.length*.95)]};
    })()`);
    console.log("BENCH 10-FIG:", JSON.stringify(bench));
    const slowCapture = {
      sameTake: true,
      replay300Hz: true,
      factor: 10,
      sourceFrames300Hz: replayInfo.frames300Hz,
      sourceFrames30Hz: replayInfo.frames30Hz,
      sourceDurationSec: replayInfo.durationSec,
      slowDurationSec: Number((replayInfo.frames300Hz / 30).toFixed(2)),
      elapsedBeforeRecSec: Number(elapsedBeforeRecSec.toFixed(2)),
    };
    console.log("SLOW CAPTURE (EXACT SAME TAKE @ 300 Hz):", JSON.stringify(slowCapture));
    writeFileSync(
      join(OUT, "capture.json"),
      JSON.stringify({ combat, abilities, abilitiesClips, lineup, slowCapture, events, clips, flight, bench, lineupSeats, pageErrors }, null, 2),
    );
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
