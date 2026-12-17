// Headless Chromium visual proof & performance benchmark script for the HQ figure upgrade (SUDO & HUSH).
// Runs ONE headless Chromium instance at a time, strictly muted and silent, with guaranteed process-group cleanup.
//
// Modes (HQ_MODE):
//   stages — Captures Room, Shop (default + drag-orbited) and Result screens BEFORE (?stage=art) vs AFTER (3D Close LOD)
//            for both SUDO and HUSH, plus verifies lazy-loading (_close.glb never fetched before a close view opens).
//   match  — Captures true 1600x900 match-camera attack & cast clips for SUDO and HUSH (HQ_TAG=new or HQ_TAG=old)
//            and runs the 4v4 + 10-HQ-figure + full Drone wave 60 FPS benchmark (when HQ_TAG=new).
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const MODE = process.env.HQ_MODE ?? "stages";
const TAG = process.env.HQ_TAG ?? "new";
const DIST = process.env.HQ_DIST ?? join(repo, "tmp", "figures-hq", "dist");
const OUT = process.env.HQ_OUT ?? join(repo, "tmp", "figures-hq", "captures");
const GPU = process.env.HQ_GPU !== "0";
const W = Number(process.env.HQ_W ?? "1600");
const H = Number(process.env.HQ_H ?? "900");
const FIGS = (process.env.HQ_FIGS ?? "sudo,hush").split(",").map((s) => s.trim()).filter(Boolean);

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let standing: ((m: StageMatch) => void) | null = null;
let activeRoomCode = "";
const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
  if (standing) standing(match);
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
  e.x = e.prevX = e.goalX = x;
  e.y = e.prevY = e.goalY = y;
  e.path.length = 0;
  e.pathIdx = 0;
  e.order = 0;
  e.targetId = 0;
  e.amActive = false;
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

async function clickEl(tab: Tab, selector: string): Promise<boolean> {
  const p = await tab.eval<{ x: number; y: number } | null>(`(() => {
    const e = document.querySelector(${JSON.stringify(selector)});
    if (!e) return null;
    e.scrollIntoView({ block: "center" });
    const b = e.getBoundingClientRect();
    return b.width > 0 && b.height > 0 ? { x: b.left + b.width / 2, y: b.top + b.height / 2 } : null;
  })()`);
  if (!p) return false;
  await clickAt(tab, p.x, p.y);
  await sleep(120);
  return true;
}

async function key(tab: Tab, code: string, k: string, keyCode: number): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  await sleep(45);
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

async function shot(tab: Tab, filePath: string): Promise<void> {
  const r = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
  writeFileSync(filePath, Buffer.from(r.data, "base64"));
  console.log(`  captured ${relative(repo, filePath)}`);
}

async function recordClip(tab: Tab, tmpDir: string, outMp4: string, durationMs: number, stepFn?: (elapsedMs: number) => Promise<void>): Promise<{ frames: number; seconds: number }> {
  const frames: { data: string; t: number }[] = [];
  let recording = true;
  const listener = (method: string, params: Record<string, unknown>): void => {
    if (!recording || method !== "Page.screencastFrame") return;
    frames.push({ data: params.data as string, t: (params.metadata as { timestamp: number }).timestamp });
    void tab.send("Page.screencastFrameAck", { sessionId: params.sessionId });
  };
  tab.on(listener);
  await tab.send("Page.startScreencast", { format: "jpeg", quality: 92, maxWidth: W, maxHeight: H, everyNthFrame: 1 });
  const t0 = Date.now();
  while (Date.now() - t0 < durationMs) {
    if (stepFn) await stepFn(Date.now() - t0);
    await sleep(120);
  }
  await tab.send("Page.stopScreencast");
  recording = false;

  const dir = mkdtempSync(join(tmpDir, "clip-"));
  const list: string[] = [];
  frames.forEach((f, i) => {
    const file = join(dir, `f${String(i).padStart(5, "0")}.jpg`);
    writeFileSync(file, Buffer.from(f.data, "base64"));
    const next = frames[i + 1];
    list.push(`file '${file}'`, `duration ${next ? Math.max(0.001, next.t - f.t).toFixed(4) : "0.0333"}`);
  });
  if (frames.length > 0) list.push(`file '${join(dir, `f${String(frames.length - 1).padStart(5, "0")}.jpg`)}'`);
  const listFile = join(dir, "list.txt");
  writeFileSync(listFile, list.join("\n") + "\n");
  const ff = spawnSync(
    "ffmpeg",
    ["-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", listFile, "-vf", "fps=30,format=yuv420p", "-c:v", "libx264", "-preset", "medium", "-crf", "18", "-movflags", "+faststart", outMp4],
    { encoding: "utf8" },
  );
  if (ff.status !== 0) throw new Error(`ffmpeg failed: ${ff.stderr}`);
  const seconds = frames.length > 1 ? frames[frames.length - 1].t - frames[0].t : 0;
  console.log(`  recorded ${relative(repo, outMp4)} (${frames.length} frames, ${seconds.toFixed(2)}s)`);
  return { frames: frames.length, seconds: Number(seconds.toFixed(2)) };
}

