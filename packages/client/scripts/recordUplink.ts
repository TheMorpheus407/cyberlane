// Headless match-size (1600x900) Uplink proof recorder with synchronized Web Audio capture.
// Stages three real match moments on District:
//   01_full        — Own Operative (unlocked camera panned off-centre) presses B, channels full Uplink,
//                    departs from lane, camera focuses to base, arrives on base re-entry pad.
//   02_interrupted — Own Operative channels Uplink in lane and takes damage mid-channel, breaking it.
//   03_enemy       — Enemy Operative channels Uplink in lane within vision and departs into fog.
//
//   UPLINK_TAG=before node packages/client/scripts/recordUplink.ts
//   UPLINK_TAG=after UPLINK_FIGURE=sudo node packages/client/scripts/recordUplink.ts
//   UPLINK_BUILD=0 UPLINK_GPU=0
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, getEntity, submitCommand } from "@cyberlane/sim";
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
const TAG = process.env.UPLINK_TAG ?? "after";
const FIGURE = process.env.UPLINK_FIGURE ?? "sudo";
const outDir = process.env.UPLINK_OUT ?? join(repo, "tmp", "captures", "evidence", `uplink_${TAG}`);
const DIST = process.env.UPLINK_DIST ?? join(repo, "tmp", "uplink-dist");
const GPU = process.env.UPLINK_GPU !== "0";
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
  e.x = e.prevX = e.goalX = x;
  e.y = e.prevY = e.goalY = y;
  e.path.length = 0;
  e.pathIdx = 0;
  e.order = 0;
  e.targetId = 0;
  e.amActive = false;
}

