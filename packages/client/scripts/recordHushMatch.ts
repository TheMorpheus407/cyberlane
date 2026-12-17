// Capture real HUSH match combat, lineup, zoom stills, 1/10th-speed slow-motion combat parts,
// and 10-figure 1600x900 FPS benchmark on District with synchronized game sound.
//
// Modes:
//   HUSH_MODE=build -> records `match_build.mp4`, `match_build_lineup.mp4`, `build_zoom_default.png`, `build_zoom_far.png`
//   HUSH_MODE=quick -> records `match_combat.mp4`, `match_lineup.mp4`, `new_zoom_default.png`, `new_zoom_far.png` (fast pass)
//   HUSH_MODE=new   -> full delivery set + 10-figure 60 FPS benchmark + distinct-frame 1/10th-speed slow-motion parts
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
const MODE = (process.env.HUSH_MODE ?? "new") as "build" | "quick" | "new";
const OUT = process.env.HUSH_OUT ?? join(repo, "tmp", "remote-out", `hush-match-${MODE}`);
const DIST = process.env.HUSH_DIST ?? join(repo, "tmp", "hush-match-dist");
const REBUILD = process.env.HUSH_BUILD !== "0";
const W = 1600;
const H = 900;
const ANGLE = process.env.HUSH_ANGLE ?? "gl";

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
      if (e.type === "cast") {
        events.push({ type: "cast", tick: e.tick, seat: e.seat, program: e.program });
      } else if (e.type === "damage") {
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
  const snap = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
  writeFileSync(path, Buffer.from(snap.data, "base64"));
}

function splitMp4Parts(srcFramesDir: string, count: number, outDir: string, prefix: string, fps = 30, maxSec = 34): string[] {
  const perPart = Math.max(30, Math.floor(maxSec * fps));
  const outFiles: string[] = [];
  let partIdx = 1;
  for (let start = 0; start < count; start += perPart) {
    const n = Math.min(perPart, count - start);
    if (n < 15 && outFiles.length > 0) break;
    const outPath = join(outDir, `${prefix}-${partIdx}.mp4`);
    let crf = 20;
    while (crf <= 28) {
      const enc = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error",
        "-framerate", String(fps),
        "-start_number", String(start),
        "-i", join(srcFramesDir, "s%05d.jpg"),
        "-frames:v", String(n),
        "-an",
        "-c:v", "libx264", "-preset", "veryfast", "-crf", String(crf),
        "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        outPath,
      ], { encoding: "utf8" });
      if (enc.status !== 0) throw new Error(`slow part ${partIdx} encode failed: ${enc.stderr}`);
      const mb = statSync(outPath).size / (1024 * 1024);
      if (mb <= 7.6) break;
      crf += 2;
    }
    outFiles.push(outPath);
    partIdx++;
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

