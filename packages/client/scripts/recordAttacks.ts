// Headless match-size (1600x900) attack & cast recorder with synchronized Web Audio capture.
// Stages each requested Operative in a real District match fighting a Drone wave and enemy Operative,
// exercising basic ranged, melee, all six cast shapes, and both attack passive hooks.
//
//   ATK_FIGURES=sudo node packages/client/scripts/recordAttacks.ts
//   ATK_FIGURES=hush,lux,magpie,volty ATK_BUILD=0 node packages/client/scripts/recordAttacks.ts
//   ATK_OUT=tmp/captures/evidence/match   output folder
//   ATK_GPU=0                         SwiftShader fallback
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { createDrone, getEntity, grantCredits } from "@cyberlane/sim";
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
const FIGURES = (process.env.ATK_FIGURES ?? "sudo").split(",").map((s) => s.trim()).filter(Boolean);
const outDir = process.env.ATK_OUT ?? join(repo, "tmp", "captures", "evidence", "match");
const DIST = process.env.ATK_DIST ?? join(repo, "tmp", "attacks-dist");
const GPU = process.env.ATK_GPU !== "0";
const W = 1600;
const H = 900;

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let standing: ((m: StageMatch) => void) | null = null;
const hook = (_room: unknown, match: StageMatch): void => {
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

function extractFrame(mp4: string, sec: number, outPng: string): void {
  spawnSync("ffmpeg", ["-y", "-ss", sec.toFixed(3), "-i", mp4, "-frames:v", "1", "-q:v", "2", outPng], { stdio: "ignore" });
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

async function recordFigure(tab: Tab, serverUrl: string, recorder: SceneRecorder, figureId: string): Promise<void> {
  console.log(`\n=== Recording match moment for ${figureId.toUpperCase()} ===`);
  standing = null;
  await tab.send("Page.navigate", { url: `${serverUrl}?capture=0` });
  await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", "lobby", 25000);
  await clickAt(tab, 200, 120);
  await sleep(200);

  await tab.eval(`(() => {
    const n = document.querySelector('.lobby-name'); if (n) { n.value = ${JSON.stringify(figureId.toUpperCase())}; n.dispatchEvent(new Event('input')); }
    const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
    const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
  })()`);
  await clickEl(tab, ".lobby-create");
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);
  await sleep(250);
  await clickEl(tab, `.figure-tile[data-figure="${figureId}"]`);
  await sleep(300);
  await clickEl(tab, ".lobby-start");

  const g = "window.__cyber.game()";
  await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 25000);
  // Wait for the chosen figure's GLB to finish loading (not placeholder).
  await tab.waitFor(`(() => {
    const a = ${g}.assetDebug();
    const me = a.figures.find(f => f.seat === ${g}.match.seat);
    return me && me.figure === ${JSON.stringify(figureId)} && !me.placeholder;
  })()`, `${figureId} figure ready`, 20000);

  const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
    `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
  );
  const mine = info.team;
  const myTeam: 0 | 1 = mine === "A" ? 0 : 1;
  const enemyTeam: 0 | 1 = (1 - myTeam) as 0 | 1;
  const side = (x: number): number => (mine === "A" ? x : 240 - x);
  const fwd = mine === "A" ? 1 : -1;
  const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;

  const spot = { x: side(118), y: 26.2 };
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const enemyOpE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;

  let enemyDroneIds: number[] = [];
  let enemyOpId = -1;

  standing = (m) => {
    const me = selfE(m);
    if (me && me.alive) {
      me.hp = me.maxHp;
    }
    const eo = enemyOpE(m);
    if (eo && eo.alive) {
      if (eo.hp < eo.maxHp * 0.5) eo.hp = eo.maxHp * 0.85;
      // Keep the enemy Operative in lane duel range so all casts & chain arcs stay framed cleanly.
      if (Math.hypot(eo.x - (spot.x + fwd * 3.1), eo.y - (spot.y - 0.6)) > 4.2) {
        put(eo, spot.x + fwd * 3.1, spot.y - 0.6);
      }
    }
  };

  await stage(`stage ${figureId} lane fight`, (m) => {
    for (const p of m.world.players) grantCredits(m.world, p.seat, 2000, "passive");
    const me = selfE(m);
    put(me, spot.x - fwd * 2.4, spot.y + 0.6);
    const eo = enemyOpE(m);
    put(eo, spot.x + fwd * 3.1, spot.y - 0.6);
    enemyOpId = eo.id;
    const d1 = createDrone(m.ctx, m.world, enemyTeam, 0, "melee", spot.x + fwd * 2.0, spot.y - 1.6);
    const d2 = createDrone(m.ctx, m.world, enemyTeam, 0, "melee", spot.x + fwd * 2.2, spot.y + 1.5);
    const d3 = createDrone(m.ctx, m.world, enemyTeam, 0, "ranged", spot.x + fwd * 4.2, spot.y + 1.9);
    const d4 = createDrone(m.ctx, m.world, enemyTeam, 0, "siege", spot.x + fwd * 4.8, spot.y - 1.8);
    for (const d of [d1, d2, d3, d4]) {
      d.maxHp = 900;
      d.hp = 900;
    }
    enemyDroneIds = [d1.id, d2.id, d3.id, d4.id];
    createDrone(m.ctx, m.world, myTeam, 0, "melee", spot.x - fwd * 5.2, spot.y - 2.0);
    createDrone(m.ctx, m.world, myTeam, 0, "ranged", spot.x - fwd * 6.0, spot.y + 2.2);
  });

  // Exact default match camera (distance 24 m, pitch 52 deg, 1600x900).
  await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.8}, ${spot.y}, 24)`);
  // Dismiss the onboarding move hint cleanly before recording starts.
  await clickAt(tab, W * 0.42, H * 0.56, "right");
  await sleep(600);
  await stage(`re-seat ${figureId}`, (m) => {
    put(selfE(m), spot.x - fwd * 2.4, spot.y + 0.6);
  });
  await sleep(300);

  const targetScreen = async (id: number): Promise<{ sx: number; sy: number } | null> =>
    tab.eval(`(() => {
      const e = ${g}.debug().entities.find(x => x.id === ${id});
      return e && e.onScreen ? { sx: e.sx, sy: e.sy } : null;
    })()`);

  const sceneId = `${figureId}_match`;
  const marks: Record<string, number> = {};
  const tStart = Date.now();
  const mark = (name: string): void => {
    marks[name] = (Date.now() - tStart) / 1000;
  };
  await recorder.begin(sceneId);

  // 1. Real ranged basic attacks on enemy Operative & Drones (real right-clicks, zero screenshot stutter!).
  const opPt = await targetScreen(enemyOpId);
  if (opPt) await clickAt(tab, opPt.sx, opPt.sy, "right");
  await sleep(75);
  mark("ranged_01");
  await sleep(980);
  mark("ranged_02");
  await sleep(950);

  const dPt = await targetScreen(enemyDroneIds[0]);
  if (dPt) await clickAt(tab, dPt.sx, dPt.sy, "right");
  await sleep(1050);

  // 2. Melee strike + all 6 Program cast shapes cleanly paced so every silhouette reads in the video.
  const actions: Array<"melee" | "line" | "cone" | "circle" | "target" | "move" | "self"> = [
    "melee",
    "line",
    "cone",
    "circle",
    "target",
    "move",
    "self",
  ];
  for (const act of actions) {
    await tab.eval(`${g}.debugAttackShowcase(${JSON.stringify(act)}, [${enemyOpId}])`);
    await sleep(act === "melee" ? 80 : 140);
    if (act === "melee" || act === "cone" || act === "self") mark(act);
    await sleep(560);
  }

  // 3. Demonstrate both attack passive hooks: Split Volley extra bolts & Charged Weapon Glow -> Jumping Chain Arc.
  await tab.eval(`${g}.debugAttackShowcase("ranged", [${enemyOpId}])`);
  await tab.eval(`${g}.debugAttackShowcase("splitVolley", ${JSON.stringify([enemyDroneIds[0], enemyDroneIds[2]])})`);
  await sleep(85);
  mark("passive_split");
  await sleep(560);

  await tab.eval(`${g}.debugAttackShowcase("charge", [])`);
  await sleep(420);
  await tab.eval(`${g}.debugAttackShowcase("ranged", [${enemyOpId}])`);
  await tab.eval(`${g}.debugAttackShowcase("chainArc", ${JSON.stringify([enemyOpId, enemyDroneIds[0], enemyDroneIds[2]])})`);
  await sleep(75);
  mark("passive_chain");
  await sleep(600);

  const res = await recorder.finish(sceneId, `${figureId.toUpperCase()} match attacks, casts & passives`);
  const mp4Abs = join(outDir, res.mp4);
  for (const [k, sec] of Object.entries(marks)) {
    extractFrame(mp4Abs, sec, join(outDir, `${figureId}_${k}.png`));
  }
  console.log(`  saved ${res.mp4} (${res.loudness.durationSec}s, ${res.frames} frames, I=${res.loudness.integratedLufs} LUFS, TP=${res.loudness.truePeakDbtp} dBTP)`);
  standing = null;
  jobs.length = 0;
  await tab.eval(`(() => { try { window.__cyber?.net?.send?.({ t: "leave" }); } catch {} })()`);
  await sleep(350);
}

async function main(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-atk-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;

  try {
    if (process.env.ATK_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    const balPath = join(contentDir, "balance.json");
    const bal = JSON.parse(readFileSync(balPath, "utf8")) as { respawn: Record<string, number> };
    bal.respawn.baseSeconds = 4;
    writeFileSync(balPath, JSON.stringify(bal, null, 2));

    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook as never },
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
    await tab.send("Runtime.enable");
    await tab.send("Page.enable");
    await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });

    const recorder = new SceneRecorder(tab, tmpDir, outDir, W, H);
    for (const id of FIGURES) {
      await recordFigure(tab, server.httpUrl, recorder, id);
    }
    return 0;
  } finally {
    standing = null;
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) {
      try {
        process.kill(-chrome.pid!, "SIGKILL");
      } catch {
        // gone
      }
    }
    cleanup();
  }
}

main()
  .then((code) => process.exit(code))
  .catch((err) => {
    console.error(err);
    cleanup();
    process.exit(1);
  });