function makeOldDist(srcDist: string, dstDist: string): void {
  rmSync(dstDist, { recursive: true, force: true });
  cpSync(srcDist, dstDist, { recursive: true });
  const assetsDir = join(dstDist, "assets");
  for (const fig of ["sudo", "hush"]) {
    const beforePath = join(repo, "tmp", "figures-hq", "before", `${fig}_before.glb`);
    if (!existsSync(beforePath)) throw new Error(`Missing backup GLB: ${beforePath}`);
    const match = readdirSync(assetsDir).find((f) => f.startsWith(`${fig}-`) && f.endsWith(".glb") && !f.includes("_close"));
    if (!match) throw new Error(`Could not find built ${fig}-*.glb in ${assetsDir}`);
    cpSync(beforePath, join(assetsDir, match));
    console.log(`  swapped ${match} -> ${fig}_before.glb`);
  }
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try {
      process.kill(-chromePid, "SIGKILL");
    } catch {
      // already exited
    }
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 6, retryDelay: 150 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

let navSeq = 0;
async function enterRoom(tab: Tab, url: string, figure: string): Promise<void> {
  await tab.eval(`(() => { try { localStorage.clear(); sessionStorage.clear(); } catch {} })()`).catch(() => {});
  await tab.send("Page.navigate", { url: "about:blank" });
  await sleep(100);
  const sep = url.includes("?") ? "&" : "?";
  await tab.send("Page.navigate", { url: `${url}${sep}run=${++navSeq}` });
  await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 25000);
  await tab.eval(`(() => {
    const n = document.querySelector('.lobby-name'); if (n) { n.value = 'HQ'; n.dispatchEvent(new Event('input')); }
    const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
    const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
    document.querySelector('.lobby-create')?.click();
  })()`);
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);
  activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
  await sleep(200);
  await tab.eval(`document.querySelector('.figure-tile[data-figure="${figure}"]')?.click()`);
  await sleep(250);
}

