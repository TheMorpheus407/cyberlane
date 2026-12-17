// Capture real LUX match combat, lineup, slow-motion combat, zoom comparison stills, and 10-figure 60 FPS benchmark.
//
// Modes:
//   LUX_MODE=build  -> records `match_build.mp4`, `match_build_lineup.mp4`, `build_zoom_default.png`, `build_zoom_far.png`
//   LUX_MODE=new    -> records `match_combat.mp4`, `match_lineup.mp4`, `match_combat_slow10x-*.mp4`,
//                      `new_zoom_default.png`, `new_zoom_far.png`, and 10-figure 1600x900 FPS benchmark
//   LUX_SKIP_SLOW=1 -> skip the 10x slow-motion pass (fast iteration)
//   LUX_SKIP_BENCH=1 -> skip the 10-figure benchmark pass (fast iteration)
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
const MODE = process.env.LUX_MODE ?? "new";
const OUT = process.env.LUX_OUT ?? join(repo, "tmp", "remote-out", `lux-match-${MODE}`);
const DIST = process.env.LUX_DIST ?? join(repo, "tmp", "lux-match-dist");
const REBUILD = process.env.LUX_BUILD !== "0";
const SKIP_SLOW = process.env.LUX_SKIP_SLOW === "1" || MODE === "build";
const SKIP_BENCH = process.env.LUX_SKIP_BENCH === "1" || MODE === "build";
const ANGLE = process.env.LUX_ANGLE ?? "vulkan";
const W = 1600;
const H = 900;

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
      else if (e.type === "damage") {
        events.push({ type: "damage", tick: e.tick, target: e.targetId, seat: e.instance.attackerSeat, program: e.instance.programId });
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

async function pressKey(tab: Tab, code: string, k: string, keyCode: number): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  await sleep(45);
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

async function saveShot(tab: Tab, path: string): Promise<void> {
  const shot = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
  writeFileSync(path, Buffer.from(shot.data, "base64"));
}

function splitFramesToMp4(framesDir: string, count: number, outDir: string, prefix: string, fps = 30, maxSec = 34): string[] {
  const perPart = Math.max(30, Math.floor(fps * maxSec));
  const parts = Math.max(1, Math.ceil(count / perPart));
  const outFiles: string[] = [];
  for (let i = 0; i < parts; i++) {
    const startIdx = i * perPart;
    const nFrames = Math.min(perPart, count - startIdx);
    if (nFrames <= 0) break;
    const dst = join(outDir, `${prefix}-${i + 1}.mp4`);
    let crf = 21;
    for (let attempt = 0; attempt < 3; attempt++) {
      const enc = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error",
        "-framerate", String(fps),
        "-start_number", String(startIdx),
        "-i", join(framesDir, "s%05d.jpg"),
        "-frames:v", String(nFrames),
        "-an", "-c:v", "libx264", "-preset", "medium", "-crf", String(crf),
        "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        dst,
      ], { encoding: "utf8" });
      if (enc.status !== 0) throw new Error(`slow mp4 part ${i + 1} failed: ${enc.stderr}`);
      if (statSync(dst).size <= 7_800_000) break;
      crf += 3;
    }
    outFiles.push(dst);
  }
  return outFiles;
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

