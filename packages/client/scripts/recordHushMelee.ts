// Record HUSH close-range basic melee at the match camera (1600x900 with synchronized sound)
// at normal speed and at 1/10th speed (distinct rendered frames), plus matching build baseline.
//
// Modes:
//   HUSH_MELEE_MODE=new   -> records `match_melee.mp4` + `match_melee_slow10x.mp4`
//   HUSH_MELEE_MODE=build -> records `match_melee_build.mp4`
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder } from "./soundCapture.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const MODE = (process.env.HUSH_MELEE_MODE ?? "new") as "new" | "build";
const OUT = process.env.HUSH_MELEE_OUT ? resolve(process.env.HUSH_MELEE_OUT) : join(repo, "tmp", "remote-out", `hush-melee-${MODE}`);
const DIST = process.env.HUSH_MELEE_DIST ? resolve(process.env.HUSH_MELEE_DIST) : join(repo, "tmp", `hush-melee-dist-${MODE}`);
const REBUILD = process.env.HUSH_MELEE_BUILD !== "0";
const W = 1600;
const H = 900;
const ANGLE = process.env.HUSH_ANGLE ?? "gl";

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let activeRoomCode = "";

const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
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
    const t = setTimeout(() => reject(new Error(`stage timeout (${what})`)), 15000);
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

async function mouse(tab: Tab, type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
  await tab.send("Input.dispatchMouseEvent", {
    type,
    x,
    y,
    button,
    buttons: button === "left" ? 1 : button === "right" ? 2 : 0,
    clickCount: type === "mouseMoved" ? 0 : 1,
  });
}