/** Identical HUSH combat choreography shared across build, new, and 1/10th-speed slow-motion recordings. */
async function runHushCombatTake(
  tab: Tab,
  info: MatchSession,
  speedScale: number,
  playVoice: boolean,
): Promise<void> {
  const g = "window.__cyber.game()";
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.enemySeat].entityId) as Entity;
  const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
  const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${info.enemySeat})`);
  const wait = (ms: number) => sleep(Math.round(ms * speedScale));
  const { spot, fwd, enemySeat } = info;

  const refill = async () => {
    await stage("refill", (m) => {
      const me = selfE(m);
      const foeEnt = foeE(m);
      me.hp = me.maxHp = 3500;
      foeEnt.hp = foeEnt.maxHp = 4500;
      for (const ps of m.world.players[info.seat].programs) {
        ps.charges = ps.prog.maxCharges;
        ps.fill = 0;
      }
    });
  };

  if (playVoice) {
    await wait(160);
    await tab.eval(`${g}.matchAudio?.onOwnRespawn?.()`);
  }

  // 1. Calm upright wall idle beat (~0.85 s)
  await wait(850);

  // 2. Deliberate walk + turn while enemy returns fire (hit taken!)
  const walk1 = await ground(spot.x + fwd * 0.9, spot.y - 1.15);
  await clickAt(tab, walk1.x, walk1.y, "right");
  await wait(550);
  const walk2 = await ground(spot.x + fwd * 0.35, spot.y + 0.30);
  await clickAt(tab, walk2.x, walk2.y, "right");
  await stage("foe return fire 1", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
  await wait(500);

  // 3. Basic ranged attacks on a moving, fighting target + hit taken
  const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1250);
  await stage("foe sidestep", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: spot.y + 1.1 }));
  await wait(700);
  await stage("foe return fire 2", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
  await wait(1400);

  // 4. Cast shape 1: LINE (`needle` — braced monolith forearm cannon) on moving foe (clear auto-attack first so full cast plays!)
  await refill();
  await stage("stop before line cast", (m) => {
    selfE(m).targetId = 0;
    const e = foeE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x - fwd * 1.1, y: spot.y - 0.1 });
  });
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(240);
  let f = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"needle",x:${f.x - fwd * 0.4},y:${f.y}},"script")`);
  await wait(1050);

  // 5. Cast shape 2: MOVE/DASH (`stride` — upright heavy shoulder-barge closing to melee!)
  await refill();
  f = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${f.x - fwd * 1.45},y:${f.y}},"script")`);
  await wait(780);

  // 6. Close-range MELEE basic attacks (solemn vertical hydraulic hammer blow!)
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1650);

  // Step foe cleanly 3.5 m east (do NOT override move with attack on same tick!) so HUSH has clean open framing
  // and receives a clean standalone incoming hit beat before W/E/R/F casts!
  await refill();
  await stage("step foe clear for hit and casts", (m) => {
    const me = selfE(m);
    me.targetId = 0;
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: me.x + fwd * 3.6, y: me.y + 0.15 });
  });
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(650);
  await stage("foe fires clean hit beat", (m) => {
    const me = selfE(m);
    const fe = foeE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: me.alias[fe.team === 0 ? 0 : 1] });
  });
  await wait(750);

  // 7. Cast shape 3: CONE (`sweep` — cathedral doors sweeping wide forward)
  f = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"sweep",x:${f.x},y:${f.y}},"script")`);
  await wait(1050);

  // 8. Cast shape 4: CIRCLE (`ripple` — overhead two-hand benediction pressed to ground)
  await refill();
  f = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"ripple",x:${f.x},y:${f.y}},"script")`);
  await wait(1050);

  // 9. Cast shape 5: TARGET (`contact` — polite bow with left palm over chest & right emitter lock)
  await refill();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
  await wait(1050);

  // 10. Cast shape 6: SELF (`buffer` — cross-chest seal expanding wide into tall monolith)
  await refill();
  await stage("clear target before self cast", (m) => { selfE(m).targetId = 0; });
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(120);
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"buffer"},"script")`);
  await wait(1100);

  // 11. Disengage opponent cleanly & cast B: Uplink (solemn confessional vigil with unobstructed 5-candle visor!)
  await stage("foe disengages", (m) => {
    const e = foeE(m);
    e.targetId = 0;
    selfE(m).targetId = 0;
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x + fwd * 9.0, y: e.y + 2.5 });
  });
  await tab.eval(`${g}.foreignCommand({type:"stop"},"script")`);
  await wait(420);
  await pressKey(tab, "KeyB", "b", 66);
  await wait(3600);
}