/** Deterministic LUX combat choreography used identically for build, new, and slow-motion takes. */
async function runCombatTake(tab: Tab, s: MatchSession, timeScale: number): Promise<void> {
  const g = "window.__cyber.game()";
  const wait = (ms: number) => sleep(Math.round(ms * timeScale));
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[s.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[s.enemySeat].entityId) as Entity;
  const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
  const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${s.enemySeat})`);

  const refill = async (what: string) => {
    await stage(what, (m) => {
      const me = selfE(m);
      const fe = foeE(m);
      me.hp = me.maxHp = 3500;
      fe.hp = fe.maxHp = 4500;
      for (const ps of m.world.players[s.seat].programs) {
        ps.charges = ps.prog.maxCharges;
        ps.fill = 0;
      }
    });
  };

  // 1. Calm runway idle (~0.9 s)
  await wait(850);

  // 2. Walk ~90 deg north-right then sharp ~150 deg runway turn back toward fighting rival
  const wp1 = await ground(s.spot.x + s.fwd * 0.95, s.spot.y - 1.35);
  await clickAt(tab, wp1.x, wp1.y, "right");
  await wait(580);
  const wp2 = await ground(s.spot.x + s.fwd * 0.35, s.spot.y + 0.35);
  await clickAt(tab, wp2.x, wp2.y, "right");
  await stage("foe return fire 1", (m) => submitCommand(m.ctx, m.world, s.enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
  await wait(480);

  // 3. Ranged basic combo on a moving, fighting target + hit taken
  const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1200);
  await stage("foe sidestep", (m) => submitCommand(m.ctx, m.world, s.enemySeat, { type: "move", x: foeE(m).x, y: s.spot.y + 1.1 }));
  await wait(650);
  await stage("foe return fire 2", (m) => submitCommand(m.ctx, m.world, s.enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
  await wait(1550);

  // 4. Q: line (needle) on moving rival — also triggers LUX's "Clip that!" voice line on hit!
  await refill("refill Q");
  await stage("foe moves for Q", (m) => {
    const e = foeE(m);
    submitCommand(m.ctx, m.world, s.enemySeat, { type: "move", x: e.x - s.fwd * 1.2, y: s.spot.y - 0.1 });
  });
  await wait(180);
  let fpos = await foe();
  let aim = await ground(fpos.x - s.fwd * 0.35, fpos.y);
  await mouse(tab, "mouseMoved", aim.x, aim.y);
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"needle",x:${fpos.x - s.fwd * 0.35},y:${fpos.y}},"script")`);
  await wait(1050);

  // 5. Close into true melee range (<= 2.2 m) for runway backhand melee strikes
  await refill("refill melee");
  await stage("close for melee", (m) => {
    const me = selfE(m);
    submitCommand(m.ctx, m.world, s.enemySeat, { type: "move", x: me.x + s.fwd * 1.40, y: me.y + 0.08 });
  });
  await wait(850);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1400);

  // 6. Step opponent out to W/E/R distance & return fire (so casts play cleanly without melee override!)
  await refill("refill W/E/R");
  await stage("opponent steps for W/E", (m) => {
    const me = selfE(m);
    const fe = foeE(m);
    me.targetId = 0;
    submitCommand(m.ctx, m.world, s.enemySeat, { type: "move", x: me.x + s.fwd * 3.1, y: me.y + 0.15 });
    submitCommand(m.ctx, m.world, s.enemySeat, { type: "attack", target: me.alias[fe.team === 0 ? 0 : 1] });
  });
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(350);

  // W: cone (sweep)
  fpos = await foe();
  aim = await ground(fpos.x, fpos.y);
  await mouse(tab, "mouseMoved", aim.x, aim.y);
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"sweep",x:${fpos.x},y:${fpos.y}},"script")`);
  await wait(950);

  // E: ground area / circle (ripple)
  fpos = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"ripple",x:${fpos.x},y:${fpos.y}},"script")`);
  await wait(950);

  // R: targeted cast (contact)
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
  await wait(950);

  // 7. D: dash (stride)
  await refill("refill D/F");
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${s.spot.x - s.fwd * 0.9},y:${s.spot.y - 0.6}},"script")`);
  await wait(800);

  // 8. F: self-cast (buffer) — circular ring-light crown above head
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"buffer"},"script")`);
  await wait(1050);

  // 9. Disengage opponent & cast B: Uplink
  await stage("opponent disengages", (m) => {
    const me = selfE(m);
    const fe = foeE(m);
    me.targetId = 0;
    fe.targetId = 0;
    submitCommand(m.ctx, m.world, s.enemySeat, { type: "move", x: fe.x + s.fwd * 9.0, y: fe.y + 2.5 });
  });
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(450);
  await pressKey(tab, "KeyB", "b", 66);
  await wait(3600);
}

