// Record VOLTY in a real District match at 1600x900 with synchronized sound:
//   - match_combat.mp4 (or match_build.mp4 when VOLTY_MODE=build): idle, walk, turn, basic ranged on moving
//     fighting target, melee up close, all 6 cast shapes (line, cone, point, target, dash, self), hit taken, Uplink
//   - match_combat_slow10x-1.mp4 .. -N.mp4 (when VOLTY_SLOW=1): same take in slow motion with distinct rendered frames
//   - match_lineup.mp4: VOLTY standing and walking among 4 other figures + drone wave at default (24) & farthest (33) zoom
//   - zoom_default.png & zoom_far.png stills for side-by-side build-vs-new comparison
//   - 10-figure 1600x900 FPS benchmark (when VOLTY_BENCH=1)
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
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
const MODE = process.env.VOLTY_MODE ?? "new"; // "build" or "new"
const OUT = process.env.VOLTY_OUT ?? join(repo, "tmp", "remote-out", `volty-${MODE}`);
const DIST = process.env.VOLTY_DIST ?? join(repo, "tmp", "volty-dist");
const REBUILD = process.env.VOLTY_BUILD !== "0";
const DO_SLOW = process.env.VOLTY_SLOW === "1";
const DO_BENCH = process.env.VOLTY_BENCH !== "0";
const STILL_ONLY = process.env.VOLTY_STILL_ONLY === "1";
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
      if (e.type === "cast") events.push({ ...e });
      else if (e.type === "damage") events.push({ type: "damage", tick: e.tick, target: e.targetId, seat: e.instance.attackerSeat, program: e.instance.programId });
    }
  }
  arrange?.(match);
  for (const j of jobs.splice(0)) {
    try { j.resolve(j.fn(match)); } catch (e) { j.reject(e); }
  }
};

function stage<T>(what: string, fn: (m: StageMatch) => T): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const t = setTimeout(() => reject(new Error(`stage timeout (${what})`)), 15000);
    jobs.push({ fn, resolve: (v) => (clearTimeout(t), resolve(v as T)), reject: (e) => (clearTimeout(t), reject(e)) });
  });
}

function put(e: Entity, x: number, y: number): void {
  e.x = x; e.y = y; e.prevX = x; e.prevY = y;
  e.path.length = 0; e.pathIdx = 0;
}

async function mouse(tab: Tab, type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
  await tab.send("Input.dispatchMouseEvent", {
    type, x, y, button,
    buttons: button === "left" ? 1 : button === "right" ? 2 : 0,
    clickCount: type === "mouseMoved" ? 0 : 1,
  });
}

async function clickAt(tab: Tab, x: number, y: number, button: "left" | "right" = "left"): Promise<void> {
  await mouse(tab, "mouseMoved", x, y);
  await mouse(tab, "mousePressed", x, y, button);
  await mouse(tab, "mouseReleased", x, y, button);
}

async function pressKey(tab: Tab, code: string, k: string, keyCode: number): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  await sleep(45);
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

async function snapPng(tab: Tab, path: string): Promise<void> {
  const res = await tab.send("Page.captureScreenshot", { format: "png" }) as { data: string };
  writeFileSync(path, Buffer.from(res.data, "base64"));
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) { try { process.kill(-chromePid, "SIGKILL"); } catch {} }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

function gpuFlags(): string[] {
  return ANGLE === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : ANGLE === "vulkan"
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];
}

function getPrograms() {
  const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as {
    programs: { id: string; def: unknown }[];
  };
  const ids = ["needle", "sweep", "ripple", "contact", "stride", "pulse"] as const;
  return ids.map((id) => {
    const p = catalogue.programs.find((x) => x.id === id);
    if (!p) throw new Error(`Program ${id} missing from catalogue`);
    return p;
  });
}

