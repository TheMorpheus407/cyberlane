// Repeatable headless match audio+video recorder: stages the key moments of a match and captures the browser's
// real Web Audio output alongside screencast frames without playing anything aloud.
//
//   SOUND_TAG=before node packages/client/scripts/recordSound.ts
//   SOUND_OUT=tmp/captures/evidence/before   output folder (default tmp/captures/evidence/<tag>)
//   SOUND_BUILD=0                        skip Vite rebuild (reuse SOUND_DIST)
//   SOUND_ONLY=03                        record only matching scene prefixes (e.g. 03 for teamfight)
//   SOUND_GPU=0                          SwiftShader fallback
//   SOUND_QUERY=preset=focused           extra query string parameters
import type { ChildProcess } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, createDrone, dropPickup, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder, stitchReel, type SceneResult } from "./soundCapture.ts";
import { joinOpponent } from "./feelOpponent.ts";
import { recordMatchFight } from "./recordMatchFight.ts";
import { verifyObjectives, verifyStack } from "./verifyFeel.ts";
import { recordField } from "./recordField.ts";
import { recordFeel } from "./recordFeel.ts";
import { recordDash } from "./recordFeelDash.ts";
import { recordCast } from "./recordFeelCast.ts";
import { recordRespawn } from "./recordSoundRespawn.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const TAG = process.env.SOUND_TAG ?? "now";
const outDir = resolve(process.env.SOUND_OUT ?? join(repo, "tmp", "captures", "evidence", TAG));
const DIST = process.env.SOUND_DIST ?? join(repo, "tmp", "sound-dist");
const ONLY = process.env.SOUND_ONLY ? new Set(process.env.SOUND_ONLY.split(",")) : null;
const GPU = process.env.SOUND_GPU !== "0";
const feel = process.env.SOUND_FEEL;
const live = feel === "live" || feel?.startsWith("live-");
const W = feel ? 1920 : 1280;
const H = feel ? 1080 : 720;

const want = (id: string): boolean => !ONLY || ONLY.has(id) || ONLY.has(id.slice(0, 2));
const respawnOnly = ONLY?.size === 1 && want("05-death-respawn");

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