async function setupArena(tab: Tab, programs: unknown[], spotX: number, spotY: number): Promise<MatchSession> {
  const g = "window.__cyber.game()";
  const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
    `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`
  );
  observerSeat = info.seat;
  const mine = info.team;
  const side = (x: number): number => (mine === "A" ? x : 240 - x);
  const fwd = mine === "A" ? 1 : -1;
  const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;
  const spot = { x: side(spotX), y: spotY };

  await stage("place combatants and lane wave", (m) => {
    const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
    if (controllers) controllers[enemySeat] = null;
    grantCredits(m.world, info.seat, 50000, "passive");
    const quote = commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 12 }, programs: programs as never });
    if (!quote.ok) throw new Error(`commitBuild failed: ${quote.reason}`);
    for (const ps of m.world.players[info.seat].programs) {
      ps.charges = ps.prog.maxCharges;
      ps.fill = 0;
    }
    const me = selfE(m);
    const fe = foeE(m);
    me.hp = me.maxHp = 3500;
    fe.hp = fe.maxHp = 4500;
    put(me, spot.x, spot.y);
    put(fe, spot.x + fwd * 5.0, spot.y + 0.15);
    for (let i = 0; i < 4; i++) {
      createDrone(m.ctx, m.world, me.team === 0 ? 0 : 1, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.9), spot.y - 2.9);
    }
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: fe.x, y: spot.y + 1.1 });
  });
  await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.0}, ${spot.y}, 24, true)`);
  await tab.eval(`${g}.debugCamera(${spot.x + fwd * 2.0}, ${spot.y}, 24)`);
  return { seat: info.seat, team: mine, enemySeat, fwd, spot, roster: info.roster };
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
  // Preserve WebGL drawing buffer on both normal and slow sessions so screencast readback never strobes black or swaps channels.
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
    const n = document.querySelector('.lobby-name'); if (n) { n.value = 'LUX'; n.dispatchEvent(new Event('input')); }
    const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
    const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
    document.querySelector('.lobby-create')?.click();
  })()`);
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
  activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
  await sleep(250);
  await tab.eval(`document.querySelector('.figure-tile[data-figure="lux"]')?.click()`);
  await sleep(300);
  return { chrome: launched.chrome, tab };
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `lux-match-${MODE}-`));

  if (REBUILD) {
    console.log("building client into", relative(repo, DIST), "...");
    await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  }

  const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as {
    programs: { id: string; def: unknown }[];
  };
  const wantIds = ["needle", "sweep", "ripple", "contact", "stride", "buffer"];
  const programs = wantIds.map((id) => {
    const found = catalogue.programs.find((p) => p.id === id);
    if (!found) throw new Error(`Missing catalogue program: ${id}`);
    return found.def;
  });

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
      return me && me.figure === 'lux' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "all figures ready", 45000);

    const info = await setupArena(tab, programs, 112, 28.7);
    // Wait cleanly past opening horn, intro bark, and first_wave ("Drones deployed." at tick 300) so frame 0 never clips speech mid-word.
    await tab.waitFor(`${g}.debug().tick >= 380`, "opening audio settled", 25000);
    await sleep(600);

    const combatId = MODE === "build" ? "match_build" : "match_combat";
    await rec.begin(combatId);
    await tab.eval(`(function track(){
      const g=window.__cyber.game();
      const ref=g.units.figureOf(g.latest.self.id);
      const d=ref?.director;
      const name=d?.action && d.chosen===d.action.clip ? d.action.playClip : d?.chosen;
      const changes=window.__luxClips??=[];
      if(name && changes.at(-1)?.clip!==name) changes.push({clip:name,tick:g.latest.tick});
      if(!window.__luxEnd) requestAnimationFrame(track);
    })()`);
    await tab.eval(`(()=>{
      const g=window.__cyber.game(), launches=[], contacts=[];
      window.__luxLaunches=launches;
      window.__luxContacts=contacts;
      const place=g.attackPred.muzzlePoint.bind(g.attackPred);
      g.attackPred.muzzlePoint=(tip,offset)=>{
        const shot=place(tip,offset);
        if(tip) {
          launches.push({
            tick:g.latest.tick,
            error:Math.hypot(shot.x-tip.x,shot.y-tip.z,shot.h-tip.y),
            target:shot.target,
          });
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

    await runCombatTake(tab, info, 1.0);
    const clips = await tab.eval("window.__luxEnd=true; window.__luxClips");
    const launches = await tab.eval("window.__luxLaunches");
    const contacts = await tab.eval("window.__luxContacts");
    const combat = await rec.finish(combatId, MODE === "build" ? "LUX build combat" : "LUX combat", undefined, 38);

    // Ensure combat MP4 <= 7.8 MB
    const combatPath = join(OUT, `${combatId}.mp4`);
    let combatMb = statSync(combatPath).size / (1024 * 1024);
    if (combatMb > 7.8) {
      const tmpRe = join(tmpDir, `${combatId}_re.mp4`);
      const enc = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error", "-i", combatPath,
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "23", "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart", tmpRe,
      ], { encoding: "utf8" });
      if (enc.status === 0) cpSync(tmpRe, combatPath);
      combatMb = statSync(combatPath).size / (1024 * 1024);
    }
    console.log(`RECORDED ${combatId}.mp4 (${combatMb.toFixed(2)} MB, ${combat.loudness.durationSec}s)`);

    // --- Lineup + Zoom Stills ---
    await sleep(1400);
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const lineupSeats = info.roster.filter((r, i, rs) => r.figure !== "lux" && rs.findIndex((q) => q.figure === r.figure) === i).slice(0, 4);
    await stage("lineup", (m) => {
      put(selfE(m), info.spot.x, info.spot.y);
      const park = (world: StageMatch, e: Entity) => {
        e.atkReadyTick = world.world.tick + 100;
        e.hp = e.maxHp;
        e.targetId = 0;
      };
      arrange = (current) => {
        const me = selfE(current);
        park(current, me);
        if (Math.hypot(me.x - info.spot.x, me.y - info.spot.y) > 7) put(me, info.spot.x, info.spot.y);
        lineupSeats.forEach((r, i) => {
          const e = getEntity(current.world, current.world.players[r.seat].entityId);
          if (e) {
            park(current, e);
            put(e, info.spot.x + (i < 2 ? i - 2 : i - 1) * 2.4, info.spot.y - 2.4);
          }
        });
      };
      arrange(m);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged", info.spot.x - 3.6 + i * 1.6, info.spot.y + 4.8);
      }
    });
    const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
    await tab.eval(`${g}.debugCamera(${info.spot.x},${info.spot.y},24,true)`);
    await tab.eval(`${g}.debugCamera(${info.spot.x},${info.spot.y},24)`);
    await sleep(1100);
    const prefix = MODE === "build" ? "build" : "new";
    await saveShot(tab, join(OUT, `${prefix}_zoom_default.png`));

    const lineupId = MODE === "build" ? "match_build_lineup" : "match_lineup";
    await rec.begin(lineupId);
    await sleep(1100);
    let dest = await ground(info.spot.x + 2.4, info.spot.y + 0.1);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3600);
    await tab.eval(`${g}.debugCamera(${info.spot.x},${info.spot.y},33,true)`);
    await sleep(1100);
    await saveShot(tab, join(OUT, `${prefix}_zoom_far.png`));
    await sleep(300);
    dest = await ground(info.spot.x - 2.4, info.spot.y + 0.1);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3600);
    const lineup = await rec.finish(lineupId, "LUX District lineup", undefined, 10.5);
    console.log(`RECORDED ${lineupId}.mp4 (${(statSync(join(OUT, `${lineupId}.mp4`)).size / 1048576).toFixed(2)} MB)`);

    if (MODE === "new") {
      // Live match-lighting side-by-side Ally Pink vs Rival Lime (front-3/4 + back-3/4 showing glowing fibre-optic ponytail & PIP)
      const tx = info.spot.x;
      const ty = info.spot.y;
      await stage("teams clear", (m) => {
        const clearAway = (current: StageMatch) => {
          for (const e of current.world.entities) {
            if (!e.alive || (e.kind !== "operative" && e.kind !== "drone")) continue;
            if (Math.hypot(e.x - tx, e.y - ty) < 14) {
              e.atkReadyTick = current.world.tick + 100;
              e.targetId = 0;
              put(e, tx - 18, ty - 14);
            }
          }
        };
        arrange = clearAway;
        clearAway(m);
      });
      await tab.eval(`(() => {
        const g = ${g};
        g.debugShowcase(["lux","lux","lux","lux"], ${tx}, ${ty}, 1.95, false);
        const yaws = [0.32, 0.32, 2.55, 2.55];
        g.showcase.forEach((s, i) => { s.yaw = yaws[i]; s.group.rotation.y = yaws[i]; });
        g.debugCamera(${tx}, ${ty}, 11.4, true);
      })()`);
      await sleep(850);
      await saveShot(tab, join(OUT, "lux_in_match_teams.png"));
      await tab.eval(`${g}.debugShowcase(null)`);

      // Capture real-match B Uplink at match camera (distance 24) across all 8 compass facings (0..315 deg)!
      await stage("uplink8 clear", (m) => {
        const me = selfE(m);
        put(me, tx, ty);
        me.hp = me.maxHp = 3500;
        for (const ps of m.world.players[info.seat].programs) {
          ps.charges = ps.prog.maxCharges;
          ps.fill = 0;
        }
        arrange = (current) => {
          const curMe = selfE(current);
          curMe.hp = curMe.maxHp = 3500;
          curMe.targetId = 0;
          for (const e of current.world.entities) {
            if (e.id === curMe.id || !e.alive || (e.kind !== "operative" && e.kind !== "drone")) continue;
            if (Math.hypot(e.x - tx, e.y - ty) < 16) {
              e.atkReadyTick = current.world.tick + 100;
              e.targetId = 0;
              put(e, tx - 20, ty - 16);
            }
          }
        };
        arrange(m);
      });
      await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
      await tab.eval(`${g}.debugCamera(${tx}, ${ty}, 24, true)`);
      await tab.eval(`${g}.debugCamera(${tx}, ${ty}, 24)`);
      await sleep(350);
      await pressKey(tab, "KeyB", "b", 66);
      await sleep(500);
      const uplink8Meta: { k: number; deg: number; chosen: string; yaw: number }[] = [];
      for (let k = 0; k < 8; k++) {
        const yaw = (k * Math.PI) / 4;
        await tab.eval(`(() => {
          const g = ${g};
          const y = ${yaw};
          g.predictor.facingX = Math.sin(y);
          g.predictor.facingY = Math.cos(y);
          const v = g.units.visuals.get(g.latest.self.id);
          if (v) { v.yaw = y; v.group.rotation.y = y; }
        })()`);
        await sleep(95);
        const st = await tab.eval<{ chosen: string; yaw: number }>(`(() => {
          const g = ${g};
          const v = g.units.visuals.get(g.latest.self.id);
          return { chosen: v?.figure?.director.chosen ?? "none", yaw: Number((v?.yaw ?? 0).toFixed(3)) };
        })()`);
        uplink8Meta.push({ k, deg: k * 45, ...st });
        await saveShot(tab, join(OUT, `uplink8_f${k}.png`));
      }
      writeFileSync(join(OUT, "uplink8_meta.json"), JSON.stringify(uplink8Meta, null, 2));
      console.log("UPLINK 8-FACING:", JSON.stringify(uplink8Meta));
    }

    let bench: unknown = null;
    let slowCapture: unknown = null;

    if (MODE === "new" && !SKIP_BENCH) {
      if (chrome && chrome.exitCode === null) {
        try { process.kill(-chromePid!, "SIGKILL"); } catch {}
        chrome = null;
        chromePid = undefined;
      }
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
      const launchedBench = await launchChrome(join(tmpDir, "profile-bench"), `${W},${H}`, ["--hide-scrollbars", ...gpuArgs]);
      chrome = launchedBench.chrome;
      chromePid = chrome.pid;
      const btab = await Tab.open(launchedBench.devtools);
      await btab.send("Page.enable");
      await btab.send("Runtime.enable");
      await btab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
      await btab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
      await btab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "bench lobby", 30000);
      await btab.eval(`(() => {
        const n = document.querySelector('.lobby-name'); if (n) { n.value = 'LUX'; n.dispatchEvent(new Event('input')); }
        const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
        const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
        document.querySelector('.lobby-create')?.click();
      })()`);
      await btab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "bench room", 15000);
      activeRoomCode = await btab.eval<string>("window.__cyber.room?.code ?? ''");
      await sleep(200);
      await btab.eval(`document.querySelector('.figure-tile[data-figure="lux"]')?.click()`);
      await sleep(200);
      await btab.eval("document.querySelector('.lobby-start')?.click()");
      await btab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "bench start", 30000);
      await btab.waitFor(`(() => {
        const a = ${g}.assetDebug();
        const me = a.figures.find(f => f.seat === ${g}.match.seat);
        return me && me.figure === 'lux' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
      })()`, "bench figures ready", 45000);
      const binfo = await btab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
        `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`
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
      await btab.eval(`${g}.debugCamera(${bspot.x},${bspot.y},24,true)`);
      await btab.eval(`${g}.debugShowcase(["lux","lux"],${bspot.x},${bspot.y + 2},1.38,true)`);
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
        return {visible,seats,row,medianMs:sorted[Math.floor(sorted.length*.5)],frames:samples.length,fps:1000*samples.length/samples.reduce((a,b)=>a+b,0),p95ms:sorted[Math.floor(sorted.length*.95)]};
      })()`);
      console.log("BENCH 10-FIG:", JSON.stringify(bench));
    }

    if (MODE === "new" && !SKIP_SLOW) {
      if (server) { await server.close().catch(() => {}); server = null; }
      if (chrome && chrome.exitCode === null) {
        try { process.kill(-chromePid!, "SIGKILL"); } catch {}
        chrome = null;
        chromePid = undefined;
      }
      const SLOW_SPEED = 0.15;
      const slowScale = 1 / SLOW_SPEED;
      activeRoomCode = "";
      arrange = null;
      observerSeat = -1;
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
        return me && me.figure === 'lux' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
      })()`, "slow figures ready", 45000);

      const sinfo = await setupArena(stab, programs, 112, 28.7);
      await sleep(1200);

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
      await runCombatTake(stab, sinfo, slowScale);
      await stab.send("Page.stopScreencast");
      slowCapturing = false;
      const slowWallSec = (Date.now() - slowStartMs) / 1000;
      const slowGameSec = slowWallSec * SLOW_SPEED;
      const parts = splitFramesToMp4(slowFramesDir, distinctCount, OUT, "match_combat_slow10x", 30, 34);
      slowCapture = {
        speed: SLOW_SPEED,
        wallSec: Number(slowWallSec.toFixed(2)),
        gameSec: Number(slowGameSec.toFixed(2)),
        rawFrames: rawCount,
        distinctFrames: distinctCount,
        duplicatesDropped: rawCount - distinctCount,
        playbackSec: Number((distinctCount / 30).toFixed(2)),
        effectiveSlowFactor: Number(((distinctCount / 30) / Math.max(slowGameSec, 0.1)).toFixed(2)),
        parts: parts.map((p) => ({ file: relative(OUT, p), mb: Number((statSync(p).size / 1048576).toFixed(2)) })),
      };
      console.log("SLOW CAPTURE:", JSON.stringify(slowCapture));
    }

    writeFileSync(join(OUT, `capture_${MODE}.json`), JSON.stringify({ mode: MODE, combat, lineup, slowCapture, events, clips, launches, contacts, bench, lineupSeats, pageErrors }, null, 2));
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