async function setupArena(
  tab: Tab,
  programs: unknown[],
  spotX: number,
  spotY: number,
): Promise<MatchSession> {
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
    const quote = commitBuild(m.ctx, m.world, info.seat, {
      augments: { compute: 12 },
      programs: programs as never,
    });
    if (!quote.ok) throw new Error(`commitBuild failed: ${quote.reason}`);
    for (const ps of m.world.players[info.seat].programs) {
      ps.charges = ps.prog.maxCharges;
      ps.fill = 0;
    }
    const me = selfE(m);
    const foeEnt = foeE(m);
    me.hp = me.maxHp = 3500;
    foeEnt.hp = foeEnt.maxHp = 4500;
    put(me, spot.x, spot.y);
    put(foeEnt, spot.x + fwd * 5.0, spot.y + 0.15);
    for (let i = 0; i < 4; i++) {
      createDrone(m.ctx, m.world, me.team === 0 ? 0 : 1, 0, i < 2 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.9), spot.y - 3.0);
    }
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeEnt.x, y: spot.y + 1.15 });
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

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `hush-match-${MODE}-`));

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
      return me && me.figure === 'hush' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "all figures ready", 45000);

    const info = await setupArena(tab, programs, 112, 28.7);
    // Let opening callouts finish cleanly before frame 0 so speech is never clipped mid-sentence.
    await sleep(7800);

    const combatId = MODE === "build" ? "match_build" : "match_combat";
    await rec.begin(combatId);
    await tab.eval(`(function track(){
      const g=window.__cyber.game();
      const ref=g.units.figureOf(g.latest.self.id);
      const d=ref?.director;
      const name=d?.action && d.chosen===d.action.clip ? d.action.playClip : d?.chosen;
      const changes=window.__hushClips??=[];
      if(name && changes.at(-1)?.clip!==name) changes.push({clip:name,tick:g.latest.tick});
      if(!window.__hushEnd) requestAnimationFrame(track);
    })()`);
    await tab.eval(`(()=>{
      const g=window.__cyber.game(), launches=[], contacts=[];
      window.__hushLaunches=launches;
      window.__hushContacts=contacts;
      const place=g.attackPred.muzzlePoint.bind(g.attackPred);
      g.attackPred.muzzlePoint=(tip,offset)=>{
        const shot=place(tip,offset);
        if(tip) {
          const director=g.units.figureOf(g.latest.self.id)?.director;
          launches.push({
            tick:g.latest.tick,
            error:Number(Math.hypot(shot.x-tip.x,shot.y-tip.z,shot.h-tip.y).toFixed(4)),
            target:shot.target,
            leadMs:director?.action ? Math.round((director.action.markAt-director.action.start)*1000) : null,
          });
        }
        return shot;
      };
      const hit=g.units.hit.bind(g.units);
      g.units.hit=(id)=>{
        const shot=g.attackPred.shots.find(s=>s.target===id && s.hitTick!==null);
        const target=g.lastPos.get(id);
        if(shot && target) contacts.push({tick:shot.hitTick,centreDistance:Number(Math.hypot(shot.x-target.x,shot.y-target.y).toFixed(3)),radius:target.radius});
        hit(id);
      };
    })()`);

    await runHushCombatTake(tab, info, 1.0, true);
    const clips = await tab.eval("window.__hushEnd=true; window.__hushClips");
    const flight = await tab.eval("({launches:window.__hushLaunches,contacts:window.__hushContacts})");
    const combat = await rec.finish(combatId, MODE === "build" ? "HUSH build combat" : "HUSH combat", undefined, 38);

    const combatPath = join(OUT, `${combatId}.mp4`);
    let combatMb = statSync(combatPath).size / 1048576;
    if (combatMb > 7.6) {
      const tmpRe = join(tmpDir, `${combatId}_re.mp4`);
      const enc = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error", "-i", combatPath,
        "-c:v", "libx264", "-preset", "veryfast", "-crf", "23", "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "128k", "-movflags", "+faststart", tmpRe,
      ], { encoding: "utf8" });
      if (enc.status === 0) cpSync(tmpRe, combatPath);
      combatMb = statSync(combatPath).size / 1048576;
    }
    console.log(`RECORDED ${combatId}.mp4 (${combatMb.toFixed(2)} MB, ${combat.loudness.durationSec}s, clips=${JSON.stringify(clips)})`);

    // --- LINEUP + ZOOM STILLS ---
    await sleep(1400);
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const lineupSeats = info.roster.filter((r, i, rs) => r.figure !== "hush" && rs.findIndex((q) => q.figure === r.figure) === i).slice(0, 4);
    const lineupSeatIds = new Set(lineupSeats.map((r) => r.seat));
    await stage("lineup", (m) => {
      put(selfE(m), info.spot.x, info.spot.y);
      const park = (world: StageMatch, e: Entity) => {
        e.atkReadyTick = world.world.tick + 120;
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
            put(e, info.spot.x + (i < 2 ? i - 2 : i - 1) * 2.45, info.spot.y - 2.45);
          }
        });
        // Keep non-lineup seats cleanly away from center lane so stray bots never fire beams into the lineup frame
        for (const r of info.roster) {
          if (r.seat === info.seat || lineupSeatIds.has(r.seat)) continue;
          const e = getEntity(current.world, current.world.players[r.seat].entityId);
          if (e) {
            park(current, e);
            put(e, r.team === "A" ? 24 : 216, 28.7);
          }
        }
      };
      arrange(m);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0, i < 3 ? "melee" : "ranged", info.spot.x - 3.6 + i * 1.6, info.spot.y + 4.9);
      }
    });
    const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
    await tab.eval(`${g}.debugCamera(${info.spot.x},${info.spot.y},24,true)`);
    await tab.eval(`${g}.debugCamera(${info.spot.x},${info.spot.y},24)`);
    await sleep(500);
    // Face front-3/4 toward the match camera cleanly before snapping default zoom still!
    const faceCam = await ground(info.spot.x + 0.18, info.spot.y + 0.35);
    await clickAt(tab, faceCam.x, faceCam.y, "right");
    await sleep(800);
    const prefix = MODE === "build" ? "build" : "new";
    await saveShot(tab, join(OUT, `${prefix}_zoom_default.png`));

    const lineupId = MODE === "build" ? "match_build_lineup" : "match_lineup";
    await rec.begin(lineupId);
    await sleep(1000);
    // Walk East, then SW front-left, then far zoom walk West so all lane headings are visible!
    let dest = await ground(info.spot.x + 2.5, info.spot.y + 0.15);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(2200);
    dest = await ground(info.spot.x + 0.15, info.spot.y + 0.85);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(1600);
    await tab.eval(`${g}.debugCamera(${info.spot.x},${info.spot.y},33,true)`);
    await sleep(1000);
    await saveShot(tab, join(OUT, `${prefix}_zoom_far.png`));
    dest = await ground(info.spot.x - 2.5, info.spot.y + 0.15);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3400);
    const lineup = await rec.finish(lineupId, "HUSH District lineup", undefined, 11.0);
    console.log(`RECORDED ${lineupId}.mp4 (${(statSync(join(OUT, `${lineupId}.mp4`)).size / 1048576).toFixed(2)} MB)`);

    let bench: unknown = null;
    let slowCapture: unknown = null;

    if (MODE === "new") {
      // --- 10-FIGURE 1600x900 FPS BENCHMARK ---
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
        const n = document.querySelector('.lobby-name'); if (n) { n.value = 'HUSH'; n.dispatchEvent(new Event('input')); }
        const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
        const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
        document.querySelector('.lobby-create')?.click();
      })()`);
      await btab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "bench room", 15000);
      activeRoomCode = await btab.eval<string>("window.__cyber.room?.code ?? ''");
      await sleep(200);
      await btab.eval(`document.querySelector('.figure-tile[data-figure="hush"]')?.click()`);
      await sleep(200);
      await btab.eval("document.querySelector('.lobby-start')?.click()");
      await btab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "bench start", 30000);
      await btab.waitFor(`(() => {
        const a = ${g}.assetDebug();
        const me = a.figures.find(f => f.seat === ${g}.match.seat);
        return me && me.figure === 'hush' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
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
              e.atkReadyTick = current.world.tick + 120;
              put(e, bspot.x + (i % 4 - 1.5) * 2.1, bspot.y + (i < 4 ? -2 : 1));
            }
          });
        };
        arrange(m);
      });
      await btab.eval(`${g}.debugCamera(${bspot.x},${bspot.y},24,true)`);
      await btab.eval(`${g}.debugShowcase(["hush","hush"],${bspot.x},${bspot.y + 2.2},1.45,true)`);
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

      // Capture real-match Team A (magenta) + Team B (lime) HUSH side-by-side at 24 m and 33 m zoom on District!
      await btab.eval(`${g}.debugShowcase(["hush","hush"],${bspot.x},${bspot.y + 2.2},2.1,false)`);
      await btab.eval(`${g}.debugCamera(${bspot.x},${bspot.y + 2.2},24,true)`);
      await sleep(350);
      await saveShot(btab, join(OUT, "new_teams_default.png"));
      await btab.eval(`${g}.debugCamera(${bspot.x},${bspot.y + 2.2},33,true)`);
      await sleep(350);
      await saveShot(btab, join(OUT, "new_teams_far.png"));

      // --- 1/10th-SPEED DISTINCT-FRAME SLOW-MOTION TAKE ---
      await server.close().catch(() => {});
      server = null;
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
        return me && me.figure === 'hush' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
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
      await runHushCombatTake(stab, sinfo, slowScale, false);
      await stab.send("Page.stopScreencast");
      slowCapturing = false;
      const slowWallSec = (Date.now() - slowStartMs) / 1000;
      const slowGameSec = slowWallSec * SLOW_SPEED;
      const parts = splitMp4Parts(slowFramesDir, distinctCount, OUT, "match_combat_slow10x", 30, 34);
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

    writeFileSync(join(OUT, `capture_${MODE}.json`), JSON.stringify({
      mode: MODE, combat, lineup, slowCapture, events, clips, flight, bench, lineupSeats, pageErrors,
    }, null, 2));
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    if (server) await server.close().catch(() => {});
    if (chrome && chrome.exitCode === null) cleanup();
    else if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