async function clickAt(tab: Tab, x: number, y: number, button: "left" | "right" = "left"): Promise<void> {
  await mouse(tab, "mouseMoved", x, y);
  await mouse(tab, "mousePressed", x, y, button);
  await mouse(tab, "mouseReleased", x, y, button);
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

interface MatchSession {
  seat: number;
  team: "A" | "B";
  enemySeat: number;
  fwd: number;
  spot: { x: number; y: number };
  roster: { seat: number; team: "A" | "B"; figure: string }[];
}

async function setupMeleeArena(tab: Tab, programs: unknown[]): Promise<MatchSession> {
  const g = "window.__cyber.game()";
  const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
    `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
  );
  const mine = info.team;
  const side = (x: number): number => (mine === "A" ? x : 240 - x);
  const fwd = mine === "A" ? 1 : -1;
  const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;
  const spot = { x: side(112), y: 28.7 };

  await stage("setup melee arena", (m) => {
    const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
    if (controllers) controllers[enemySeat] = null;
    grantCredits(m.world, info.seat, 50000, "passive");
    const quote = commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: programs as never });
    if (!quote.ok) throw new Error(`commitBuild failed: ${quote.reason}`);
    for (const ps of m.world.players[info.seat].programs) {
      ps.charges = ps.prog.maxCharges;
      ps.fill = 0;
    }
    const me = selfE(m), fo = foeE(m);
    me.hp = me.maxHp = 6000;
    fo.hp = fo.maxHp = 6000;
    me.targetId = 0;
    fo.targetId = 0;
    fo.atkReadyTick = m.world.tick + 3000;
    for (const r of info.roster) {
      if (r.seat === info.seat || r.seat === enemySeat) continue;
      const oe = getEntity(m.world, m.world.players[r.seat].entityId);
      if (oe) {
        oe.atkReadyTick = m.world.tick + 3000;
        put(oe, r.team === "A" ? 24 : 216, 28.7);
      }
    }
    put(me, spot.x, spot.y);
    put(fo, spot.x + fwd * 4.5, spot.y + 0.15);
    for (let i = 0; i < 4; i++) {
      createDrone(m.ctx, m.world, me.team === 0 ? 0 : 1, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.9), spot.y - 3.0);
    }
  });
  await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.4}, ${spot.y}, 24, true)`);
  await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.4}, ${spot.y}, 24)`);
  return { seat: info.seat, team: mine, enemySeat, fwd, spot, roster: info.roster };
}

/** Beat 1: D Dash closing into 3 consecutive close-range melee combo strikes (attack_melee -> attack_melee_2 -> attack_melee). */
async function runDashMeleeBeat(tab: Tab, info: MatchSession, speedScale: number, includeClickBeat: boolean): Promise<void> {
  const g = "window.__cyber.game()";
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.enemySeat].entityId) as Entity;
  const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${info.enemySeat})`);
  const wait = (ms: number) => sleep(Math.round(ms * speedScale));
  const { spot, fwd } = info;
  const targetAlias = await stage("target alias", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);

  // Ensure exact deterministic starting positions (immune to drone aggro during opening voiceover wait)
  await stage("park before beat1", (m) => {
    const me = selfE(m), fo = foeE(m);
    me.hp = me.maxHp = 6000;
    fo.hp = fo.maxHp = 6000;
    me.targetId = 0;
    fo.targetId = 0;
    fo.atkReadyTick = m.world.tick + 3000;
    put(me, spot.x, spot.y);
    put(fo, spot.x + fwd * 4.5, spot.y + 0.15);
  });
  await wait(350);

  // 1. D Dash (`stride`) closing onto TANK BOT, followed immediately by 3 close-range melee combo strikes!
  const f1 = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${f1.x - fwd * 1.45},y:${f1.y}},"script")`);
  await wait(780);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(2950);

  if (!includeClickBeat) return;

  // 2. Clean stop + standing right-click 3-strike close-range melee combo (showing attack_melee_2 -> attack_melee -> attack_melee_2)!
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await stage("reset standing melee", (m) => {
    const me = selfE(m), fo = foeE(m);
    me.hp = me.maxHp = 6000;
    fo.hp = fo.maxHp = 6000;
    me.targetId = 0;
    fo.targetId = 0;
    fo.atkReadyTick = m.world.tick + 3000;
    put(me, spot.x + fwd * 1.8, spot.y);
    put(fo, me.x + fwd * 1.45, me.y + 0.05);
  });
  await wait(550);
  const f2 = await foe();
  await clickAt(tab, f2.sx, f2.sy, "right");
  await wait(3050);
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(450);
}

async function launchMatchTab(
  serverUrl: string,
  profileDir: string,
  gpuArgs: string[],
  pageErrors: string[],
  withAudioTap: boolean,
  slowSpeed: number | null,
): Promise<{ chrome: ChildProcess; tab: Tab }> {
  const launched = await launchChrome(profileDir, `${W},${H}`, [
    "--hide-scrollbars",
    "--autoplay-policy=no-user-gesture-required",
    ...gpuArgs,
  ]);
  chromePid = launched.chrome.pid;
  const tab = await Tab.open(launched.devtools);
  await tab.send("Page.enable");
  await tab.send("Runtime.enable");
  if (withAudioTap) {
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
  }
  await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: `
    const context = HTMLCanvasElement.prototype.getContext;
    HTMLCanvasElement.prototype.getContext = function(kind, options) {
      return context.call(this, kind, this.classList.contains("game-canvas") && kind.startsWith("webgl")
        ? {...options, preserveDrawingBuffer:true} : options);
    };
  ` });
  if (slowSpeed !== null) {
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: `(() => {
      const S = ${slowSpeed};
      const origNow = performance.now.bind(performance);
      const t0 = origNow();
      performance.now = () => (origNow() - t0) * S;
      const origRaf = window.requestAnimationFrame.bind(window);
      window.requestAnimationFrame = (cb) => origRaf(() => cb(performance.now()));
    })();` });
  }
  await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
  tab.on((method, params) => {
    if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params));
    else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
      const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
      pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
    }
  });
  await tab.send("Page.navigate", { url: `${serverUrl}?capture=0` });
  await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);
  await tab.eval(`(() => {
    const n = document.querySelector('.lobby-name'); if (n) { n.value = 'HUSH'; n.dispatchEvent(new Event('input')); }
    const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
    const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
    document.querySelector('.lobby-create')?.click();
  })()`);
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
  activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
  await sleep(250);
  await tab.eval(`document.querySelector('.figure-tile[data-figure="hush"]')?.click()`);
  await sleep(300);
  return { chrome: launched.chrome, tab };
}

function encodeSingleMp4(srcFramesDir: string, count: number, outPath: string, fps = 30): { mb: number; sec: number } {
  // Trim cleanly if > 39.5 s so we strictly obey <= 40 s and <= 8 MB!
  const maxFrames = Math.min(count, Math.floor(39.0 * fps));
  let crf = 20;
  while (crf <= 28) {
    const enc = spawnSync("ffmpeg", [
      "-y", "-loglevel", "error",
      "-framerate", String(fps),
      "-start_number", "0",
      "-i", join(srcFramesDir, "s%05d.jpg"),
      "-frames:v", String(maxFrames),
      "-an",
      "-c:v", "libx264", "-preset", "veryfast", "-crf", String(crf),
      "-pix_fmt", "yuv420p", "-movflags", "+faststart",
      outPath,
    ], { encoding: "utf8" });
    if (enc.status !== 0) throw new Error(`slow encode failed: ${enc.stderr}`);
    const mb = statSync(outPath).size / 1048576;
    if (mb <= 7.6) return { mb: Number(mb.toFixed(2)), sec: Number((maxFrames / fps).toFixed(2)) };
    crf += 2;
  }
  return { mb: Number((statSync(outPath).size / 1048576).toFixed(2)), sec: Number((maxFrames / fps).toFixed(2)) };
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `hush-melee-${MODE}-`));

  if (REBUILD) {
    console.log(`[${MODE}] building client into ${relative(repo, DIST)} ...`);
    await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  }

  const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as { programs: { id: string; def: unknown }[] };
  const programs = ["needle", "sweep", "ripple", "contact", "stride", "buffer"].map((id) => catalogue.programs.find((p) => p.id === id)!.def);
  const gpuArgs = ANGLE === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : ANGLE === "vulkan"
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

  const pageErrors: string[] = [];
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  const g = "window.__cyber.game()";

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

    const mainRun = await launchMatchTab(server.httpUrl, join(tmpDir, "profile"), gpuArgs, pageErrors, true, null);
    chrome = mainRun.chrome;
    const tab = mainRun.tab;
    const rec = new SceneRecorder(tab, tmpDir, OUT, W, H, true);
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'hush' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "all figures ready", 45000);

    const info = await setupMeleeArena(tab, programs);
    await sleep(7500); // Wait for opening voiceover to finish cleanly

    const filmId = MODE === "build" ? "match_melee_build" : "match_melee";
    await rec.begin(filmId);
    await runDashMeleeBeat(tab, info, 1.0, true);
    const meta = await rec.finish(filmId, MODE === "build" ? "HUSH build melee" : "HUSH Round 3 melee", undefined, 38);
    const filmPath = join(OUT, `${filmId}.mp4`);
    let mb = statSync(filmPath).size / 1048576;
    if (mb > 7.6) {
      const tmpRe = join(tmpDir, `${filmId}_re.mp4`);
      const enc = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error", "-i", filmPath,
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "23", "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart", tmpRe,
      ], { encoding: "utf8" });
      if (enc.status === 0) cpSync(tmpRe, filmPath);
      mb = statSync(filmPath).size / 1048576;
    }
    console.log(`RECORDED ${filmId}.mp4 (${mb.toFixed(2)} MB, ${meta.loudness.durationSec}s)`);

    let slowMeta: unknown = null;
    if (MODE === "new") {
      await server.close().catch(() => {});
      server = null;
      if (chrome && chrome.exitCode === null) {
        try { process.kill(-chromePid!, "SIGKILL"); } catch {}
        chrome = null;
        chromePid = undefined;
      }
      // 1/10th speed distinct-frame capture of Beat 1 (Dash -> 3-strike melee combo: attack_melee, attack_melee_2, attack_melee)
      const SLOW_SPEED = 0.10;
      const slowScale = 1 / SLOW_SPEED;
      activeRoomCode = "";
      jobs.length = 0;

      server = await startServer({
        port: 0,
        speed: SLOW_SPEED,
        staticDir: DIST,
        logDir: join(tmpDir, "logs-slow"),
        log: () => {},
        contentDir,
        hooks: { boundary: hook },
      });
      const slowRun = await launchMatchTab(server.httpUrl, join(tmpDir, "profile-slow"), gpuArgs, pageErrors, false, SLOW_SPEED);
      chrome = slowRun.chrome;
      const stab = slowRun.tab;
      await stab.eval("document.querySelector('.lobby-start')?.click()");
      await stab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 2`, "slow match start", 45000);
      await stab.waitFor(`(() => {
        const a = ${g}.assetDebug();
        const me = a.figures.find(f => f.seat === ${g}.match.seat);
        return me && me.figure === 'hush' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
      })()`, "slow figures ready", 45000);

      const sinfo = await setupMeleeArena(stab, programs);
      await sleep(1000);

      const slowFramesDir = join(tmpDir, "slow_frames");
      mkdirSync(slowFramesDir, { recursive: true });
      let slowCapturing = true;
      let rawCount = 0;
      let distinctCount = 0;
      let prevB64 = "";
      const slowStartMs = Date.now();
      stab.on((method, params) => {
        if (!slowCapturing || method !== "Page.screencastFrame") return;
        const b64 = params.data as string;
        rawCount++;
        if (b64 !== prevB64) {
          writeFileSync(join(slowFramesDir, `s${String(distinctCount++).padStart(5, "0")}.jpg`), Buffer.from(b64, "base64"));
          prevB64 = b64;
        }
        void stab.send("Page.screencastFrameAck", { sessionId: params.sessionId });
      });
      await stab.send("Page.startScreencast", { format: "jpeg", quality: 90, maxWidth: W, maxHeight: H, everyNthFrame: 1 });
      await runDashMeleeBeat(stab, sinfo, slowScale, false);
      await stab.send("Page.stopScreencast");
      slowCapturing = false;
      const slowWallSec = (Date.now() - slowStartMs) / 1000;
      const slowGameSec = slowWallSec * SLOW_SPEED;
      // Compute playback fps so the entire distinct-frame clip stays <= 38 s and plays smoothly at ~1/10th speed
      const targetFps = distinctCount / 30 <= 38 ? 30 : Math.min(60, Math.ceil(distinctCount / 37));
      const enc = encodeSingleMp4(slowFramesDir, distinctCount, join(OUT, "match_melee_slow10x.mp4"), targetFps);
      slowMeta = {
        speed: SLOW_SPEED,
        fps: targetFps,
        wallSec: Number(slowWallSec.toFixed(2)),
        gameSec: Number(slowGameSec.toFixed(2)),
        rawFrames: rawCount,
        distinctFrames: distinctCount,
        duplicatesDropped: rawCount - distinctCount,
        playbackSec: enc.sec,
        mb: enc.mb,
        effectiveSlowFactor: Number((enc.sec / Math.max(slowGameSec, 0.1)).toFixed(2)),
      };
      console.log("RECORDED match_melee_slow10x.mp4:", JSON.stringify(slowMeta));
    }

    writeFileSync(join(OUT, `capture_melee_${MODE}.json`), JSON.stringify({ mode: MODE, meta, slowMeta, pageErrors }, null, 2));
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