function chargeUplink(m: StageMatch, seat: number): void {
  const ps = m.world.players[seat]?.programs.find((p) => p.prog.id === "uplink");
  if (ps) {
    ps.charges = Math.max(1, ps.prog.maxCharges);
    ps.fill = 0;
  }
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

function extractFrame(mp4: string, sec: number, outPng: string): void {
  spawnSync("ffmpeg", ["-y", "-ss", Math.max(0, sec).toFixed(3), "-i", mp4, "-frames:v", "1", "-q:v", "2", outPng], { stdio: "ignore" });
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

async function main(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-uplink-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;

  try {
    if (process.env.UPLINK_BUILD !== "0") {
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

    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", "lobby", 25000);
    await clickAt(tab, 200, 120);
    await sleep(200);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'UPLINK'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
    })()`);
    await clickEl(tab, ".lobby-create");
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);
    await sleep(250);
    await clickEl(tab, `.figure-tile[data-figure="${FIGURE}"]`);
    await sleep(250);
    await clickEl(tab, ".lobby-start");

    const g = "window.__cyber.game()";
    await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 25000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === ${JSON.stringify(FIGURE)} && !me.placeholder;
    })()`, `${FIGURE} ready`, 20000);

    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
    );
    const mine = info.team;
    const myTeam: 0 | 1 = mine === "A" ? 0 : 1;
    const enemyTeam: 0 | 1 = (1 - myTeam) as 0 | 1;
    const side = (x: number): number => (mine === "A" ? x : 240 - x);
    const fwd = mine === "A" ? 1 : -1;
    const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const enemyOpE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;

    // Quiet mid-top lane spot away from enemy towers and first wave clash.
    const laneSpot = { x: side(96), y: 26.2 };

    // Dismiss onboarding move hint cleanly and unlock camera so we prove camera focus even when unlocked & panned!
    await stage("initial lane seat", (m) => {
      put(selfE(m), laneSpot.x, laneSpot.y);
      chargeUplink(m, info.seat);
    });
    await tab.eval(`(() => { const game = ${g}; game.locked = false; game.rig.jumpTo(${laneSpot.x}, ${laneSpot.y}); })()`);
    await clickAt(tab, W * 0.45, H * 0.56, "right");
    await sleep(500);

    const recorder = new SceneRecorder(tab, tmpDir, outDir, W, H);
    const report: Record<string, unknown> = { tag: TAG, figure: FIGURE, scenes: {} };

    // ---------------- Scene 1: Full Uplink from lane to base (with unlocked panned camera) ----------------
    console.log(`\n=== [${TAG}] Scene 1: Full Uplink (lane -> base, unlocked camera) ===`);
    standing = (m) => {
      const me = selfE(m);
      if (me && me.alive) me.hp = me.maxHp;
      // Keep hostile bots away from laneSpot during clean Uplink test.
      for (const e of m.world.entities) {
        if (e.alive && e.team !== myTeam && Math.hypot(e.x - laneSpot.x, e.y - laneSpot.y) < 18) {
          put(e, side(170), 75);
        }
      }
    };
    await stage("stage scene 1", (m) => {
      put(selfE(m), laneSpot.x, laneSpot.y);
      chargeUplink(m, info.seat);
    });
    await sleep(300);
    // Unlock camera and offset it 5 m down-lane so it is deliberately off-centre and unlocked!
    await tab.eval(`(() => { const game = ${g}; game.locked = false; game.rig.jumpTo(${laneSpot.x + fwd * 4.5}, ${laneSpot.y + 1.5}); })()`);
    await sleep(250);

    const t1Start = Date.now();
    await recorder.begin("01_full_uplink");
    await sleep(350);
    await key(tab, "KeyB", "b", 66);
    const tPress = (Date.now() - t1Start) / 1000;
    await sleep(2400);
    const tMid = (Date.now() - t1Start) / 1000;
    await sleep(2250);
    const tLate = (Date.now() - t1Start) / 1000;
    await tab.waitFor(`${g}.programDebug().inBase`, "arrived in base", 3500);
    const tArrived = (Date.now() - t1Start) / 1000;
    await sleep(1100);
    const camAfter = await tab.eval<{ focusX: number; focusY: number; selfX: number; selfY: number; dist: number; locked: boolean }>(`(() => {
      const game = ${g};
      const fx = game.rig.focusX, fy = game.rig.focusY;
      const sx = game.latest.self.x, sy = game.latest.self.y;
      return { focusX: +fx.toFixed(2), focusY: +fy.toFixed(2), selfX: +sx.toFixed(2), selfY: +sy.toFixed(2), dist: +Math.hypot(fx - sx, fy - sy).toFixed(2), locked: game.locked };
    })()`);
    const res1 = await recorder.finish("01_full_uplink", "Full Uplink lane to base");
    const mp4_1 = join(outDir, res1.mp4);
    extractFrame(mp4_1, tMid, join(outDir, "01_full_channel_mid.png"));
    extractFrame(mp4_1, tLate, join(outDir, "01_full_channel_late.png"));
    extractFrame(mp4_1, tArrived + 0.08, join(outDir, "01_full_depart_glide.png"));
    extractFrame(mp4_1, tArrived + 0.55, join(outDir, "01_full_arrived.png"));
    console.log(`  01_full_uplink: camera dist after arrival = ${camAfter.dist} m (locked=${camAfter.locked}), I=${res1.loudness.integratedLufs} LUFS, TP=${res1.loudness.truePeakDbtp} dBTP`);
    (report.scenes as Record<string, unknown>).full = { ...res1, camAfter, marks: { tPress, tMid, tLate, tArrived } };

    // ---------------- Scene 2: Interrupted Uplink (broken by damage mid-channel) ----------------
    console.log(`\n=== [${TAG}] Scene 2: Interrupted Uplink ===`);
    await stage("stage scene 2", (m) => {
      put(selfE(m), laneSpot.x, laneSpot.y);
      chargeUplink(m, info.seat);
    });
    await tab.eval(`(() => { const game = ${g}; game.locked = false; game.rig.jumpTo(${laneSpot.x}, ${laneSpot.y}); })()`);
    await sleep(350);

    const t2Start = Date.now();
    await recorder.begin("02_interrupted_uplink");
    await sleep(300);
    await key(tab, "KeyB", "b", 66);
    await sleep(2200);
    await stage("damage interrupts uplink", (m) => {
      const me = selfE(m);
      const eo = enemyOpE(m);
      applyDamage(m.ctx, m.world, me, {
        targetId: me.id,
        amount: 65,
        type: "kinetic",
        sourceKind: "basicAttack",
        attackerId: eo ? eo.id : -1,
        attackerTeam: enemyTeam,
        attackerSeat: enemySeat,
        programId: null,
        tick: m.world.tick,
      } as never);
    });
    const tBreak = (Date.now() - t2Start) / 1000;
    await sleep(1100);
    const res2 = await recorder.finish("02_interrupted_uplink", "Interrupted Uplink");
    const mp4_2 = join(outDir, res2.mp4);
    extractFrame(mp4_2, tBreak - 0.35, join(outDir, "02_interrupted_before.png"));
    extractFrame(mp4_2, tBreak + 0.14, join(outDir, "02_interrupted_break.png"));
    console.log(`  02_interrupted_uplink: I=${res2.loudness.integratedLufs} LUFS, TP=${res2.loudness.truePeakDbtp} dBTP`);
    (report.scenes as Record<string, unknown>).interrupted = { ...res2, marks: { tBreak } };

    // ---------------- Scene 3: Enemy Uplink seen from our side ----------------
    console.log(`\n=== [${TAG}] Scene 3: Enemy Uplink seen from our side ===`);
    const enemySpot = { x: laneSpot.x + fwd * 4.4, y: laneSpot.y - 0.8 };
    let keepEnemyStill = true;
    standing = (m) => {
      const me = selfE(m);
      if (me && me.alive) {
        me.hp = me.maxHp;
        me.order = 0;
        me.targetId = 0;
      }
      const eo = enemyOpE(m);
      if (eo && eo.alive && keepEnemyStill) {
        eo.hp = eo.maxHp;
        // Drop bot move/attack commands while our staged enemy Uplink runs so the bot doesn't self-cancel.
        m.world.commandBuffer = m.world.commandBuffer.filter(
          (c) => c.seat !== enemySeat || (c.cmd.type === "cast" && c.cmd.program === "uplink"),
        );
        if (m.world.players[enemySeat].channel !== null) {
          eo.order = 0;
          eo.path.length = 0;
          eo.pathIdx = 0;
        }
      }
      for (const e of m.world.entities) {
        if (e.alive && e.id !== me.id && e.id !== eo.id && Math.hypot(e.x - laneSpot.x, e.y - laneSpot.y) < 16) {
          put(e, side(170), 75);
        }
      }
    };
    await stage("stage scene 3", (m) => {
      const me = selfE(m);
      const eo = enemyOpE(m);
      put(me, laneSpot.x - fwd * 1.6, laneSpot.y + 0.8);
      put(eo, enemySpot.x, enemySpot.y);
      chargeUplink(m, enemySeat);
    });
    await tab.eval(`(() => { const game = ${g}; game.locked = false; game.rig.jumpTo(${laneSpot.x + fwd * 1.4}, ${laneSpot.y}); })()`);
    await sleep(400);

    const t3Start = Date.now();
    await recorder.begin("03_enemy_uplink");
    await sleep(300);
    await stage("enemy casts uplink", (m) => {
      const eo = enemyOpE(m);
      put(eo, enemySpot.x, enemySpot.y);
      chargeUplink(m, enemySeat);
      submitCommand(m.ctx, m.world, enemySeat, { type: "cast", program: "uplink" });
    });
    await sleep(2500);
    const tEnemyMid = (Date.now() - t3Start) / 1000;
    await sleep(2150);
    const tEnemyLate = (Date.now() - t3Start) / 1000;
    // Wait until enemy actually finishes Uplink and teleports away into fog (keepEnemyStill prevents bot self-cancel!).
    const enemyEntityId = await stage("enemy id", (m) => enemyOpE(m).id);
    await tab.waitFor(`!${g}.debug().entities.some(e => e.id === ${enemyEntityId})`, "enemy departed into fog", 3500);
    const tEnemyDepart = (Date.now() - t3Start) / 1000;
    keepEnemyStill = false;
    await sleep(850);
    const res3 = await recorder.finish("03_enemy_uplink", "Enemy Uplink seen from our side");
    const mp4_3 = join(outDir, res3.mp4);
    extractFrame(mp4_3, tEnemyMid, join(outDir, "03_enemy_channel_mid.png"));
    extractFrame(mp4_3, tEnemyLate, join(outDir, "03_enemy_channel_late.png"));
    extractFrame(mp4_3, tEnemyDepart + 0.14, join(outDir, "03_enemy_depart.png"));
    console.log(`  03_enemy_uplink: I=${res3.loudness.integratedLufs} LUFS, TP=${res3.loudness.truePeakDbtp} dBTP`);
    (report.scenes as Record<string, unknown>).enemy = { ...res3, marks: { tEnemyMid, tEnemyLate, tEnemyDepart } };

    writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
    console.log(`\nSaved Uplink proof report -> ${join(outDir, "report.json")}`);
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