function hit(m: StageMatch, target: Entity, amount: number, attacker: Entity | null, attackerTeam: 0 | 1): void {
  applyDamage(m.ctx, m.world, target, {
    targetId: target.id,
    amount,
    type: "kinetic",
    sourceKind: "basicAttack",
    attackerId: attacker ? attacker.id : -1,
    attackerTeam,
    attackerSeat: attacker ? attacker.seat : -1,
    programId: null,
    tick: m.world.tick,
  } as never);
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

async function key(tab: Tab, code: string, k: string, keyCode: number, type: "keyDown" | "keyUp" | "press" = "press"): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  if (type !== "keyUp") await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  if (type !== "keyDown") await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

async function castAndAttack(tab: Tab, g: string, keysToCast: [string, string, number][]): Promise<void> {
  const t = await tab.eval<{ sx: number; sy: number } | null>(`(() => {
    const d = ${g}.debug();
    const es = d.entities.filter(e => (e.kind === "operative" || e.kind === "drone" || e.kind === "neutral") && e.team !== d.team && e.onScreen && e.sy > 70 && e.sy < ${H - 180});
    es.sort((a, b) => Math.hypot(a.x - d.predicted.x, a.y - d.predicted.y) - Math.hypot(b.x - d.predicted.x, b.y - d.predicted.y));
    return es[0] ? { sx: es[0].sx, sy: es[0].sy } : null;
  })()`);
  if (!t) return;
  await mouse(tab, "mouseMoved", t.sx, t.sy);
  await sleep(100);
  await clickAt(tab, t.sx, t.sy, "right");
  for (const [code, k, kc] of keysToCast) {
    await key(tab, code, k, kc, "keyDown");
    await sleep(60);
    await key(tab, code, k, kc, "keyUp");
    await sleep(90);
  }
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

async function run(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-sound-"));
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  const pageErrors: string[] = [];

  try {
    if (process.env.SOUND_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    const balPath = join(contentDir, "balance.json");
    const bal = JSON.parse(readFileSync(balPath, "utf8")) as {
      respawn: Record<string, number>;
      objectives: { relay: Record<string, number>; wrecker: Record<string, unknown> & { neutral: Record<string, unknown> } };
    };
    bal.respawn.baseSeconds = 4;
    bal.respawn.perMinuteSeconds = 0;
    bal.objectives.relay.firstSeconds = feel === "checks" || feel === "field" ? 1 : 12;
    bal.objectives.relay.captureSeconds = 4;
    bal.objectives.relay.lockSeconds = 20;
    bal.objectives.wrecker.firstSpawnSeconds = feel ? 2 : 20;
    bal.objectives.wrecker.neutral.integrity = 700;
    if (!live) writeFileSync(balPath, JSON.stringify(bal, null, 2));

    server = await startServer({
      port: 0,
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: live ? undefined : { boundary: hook as never },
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
      if (method === "Runtime.consoleAPICalled" && params.type === "error") pageErrors.push(JSON.stringify(params.args).slice(0, 700));
    });
    await tab.send("Runtime.enable");
    await tab.send("Page.enable");
    await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
    if (process.env.FIELD_CASES === "transfer") {
      await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: "performance.setResourceTimingBufferSize(4096)" });
    }

    const query = process.env.SOUND_QUERY ? `?capture=0&edgepan=0&${process.env.SOUND_QUERY}` : "?capture=0&edgepan=0";
    await tab.send("Page.navigate", { url: `${server.httpUrl}${query}` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", "lobby", 25000);
    // Real gesture unlocks Web Audio immediately.
    await clickAt(tab, 200, 120);
    await sleep(300);

    const recorder = new SceneRecorder(tab, tmpDir, outDir, W, H, feel ? { width: W, height: H, fps: 60 } : undefined);
    const scenes: SceneResult[] = [];
    const waitSpeechIdle = async (minMs = 200, maxMs = 5500): Promise<void> => {
      if (minMs > 0) await sleep(minMs);
      const t0 = Date.now();
      while (Date.now() - t0 < maxMs) {
        const busy = await tab.eval<boolean>(`(() => {
          const a = window.__cyber?.audio;
          if (!a) return false;
          const now = a.currentTime;
          return Boolean(a.announcer?.isBusy?.(now) || a.announcer?.pendingCount?.() > 0 || a.hasPendingDelayedAnnouncements?.() || (a.voices?.remainingSpeech?.(now) ?? 0) > 0.05);
        })()`);
        if (!busy) {
          await sleep(320);
          return;
        }
        await sleep(160);
      }
    };

    const recordScene = async (id: string, label: string, body: () => Promise<void>, notes?: string): Promise<void> => {
      if (!want(id)) {
        await body();
        return;
      }
      if (id !== "00-menu-select" && id !== "01-opening-buy-lane") await waitSpeechIdle(150, 4500);
      console.log(`recording ${id} (${label}) ...`);
      await recorder.begin(id);
      await body();
      await waitSpeechIdle(150, 3500);
      const res = await recorder.finish(id, label, notes);
      scenes.push(res);
      console.log(`  done ${id}: ${res.loudness.durationSec}s | I=${res.loudness.integratedLufs} LUFS | Mmax=${res.loudness.maxMomentaryLufs} | TP=${res.loudness.truePeakDbtp} dBTP | clip=${res.loudness.clippedSamples}`);
    };

    const g = "window.__cyber.game()";
    const cam = (x: number, y: number, d: number | null = null): Promise<unknown> => tab.eval(`${g}.debugCamera(${x}, ${y}, ${d === null ? "null" : d})`);

    // Configure 4v4 District custom match and enter room.
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'Listener'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '${feel === "live-lane" ? "2v2" : "4v4"}'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = '${feel === "live-lane" ? "backstreet" : "district"}'; p.dispatchEvent(new Event('change')); }
    })()`);

    if (feel) {
      await clickEl(tab, ".lobby-create");
      await tab.waitFor("document.querySelector('.lobby-start')", "room", 12000);
      await clickEl(tab, '.figure-tile[data-figure="sudo"]');
      const opponent = feel === "live-team" ? await joinOpponent(server.wsUrl, await tab.eval<string>("location.hash.slice(1)")) : undefined;
      await clickEl(tab, ".lobby-start");
      await tab.waitFor(`window.__cyber.inGame && ${g}.debug().tick > 4`, "match", 30000);
      if (!live && !(feel === "field" && process.env.FIELD_CASES === "transfer")) {
        await tab.eval(`(() => {const g=${g}, s=g.latest.self; g.orderMove(s.x + (g.latest.team === "A" ? 2 : -2),s.y,true,performance.now())})()`);
        await tab.waitFor("!document.querySelector('.move-guide')", "walk away from spawn", 8000);
      }
      if (live) {
        try { await recordMatchFight(tab, recorder, outDir, feel); } finally { opponent?.close(); }
      }
      else if (feel === "checks") await verifyObjectives(tab, recorder, outDir, stage, put, pin => { standing = pin; });
      else if (feel === "field") await recordField({ tab, recorder, outDir, stage, put, stand: fn => { standing = fn; } });
      else if (feel === "dash") await recordDash(tab, recorder, outDir, stage, put, pin => { standing = pin; });
      else if (feel === "cast") await recordCast(tab, recorder, outDir, stage, put, pin => { standing = pin; });
      else if (feel === "stack") await verifyStack(tab, outDir, stage, put, pin => { standing = pin; });
      else await recordFeel({ tab, recorder, outDir, stage, put, stand: fn => { standing = fn; } }, feel);
      if (pageErrors.length) throw new Error(pageErrors.join("\n"));
      return 0;
    }

    // ---- 00 Menu music & Operative select + Sound panel preview
    await recordScene("00-menu-select", "Lobby music, Operative selection & Announcer preview", async () => {
      await sleep(2600);
      await clickEl(tab, ".lobby-create");
      await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);
      await sleep(600);
      if (respawnOnly) return;
      await clickEl(tab, '.figure-tile[data-figure="lux"]');
      await sleep(3400);
      await clickEl(tab, '.figure-tile[data-figure="oma"]');
      await sleep(4000);
      await clickEl(tab, '.figure-tile[data-figure="hush"]');
      await sleep(4400);
      await clickEl(tab, ".menu-tile-sound > summary");
      await sleep(250);
      await clickEl(tab, ".snd-preview");
      await sleep(2800);
    });

    // ---- 01 Opening, buying, first wave & lane combat
    let info!: { seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] };
    let mine!: "A" | "B";
    let myTeam!: 0 | 1;
    let enemyTeam!: 0 | 1;
    let side!: (x: number) => number;
    let fwd!: number;
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const opE = (m: StageMatch, seat: number): Entity => getEntity(m.world, m.world.players[seat].entityId) as Entity;

    await recordScene("01-opening-buy-lane", "Match start, shop buying, first wave & lane fight", async () => {
      await clickEl(tab, ".lobby-start");
      await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 60000);
      info = await tab.eval(`(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`);
      mine = info.team;
      myTeam = mine === "A" ? 0 : 1;
      enemyTeam = (1 - myTeam) as 0 | 1;
      side = (x: number) => (mine === "A" ? x : 240 - x);
      fwd = mine === "A" ? 1 : -1;

      if (respawnOnly) {
        await sleep(11000);
        return;
      }
      await stage("grant starting credits to all seats", (m) => {
        for (const p of m.world.players) grantCredits(m.world, p.seat, 3500, "passive");
      });
      await sleep(2800);

      // Buying: open shop, buy 5 distinct starter Programs across slots Q/W/E/R/D, close shop.
      await key(tab, "KeyP", "p", 80);
      await tab.waitFor("document.querySelector('.shop') && !document.querySelector('.shop').classList.contains('hidden')", "shop", 5000);
      await sleep(300);
      const starters = ["needle", "contact", "ripple", "buffer", "stride"];
      for (let idx = 0; idx < starters.length; idx++) {
        await clickEl(tab, `[data-focus="slot-${idx}"]`);
        await sleep(120);
        await clickEl(tab, `[data-offer="${starters[idx]}"]`);
        await sleep(420);
      }
      await key(tab, "KeyP", "p", 80);
      await sleep(400);

      // Jump to own top outer Node with a drone wave marching and fighting.
      const node = { x: side(88), y: 26.2 };
      await stage("lane fight at own top outer Node", (m) => {
        for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "melee", node.x + fwd * 8.5, node.y - 2.2 + i * 2.2);
        for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemyTeam, 0, "ranged", node.x + fwd * 11.5, node.y - 2.2 + i * 2.2);
        createDrone(m.ctx, m.world, enemyTeam, 0, "siege", node.x + fwd * 13.5, node.y);
        for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, myTeam, 0, "melee", node.x + fwd * 4.0, node.y - 2.0 + i * 2.0);
        put(selfE(m), node.x + fwd * 2.0, node.y + 3.0);
      });
      await cam(node.x + fwd * 5, node.y + 1.0);
      for (let i = 0; i < 6; i++) {
        await castAndAttack(tab, g, []);
        await sleep(950);
      }
    });

    // ---- 02 Last hits, deny & 1v1 duel with Programs and tower lock
    if (!respawnOnly) await recordScene("02-lasthit-duel", "Last hits, deny, 1v1 duel with Programs & tower lock", async () => {
      const spot = { x: side(132), y: 26.2 };
      standing = (m) => {
        const me = selfE(m);
        if (me && me.alive && me.hp < me.maxHp * 0.65) me.hp = me.maxHp * 0.65;
      };
      await stage("stage low-HP drones for last hits and deny", (m) => {
        const me = selfE(m);
        me.hp = me.maxHp;
        put(me, spot.x - fwd * 3, spot.y);
        const d1 = createDrone(m.ctx, m.world, enemyTeam, 0, "melee", spot.x + fwd * 1.5, spot.y - 1.2);
        const d2 = createDrone(m.ctx, m.world, enemyTeam, 0, "ranged", spot.x + fwd * 1.5, spot.y + 1.2);
        d1.hp = 35;
        d2.hp = 35;
        const ownD = createDrone(m.ctx, m.world, myTeam, 0, "melee", spot.x - fwd * 0.5, spot.y + 2.2);
        ownD.hp = 30;
      });
      await cam(spot.x, spot.y);
      await sleep(500);
      // Last-hit two enemy Drones.
      await castAndAttack(tab, g, []);
      await sleep(1100);
      await castAndAttack(tab, g, []);
      await sleep(1100);
      // Deny own low-HP Drone using A + left click.
      const ownPos = await tab.eval<{ sx: number; sy: number } | null>(`(() => {
        const d = ${g}.debug();
        const o = d.entities.find(e => e.kind === "drone" && e.team === d.team && e.onScreen);
        return o ? { sx: o.sx, sy: o.sy } : null;
      })()`);
      if (ownPos) {
        await key(tab, "KeyA", "a", 65);
        await sleep(80);
        await clickAt(tab, ownPos.sx, ownPos.sy, "left");
        await sleep(1200);
      }

      // 1v1 duel beside enemy outer Node (triggers shield, Programs, tower lock warning, enemy kill).
      const enemyNode = { x: side(152), y: 26.2 };
      const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 1;
      await stage("stage 1v1 duel near enemy outer Node", (m) => {
        const me = selfE(m);
        const foe = opE(m, enemySeat);
        me.hp = me.maxHp;
        foe.hp = 360;
        put(me, enemyNode.x - fwd * 7.2, enemyNode.y + 1.2);
        put(foe, enemyNode.x - fwd * 3.5, enemyNode.y + 0.4);
      });
      await cam(enemyNode.x - fwd * 4.5, enemyNode.y + 0.8);
      await sleep(400);
      // Cast self-shield (R) then skillshot (Q), targeted (W), circle (E), dash (D).
      await key(tab, "KeyR", "r", 82);
      await sleep(250);
      await castAndAttack(tab, g, [
        ["KeyQ", "q", 81],
        ["KeyW", "w", 87],
        ["KeyE", "e", 69],
      ]);
      await sleep(1800);
      await castAndAttack(tab, g, [["KeyD", "d", 68]]);
      await sleep(1400);
      // Finish enemy Operative for kill confirmation + voice + announcer.
      await stage("finish duel opponent", (m) => {
        const me = selfE(m);
        const foe = opE(m, enemySeat);
        if (foe && foe.alive) hit(m, foe, foe.hp + 200, me, myTeam);
      });
      await sleep(2400);
      standing = null;
    });

    // ---- 03 Dense 8-Operative team fight with spells & waves
    if (!respawnOnly) await recordScene("03-teamfight-8", "8-Operative team fight with spells & waves", async () => {
      const mid = { x: 120, y: 125 };
      await stage("stage 8-operative teamfight + waves", (m) => {
        const count = { A: 0, B: 0 };
        for (const r of info.roster) {
          const e = opE(m, r.seat);
          if (!e) continue;
          if (!e.alive) {
            e.alive = true;
            e.hp = e.maxHp;
            e.respawnTick = 0;
          }
          const idx = count[r.team]++;
          const dir = r.team === "A" ? -1 : 1;
          put(e, mid.x + dir * (3.8 + (idx % 2) * 2.8), mid.y - 4.0 + idx * 2.6);
          e.hp = e.maxHp;
        }
        for (const t of [0, 1] as const) {
          const dir = t === 0 ? -1 : 1;
          for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, t, 1, "melee", mid.x + dir * 1.4, mid.y - 1.8 + i * 1.8);
          for (let i = 0; i < 2; i++) createDrone(m.ctx, m.world, t, 1, "ranged", mid.x + dir * 7.5, mid.y - 1.2 + i * 2.4);
          createDrone(m.ctx, m.world, t, 1, "siege", mid.x + dir * 9.5, mid.y);
        }
      });
      let lastTopup = 0;
      let drainPhase = false;
      const startMs = Date.now();
      standing = (m) => {
        const elapsed = Date.now() - startMs;
        const me = selfE(m);
        if (drainPhase) {
          // Hold all Operatives alive during the final speech drain so no last-frame kill triggers a cut callout.
          for (const r of info.roster) {
            const e = opE(m, r.seat);
            if (e && e.alive && e.hp < e.maxHp * 0.8) e.hp = e.maxHp;
          }
          return;
        }
        // First half: normal incoming damage (>= 55% HP); second half: drop below 40% so darker incoming cue sounds live!
        const hpFloor = elapsed < 9500 ? 0.55 : 0.26;
        if (me && me.alive && me.hp < me.maxHp * hpFloor) me.hp = me.maxHp * hpFloor;
        if (m.world.tick - lastTopup < 45) return;
        lastTopup = m.world.tick;
        for (const r of info.roster) {
          const e = opE(m, r.seat);
          if (!e || !e.alive) continue;
          if (Math.hypot(e.x - mid.x, e.y - mid.y) > 12) put(e, mid.x + (r.team === "A" ? -4.5 : 4.5), mid.y + ((r.seat % 4) - 1.5) * 2.2);
        }
      };
      await cam(mid.x, mid.y + 0.5);
      let step = 0;
      let dippedLow = false;
      while (Date.now() - startMs < 18500) {
        if (!dippedLow && Date.now() - startMs >= 10000) {
          dippedLow = true;
          await stage("bring own Operative below 40% integrity for low-HP incoming cue", (m) => {
            const me = selfE(m);
            if (me && me.alive && me.hp > me.maxHp * 0.36) me.hp = Math.round(me.maxHp * 0.35);
          });
        }
        const castKeys: [string, string, number][] =
          step % 3 === 0 ? [["KeyQ", "q", 81], ["KeyR", "r", 82]] : step % 3 === 1 ? [["KeyW", "w", 87], ["KeyE", "e", 69]] : [["KeyD", "d", 68]];
        await castAndAttack(tab, g, castKeys);
        if (step === 6) {
          // Ensure a multi-takedown moment in the middle of the clash.
          await stage("stage multi-kill inside teamfight", (m) => {
            const me = selfE(m);
            const foes = info.roster.filter((r) => r.team !== mine).map((r) => opE(m, r.seat)).filter((e) => e && e.alive);
            if (foes[0]) hit(m, foes[0], foes[0].hp + 500, me, myTeam);
            if (foes[1]) hit(m, foes[1], foes[1].hp + 500, me, myTeam);
          });
        }
        step++;
        await sleep(950);
      }
      drainPhase = true;
      await waitSpeechIdle(450, 3500);
    });
    standing = null;

    const waitAnnouncerIdle = async (minMs = 1200, maxMs = 7000): Promise<void> => {
      await sleep(minMs);
      const t0 = Date.now();
      while (Date.now() - t0 < maxMs) {
        const busy = await tab.eval<boolean>("Boolean(window.__cyber?.audio?.announcer?.isBusy?.(window.__cyber.audio.currentTime) || window.__cyber?.audio?.announcer?.pendingCount?.() > 0 || window.__cyber?.audio?.hasPendingDelayedAnnouncements?.())");
        if (!busy) {
          await sleep(350);
          return;
        }
        await sleep(180);
      }
    };

    // ---- 04 Structures falling, Core alarm, Relay, buffs & Wrecker
    if (!respawnOnly && want("04-structures-objectives")) {
      // Ensure the player Operative is alive (not sitting on a Death Recap from 03) before opening Scene 04.
      await stage("ensure own Operative alive before Scene 04", (m) => {
        const me = selfE(m);
        if (me) {
          me.alive = true;
          me.hp = me.maxHp;
          me.respawnTick = -1;
        }
      });
      await sleep(350);
      await waitAnnouncerIdle(300, 3500);
      await recordScene("04-structures-objectives", "Node & Gate falling, Core exposed & alarm, Relay, buffs & Wrecker", async () => {
      // Keep off-camera bots parked near their home pads during the scripted tour so off-screen Nodes/Wrecker never die out of sync with the camera.
      let stagedTargetId = -1;
      standing = (m) => {
        const me = selfE(m);
        if (me) {
          if (!me.alive) {
            me.alive = true;
            me.respawnTick = -1;
          }
          if (me.hp < me.maxHp * 0.7) me.hp = me.maxHp * 0.7;
        }
        for (const r of info.roster) {
          if (r.seat === info.seat) continue;
          const e = opE(m, r.seat);
          if (!e || !e.alive) continue;
          const homeX = r.team === "A" ? 18 : 222;
          if (Math.hypot(e.x - homeX, e.y - 75) > 8) put(e, homeX, 75 + (r.seat % 4) * 2);
        }
        for (const st of m.world.structures) {
          if (st.id !== stagedTargetId && st.alive && st.hp < st.maxHp * 0.5) st.hp = st.maxHp;
        }
      };
      // 1) Enemy outer Node destroyed (voice + video synced on camera).
      const enPos = await stage("move beside enemy top outer Node", (m) => {
        const st = m.world.structures.find((s) => s.team === enemyTeam && s.subtype === "outer" && s.alive);
        if (!st) return null;
        stagedTargetId = st.id;
        put(selfE(m), st.x - fwd * 4.5, st.y + 2.5);
        return { x: st.x, y: st.y, id: st.id };
      });
      if (enPos) {
        await cam(enPos.x, enPos.y);
        await sleep(700);
        await stage("hit then destroy enemy outer Node", (m) => {
          const st = m.world.structures.find((s) => s.id === enPos.id);
          if (st && st.alive) hit(m, st, 250, selfE(m), myTeam);
        });
        await sleep(600);
        await stage("destroy enemy outer Node", (m) => {
          const st = m.world.structures.find((s) => s.id === enPos.id);
          if (st && st.alive) hit(m, st, st.hp + 5000, selfE(m), myTeam);
        });
        await waitAnnouncerIdle(1800, 5000);
      }

      // 2) Own Gate down -> Core exposed -> Core damaged (Core alarm + Core under fire).
      const ownGatePos = await stage("move beside own top Gate", (m) => {
        const st = m.world.structures.find((s) => s.team === myTeam && s.subtype === "gate" && s.alive);
        if (!st) return null;
        stagedTargetId = st.id;
        put(selfE(m), st.x + fwd * 3.5, st.y + 2.5);
        return { x: st.x, y: st.y, id: st.id };
      });
      if (ownGatePos) {
        await cam(ownGatePos.x, ownGatePos.y);
        await sleep(600);
        await stage("bring own Gate down to expose Core", (m) => {
          const st = m.world.structures.find((s) => s.id === ownGatePos.id);
          if (st && st.alive) {
            st.vulnerable = true;
            hit(m, st, st.hp + 5000, null, enemyTeam);
          }
        });
        await waitAnnouncerIdle(2600, 6000);
      }
      const ownCorePos = await stage("damage own Core for stage + alarm", (m) => {
        const st = m.world.structures.find((s) => s.team === myTeam && s.subtype === "core" && s.alive);
        if (!st) return null;
        stagedTargetId = st.id;
        put(selfE(m), st.x + fwd * 4, st.y + 2);
        st.vulnerable = true;
        hit(m, st, st.maxHp * 0.3, null, enemyTeam);
        return { x: st.x, y: st.y };
      });
      if (ownCorePos) {
        await cam(ownCorePos.x, ownCorePos.y);
        await waitAnnouncerIdle(2400, 5000);
      }

      // 3) Relay capture & buff pickup (clean gap before Overclock pickup so it rings out unobstructed).
      const relay = { x: 120, y: 47 };
      await stage("move to Relay", (m) => {
        stagedTargetId = -1;
        const me = selfE(m);
        put(me, relay.x - fwd * 1.5, relay.y + 1.0);
      });
      await cam(relay.x, relay.y);
      await sleep(600);
      await stage("drop OVERCLOCK pickup at Relay", (m) => {
        const me = selfE(m);
        dropPickup(m.ctx, m.world, "OVERCLOCK", me.x, me.y, 0, -1);
      });
      await waitAnnouncerIdle(4200, 6000);

      // 4) Wrecker fight & taken strictly ON CAMERA in the pit (Bite rings out cleanly before collapse).
      const pit = { x: 120, y: 103 };
      await stage("move to Wrecker pit", (m) => {
        const me = selfE(m);
        put(me, pit.x - fwd * 3.0, pit.y + 2.0);
      });
      await cam(pit.x, pit.y);
      await sleep(600);
      await stage("drop BITE pickup in Wrecker pit", (m) => {
        const me = selfE(m);
        dropPickup(m.ctx, m.world, "BITE", me.x, me.y, 0, -1);
      });
      await sleep(1200);
      await stage("damage and take Wrecker", (m) => {
        const me = selfE(m);
        const w = getEntity(m.world, m.world.wrecker.entityId);
        if (w && w.alive) hit(m, w, w.hp + 5000, me, myTeam);
      });
      // Wait past Stage 1 collapse (0s) -> Stage 2 ground impact (1.36s) -> breath -> Wrecker announcement + horn + lane tag.
      await waitAnnouncerIdle(4200, 7500);
      standing = null;
      });
    }

    // ---- 05 Low health, death and respawn
    let respawn: Awaited<ReturnType<typeof recordRespawn>> | undefined;
    if (want("05-death-respawn")) await recordScene("05-death-respawn", "Low health, own Operative death & respawn", async () => {
      const spot = { x: 120, y: 75 };
      const foeSeat = info.roster.find((r) => r.team !== mine)?.seat ?? 1;
      respawn = await recordRespawn(tab, outDir, {
        prepare: async () => {
          await stage("bring own Operative to 18% Integrity", (m) => {
            const me = selfE(m);
            put(me, spot.x - fwd * 2, spot.y);
            me.hp = Math.round(me.maxHp * 0.18);
          });
          await cam(spot.x, spot.y);
        },
        kill: () => stage("enemy kills own Operative", (m) => {
          const me = selfE(m);
          if (me.alive) hit(m, me, me.hp + 500, opE(m, foeSeat), enemyTeam);
        }),
        pan: async () => {
          await key(tab, "ArrowDown", "ArrowDown", 40, "keyDown");
          await sleep(280);
          await key(tab, "ArrowDown", "ArrowDown", 40, "keyUp");
        },
      });
    });

    // ---- 08 Uplink full recall (channel -> depart -> base arrival) + interrupted break
    if (!respawnOnly && want("08-uplink")) await recordScene("08-uplink", "Uplink full recall & interrupted break", async () => {
      const laneSpot = { x: side(112), y: 26.2 };
      const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 1;
      standing = (m) => {
        const me = selfE(m);
        if (me && me.alive && me.hp < me.maxHp * 0.6) me.hp = me.maxHp * 0.6;
        for (const r of info.roster) {
          if (r.seat === info.seat) continue;
          const e = opE(m, r.seat);
          if (!e || !e.alive) continue;
          const homeX = r.team === "A" ? 18 : 222;
          if (Math.hypot(e.x - homeX, e.y - 75) > 8) put(e, homeX, 75 + (r.seat % 4) * 2);
        }
      };
      await waitAnnouncerIdle(300, 3500);
      await stage("stage full Uplink in lane", (m) => {
        const me = selfE(m);
        me.hp = me.maxHp;
        put(me, laneSpot.x, laneSpot.y);
        const ps = m.world.players[info.seat]?.programs.find((p) => p.prog.id === "uplink");
        if (ps) {
          ps.charges = Math.max(1, ps.prog.maxCharges);
          ps.fill = 0;
        }
      });
      // Release debug camera so the real game camera tracks the Uplink arrival home to base.
      await tab.eval(`${g}.debugCamera(null, null, null)`);
      // Let lane music breathe briefly before starting the Uplink channel so the music duck is unmistakable.
      await sleep(1400);
      await key(tab, "KeyB", "b", 66, "keyDown");
      await sleep(60);
      await key(tab, "KeyB", "b", 66, "keyUp");
      // Hold long enough after touchdown at the Charging Depot so base-arrival music relief is clearly heard.
      await sleep(7800);

      // Part 2: interrupted Uplink break in lane.
      await stage("stage interrupted Uplink in lane", (m) => {
        const me = selfE(m);
        me.hp = me.maxHp;
        put(me, laneSpot.x, laneSpot.y);
        const ps = m.world.players[info.seat]?.programs.find((p) => p.prog.id === "uplink");
        if (ps) {
          ps.charges = Math.max(1, ps.prog.maxCharges);
          ps.fill = 0;
        }
      });
      await cam(laneSpot.x, laneSpot.y);
      await sleep(450);
      await key(tab, "KeyB", "b", 66, "keyDown");
      await sleep(60);
      await key(tab, "KeyB", "b", 66, "keyUp");
      await sleep(2300);
      await stage("interrupt Uplink with hostile hit", (m) => {
        const me = selfE(m);
        const foe = opE(m, enemySeat);
        if (me && me.alive) hit(m, me, 85, foe, enemyTeam);
      });
      await sleep(2200);
      standing = null;
    });

    // ---- 06 Victory
    if (!respawnOnly && want("06-victory")) {
      standing = (m) => {
        const me = selfE(m);
        if (me) {
          if (!me.alive) {
            me.alive = true;
            me.respawnTick = -1;
          }
          me.hp = me.maxHp;
        }
      };
      await waitAnnouncerIdle(300, 3500);
      const pos = await stage("park safely & focus enemy Core before recording Victory", (m) => {
        const core = m.world.structures.find((s) => s.team === enemyTeam && s.subtype === "core");
        if (!core) return null;
        const me = selfE(m);
        if (me) {
          me.alive = true;
          me.hp = me.maxHp;
          me.respawnTick = -1;
          put(me, core.x - fwd * 14, core.y + 8);
        }
        return { x: core.x, y: core.y, id: core.id };
      });
      if (pos) {
        await cam(pos.x, pos.y);
        await sleep(450);
      }
      await recordScene("06-victory", "Enemy Core destroyed & Victory", async () => {
        if (pos) {
          await sleep(550);
          await stage("destroy enemy Core", (m) => {
            const core = m.world.structures.find((s) => s.id === pos.id);
            if (core && core.alive) {
              core.vulnerable = true;
              hit(m, core, core.hp + 50000, selfE(m), myTeam);
            }
          });
        }
        await sleep(9400);
      });
      standing = null;
    }

    // ---- 07 Defeat (fresh quick match)
    if (want("07-defeat")) {
      await tab.waitFor("!!document.querySelector('.end-back')", "end screen back button", 8000);
      await clickEl(tab, ".end-back");
      await tab.waitFor("!window.__cyber.inGame && document.querySelector('.lobby-start, .lobby-create')", "back to lobby", 15000);
      const hasStart = await tab.eval<boolean>("!!document.querySelector('.lobby-start')");
      if (!hasStart) {
        await clickEl(tab, ".lobby-create");
        await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room 2", 10000);
      }
      await clickEl(tab, ".lobby-start");
      await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match 2", 60000);
      const info2 = await tab.eval<{ seat: number; team: "A" | "B" }>(`(() => ({ seat: ${g}.match.seat, team: ${g}.match.team }))()`);
      const myT2 = (info2.team === "A" ? 0 : 1) as 0 | 1;
      const enT2 = (1 - myT2) as 0 | 1;
      // Wait for match_start + own Operative intro bark to finish completely before recording Defeat so zero speech is cut.
      await sleep(9200);
      await waitAnnouncerIdle(400, 3500);
      await recordScene("07-defeat", "Own Core destroyed & Defeat", async () => {
        const pos = await stage("focus own Core", (m) => {
          const core = m.world.structures.find((s) => s.team === myT2 && s.subtype === "core");
          return core ? { x: core.x, y: core.y, id: core.id } : null;
        });
        if (pos) {
          await cam(pos.x, pos.y);
          await sleep(600);
          await stage("destroy own Core for defeat", (m) => {
            const core = m.world.structures.find((s) => s.id === pos.id);
            if (core && core.alive) {
              core.vulnerable = true;
              hit(m, core, core.hp + 50000, null, enT2);
            }
          });
        }
        await sleep(8800);
      });
    }

    const reel = scenes.length > 1 ? stitchReel(scenes, tmpDir, outDir) : null;
    const report = {
      tag: TAG,
      createdAt: new Date().toISOString(),
      renderer: GPU ? "ANGLE/Vulkan" : "SwiftShader",
      query,
      scenes,
      respawn,
      reel,
      pageErrors: pageErrors.slice(0, 20),
    };
    writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
    console.log(`saved report to ${join(outDir, "report.json")}`);
    if (reel) {
      console.log(`REEL: ${reel.loudness.durationSec}s | I=${reel.loudness.integratedLufs} LUFS | LRA=${reel.loudness.lraLu} LU | Mmax=${reel.loudness.maxMomentaryLufs} | TP=${reel.loudness.truePeakDbtp} dBTP | clipped=${reel.loudness.clippedSamples}`);
    }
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
