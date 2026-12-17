// Capture real OPAL match combat, lineup, slow-motion combat, match stills, and 10-figure 60 FPS benchmark on District.
//
// Modes:
//   OPAL_MODE=build  -> records `match_build.mp4`, `match_build_lineup.mp4`, `build_default.png`, `build_far.png`
//   OPAL_MODE=new    -> records `match_combat.mp4`, `match_lineup.mp4`, `match_combat_slow10x-*.mp4`,
//                       `new_default.png`, `new_far.png`, and 10-figure 1600x900 FPS benchmark
//   OPAL_SKIP_SLOW=1 -> skip the 10x slow-motion pass (useful for fast iteration passes)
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
const MODE = process.env.OPAL_MODE ?? "new";
const OUT = process.env.OPAL_OUT ?? join(repo, "tmp", "remote-out", `opal-match-${MODE}`);
const DIST = process.env.OPAL_DIST ?? join(repo, "tmp", "opal-match-dist");
const REBUILD = process.env.OPAL_BUILD !== "0";
const SKIP_SLOW = process.env.OPAL_SKIP_SLOW === "1" || MODE === "build";
const SKIP_BENCH = process.env.OPAL_SKIP_BENCH === "1" || MODE === "build";
const W = 1600;
const H = 900;
const ANGLE = process.env.OPAL_ANGLE ?? "gl";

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

async function savePng(tab: Tab, path: string): Promise<void> {
  const shot = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
  writeFileSync(path, Buffer.from(shot.data, "base64"));
}

