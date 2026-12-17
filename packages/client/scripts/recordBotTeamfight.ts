// Records 30 seconds of a real, unstaged 4v4 District bot match's first team fight from the local player's view.
// Untouched content/balance.json, zero server staging hooks, zero teleports, natural camera lock and real player inputs.
//
//   BOT_OUT=tmp/remote-out/v3_bot node packages/client/scripts/recordBotTeamfight.ts
//   SOUND_BUILD=0                 skip Vite rebuild (reuse SOUND_DIST)
//   BOT_FIGURE=sudo               local player Operative (default sudo)
import type { ChildProcess } from "node:child_process";
import { mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder } from "./soundCapture.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const outDir = resolve(process.env.BOT_OUT ?? join(repo, "tmp", "remote-out", "v3_bot"));
const DIST = process.env.SOUND_DIST ?? join(repo, "tmp", "sound-dist");
const GPU = process.env.SOUND_GPU !== "0";
const FIGURE = process.env.BOT_FIGURE ?? "sudo";
const RECORD_SEC = Number(process.env.BOT_SECONDS ?? "30");
const W = 1280;
const H = 720;

async function mouse(
  tab: Tab,
  type: "mousePressed" | "mouseReleased" | "mouseMoved",
  x: number,
  y: number,
  button: "left" | "right" | "none" = "none",
): Promise<void> {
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
    if (!e || e.disabled) return null;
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
  await sleep(55);
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

interface Snapshot {
  tick: number;
  team: "A" | "B";
  alive: boolean;
  hpRatio: number;
  credits: number;
  x: number;
  y: number;
  alliesTop: number;
  alliesBot: number;
  alliesNear: number;
  enemiesNear: number;
  nearestAlly: { x: number; y: number; dist: number } | null;
  nearestEnemyOp: { x: number; y: number; sx: number; sy: number; onScreen: boolean; dist: number } | null;
  nearestEnemyDrone: { x: number; y: number; sx: number; sy: number; onScreen: boolean; dist: number } | null;
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try {
      process.kill(-chromePid, "SIGKILL");
    } catch {
      // gone
    }
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 6, retryDelay: 150 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

async function readSnapshot(tab: Tab): Promise<Snapshot | null> {
  return tab.eval<Snapshot | null>(`(() => {
    const g = window.__cyber?.game?.();
    if (!g) return null;
    const d = g.debug();
    const s = g.latest?.self;
    if (!d.server) return null;
    const mx = d.predicted.x;
    const my = d.predicted.y;
    const hpRatio = s && s.maxIntegrity > 0 ? s.integrity / s.maxIntegrity : 1;
    let alliesTop = 0, alliesBot = 0, alliesNear = 0, enemiesNear = 0;
    let nearestAlly = null, nearestEnemyOp = null, nearestEnemyDrone = null;
    for (const e of d.entities) {
      const dist = Math.hypot(e.x - mx, e.y - my);
      if (e.kind === "operative" && e.team === d.team) {
        if (dist > 0.8) {
          if (e.y < 72) alliesTop++;
          else if (e.y > 78) alliesBot++;
          if (dist < 26) alliesNear++;
          if (!nearestAlly || dist < nearestAlly.dist) nearestAlly = { x: e.x, y: e.y, dist };
        }
      } else if (e.kind === "operative" && e.team !== d.team && e.team !== "N") {
        if (dist < 26) enemiesNear++;
        if (!nearestEnemyOp || dist < nearestEnemyOp.dist) {
          nearestEnemyOp = { x: e.x, y: e.y, sx: e.sx, sy: e.sy, onScreen: e.onScreen, dist };
        }
      } else if (e.kind === "drone" && e.team !== d.team && e.team !== "N") {
        if (!nearestEnemyDrone || dist < nearestEnemyDrone.dist) {
          nearestEnemyDrone = { x: e.x, y: e.y, sx: e.sx, sy: e.sy, onScreen: e.onScreen, dist };
        }
      }
    }
    return {
      tick: d.tick,
      team: d.team,
      alive: d.server.alive,
      hpRatio,
      credits: d.credits,
      x: mx,
      y: my,
      alliesTop,
      alliesBot,
      alliesNear,
      enemiesNear,
      nearestAlly,
      nearestEnemyOp,
      nearestEnemyDrone,
    };
  })()`);
}

async function moveToward(tab: Tab, wx: number, wy: number): Promise<void> {
  const pt = await tab.eval<{ sx: number; sy: number } | null>(`(() => {
    const g = window.__cyber?.game?.();
    if (!g) return null;
    const d = g.debug();
    const dx = ${wx} - d.predicted.x;
    const dy = ${wy} - d.predicted.y;
    const len = Math.hypot(dx, dy);
    const step = len > 8 ? 8 : len;
    const tx = len > 0.1 ? d.predicted.x + (dx / len) * step : ${wx};
    const ty = len > 0.1 ? d.predicted.y + (dy / len) * step : ${wy};
    const s = d.toScreen(tx, ty);
    return {
      sx: Math.max(150, Math.min(${W - 150}, s.x)),
      sy: Math.max(100, Math.min(${H - 190}, s.y)),
    };
  })()`);
  if (pt) await clickAt(tab, pt.sx, pt.sy, "right");
}

async function buyStarters(tab: Tab): Promise<string[]> {
  const bought: string[] = [];
  await key(tab, "KeyP", "p", 80);
  await sleep(320);
  const open = await tab.eval<boolean>("Boolean(document.querySelector('.shop') && !document.querySelector('.shop').classList.contains('hidden'))");
  if (!open) return bought;
  const prefer = ["needle", "ripple", "contact", "buffer", "stride"];
  let slot = 0;
  for (const offer of prefer) {
    if (slot >= 3) break;
    await clickEl(tab, `[data-focus="slot-${slot}"]`);
    await sleep(100);
    const ok = await clickEl(tab, `[data-offer="${offer}"]`);
    if (ok) {
      bought.push(offer);
      slot++;
      await sleep(220);
    }
  }
  await key(tab, "KeyP", "p", 80);
  await sleep(250);
  return bought;
}

async function run(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-bot-tf-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  const pageErrors: string[] = [];

  try {
    if (process.env.SOUND_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }

    // Untouched real game content & zero server hooks (100% unstaged bot match).
    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir: join(repo, "content"),
    });

    const gpuArgs = GPU
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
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
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params).slice(0, 300));
    });
    await tab.send("Runtime.enable");
    await tab.send("Page.enable");
    await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });

    const query = process.env.SOUND_QUERY ? `?capture=0&edgepan=0&${process.env.SOUND_QUERY}` : "?capture=0&edgepan=0";
    await tab.send("Page.navigate", { url: `${server.httpUrl}${query}` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", "lobby", 25000);
    await clickAt(tab, 200, 120);
    await sleep(300);

    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'Player'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
    })()`);
    await clickEl(tab, ".lobby-create");
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 12000);
    await clickEl(tab, `.figure-tile[data-figure="${FIGURE}"]`);
    await sleep(350);
    await clickEl(tab, ".lobby-start");
    await tab.waitFor("window.__cyber.inGame && window.__cyber.game() && window.__cyber.game().debug().tick > 4", "match start", 25000);

    // Lock real in-game camera on our local Operative (no debugCamera).
    await key(tab, "KeyY", "y", 89);
    await sleep(200);
    const bought = await buyStarters(tab);
    console.log(`real bot match started as ${FIGURE}; bought starter programs: ${bought.join(", ") || "(none)"}`);

    const recorder = new SceneRecorder(tab, tmpDir, outDir, W, H);
    const matchStartMs = Date.now();
    let recording = false;
    let recordStartMs = 0;
    let matchSecondsAtStart = 0;
    let chosenLane: "top" | "bottom" | null = null;
    let step = 0;
    let peakEnemiesNear = 0;
    let peakOperativesNear = 0;
    let lowHpSamples = 0;
    let wasAlive = true;
    let selfDeaths = 0;

    const topWaypointsA = [
      { x: 35, y: 60 },
      { x: 52, y: 33 },
      { x: 90, y: 26.2 },
      { x: 118, y: 25.5 },
    ];
    const botWaypointsA = [
      { x: 35, y: 90 },
      { x: 52, y: 117 },
      { x: 90, y: 123.8 },
      { x: 118, y: 124.5 },
    ];

    const pilotStep = async (snap: Snapshot): Promise<void> => {
      if (!snap.alive) return;
      const homeX = snap.team === "A" ? 23 : 217;
      const homeY = 75;
      if (!chosenLane && (snap.alliesTop > 0 || snap.alliesBot > 0)) {
        chosenLane = snap.alliesTop >= snap.alliesBot ? "top" : "bottom";
      }
      const lane = chosenLane ?? "top";
      const basePts = lane === "top" ? topWaypointsA : botWaypointsA;
      const pts = snap.team === "A" ? basePts : basePts.map((p) => ({ x: 240 - p.x, y: p.y }));

      // Mild natural kiting when very low HP so we experience <40% damage and survive longer in the clash.
      if (snap.hpRatio < 0.25 && snap.nearestEnemyOp && snap.nearestEnemyOp.dist < 9) {
        const rx = snap.x + (homeX - snap.x) * 0.25;
        const ry = snap.y + (homeY - snap.y) * 0.25;
        await moveToward(tab, rx, ry);
        return;
      }

      if (snap.nearestEnemyOp && snap.nearestEnemyOp.dist < 18) {
        if (snap.nearestEnemyOp.onScreen && snap.nearestEnemyOp.sy > 75 && snap.nearestEnemyOp.sy < H - 175) {
          await mouse(tab, "mouseMoved", snap.nearestEnemyOp.sx, snap.nearestEnemyOp.sy);
          await sleep(45);
          await clickAt(tab, snap.nearestEnemyOp.sx, snap.nearestEnemyOp.sy, "right");
          if (snap.nearestEnemyOp.dist < 11.5) {
            if (step % 2 === 0) await key(tab, "KeyQ", "q", 81);
            else await key(tab, "KeyW", "w", 87);
          }
        } else {
          await moveToward(tab, snap.nearestEnemyOp.x, snap.nearestEnemyOp.y);
        }
        return;
      }

      if (snap.nearestEnemyDrone && snap.nearestEnemyDrone.dist < 12 && snap.nearestEnemyDrone.onScreen && snap.nearestEnemyDrone.sy > 75 && snap.nearestEnemyDrone.sy < H - 175) {
        await clickAt(tab, snap.nearestEnemyDrone.sx, snap.nearestEnemyDrone.sy, "right");
        if (step % 5 === 0) await key(tab, "KeyQ", "q", 81);
        return;
      }

      // Follow nearest advancing ally or march along lane waypoints toward mid clash.
      if (snap.nearestAlly && snap.nearestAlly.dist > 5 && snap.nearestAlly.dist < 32) {
        await moveToward(tab, snap.nearestAlly.x, snap.nearestAlly.y);
        return;
      }
      const targetWp = pts.find((p) => Math.hypot(p.x - snap.x, p.y - snap.y) > 7) ?? pts[pts.length - 1];
      await moveToward(tab, targetWp.x, targetWp.y);
    };

    const maxWaitMs = 110_000;
    while (true) {
      const snap = await readSnapshot(tab);
      if (!snap) {
        await sleep(300);
        continue;
      }
      const matchElapsedMs = Date.now() - matchStartMs;

      if (!recording) {
        const opsCount = 1 + snap.alliesNear + snap.enemiesNear;
        const multiOpClash = snap.enemiesNear >= 2 && (snap.nearestEnemyOp?.dist ?? 99) < 22;
        const laneTeamClash = matchElapsedMs > 30_000 && snap.enemiesNear >= 1 && snap.alliesNear >= 1 && (snap.nearestEnemyOp?.dist ?? 99) < 16;
        const timeoutFallback = matchElapsedMs > maxWaitMs;
        if (multiOpClash || laneTeamClash || timeoutFallback) {
          recording = true;
          recordStartMs = Date.now();
          matchSecondsAtStart = Math.round(matchElapsedMs / 100) / 10;
          console.log(
            `first team fight detected at t=${matchSecondsAtStart}s (enemiesNear=${snap.enemiesNear}, alliesNear=${snap.alliesNear}, ops=${opsCount}) -> recording ${RECORD_SEC}s ...`,
          );
          await recorder.begin("09-bot-teamfight");
        }
      } else {
        if (snap.enemiesNear > peakEnemiesNear) peakEnemiesNear = snap.enemiesNear;
        const totalOps = (snap.alive ? 1 : 0) + snap.alliesNear + snap.enemiesNear;
        if (totalOps > peakOperativesNear) peakOperativesNear = totalOps;
        if (snap.alive && snap.hpRatio < 0.4) lowHpSamples++;
        if (wasAlive && !snap.alive) selfDeaths++;
        wasAlive = snap.alive;

        if (Date.now() - recordStartMs >= RECORD_SEC * 1000) {
          break;
        }
      }

      await pilotStep(snap);
      step++;
      await sleep(380);
    }

    // Wait briefly (up to 1.8 s) so no in-flight voice/announcer call cuts off mid-word at the clip boundary.
    const drainStart = Date.now();
    while (Date.now() - drainStart < 1800) {
      const busy = await tab.eval<boolean>(`(() => {
        const a = window.__cyber?.audio;
        if (!a) return false;
        const now = a.currentTime;
        return Boolean(a.announcer?.isBusy?.(now) || (a.voices?.remainingSpeech?.(now) ?? 0) > 0.05);
      })()`);
      if (!busy) {
        await sleep(220);
        break;
      }
      await sleep(140);
    }

    const res = await recorder.finish("09-bot-teamfight", `Unstaged 4v4 real bot match first team fight (${FIGURE}, ${RECORD_SEC}s)`);
    console.log(
      `done 09-bot-teamfight: ${res.loudness.durationSec}s | I=${res.loudness.integratedLufs} LUFS | Mmax=${res.loudness.maxMomentaryLufs} | TP=${res.loudness.truePeakDbtp} dBTP | clip=${res.loudness.clippedSamples}`,
    );

    const report = {
      createdAt: new Date().toISOString(),
      renderer: GPU ? "ANGLE/Vulkan" : "SwiftShader",
      unstaged: true,
      figure: FIGURE,
      boughtStarters: bought,
      matchSecondsAtStart,
      peakEnemiesNear,
      peakOperativesNear,
      lowHpSamples,
      selfDeaths,
      scene: res,
      pageErrors: pageErrors.slice(0, 20),
    };
    writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
    console.log(`saved report to ${join(outDir, "report.json")}`);
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    await server?.close().catch(() => {});
    cleanup();
    void chrome;
  }
}

run().then(
  (code) => process.exit(code),
  (err) => {
    console.error(err);
    cleanup();
    process.exit(1);
  },
);