async function startMatchAndWait(tab: Tab, figure: string): Promise<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }> {
  await tab.eval("document.querySelector('.lobby-start')?.click()");
  const g = "window.__cyber.game()";
  await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 25000);
  await tab.waitFor(`(() => {
    const a = ${g}.assetDebug();
    const me = a.figures.find(f => f.seat === ${g}.match.seat);
    return me && me.figure === ${JSON.stringify(figure)} && !me.placeholder;
  })()`, `${figure} ready`, 25000);
  return tab.eval(`(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`);
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-hq-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  const pageErrors: string[] = [];

  try {
    if (process.env.HQ_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    let staticDir = DIST;
    if (MODE === "match" && TAG === "old") {
      staticDir = join(tmpDir, "dist-old");
      makeOldDist(DIST, staticDir);
    }

    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({
      port: 0,
      speed: 1,
      staticDir,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook as never },
    });

    const angle = process.env.HQ_ANGLE ?? "vulkan";
    const gpuArgs = !GPU
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : angle === "gl"
        ? ["--enable-gpu", "--use-angle=gl", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"];
    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars",
      "--disable-background-timer-throttling",
      "--disable-renderer-backgrounding",
      "--disable-backgrounding-occluded-windows",
      "--autoplay-policy=no-user-gesture-required",
      ...gpuArgs,
    ]);
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Runtime.enable");
    await tab.send("Page.enable");
    await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") {
        const ex = (params.exceptionDetails as { text?: string; exception?: { description?: string } } | undefined);
        pageErrors.push(ex?.exception?.description ?? ex?.text ?? "exception");
      } else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });

    const report: Record<string, unknown> = { mode: MODE, tag: TAG, gpu: GPU };

    if (MODE === "stages") {
      const stageReport: Record<string, unknown> = {};

      // Verify lazy-loading first unless skipped
      if (process.env.HQ_SKIP_LAZY !== "1") {
        console.log("\n=== Lazy-load check (match boot with lux, no close view for sudo/hush) ===");
        await enterRoom(tab, `${server.httpUrl}?mute=1&capture=0`, "lux");
        await startMatchAndWait(tab, "lux");
        await sleep(1000);
        const fetchedClose = await tab.eval<string[]>(`performance.getEntriesByType('resource').map(e => e.name).filter(n => n.includes('_close'))`);
        stageReport.lazyLoadClean = fetchedClose.length === 0;
        stageReport.fetchedCloseDuringMatch = fetchedClose;
        console.log(`  lazyLoadClean=${stageReport.lazyLoadClean} (fetchedClose=${JSON.stringify(fetchedClose)})`);
      }

      const variants = process.env.HQ_ONLY_AFTER === "1" ? (["after"] as const) : (["before", "after"] as const);
      for (const variant of variants) {
        const query = variant === "before" ? "?mute=1&capture=0&stage=art" : "?mute=1&capture=0";
        for (const fig of FIGS) {
          console.log(`\n=== Stage capture: ${fig} (${variant}) ===`);
          await enterRoom(tab, `${server.httpUrl}${query}`, fig);
          if (variant === "after") {
            await tab.waitFor(`document.querySelector('.figure-scene')?.dataset.stageMode === '3d'`, `${fig} room 3d`, 25000);
            await sleep(500);
          } else {
            await tab.waitFor(`document.querySelector('.figure-scene img')?.naturalWidth > 0`, `${fig} room image`, 10000);
            await sleep(300);
          }
          await tab.eval("window.scrollTo(0, 0); document.querySelector('.lobby')?.scrollTo(0, 0);");
          await sleep(150);
          await shot(tab, join(OUT, `${fig}_room_${variant}.png`));

          const info = await startMatchAndWait(tab, fig);
          await sleep(400);
          await key(tab, "KeyP", "p", 80);
          await tab.waitFor(`document.querySelector('.shop') && !document.querySelector('.shop').classList.contains('hidden')`, "shop open", 5000);
          if (variant === "after") {
            await tab.waitFor(`document.querySelector('.character-stage')?.dataset.stageMode === '3d'`, `${fig} shop 3d`, 25000);
            await sleep(500);
          } else {
            await tab.waitFor(`document.querySelector('.character-stage img')?.naturalWidth > 0`, `${fig} shop image`, 10000);
            await sleep(300);
          }
          await shot(tab, join(OUT, `${fig}_shop_${variant}.png`));

          if (variant === "after") {
            const box = await tab.eval<{ x: number; y: number; w: number; h: number } | null>(`(() => {
              const r = document.querySelector('.character-stage')?.getBoundingClientRect();
              return r ? { x: r.left, y: r.top, w: r.width, h: r.height } : null;
            })()`);
            if (box) {
              const cx = box.x + box.w * 0.5;
              const cy = box.y + box.h * 0.5;
              await mouse(tab, "mouseMoved", cx, cy);
              await mouse(tab, "mousePressed", cx, cy, "left");
              for (let i = 1; i <= 12; i++) {
                await mouse(tab, "mouseMoved", cx + (210 * i) / 12, cy, "left");
                await sleep(25);
              }
              await mouse(tab, "mouseReleased", cx + 210, cy, "left");
              await sleep(250);
              await shot(tab, join(OUT, `${fig}_shop_after_back.png`));
            }
          }

          await key(tab, "KeyP", "p", 80);
          await sleep(200);
          const myTeam = info.team === "A" ? 0 : 1;
          await stage("end match for result screen", (m) => {
            const enemyCore = m.world.structures.find((s) => s.subtype === "core" && s.team !== myTeam);
            if (!enemyCore) throw new Error("enemy core not found");
            enemyCore.vulnerable = true;
            applyDamage(m.ctx, m.world, enemyCore, {
              targetId: enemyCore.id,
              amount: enemyCore.hp + 50000,
              type: "kinetic",
              sourceKind: "basicAttack",
              attackerId: m.world.players[info.seat].entityId,
              attackerTeam: myTeam as 0 | 1,
              attackerSeat: info.seat,
              programId: null,
              tick: m.world.tick,
            } as never);
          });
          await tab.waitFor(`document.querySelector('.result-stage')`, "result screen", 10000);
          if (variant === "after") {
            await tab.waitFor(`document.querySelector('.result-stage')?.dataset.stageMode === '3d'`, `${fig} result 3d`, 25000);
            await sleep(500);
          } else {
            await tab.waitFor(`document.querySelector('.result-stage img')?.naturalWidth > 0`, `${fig} result image`, 10000);
            await sleep(300);
          }
          await shot(tab, join(OUT, `${fig}_result_${variant}.png`));
          stageReport[`${fig}_${variant}`] = "ok";
        }
      }

      const rendererInfo = await tab.eval<string>(`(() => {
        const c = document.createElement('canvas');
        const gl = c.getContext('webgl2') || c.getContext('webgl');
        if (!gl) return 'none';
        const ext = gl.getExtension('WEBGL_debug_renderer_info');
        return ext ? String(gl.getParameter(ext.UNMASKED_RENDERER_WEBGL)) : String(gl.getParameter(gl.RENDERER));
      })()`);
      report.renderer = rendererInfo;
      report.stages = stageReport;
      report.pageErrors = pageErrors;
      writeFileSync(join(OUT, "stages_report.json"), JSON.stringify(report, null, 2));
      console.log(`\nStages complete. Renderer: ${rendererInfo}. Page errors: ${pageErrors.length}`);
      return pageErrors.length ? 1 : 0;
    }

    // ---------------- MODE === "match" ----------------
    const matchReport: Record<string, unknown> = {};
    const g = "window.__cyber.game()";
    for (const fig of FIGS) {
      console.log(`\n=== Match attack capture: ${fig} (${TAG}) ===`);
      await enterRoom(tab, `${server.httpUrl}?mute=1&capture=0`, fig);
      const info = await startMatchAndWait(tab, fig);
      const mine = info.team;
      const side = (x: number): number => (mine === "A" ? x : 240 - x);
      const fwd = mine === "A" ? 1 : -1;
      const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
      const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
      const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;

      // Grant credits & buy Needle so we can show basic attack + cast cleanly
      await stage("credits", (m) => {
        grantCredits(m.world, info.seat, 3000, "passive");
      });
      await key(tab, "KeyP", "p", 80);
      await tab.waitFor("document.querySelector('[data-focus=\"empty-0-up\"]')", "shop slot", 5000);
      await clickEl(tab, '[data-focus="empty-0-up"]');
      await tab.waitFor("document.querySelector('[data-offer=needle]:not(:disabled)')", "needle offer", 5000);
      await clickEl(tab, '[data-offer="needle"]');
      await tab.waitFor(`${g}.programDebug().build.includes('needle')`, "needle installed", 5000);
      await key(tab, "KeyP", "p", 80);
      await sleep(250);

      const spot = { x: side(94), y: 26.2 };
      const foeSpot = { x: spot.x + fwd * (fig === "hush" ? 2.2 : 4.8), y: spot.y + 0.4 };
      // Dismiss onboarding move hint cleanly before recording.
      await stage("place initial", (m) => {
        put(selfE(m), spot.x, spot.y);
        put(foeE(m), foeSpot.x, foeSpot.y);
      });
      await tab.eval(`${g}.debugCamera(${((spot.x + foeSpot.x) * 0.5).toFixed(2)}, ${(spot.y + 0.3).toFixed(2)}, 24)`);
      await clickAt(tab, W * 0.44, H * 0.54, "right");
      await sleep(300);

      standing = (m) => {
        const me = selfE(m);
        const foe = foeE(m);
        if (me && me.alive) {
          me.hp = me.maxHp;
          if (Math.hypot(me.x - spot.x, me.y - spot.y) > 1.8) put(me, spot.x, spot.y);
        }
        if (foe && foe.alive) {
          foe.hp = foe.maxHp;
          put(foe, foeSpot.x, foeSpot.y);
          foe.order = 0;
        }
        for (const e of m.world.entities) {
          if (e.id !== me.id && e.id !== foe.id && e.alive && Math.hypot(e.x - spot.x, e.y - spot.y) < 16) {
            put(e, side(165), 115);
          }
        }
      };
      await stage("place duel", (m) => {
        put(selfE(m), spot.x, spot.y);
        put(foeE(m), foeSpot.x, foeSpot.y);
        const ps = m.world.players[info.seat]?.programs.find((p) => p.prog.id === "needle");
        if (ps) { ps.charges = Math.max(1, ps.prog.maxCharges); ps.fill = 0; }
      });
      const camX = (spot.x + foeSpot.x) * 0.5;
      const camY = spot.y + 0.3;
      await tab.eval(`${g}.debugCamera(${camX.toFixed(2)}, ${camY.toFixed(2)}, 24)`);
      await sleep(500);
      await shot(tab, join(OUT, `${fig}_match_${TAG}_idle.png`));

      let castFired = false;
      const clipFile = join(OUT, `${fig}_match_${TAG}_attack.mp4`);
      let lastAtk = -1;
      const clipStats = await recordClip(tab, tmpDir, clipFile, 6200, async (ms) => {
        // Trigger continuous auto-attacks across 0..4.2 s (shows all 3 hits of SUDO V2's alternating combo!)
        if (ms < 4200 && Math.floor(ms / 750) > lastAtk) {
          lastAtk = Math.floor(ms / 750);
          await stage("attack foe", (m) => {
            submitCommand(m.ctx, m.world, info.seat, { type: "attack", target: foeE(m).id });
          });
        } else if (ms >= 4300 && !castFired) {
          castFired = true;
          await stage("cast Q", (m) => {
            const foe = foeE(m);
            submitCommand(m.ctx, m.world, info.seat, { type: "cast", program: "needle", x: foe.x, y: foe.y });
          });
        }
      });
      await stage("peak attack", (m) => {
        submitCommand(m.ctx, m.world, info.seat, { type: "attack", target: foeE(m).id });
      });
      await sleep(220);
      await shot(tab, join(OUT, `${fig}_match_${TAG}_attack.png`));
      standing = null;
      matchReport[fig] = clipStats;
    }

    // ---------------- 60 FPS Benchmark (only on TAG === "new" and HQ_BENCH !== "0") ----------------
    if (TAG === "new" && process.env.HQ_BENCH !== "0") {
      console.log("\n=== 60 FPS Benchmark: 4v4 + full Drone wave & 10-HQ-figure stress ===");
      await enterRoom(tab, `${server.httpUrl}?mute=1&capture=0`, "sudo");
      const info = await startMatchAndWait(tab, "sudo");
      await tab.waitFor(`(() => { const a = ${g}.assetDebug(); return a.library && Object.values(a.library).every(f => f.state === 'ready' || f.state === 'failed'); })()`, "all 8 figures ready", 40000);
      const mid = { x: 120, y: 125 };
      const op = (m: StageMatch, seat: number): Entity => getEntity(m.world, m.world.players[seat].entityId) as Entity;
      await stage("place 8 operatives + 12-drone wave", (m) => {
        const count = { A: 0, B: 0 };
        for (const r of info.roster) {
          const e = op(m, r.seat);
          if (!e || !e.alive) continue;
          const i = count[r.team]++;
          const dir = r.team === "A" ? -1 : 1;
          put(e, mid.x + dir * (3.5 + (i % 2) * 3.0), mid.y - 4.0 + i * 2.6);
          e.hp = e.maxHp;
        }
        for (const t of [0, 1] as const) {
          const dir = t === 0 ? -1 : 1;
          for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, t, 1, "melee", mid.x + dir * 1.4, mid.y - 2.0 + i * 2.0);
          for (let i = 0; i < 2; i++) createDrone(m.ctx, m.world, t, 1, "ranged", mid.x + dir * 6.5, mid.y - 1.2 + i * 2.4);
          createDrone(m.ctx, m.world, t, 1, "siege", mid.x + dir * 8.2, mid.y);
        }
      });
      standing = (m) => {
        for (const r of info.roster) {
          const e = op(m, r.seat);
          if (!e || !e.alive) continue;
          if (e.hp < e.maxHp * 0.6) e.hp = e.maxHp * 0.6;
          if (Math.hypot(e.x - mid.x, e.y - mid.y) > 10) put(e, mid.x + (r.team === "A" ? -4 : 4), mid.y + ((r.seat % 4) - 1.5) * 2.2);
        }
      };
      await tab.eval(`${g}.debugCamera(${mid.x}, ${mid.y}, 24)`);
      await sleep(1000);

      const measureFps = async (label: string, ms: number): Promise<Record<string, unknown>> => {
        const res = await tab.eval<Record<string, unknown>>(`new Promise((resolve) => {
          const dts = [];
          let last = performance.now();
          const end = last + ${ms};
          function step(now) {
            dts.push(now - last);
            last = now;
            if (now < end) requestAnimationFrame(step);
            else {
              dts.sort((a, b) => a - b);
              const avg = dts.reduce((s, v) => s + v, 0) / dts.length;
              const p50 = dts[Math.floor(dts.length * 0.5)];
              const p95 = dts[Math.floor(dts.length * 0.95)];
              const p99 = dts[Math.floor(dts.length * 0.99)];
              const game = ${g};
              const info = game.renderer?.info?.render ?? {};
              const lib = game.assetDebug().library ?? {};
              resolve({
                label: ${JSON.stringify(label)},
                frames: dts.length,
                avgMs: Number(avg.toFixed(2)),
                avgFps: Number((1000 / avg).toFixed(1)),
                p50Ms: Number(p50.toFixed(2)),
                p95Ms: Number(p95.toFixed(2)),
                p99Ms: Number(p99.toFixed(2)),
                calls: info.calls ?? 0,
                triangles: info.triangles ?? 0,
                sudoTris: lib.sudo?.triangles ?? null,
                hushTris: lib.hush?.triangles ?? null,
              });
            }
          }
          requestAnimationFrame(step);
        })`);
        console.log(`  bench [${label}]:`, JSON.stringify(res));
        return res;
      };

      const bench4v4 = await measureFps("4v4_8ops_12drones", 4500);
      await shot(tab, join(OUT, "bench_4v4_fight.png"));

      // Now add 2 more full HQ figures (5 SUDO + 5 HUSH total = 10 HQ 35k-tri figures!) right into the scene next to the fight
      // so we directly measure 10 HQ figures + full 12-Drone wave at the match camera!
      const extraAdded = await tab.eval<number>(`(async () => {
        const game = ${g};
        const lib = game.figures;
        if (!lib) return 0;
        await lib.request('sudo');
        await lib.request('hush');
        const extras = [];
        for (let i = 0; i < 10; i++) {
          const id = i % 2 === 0 ? 'sudo' : 'hush';
          const f = lib.create(id, i < 5 ? 0xff4fd8 : 0xc6ff3c);
          if (!f) continue;
          f.object.position.set(${mid.x} + (i - 4.5) * 1.4, 0, ${mid.y} + (i % 2 === 0 ? -2.8 : 2.8));
          f.setDetail(false);
          game.scene.add(f.object);
          extras.push(f);
        }
        window.__hqBenchExtras = extras;
        let t = 0;
        const tickExtras = () => {
          if (!window.__hqBenchExtras) return;
          t += 1 / 60;
          for (const f of window.__hqBenchExtras) {
            f.update(t, 1 / 60, { alive: true, speed: 4.5, stunned: false, channel: null, victory: false });
          }
          requestAnimationFrame(tickExtras);
        };
        requestAnimationFrame(tickExtras);
        return extras.length;
      })()`);
      await sleep(600);
      const bench10Hq = await measureFps(`stress_10hq_plus_8ops_12drones_extra${extraAdded}`, 4500);
      await tab.eval(`(() => {
        const game = ${g};
        for (const f of (window.__hqBenchExtras || [])) { game.scene.remove(f.object); f.dispose(); }
        window.__hqBenchExtras = null;
      })()`);
      standing = null;

      const rendererInfo = await tab.eval<string>(`(() => {
        const c = document.createElement('canvas');
        const gl = c.getContext('webgl2') || c.getContext('webgl');
        if (!gl) return 'none';
        const ext = gl.getExtension('WEBGL_debug_renderer_info');
        return ext ? String(gl.getParameter(ext.UNMASKED_RENDERER_WEBGL)) : String(gl.getParameter(gl.RENDERER));
      })()`);
      matchReport.renderer = rendererInfo;
      matchReport.benchmark = { bench4v4, bench10Hq };
    }

    report.match = matchReport;
    report.pageErrors = pageErrors;
    writeFileSync(join(OUT, `match_${TAG}_report.json`), JSON.stringify(report, null, 2));
    console.log(`\nMatch capture (${TAG}) complete. Page errors: ${pageErrors.length}`);
    return pageErrors.length ? 1 : 0;
  } finally {
    await server?.close().catch(() => {});
    cleanup();
    void chrome;
  }
}

main().then(
  (code) => process.exit(code),
  (err) => {
    console.error(err);
    cleanup();
    process.exit(1);
  },
);