function splitMp4Parts(srcMp4: string, outPrefix: string, maxSec = 32, maxBytes = 7_600_000): string[] {
  const probe = spawnSync("ffprobe", [
    "-v", "error", "-show_entries", "format=duration", "-of", "default=noprint_wrappers=1:nokey=1", srcMp4,
  ], { encoding: "utf8" });
  const dur = Number.parseFloat((probe.stdout || "0").trim()) || 0;
  const sz = statSync(srcMp4).size;
  if (dur <= maxSec && sz <= maxBytes) {
    const single = `${outPrefix}-1.mp4`;
    cpSync(srcMp4, single);
    return [single];
  }
  const nByDur = Math.ceil(dur / maxSec);
  const nBySize = Math.ceil(sz / (maxBytes * 0.85));
  const parts = Math.max(nByDur, nBySize, 2);
  const seg = dur / parts;
  const outFiles: string[] = [];
  for (let i = 0; i < parts; i++) {
    const ss = (i * seg).toFixed(3);
    const dst = `${outPrefix}-${i + 1}.mp4`;
    const enc = spawnSync("ffmpeg", [
      "-y", "-loglevel", "error", "-ss", ss, "-i", srcMp4, "-t", (seg + 0.05).toFixed(3),
      "-an", "-c:v", "libx264", "-preset", "medium", "-crf", "21", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
      dst,
    ], { encoding: "utf8" });
    if (enc.status !== 0) throw new Error(`split part ${i + 1} failed: ${enc.stderr}`);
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

interface CombatRunOpts {
  tab: Tab;
  g: string;
  info: { seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] };
  enemySeat: number;
  spot: { x: number; y: number };
  fwd: number;
  timeScale: number;
  triggerSpawnVoice?: boolean;
}

/** Deterministic OPAL combat choreography used identically for normal speed, build comparison, and slow-mo takes. */
async function runOpalCombatChoreography(o: CombatRunOpts): Promise<void> {
  const { tab, g, info, enemySeat, spot, fwd, timeScale } = o;
  const wait = (ms: number) => sleep(Math.round(ms * timeScale));
  const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
  const foeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[enemySeat].entityId) as Entity;
  const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
  const foe = () => tab.eval<{ x: number; y: number; sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${enemySeat})`);

  const refillResources = async (what: string) => {
    await stage(what, (m) => {
      const me = selfE(m);
      me.hp = me.maxHp = 3500;
      const fe = foeE(m);
      fe.hp = fe.maxHp = 3500;
      for (const ps of m.world.players[info.seat].programs) {
        ps.charges = ps.prog.maxCharges;
      }
    });
  };

  if (o.triggerSpawnVoice) {
    await wait(120);
    await tab.eval(`${g}.matchAudio?.onOwnRespawn?.()`);
  }

  // 1. Calm idle (~0.9 s) so OPAL's standing silhouette reads cleanly first.
  await wait(850);

  // 2. Walk ~90 deg north-right then sharp ~150 deg turn back south-east toward fighting target.
  const wp1 = await ground(spot.x + fwd * 0.9, spot.y - 1.35);
  await clickAt(tab, wp1.x, wp1.y, "right");
  await wait(550);
  const wp2 = await ground(spot.x + fwd * 0.35, spot.y + 0.35);
  await clickAt(tab, wp2.x, wp2.y, "right");
  await stage("foe return fire", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
  await wait(500);

  // 3. Basic ranged attacks on a moving, fighting target + hit taken!
  const targetAlias = await stage("target handle", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(1150);
  await stage("foe sidestep 1", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: spot.y + 1.0 }));
  await wait(650);
  await stage("foe return fire 2", (m) => submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: selfE(m).alias[foeE(m).team === 0 ? 0 : 1] }));
  await wait(1650);

  // 4. Cast Q: line (needle) on moving target
  await refillResources("refill Q");
  await stage("foe advances for Q", (m) => {
    const e = foeE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x - fwd * 1.4, y: spot.y - 0.1 });
  });
  await wait(180);
  let fpos = await foe();
  let aim = await ground(fpos.x - fwd * 0.45, fpos.y);
  await mouse(tab, "mouseMoved", aim.x, aim.y);
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"needle",x:${fpos.x - fwd * 0.4},y:${fpos.y}},"script")`);
  await wait(1050);

  // 5. Close in to real melee range (<= 2.2 m center-to-center) for melee attack + Cast W (cone) + Cast E (circle)
  await refillResources("refill W/E");
  await stage("close for melee", (m) => {
    const me = selfE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: me.x + fwd * 1.40, y: me.y + 0.08 });
  });
  await wait(850);
  await tab.eval(`${g}.foreignCommand({type:"attack",target:${targetAlias}},"script")`);
  await wait(850);

  // Step opponent cleanly out to cone/circle distance & return fire
  await stage("opponent steps for W/E", (m) => {
    const me = selfE(m);
    const fe = foeE(m);
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: me.x + fwd * 3.1, y: me.y + 0.15 });
    submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: me.alias[fe.team === 0 ? 0 : 1] });
  });
  await wait(300);

  // W: cone (sweep)
  fpos = await foe();
  aim = await ground(fpos.x, fpos.y);
  await mouse(tab, "mouseMoved", aim.x, aim.y);
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"sweep",x:${fpos.x},y:${fpos.y}},"script")`);
  await wait(1000);

  // E: circle / ground area (ripple)
  fpos = await foe();
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"ripple",x:${fpos.x},y:${fpos.y}},"script")`);
  await wait(1000);

  // 6. R: targeted cast (contact)
  await refillResources("refill R/D/F");
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`);
  await wait(950);

  // 7. D: dash (stride) — eerily upright floating mannequin hover-glide
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${spot.x - fwd * 0.8},y:${spot.y - 0.6}},"script")`);
  await wait(850);

  // 8. F: self-cast (buffer) — symmetrical oval arms framing tall opal crest
  await tab.eval(`${g}.foreignCommand({type:"cast",program:"buffer"},"script")`);
  await wait(1100);

  // 9. Disengage opponent & cast B: Uplink (pedestal framing pose + channel!)
  await stage("opponent disengages", (m) => {
    const e = foeE(m);
    e.targetId = 0;
    submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: e.x + fwd * 8.5, y: e.y + 2.5 });
  });
  await pressKey(tab, "KeyS", "s", 83);
  await wait(450);
  await pressKey(tab, "KeyB", "b", 66);
  await wait(3400);
}

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `opal-match-${MODE}-`));

  if (REBUILD) {
    console.log("building client into", relative(repo, DIST), "...");
    await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  }

  const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as {
    programs: { id: string; def: unknown }[];
  };
  const wantedProgs = ["needle", "sweep", "ripple", "contact", "stride", "buffer"];
  const progDefs = wantedProgs.map((pid) => {
    const found = catalogue.programs.find((p) => p.id === pid);
    if (!found) throw new Error(`Missing program in catalogue: ${pid}`);
    return found.def;
  });

  const gpuArgs = ANGLE === "swiftshader"
    ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
    : ANGLE === "vulkan"
      ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
      : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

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

    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'OPAL'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(250);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="opal"]')?.click()`);
    await sleep(300);
    const rec = new SceneRecorder(tab, tmpDir, OUT, W, H, true);
    await tab.eval("document.querySelector('.lobby-start')?.click()");

    const g = "window.__cyber.game()";
    await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === 'opal' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "all figures ready", 45000);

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
    const spot = { x: side(112), y: 28.7 };

    await stage("place combatants and lane wave", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) controllers[enemySeat] = null;
      grantCredits(m.world, info.seat, 50000, "passive");
      const quote = commitBuild(m.ctx, m.world, info.seat, { augments: { compute: 10 }, programs: progDefs });
      if (!quote.ok) throw new Error(`OPAL build failed: ${quote.reason}`);
      for (const ps of m.world.players[info.seat].programs) ps.charges = ps.prog.maxCharges;
      for (const e of [selfE(m), foeE(m)]) {
        e.hp = e.maxHp = 3500;
      }
      put(selfE(m), spot.x, spot.y);
      put(foeE(m), spot.x + fwd * 4.8, spot.y + 0.15);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0,
          i < 3 ? "melee" : "ranged", spot.x - fwd * (2.6 + i * 0.85), spot.y - 3.2);
      }
      submitCommand(m.ctx, m.world, enemySeat, { type: "move", x: foeE(m).x, y: spot.y + 1.1 });
    });

    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.8}, ${spot.y}, 24, true)`);
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.8}, ${spot.y}, 24)`);
    // Wait cleanly so match-opening MERIDIAN VO finishes completely before frame 0 (zero clipped audio!).
    await sleep(4200);

    const combatName = MODE === "build" ? "match_build" : "match_combat";
    await rec.begin(combatName);
    await tab.eval(`(function track(){
      const g=window.__cyber.game();
      const ref=g.units.figureOf(g.latest.self.id);
      const d=ref?.director;
      const name=d?.action && d.chosen===d.action.clip ? d.action.playClip : d?.chosen;
      const changes=window.__opalClips??=[];
      if(name && changes.at(-1)?.clip!==name) changes.push({clip:name,tick:g.latest.tick});
      if(!window.__opalEnd) requestAnimationFrame(track);
    })()`);
    await tab.eval(`(()=>{
      const g=window.__cyber.game(), launches=[], contacts=[];
      window.__opalLaunches=launches;
      window.__opalContacts=contacts;
      const place=g.attackPred.muzzlePoint.bind(g.attackPred);
      g.attackPred.muzzlePoint=(tip,offset)=>{
        const shot=place(tip,offset);
        if(tip) {
          const director=g.units.figureOf(g.latest.self.id)?.director;
          launches.push({
            tick:g.latest.tick,
            error:Math.hypot(shot.x-tip.x,shot.y-tip.z,shot.h-tip.y),
            target:shot.target,
            leadMs:director?.action ? (director.action.markAt-director.action.start)*1000 : null,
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

    await runOpalCombatChoreography({
      tab, g, info, enemySeat, spot, fwd, timeScale: 1.0, triggerSpawnVoice: true,
    });
    const clips = await tab.eval("window.__opalEnd=true; window.__opalClips");
    const flight = await tab.eval("({launches:window.__opalLaunches,contacts:window.__opalContacts})");
    const combat = await rec.finish(combatName, `OPAL ${MODE} District combat`);

    // --- LINEUP SCENE (default zoom 24 + farthest zoom 33, 4 other figures + drone wave + clean stills) ---
    await sleep(1400);
    const lineupSeats = info.roster.filter((r, i, rs) => r.figure !== "opal" && rs.findIndex((q) => q.figure === r.figure) === i).slice(0, 4);
    await stage("lineup", (m) => {
      put(selfE(m), spot.x, spot.y);
      const park = (world: StageMatch, e: Entity) => {
        e.atkReadyTick = world.world.tick + 120;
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
            put(e, spot.x + (i < 2 ? i - 2 : i - 1) * 2.4, spot.y - 2.3);
          }
        });
      };
      arrange(m);
      for (let i = 0; i < 5; i++) {
        createDrone(m.ctx, m.world, selfE(m).team === 0 ? 0 : 1, 0,
          i < 3 ? "melee" : "ranged", spot.x - 3.6 + i * 1.6, spot.y + 4.8);
      }
    });
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24, true)`);
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24)`);
    await sleep(1100);
    await savePng(tab, join(OUT, `${MODE}_default.png`));

    const lineupName = MODE === "build" ? "match_build_lineup" : "match_lineup";
    await rec.begin(lineupName);
    await sleep(1100);
    const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);
    let dest = await ground(spot.x + 2.5, spot.y + 0.15);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3400);
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 33, true)`);
    await sleep(1200);
    await savePng(tab, join(OUT, `${MODE}_far.png`));
    dest = await ground(spot.x - 2.5, spot.y + 0.15);
    await clickAt(tab, dest.x, dest.y, "right");
    await sleep(3600);
    const lineup = await rec.finish(lineupName, `OPAL ${MODE} District lineup`, undefined, 10);

    // --- 10-FIGURE 60 FPS BENCHMARK ---
    let bench: unknown = null;
    if (!SKIP_BENCH) {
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
        const n = document.querySelector('.lobby-name'); if (n) { n.value = 'OPAL'; n.dispatchEvent(new Event('input')); }
        const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
        const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
        document.querySelector('.lobby-create')?.click();
      })()`);
      await btab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "bench room", 15000);
      activeRoomCode = await btab.eval<string>("window.__cyber.room?.code ?? ''");
      await sleep(200);
      await btab.eval(`document.querySelector('.figure-tile[data-figure="opal"]')?.click()`);
      await sleep(200);
      await btab.eval("document.querySelector('.lobby-start')?.click()");
      await btab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, "bench start", 30000);
      await btab.waitFor(`(() => {
        const a = ${g}.assetDebug();
        const me = a.figures.find(f => f.seat === ${g}.match.seat);
        return me && me.figure === 'opal' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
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
              put(e, bspot.x + (i % 4 - 1.5) * 2, bspot.y + (i < 4 ? -2 : 1));
            }
          });
        };
        arrange(m);
      });
      await btab.eval(`${g}.debugCamera(${bspot.x}, ${bspot.y}, 24, true)`);
      await btab.eval(`${g}.debugShowcase(["opal","opal"], ${bspot.x}, ${bspot.y + 2}, 1.38, true)`);
      await sleep(1500);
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

    // --- DISTINCT-FRAME 10x SLOW-MOTION TAKE (identical choreography at 0.16x server+client clock!) ---
    let slowCapture: unknown = null;
    if (!SKIP_SLOW) {
      if (chrome && chrome.exitCode === null) {
        try { process.kill(-chromePid!, "SIGKILL"); } catch {}
        chrome = null;
        chromePid = undefined;
      }
      if (server) {
        await server.close().catch(() => {});
        server = null;
      }
      const SLOW_SPEED = 0.16;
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
      const launchedSlow = await launchChrome(join(tmpDir, "profile-slow"), `${W},${H}`, [
        "--hide-scrollbars",
        "--run-all-compositor-stages-before-draw",
        "--disable-gpu-compositing",
        "--autoplay-policy=no-user-gesture-required",
        ...gpuArgs,
      ]);
      chrome = launchedSlow.chrome;
      chromePid = chrome.pid;
      const stab = await Tab.open(launchedSlow.devtools);
      await stab.send("Page.enable");
      await stab.send("Runtime.enable");
      await stab.send("Page.addScriptToEvaluateOnNewDocument", { source: `(() => {
        const S = ${SLOW_SPEED};
        const origNow = performance.now.bind(performance);
        const t0 = origNow();
        performance.now = () => (origNow() - t0) * S;
        const origRaf = window.requestAnimationFrame.bind(window);
        window.requestAnimationFrame = (cb) => origRaf(() => cb(performance.now()));
      })();` });
      await stab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
      await stab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
      await stab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "slow lobby", 30000);
      await stab.eval(`(() => {
        const n = document.querySelector('.lobby-name'); if (n) { n.value = 'OPAL'; n.dispatchEvent(new Event('input')); }
        const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
        const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
        document.querySelector('.lobby-create')?.click();
      })()`);
      await stab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "slow room", 15000);
      activeRoomCode = await stab.eval<string>("window.__cyber.room?.code ?? ''");
      await sleep(250);
      await stab.eval(`document.querySelector('.figure-tile[data-figure="opal"]')?.click()`);
      await sleep(250);
      await stab.eval("document.querySelector('.lobby-start')?.click()");
      await stab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 2`, "slow match start", 45000);
      await stab.waitFor(`(() => {
        const a = ${g}.assetDebug();
        const me = a.figures.find(f => f.seat === ${g}.match.seat);
        return me && me.figure === 'opal' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
      })()`, "slow figures ready", 45000);

      const sinfo = await stab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
        `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`
      );
      const smine = sinfo.team;
      const sside = (x: number): number => (smine === "A" ? x : 240 - x);
      const sfwd = smine === "A" ? 1 : -1;
      const senemySeat = sinfo.roster.find((r) => r.team !== smine)?.seat ?? 4;
      const sselfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[sinfo.seat].entityId) as Entity;
      const sfoeE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[senemySeat].entityId) as Entity;
      const sspot = { x: sside(112), y: 28.7 };

      await stage("slow place", (m) => {
        const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
        if (controllers) controllers[senemySeat] = null;
        grantCredits(m.world, sinfo.seat, 50000, "passive");
        const quote = commitBuild(m.ctx, m.world, sinfo.seat, { augments: { compute: 10 }, programs: progDefs });
        if (!quote.ok) throw new Error(`Slow OPAL build failed: ${quote.reason}`);
        for (const ps of m.world.players[sinfo.seat].programs) ps.charges = ps.prog.maxCharges;
        for (const e of [sselfE(m), sfoeE(m)]) {
          e.hp = e.maxHp = 3500;
        }
        put(sselfE(m), sspot.x, sspot.y);
        put(sfoeE(m), sspot.x + sfwd * 4.8, sspot.y + 0.15);
        for (let i = 0; i < 5; i++) {
          createDrone(m.ctx, m.world, sselfE(m).team === 0 ? 0 : 1, 0,
            i < 3 ? "melee" : "ranged", sspot.x - sfwd * (2.6 + i * 0.85), sspot.y - 3.2);
        }
        submitCommand(m.ctx, m.world, senemySeat, { type: "move", x: sfoeE(m).x, y: sspot.y + 1.1 });
      });
      await stab.eval(`${g}.debugCamera(${sspot.x + sfwd * 1.8}, ${sspot.y}, 24, true)`);
      await stab.eval(`${g}.debugCamera(${sspot.x + sfwd * 1.8}, ${sspot.y}, 24)`);
      await sleep(900);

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

      await runOpalCombatChoreography({
        tab: stab, g, info: sinfo, enemySeat: senemySeat, spot: sspot, fwd: sfwd, timeScale: slowScale, triggerSpawnVoice: false,
      });

      await stab.send("Page.stopScreencast");
      slowCapturing = false;
      const slowWallSec = (Date.now() - slowStartMs) / 1000;
      const slowGameSec = slowWallSec * SLOW_SPEED;
      const slowMaster = join(tmpDir, "match_combat_slow10x_master.mp4");
      const encSlow = spawnSync("ffmpeg", [
        "-y", "-loglevel", "error", "-framerate", "30", "-i", join(slowFramesDir, "s%05d.jpg"),
        "-an", "-c:v", "libx264", "-preset", "veryfast", "-crf", "20", "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        slowMaster,
      ], { encoding: "utf8" });
      if (encSlow.status !== 0) throw new Error(`slow encode failed: ${encSlow.stderr}`);
      const parts = splitMp4Parts(slowMaster, join(OUT, "match_combat_slow10x"), 34, 7_600_000);
      slowCapture = {
        speed: SLOW_SPEED,
        wallSec: Number(slowWallSec.toFixed(2)),
        gameSec: Number(slowGameSec.toFixed(2)),
        rawFrames: rawCount,
        distinctFrames: distinctCount,
        duplicatesDropped: rawCount - distinctCount,
        playbackSec: Number((distinctCount / 30).toFixed(2)),
        effectiveSlowFactor: Number(((distinctCount / 30) / Math.max(slowGameSec, 0.1)).toFixed(2)),
        parts: parts.map((p) => ({ file: relative(OUT, p), bytes: statSync(p).size })),
      };
      console.log("SLOW CAPTURE:", JSON.stringify(slowCapture));
    }

    writeFileSync(join(OUT, "capture.json"), JSON.stringify({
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