async function enterVoltyMatch(tab: Tab, url: string) {
  const g = "window.__cyber.game()";
  await tab.send("Page.navigate", { url: `${url}?capture=0` });
  await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);
  await tab.eval(`(() => {
    const n = document.querySelector('.lobby-name'); if (n) { n.value = 'VOLTY'; n.dispatchEvent(new Event('input')); }
    const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
    const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
    document.querySelector('.lobby-create')?.click();
  })()`);
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
  activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
  await sleep(250);
  await tab.eval(`document.querySelector('.figure-tile[data-figure="volty"]')?.click()`);
  await sleep(300);
  await tab.eval("document.querySelector('.lobby-start')?.click()");
  await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 35000);
  await tab.waitFor(`(() => {
    const a = ${g}.assetDebug();
    const me = a.figures.find(f => f.seat === ${g}.match.seat);
    return me && me.figure === 'volty' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
  })()`, "all figures ready", 45000);
  const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
    `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`
  );
  return info;
}

async function runCombatChoreography(
  tab: Tab,
  info: { seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] },
  scale: number,
) {
  const g = "window.__cyber.game()";
  const mine = info.team;
  const side = (x: number): number => (mine === "A" ? x : 240 - x);
  const fwd = mine === "A" ? 1 : -1;
  const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;
  const spot = { x: side(112), y: 28.7 };
  const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
  const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);
  const wait = (ms: number) => sleep(Math.round(ms * scale));

  // 1. Brief idle (0.55 s) so VOLTY's silhouette reads immediately
  await wait(550);

  // 2. Walk + turn + sharp reversal (1.35 s)
  const w1 = await ground(spot.x + fwd * 1.1, spot.y - 1.1);
  await clickAt(tab, w1.x, w1.y, "right");
  await wait(650);
  const w2 = await ground(spot.x - fwd * 0.4, spot.y + 0.5);
  await clickAt(tab, w2.x, w2.y, "right");
  await wait(550);

  // 3. Enemy fights back (takes visible hit + flinch!) while VOLTY fires 3-4 ranged basic attacks on moving target
  await stage("enemy return fire", (m) => {
    submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] });
  });
  await wait(350);
  const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1150);
  await stage("enemy sidesteps while fighting", (m) => {
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: foeE(m).y + 1.4 });
  });
  await wait(700);
  await stage("enemy fires back", (m) => {
    submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] });
  });
  await wait(1900);

  // 4. Cast Q: needle (cast_line) on moving target
  await stage("enemy advances for line", (m) => {
    const e = foeE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x - fwd * 1.3, y: e.y - 0.3 });
  });
  await wait(180);
  let at = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"needle",x:${at.x - fwd * 0.4},y:${at.y}},"script")`);
  await wait(1050);

  // 5. Cast E: ripple (cast_point) lobbing foam can overhead
  at = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"ripple",x:${at.x},y:${at.y}},"script")`);
  await wait(1050);

  // 6. Cast R: contact (cast_target) double-bounce point + thumbs-up
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
  await wait(1050);

  // 7. Cast D: stride (dash) head-first lightning-crest torpedo dive into melee range!
  at = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${at.x - fwd * 0.9},y:${at.y}},"script")`);
  await wait(750);

  // 8. Close-up melee basic attack (attack_melee: bouncy plush belly-bump + overhead foam-can bonk!)
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1000);

  // 9. Cast W: sweep (cast_cone) jazz-hands spin fizz fan
  at = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"sweep",x:${at.x},y:${at.y}},"script")`);
  await wait(1050);

  // 10. Cast F: pulse (cast_self) ecstatic jumping-jack mascot star-jump!
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"pulse"},"script")`);
  await wait(1050);

  // 11. Enemy disengages; stop & trigger B: Uplink (bouncy cheering mascot wave!)
  await stage("enemy disengages", (m) => {
    const e = foeE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x + fwd * 8, y: e.y + 2 });
  });
  await pressKey(tab, "KeyS", "s", 83);
  await wait(150);
  await pressKey(tab, "KeyB", "b", 66);
  await wait(3400);
}

async function setupCombatStage(
  info: { seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] },
  progs: { id: string; def: unknown }[],
) {
  const mine = info.team;
  const side = (x: number): number => (mine === "A" ? x : 240 - x);
  const fwd = mine === "A" ? 1 : -1;
  const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;
  const spot = { x: side(112), y: 28.7 };

  await stage("place combatants and kit", (m) => {
    const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
    if (controllers) controllers[enemySeat] = null;
    grantCredits(m.world, info.seat, 40000, "passive");
    const quote = commitBuild(m.ctx, m.world, info.seat, {
      augments: { compute: 12, bandwidth: 10, bandwidthRegen: 10, energy: 10 },
      programs: progs.map((p) => p.def),
    });
    if (!quote.ok) throw new Error(`commitBuild failed: ${quote.reason}`);
    for (const ps of m.world.players[info.seat].programs) ps.charges = ps.prog.maxCharges;
    for (const e of [selfE(m), foeE(m)]) { e.hp = e.maxHp = 4000; }
    put(selfE(m), spot.x, spot.y);
    put(foeE(m), spot.x + fwd * 5.2, spot.y + 0.15);
    for (let i = 0; i < 5; i++) {
      createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged",
        spot.x - fwd * (2.2 + i * 0.85), spot.y - 2.8);
    }
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: spot.y + 1.2 });
  });
  return { spot, fwd, enemySeat, selfE, foeE };
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), "volty-match-"));
  const progs = getPrograms();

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
      port: 0, speed: 1, staticDir: DIST, logDir: join(tmpDir, "logs"), log: () => {}, contentDir,
      hooks: { boundary: hook },
    });

    const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, [
      "--hide-scrollbars",
      "--run-all-compositor-stages-before-draw",
      "--disable-gpu-compositing",
      "--autoplay-policy=no-user-gesture-required",
      ...gpuFlags(),
    ]);
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: `
      const context = HTMLCanvasElement.prototype.getContext;
      HTMLCanvasElement.prototype.getContext = function(kind, options) {
        return context.call(this, kind, this.classList.contains("game-canvas") && kind.startsWith("webgl")
          ? {...options, preserveDrawingBuffer:true} : options);
      };
    ` });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    const pageErrors: string[] = [];
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });

    const rec = new SceneRecorder(tab, tmpDir, OUT, W, H, true);
    const info = await enterVoltyMatch(tab, server.httpUrl);
    observerSeat = info.seat;
    const g = "window.__cyber.game()";
    const { spot, fwd, selfE } = await setupCombatStage(info, progs);

    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.1}, ${spot.y}, 24, true)`);
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.1}, ${spot.y}, 24)`);
    // Dismiss onboarding banner cleanly & wait for match-opening MERIDIAN VO to finish before frame 0!
    const prePt = await tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${spot.x + fwd * 0.2}, ${spot.y})`);
    await clickAt(tab, prePt.x, prePt.y, "right");
    await sleep(2700);
    await stage("reset start pos", (m) => { put(selfE(m), spot.x, spot.y); });
    await sleep(250);

    // Track clips & muzzle errors during combat
    await tab.eval(`(() => {
      const g = window.__cyber.game(), launches = [], contacts = [], changes = [];
      window.__vClips = changes; window.__vLaunches = launches; window.__vContacts = contacts;
      (function track(){
        const ref = g.units.figureOf(g.latest.self.id);
        const d = ref?.director;
        const name = d?.action && d.chosen === d.action.clip ? d.action.playClip : d?.chosen;
        if (name && changes.at(-1)?.clip !== name) changes.push({ clip: name, tick: g.latest.tick });
        if (!window.__vEnd) requestAnimationFrame(track);
      })();
      const place = g.attackPred.muzzlePoint.bind(g.attackPred);
      g.attackPred.muzzlePoint = (tip, offset) => {
        const shot = place(tip, offset);
        if (tip) {
          const origin = g.lastPos.get(g.latest.self.id), target = g.lastPos.get(shot.target);
          const dx = target ? target.x - origin.x : 1, dz = target ? target.y - origin.y : 0;
          const director = g.units.figureOf(g.latest.self.id)?.director;
          launches.push({
            tick: g.latest.tick,
            error: Math.hypot(shot.x - tip.x, shot.y - tip.z, shot.h - tip.y),
            leadMs: director?.action ? (director.action.markAt - director.action.start) * 1000 : null,
            forward: ((tip.x - origin.x) * dx + (tip.z - origin.y) * dz) / (Math.hypot(dx, dz) || 1),
          });
        }
        return shot;
      };
      const hit = g.units.hit.bind(g.units);
      g.units.hit = (id) => {
        const shot = g.attackPred.shots.find(s => s.target === id && s.hitTick !== null);
        const target = g.lastPos.get(id);
        if (shot && target) contacts.push({ tick: shot.hitTick, dist: Math.hypot(shot.x - target.x, shot.y - target.y), radius: target.radius });
        hit(id);
      };
    })()`);

    let combat: unknown = null;
    let clips: unknown = null;
    let flight: unknown = null;
    if (!STILL_ONLY) {
      const combatName = MODE === "build" ? "match_build" : "match_combat";
      await rec.begin(combatName);
      await runCombatChoreography(tab, info, 1.0);
      clips = await tab.eval("window.__vEnd = true; window.__vClips");
      flight = await tab.eval("({launches: window.__vLaunches, contacts: window.__vContacts})");
      combat = await rec.finish(combatName, `VOLTY ${MODE} combat`);
    }

    // --- Lineup recording (VOLTY among 4 distinct figures + drone wave, default & farthest zoom) ---
    await sleep(1600);
    const lineupSeats = info.roster.filter((r, i, rs) => r.figure !== "volty" && rs.findIndex((q) => q.figure === r.figure) === i).slice(0, 4);
    const lineupDroneIds: number[] = [];
    await stage("lineup", (m) => {
      put(selfE(m), spot.x, spot.y);
      for (let i = 0; i < 5; i++) {
        const d = createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged", spot.x - 4.2 + i * 1.8, spot.y + 4.3);
        lineupDroneIds.push(d.id);
      }
      const park = (world: StageMatch, e: Entity) => { e.atkReadyTick = world.world.tick + 100; e.hp = e.maxHp; e.targetId = 0; };
      arrange = (current) => {
        const me = selfE(current);
        park(current, me);
        if (Math.hypot(me.x - spot.x, me.y - spot.y) > 7) put(me, spot.x, spot.y);
        lineupSeats.forEach((r, i) => {
          const e = getEntity(current.world, current.world.players[r.seat].entityId);
          if (e) { park(current, e); put(e, spot.x + (i < 2 ? i - 2 : i - 1) * 2.4, spot.y - 2.6); }
        });
        // Keep the drone wave marching cleanly along the south verge so VOLTY's walk lane stays 100% unobstructed!
        lineupDroneIds.forEach((did, i) => {
          const d = getEntity(current.world, did);
          if (d && d.alive) {
            d.atkReadyTick = current.world.tick + 100;
            d.y = spot.y + 4.3;
            d.prevY = spot.y + 4.3;
            if (Math.abs(d.x - spot.x) > 8) {
              put(d, spot.x - 4.2 + i * 1.8, spot.y + 4.3);
            }
          }
        });
      };
      arrange(m);
    });
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24, true)`);
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24)`);
    // Face VOLTY cleanly toward the camera (down-right) for the default-zoom still
    const facePt = await tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${spot.x + 0.55}, ${spot.y + 0.85})`);
    await clickAt(tab, facePt.x, facePt.y, "right");
    await sleep(600);
    await stage("center volty still", (m) => { put(selfE(m), spot.x, spot.y); });
    await sleep(600);
    // Exact still at default zoom (24)
    await snapPng(tab, join(OUT, `${MODE}_zoom_default.png`));
    let lineup: unknown = null;
    if (STILL_ONLY) {
      // Also snap back-facing view at default zoom (verifies back zipper & crest silhouette at match camera!)
      const backPt = await tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${spot.x - 0.35}, ${spot.y - 0.85})`);
      await clickAt(tab, backPt.x, backPt.y, "right");
      await sleep(600);
      await stage("center volty back", (m) => { put(selfE(m), spot.x, spot.y); });
      await sleep(550);
      await snapPng(tab, join(OUT, `${MODE}_zoom_default_back.png`));
      await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 33, true)`);
      await clickAt(tab, facePt.x, facePt.y, "right");
      await sleep(700);
      await stage("center volty far", (m) => { put(selfE(m), spot.x, spot.y); });
      await sleep(550);
      await snapPng(tab, join(OUT, `${MODE}_zoom_far.png`));
    } else {
      const lineupName = MODE === "build" ? "match_build_lineup" : "match_lineup";
      await rec.begin(lineupName);
      await sleep(1100);
      const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
      let dest = await ground(spot.x + 2.4, spot.y + 0.1);
      await clickAt(tab, dest.x, dest.y, "right");
      await sleep(3600);
      await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 33, true)`);
      await sleep(1200);
      await snapPng(tab, join(OUT, `${MODE}_zoom_far.png`));
      dest = await ground(spot.x - 2.4, spot.y + 0.1);
      await clickAt(tab, dest.x, dest.y, "right");
      await sleep(3600);
      lineup = await rec.finish(lineupName, `VOLTY ${MODE} lineup`, undefined, 10);
    }

    // --- 10-figure 1600x900 FPS benchmark ---
    let bench: unknown = null;
    if (DO_BENCH && !STILL_ONLY) {
      if (chrome && chrome.exitCode === null) { try { process.kill(-chromePid!, "SIGKILL"); } catch {} chrome = null; chromePid = undefined; }
      await server.close().catch(() => {});
      server = null; activeRoomCode = ""; arrange = null; observerSeat = -1; jobs.length = 0;

      server = await startServer({
        port: 0, speed: 1, staticDir: DIST, logDir: join(tmpDir, "logs-bench"), log: () => {}, contentDir,
        hooks: { boundary: hook },
      });
      const launchedBench = await launchChrome(join(tmpDir, "profile-bench"), `${W},${H}`, ["--hide-scrollbars", ...gpuFlags()]);
      chrome = launchedBench.chrome; chromePid = chrome.pid;
      const btab = await Tab.open(launchedBench.devtools);
      await btab.send("Page.enable"); await btab.send("Runtime.enable");
      await btab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
      const binfo = await enterVoltyMatch(btab, server.httpUrl);
      const bspot = { x: binfo.team === "A" ? 112 : 128, y: 28.7 };
      await stage("bench seats", (m) => {
        arrange = (current) => {
          binfo.roster.forEach((r, i) => {
            const e = getEntity(current.world, current.world.players[r.seat].entityId);
            if (e) { e.atkReadyTick = current.world.tick + 100; put(e, bspot.x + (i % 4 - 1.5) * 2, bspot.y + (i < 4 ? -2 : 1)); }
          });
        };
        arrange(m);
      });
      await btab.eval(`${g}.debugCamera(${bspot.x}, ${bspot.y}, 24, true)`);
      await btab.eval(`${g}.debugShowcase(["volty","volty"], ${bspot.x}, ${bspot.y + 2}, 1.38, true)`);
      await sleep(1600);
      bench = await btab.eval(`(async()=>{
        const g=window.__cyber.game(), samples=[];
        const seats=g.assetDebug().figures.filter(f=>f.onScreen && !f.placeholder).length;
        const row=g.showcase.filter(s=>s.figure && g.debug().toScreen(s.group.position.x,s.group.position.z).visible).length;
        const visible=seats+row;
        let last=performance.now();
        for(let i=0;i<210;i++) {
          const t=await new Promise(requestAnimationFrame);
          if(i>0) samples.push(t-last);
          last=t;
        }
        const sorted=[...samples].sort((a,b)=>a-b);
        return {visible,seats,row,medianMs:Number(sorted[Math.floor(sorted.length*.5)].toFixed(2)),frames:samples.length,fps:Number((1000*samples.length/samples.reduce((a,b)=>a+b,0)).toFixed(2)),p95ms:Number(sorted[Math.floor(sorted.length*.95)].toFixed(2))};
      })()`);
      console.log("BENCH 10-FIG:", JSON.stringify(bench));
    }

    // --- Distinct-frame Slow-Motion Match Capture (same take, split into parts <= 8 MB & <= 40 s) ---
    let slowCapture: unknown = null;
    if (DO_SLOW && !STILL_ONLY) {
      if (chrome && chrome.exitCode === null) { try { process.kill(-chromePid!, "SIGKILL"); } catch {} chrome = null; chromePid = undefined; }
      if (server) { await server.close().catch(() => {}); server = null; }
      activeRoomCode = ""; arrange = null; observerSeat = -1; jobs.length = 0;

      const SLOW_SPEED = 0.16;
      const slowScale = 1 / SLOW_SPEED;
      server = await startServer({
        port: 0, speed: SLOW_SPEED, staticDir: DIST, logDir: join(tmpDir, "logs-slow"), log: () => {}, contentDir,
        hooks: { boundary: hook },
      });
      const launchedSlow = await launchChrome(join(tmpDir, "profile-slow"), `${W},${H}`, [
        "--hide-scrollbars",
        "--run-all-compositor-stages-before-draw",
        "--disable-gpu-compositing",
        "--autoplay-policy=no-user-gesture-required",
        ...gpuFlags(),
      ]);
      chrome = launchedSlow.chrome; chromePid = chrome.pid;
      const stab = await Tab.open(launchedSlow.devtools);
      await stab.send("Page.enable"); await stab.send("Runtime.enable");
      await stab.send("Page.addScriptToEvaluateOnNewDocument", { source: `(() => {
        const S = ${SLOW_SPEED};
        const origNow = performance.now.bind(performance);
        const t0 = origNow();
        performance.now = () => (origNow() - t0) * S;
        const origRaf = window.requestAnimationFrame.bind(window);
        window.requestAnimationFrame = (cb) => origRaf(() => cb(performance.now()));
      })();` });
      await stab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
      const sinfo = await enterVoltyMatch(stab, server.httpUrl);
      const { spot: sspot, fwd: sfwd, selfE: sselfE } = await setupCombatStage(sinfo, progs);
      await stab.eval(`${g}.debugCamera(${sspot.x + sfwd * 2.1}, ${sspot.y}, 24, true)`);
      await stab.eval(`${g}.debugCamera(${sspot.x + sfwd * 2.1}, ${sspot.y}, 24)`);
      const sPrePt = await stab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${sspot.x + sfwd * 0.2}, ${sspot.y})`);
      await clickAt(stab, sPrePt.x, sPrePt.y, "right");
      await sleep(700);
      await stage("slow reset pos", (m) => { put(sselfE(m), sspot.x, sspot.y); });
      await sleep(300);

      const slowFramesDir = join(tmpDir, "slow_frames");
      mkdirSync(slowFramesDir, { recursive: true });
      let slowCapturing = true, rawCount = 0, distinctCount = 0, prevB64 = "";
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
      await runCombatChoreography(stab, sinfo, slowScale);
      await stab.send("Page.stopScreencast");
      slowCapturing = false;
      const slowWallSec = (Date.now() - slowStartMs) / 1000;
      const slowGameSec = slowWallSec * SLOW_SPEED;
      const totalSec = distinctCount / 30;
      // Split cleanly into consecutive <= 30 s parts so every part stays well under 8 MB & 40 s!
      const partFrames = 30 * 28; // 28 s per part
      const parts: Array<{ file: string; bytes: number; durationSec: number }> = [];
      let partIdx = 1;
      for (let startF = 0; startF < distinctCount; startF += partFrames) {
        const count = Math.min(partFrames, distinctCount - startF);
        const fname = `match_combat_slow10x-${partIdx}.mp4`;
        const outMp4 = join(OUT, fname);
        let outBytes = 0;
        for (const crf of ["22", "25", "28"]) {
          const enc = spawnSync("ffmpeg", [
            "-y", "-loglevel", "error",
            "-framerate", "30", "-start_number", String(startF),
            "-i", join(slowFramesDir, "s%05d.jpg"),
            "-frames:v", String(count),
            "-an", "-c:v", "libx264", "-preset", "veryfast", "-crf", crf, "-pix_fmt", "yuv420p", "-movflags", "+faststart",
            outMp4,
          ], { encoding: "utf8" });
          if (enc.status !== 0) throw new Error(`slow part ${partIdx} encode failed: ${enc.stderr}`);
          outBytes = statSync(outMp4).size;
          if (outBytes <= 7_800_000) break;
        }
        parts.push({ file: fname, bytes: outBytes, durationSec: Number((count / 30).toFixed(2)) });
        partIdx++;
      }
      slowCapture = {
        speed: SLOW_SPEED,
        wallSec: Number(slowWallSec.toFixed(2)),
        gameSec: Number(slowGameSec.toFixed(2)),
        rawFrames: rawCount,
        distinctFrames: distinctCount,
        playbackSec: Number(totalSec.toFixed(2)),
        effectiveSlowFactor: Number((totalSec / Math.max(slowGameSec, 0.1)).toFixed(2)),
        parts,
      };
      console.log("SLOW CAPTURE:", JSON.stringify(slowCapture));
    }

    writeFileSync(join(OUT, `${MODE}_capture.json`), JSON.stringify({ mode: MODE, combat, lineup, slowCapture, events, clips, flight, bench, lineupSeats, pageErrors }, null, 2));
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
