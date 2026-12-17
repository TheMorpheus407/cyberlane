// Deterministic match-camera capture harness for the ability FX of a figure with a kit (`FX_FIGURE`, default sudo):
//   FX_MODE=strips   -> full 13-moment capture (anticipation/peak/impact/aftermath bursts + composite strips at full & 480px)
//   FX_MODE=play     -> between abilities: Uplink arrival, re-entry, walking in six directions (`captureSudoPlay.ts`)
// FX_CAM_M sets the camera distance (24 = the stage's default), FX_ONLY the scenes, FX_DENSE=1 keeps every frame.
// Run on the build machine:
//   env FX_FIGURE=lux FX_MODE=strips FX_TAG=pass1 node packages/client/scripts/captureSudoFx.ts
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { applyDamage, commitBuild, createDrone, getEntity, grantCredits, submitCommand } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { capturePlayScenes } from "./captureSudoPlay.ts";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { startGapProbe, stopGapProbe, waitForQuietFrames } from "./frameProbe.ts";
import type { FrameGap } from "./frameProbe.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const MODE = process.env.FX_MODE ?? "strips";
const TAG = process.env.FX_TAG ?? "pass1";
/** The figure whose kit is captured (any figure with an entry in `heroFx/registry.ts`). */
const FIGURE = process.env.FX_FIGURE ?? "sudo";
/** Camera distance in metres: 19 draws a figure about 80 pixels tall, 28 about 55. */
const CAM_M = Number(process.env.FX_CAM_M ?? 24);
const ONLY_SET = process.env.FX_ONLY
  ? new Set(process.env.FX_ONLY.split(",").map((s) => s.trim()).filter(Boolean))
  : null;
const want = (name: string): boolean => !ONLY_SET || ONLY_SET.has(name);
const OUT = process.env.FX_OUT ?? join(repo, "tmp", "remote-out", `${FIGURE}-fx-${TAG}-${MODE}`);
const DIST = process.env.FX_DIST ?? join(repo, "tmp", "sudo-fx-dist");
const REBUILD = process.env.FX_BUILD !== "0";
const ANGLE = process.env.FX_ANGLE ?? "vulkan";
const W = 1600;
const H = 900;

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

function clearEnemyDrones(m: StageMatch, ownTeam: number): void {
  for (const e of m.world.entities) {
    if (e.kind === "drone" && e.alive) {
      put(e, ownTeam === 0 ? 225 : 15, 28.7);
      e.atkReadyTick = m.world.tick + 50000;
    }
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

async function pressKey(tab: Tab, code: string, k: string, keyCode: number): Promise<void> {
  const ev = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
  await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
  await sleep(30);
  await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
}

/** Longest gap between two animation frames during each burst, in ms, and when it happened: a stall shows here. */
const longestFrame: Record<string, FrameGap> = {};

// A single screenshot takes about a third of a second here, so a burst records the compositor's own frames
// (screencast) and keeps the one nearest to each requested moment; the file name carries the measured time.
// FX_DENSE=1 keeps every recorded frame under `<dir>/dense/` for judging motion.
// `action` is what the burst shows (a key press, a click). It is given only once the recording runs, and times count
// from it: on a loaded machine the recording takes a third of a second to start, longer than a short wind-up.
async function burst(tab: Tab, dir: string, prefix: string, offsetsMs: number[], action?: () => Promise<unknown>): Promise<string[]> {
  mkdirSync(dir, { recursive: true });
  const frames: { at: number; data: string }[] = [];
  let t0 = performance.now();
  let recording = true;
  tab.on((method, params) => {
    if (method !== "Page.screencastFrame") return;
    if (recording) frames.push({ at: performance.now() - t0, data: params.data as string });
    void tab.send("Page.screencastFrameAck", { sessionId: params.sessionId });
  });
  await startGapProbe(tab);
  const profiled = process.env.FX_PROFILE === prefix;
  if (profiled) {
    await tab.send("Profiler.enable");
    await tab.send("Profiler.setSamplingInterval", { interval: 500 });
    await tab.send("Profiler.start");
  }
  await tab.send("Page.startScreencast", { format: "png", everyNthFrame: 1 });
  if (action) {
    for (let waited = 0; frames.length === 0 && waited < 1500; waited += 20) await sleep(20);
    frames.length = 0;
    t0 = performance.now();
    await action();
  }
  await sleep(offsetsMs[offsetsMs.length - 1] + 120);
  if (profiled) {
    // Where the main thread spent the burst, by self time: names the cause of a stall.
    type Node = { callFrame: { functionName: string; url: string; lineNumber: number }; hitCount?: number };
    const { profile } = await tab.send<{ profile: { nodes: Node[] } }>("Profiler.stop");
    const top = profile.nodes
      .filter((n) => (n.hitCount ?? 0) > 0)
      .sort((x, y) => (y.hitCount ?? 0) - (x.hitCount ?? 0))
      .slice(0, 25)
      .map((n) => `${((n.hitCount ?? 0) * 0.5).toFixed(0)} ms  ${n.callFrame.functionName || "(anonymous)"}  ${n.callFrame.url.split("/").pop()}:${n.callFrame.lineNumber}`);
    writeFileSync(join(dir, "profile.txt"), top.join("\n"));
  }
  recording = false;
  await tab.send("Page.stopScreencast");
  longestFrame[prefix] = await stopGapProbe(tab);
  if (frames.length === 0) throw new Error(`no screencast frames for ${prefix}`);

  if (process.env.FX_DENSE === "1") {
    const dense = join(dir, "dense");
    mkdirSync(dense, { recursive: true });
    for (const f of frames) writeFileSync(join(dense, `${prefix}_${String(Math.round(f.at)).padStart(4, "0")}ms.png`), Buffer.from(f.data, "base64"));
  }
  return offsetsMs.map((offset, i) => {
    let best = frames[0];
    for (const f of frames) if (Math.abs(f.at - offset) < Math.abs(best.at - offset)) best = f;
    const p = join(dir, `${prefix}_${String(i).padStart(2, "0")}_${String(Math.round(best.at)).padStart(4, "0")}ms.png`);
    writeFileSync(p, Buffer.from(best.data, "base64"));
    return p;
  });
}

function makeStrip(inputs: string[], outFull: string, out480: string): void {
  if (inputs.length === 0) return;
  const args: string[] = ["-y"];
  for (const f of inputs) args.push("-i", f);
  const n = inputs.length;
  const filter = `${inputs.map((_, i) => `[${i}:v]`).join("")}hstack=inputs=${n}[full]`;
  spawnSync("ffmpeg", [...args, "-filter_complex", filter, "-map", "[full]", outFull], { stdio: "ignore" });
  spawnSync("ffmpeg", ["-y", "-i", outFull, "-vf", "scale=480:-1:flags=lanczos", out480], { stdio: "ignore" });
}

let chromePid: number | undefined;
let tmpDir: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try {
      process.kill(-chromePid, "SIGKILL");
    } catch {}
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 4, retryDelay: 120 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

async function main(): Promise<number> {
  mkdirSync(OUT, { recursive: true });
  tmpDir = mkdtempSync(join(tmpdir(), `${FIGURE}-fx-cap-`));

  if (REBUILD || !existsSync(join(DIST, "index.html"))) {
    console.log("building client into", relative(repo, DIST), "...");
    await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  }

  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    const balPath = join(contentDir, "balance.json");
    const bal = JSON.parse(readFileSync(balPath, "utf8")) as { respawn: Record<string, number> };
    bal.respawn.baseSeconds = 2;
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

    const gpuArgs = ANGLE === "swiftshader"
      ? ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"]
      : ANGLE === "vulkan"
        ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"]
        : ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ozone-platform=x11", "--ignore-gpu-blocklist"];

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
    await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });

    const pageErrors: string[] = [];
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") pageErrors.push(JSON.stringify(params));
      else if (method === "Runtime.consoleAPICalled" && params.type === "error") {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        pageErrors.push(args.map((a) => a.value ?? a.description ?? "").join(" "));
      }
    });

    const extraQ = process.env.FX_QUERY ? `&${process.env.FX_QUERY}` : "";
    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0${extraQ}` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);

    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = '${FIGURE.toUpperCase()}'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(200);
    if (process.env.FX_TEAM === "B") {
      await tab.eval(`document.querySelector('.lobby-team.team-B .seat-take')?.click()`);
      await sleep(300);
    }
    await tab.eval(`document.querySelector('.figure-tile[data-figure="${FIGURE}"]')?.click()`);
    await sleep(200);
    await tab.eval("document.querySelector('.lobby-start')?.click()");

    const g = "window.__cyber.game()";
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === '${FIGURE}' && a.figures.length >= 2 && a.figures.every(f => !f.placeholder);
    })()`, "figures ready", 45000);

    const worldSettled = await waitForQuietFrames(tab);
    console.log("world streamed in, frames quiet:", worldSettled);
    const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[]; bases: { team: "A" | "B"; x: number; y: number }[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })), bases: m.map.bases.map(b => ({ team: b.team, x: b.x, y: b.y })) }; })()`,
    );
    const mine = info.team;
    const side = (x: number): number => (mine === "A" ? x : 240 - x);
    const fwd = mine === "A" ? 1 : -1;
    const enemySeat = info.roster.find((r) => r.team !== mine)?.seat ?? 4;
    const enemySeat2 = info.roster.find((r) => r.team !== mine && r.seat !== enemySeat)?.seat ?? 5;
    const ownBase = info.bases.find((b) => b.team === mine) ?? { team: mine, x: side(14), y: 28.7 };
    const selfE = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const foeE = (m: StageMatch, seat = enemySeat): Entity => getEntity(m.world, m.world.players[seat].entityId) as Entity;

    const catalogue = JSON.parse(readFileSync(join(repo, "content/catalogue.json"), "utf8")) as {
      programs: { id: string; def: unknown }[];
    };
    const progOf = (id: string) => {
      const p = catalogue.programs.find((x) => x.id === id);
      if (!p) throw new Error(`Program missing: ${id}`);
      return p.def;
    };

    const spot = { x: side(112), y: 28.7 };
    const ground = (x: number, y: number) => tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x},${y})`);

    await stage("equip full kit", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) {
        for (let i = 0; i < controllers.length; i++) controllers[i] = null;
      }
      grantCredits(m.world, info.seat, 80000, "passive");
      put(selfE(m), ownBase.x, ownBase.y);
      const pl = m.world.players[info.seat];
      pl.programs = pl.programs.filter((ps) => ps.prog.innate === true);
      const q = commitBuild(m.ctx, m.world, info.seat, {
        augments: { compute: 12 },
        programs: [progOf("needle"), progOf("sweep"), progOf("ripple"), progOf("pulse"), progOf("stride"), progOf("contact")],
      });
      if (!q.ok) throw new Error(`commitBuild failed: ${q.reason}`);
      for (const ps of pl.programs) {
        ps.charges = Math.max(1, ps.prog.maxCharges);
        ps.fill = 0;
      }
      for (const r of info.roster) {
        if (r.seat === info.seat || r.seat === enemySeat || r.seat === enemySeat2) continue;
        const oe = getEntity(m.world, m.world.players[r.seat].entityId);
        if (oe) {
          oe.atkReadyTick = m.world.tick + 50000;
          put(oe, side(215), 28.7);
        }
      }
    });

    const resetStage = async (foeDx: number, foeDy = 0.05, addSecondFoe = false, addWave = false) => {
      await stage("reset stage", (m) => {
        const me = selfE(m);
        const f1 = foeE(m, enemySeat);
        const f2 = foeE(m, enemySeat2);
        clearEnemyDrones(m, me.team);
        me.hp = me.maxHp = 8000;
        me.atkReadyTick = m.world.tick;
        f1.hp = f1.maxHp = 8000;
        f1.atkReadyTick = m.world.tick + 50000;
        f2.hp = f2.maxHp = 8000;
        f2.atkReadyTick = m.world.tick + 50000;
        put(me, spot.x, spot.y);
        put(f1, spot.x + fwd * foeDx, spot.y + foeDy);
        if (addSecondFoe) put(f2, spot.x + fwd * (foeDx * 0.72), spot.y - 1.35);
        else put(f2, side(215), 28.7);
        const pl = m.world.players[info.seat];
        for (const ps of pl.programs) {
          ps.charges = Math.max(1, ps.prog.maxCharges);
          ps.fill = 0;
        }
        if (addWave) {
          const d1 = createDrone(m.ctx, m.world, f1.team === 0 ? 0 : 1, 0, "melee", spot.x + fwd * 2.1, spot.y + 1.25);
          const d2 = createDrone(m.ctx, m.world, f1.team === 0 ? 0 : 1, 0, "ranged", spot.x + fwd * 2.7, spot.y - 1.35);
          d1.atkReadyTick = m.world.tick + 50000;
          d2.atkReadyTick = m.world.tick + 50000;
        }
      });
      await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.5}, ${spot.y}, ${CAM_M}, false)`);
      await sleep(340);
    };

    await resetStage(5.0, 0.08);
    const tinyStep = await ground(spot.x + fwd * 0.2, spot.y);
    await clickAt(tab, tinyStep.x, tinyStep.y, "right");
    await sleep(300);
    await pressKey(tab, "KeyS", "s", 83);
    await sleep(180);
    await tab.eval(`document.querySelectorAll('.move-guide,.cast-guide').forEach(e => e.remove())`);

    const castAt = async (_prog: string, keyCode: string, k: string, vk: number, wx: number, wy: number) => {
      const aim = await ground(wx, wy);
      await mouse(tab, "mouseMoved", aim.x, aim.y);
      await pressKey(tab, keyCode, k, vk);
      await sleep(40);
      await clickAt(tab, aim.x, aim.y, "left");
    };

    // A basic attack as the player gives it: a right-click on the target. Only then does the client predict the
    // wind-up, and the swing leads the hit as it does in play.
    const attackByClick = async (foeDx: number, foeDy: number) => {
      const at = await ground(spot.x + fwd * foeDx, spot.y + foeDy);
      await clickAt(tab, at.x, at.y - 18, "right");
    };

    const killSelf = () => stage("kill sudo", (m) => {
      const me = selfE(m);
      const f1 = foeE(m);
      applyDamage(m.ctx, m.world, me, {
        targetId: me.id,
        attackerId: f1.id,
        attackerTeam: f1.team,
        attackerSeat: enemySeat,
        programId: null,
        type: "kinetic",
        amount: 20000,
        sourceKind: "basicAttack",
        tick: m.world.tick,
      });
    });

    const stripPicks: Record<string, [number, number, number, number]> = {};

    if (MODE === "play") {
      await capturePlayScenes({
        tab,
        game: g,
        out: OUT,
        spot,
        fwd,
        reset: (foeDx) => resetStage(foeDx, 0.05),
        killSelf,
        pressUplink: () => pressKey(tab, "KeyB", "b", 66),
        rightClickGround: async (x, y) => {
          const at = await ground(x, y);
          await clickAt(tab, at.x, at.y, "right");
        },
        burst: (dir, prefix, offsets) => burst(tab, dir, prefix, offsets),
        key: (code, k, vk) => pressKey(tab, code, k, vk),
        castAt: (code, k, vk, x, y) => castAt("", code, k, vk, x, y),
        server: stage,
        self: selfE,
        foe: (m) => foeE(m),
        enemySeat,
      }, want, ONLY_SET?.has("session") === true);
      writeFileSync(join(OUT, "summary.json"), JSON.stringify({ mode: MODE, tag: TAG, pageErrors, longestFrame }, null, 2));
      console.log("DONE play:", OUT, "errors:", pageErrors.length);
      return pageErrors.length ? 1 : 0;
    }

    if (MODE === "lowcheck") {
      // Quick verification of scene-referred look at Low quality (no bloom) + reduced cut-in/shake settings!
      await resetStage(2.25, 0.15, true, true);
      await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.8}, ${spot.y}, ${CAM_M}, false)`);
      await sleep(220);
      await burst(tab, join(OUT, "low_r_ultimate"), "low_r_ultimate", [65, 195, 385], () => pressKey(tab, "KeyR", "r", 82));
      writeFileSync(join(OUT, "summary.json"), JSON.stringify({ mode: MODE, tag: TAG, query: process.env.FX_QUERY ?? "", pageErrors }, null, 2));
      console.log("DONE lowcheck:", OUT, "errors:", pageErrors.length);
      return pageErrors.length ? 1 : 0;
    }

    // Nothing happens in these two bursts. The first recorded burst of a session always stalls once (about 170 ms,
    // whatever is on screen); the second one's longest frame is what recording alone costs, the yardstick for the rest.
    await resetStage(4.8, 0.08);
    await burst(tab, join(OUT, "idle_first"), "idle_first", [100, 400]);
    await burst(tab, join(OUT, "idle"), "idle", [100, 400, 700]);

    // 1. BASIC RANGED (dense sweep across Hit 1 anticipation, calligraphic whip peak, impact lance+starburst, aftermath + combo steps 2 & 3!)
    if (want("basic_ranged")) {
      await resetStage(4.8, 0.08);
      await burst(tab, join(OUT, "basic_ranged"), "basic_ranged", [40, 110, 180, 240, 300, 355, 410, 470, 540, 620, 740], () => attackByClick(4.8, 0.08));
      stripPicks.basic_ranged = [0, 3, 5, 10];
      if (want("basic_ranged_combo")) {
        // Let SUDO continue attacking so combo steps 2 and 3 fire cleanly!
        await burst(tab, join(OUT, "basic_ranged_c2"), "basic_ranged_c2", [260, 340, 420, 500, 580, 660]);
        await burst(tab, join(OUT, "basic_ranged_c3"), "basic_ranged_c3", [260, 340, 420, 500, 580, 660]);
      }
      await pressKey(tab, "KeyS", "s", 83);
      await sleep(280);
    }

    // 2. BASIC MELEE (dense sweep across Hit 1 anticipation, twin crescent cleave peak, impact starburst, aftermath + combo step 2!)
    if (want("basic_melee")) {
      await resetStage(1.35, 0.05);
      await burst(tab, join(OUT, "basic_melee"), "basic_melee", [40, 110, 180, 240, 300, 360, 420, 490, 580, 720], () => attackByClick(1.35, 0.05));
      stripPicks.basic_melee = [0, 3, 5, 9];
      if (want("basic_melee_combo")) {
        await burst(tab, join(OUT, "basic_melee_c2"), "basic_melee_c2", [260, 340, 420, 500, 580, 660]);
      }
      await pressKey(tab, "KeyS", "s", 83);
      await sleep(280);
    }

    // 3. Q LINE (Needle: anticipation rail charge, launch/flight helical lance, impact starburst, aftermath)
    if (want("q_line")) {
      await resetStage(5.4, 0.05);
      await burst(tab, join(OUT, "q_line"), "q_line", [20, 115, 190, 270, 355, 480, 650], () => castAt("needle", "KeyQ", "q", 81, spot.x + fwd * 5.4, spot.y + 0.05));
      stripPicks.q_line = [0, 2, 4, 6];
      await sleep(260);
    }

    // 4. DASH (Stride: anticipation coil + forward chevron track, mid-lunge boost ring + hologram + ribbons, landing burst, settle)
    if (want("dash")) {
      await resetStage(5.2, 0.08);
      await burst(tab, join(OUT, "dash"), "dash", [50, 145, 195, 250, 320, 450, 640], () => tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${spot.x + fwd * 3.4},y:${spot.y}},"script")`));
      stripPicks.dash = [0, 2, 4, 6];
      await sleep(280);
    }

    // 5. W CONE (Sweep: anticipation, forward multi-crescent fan peak, impact, aftermath)
    if (want("w_cone")) {
      await resetStage(3.2, 0.05, true);
      await burst(tab, join(OUT, "w_cone"), "w_cone", [10, 115, 195, 275, 360, 480, 660], () => castAt("sweep", "KeyW", "w", 87, spot.x + fwd * 3.2, spot.y + 0.05));
      stripPicks.w_cone = [0, 2, 3, 6];
      await sleep(260);
    }

    // 6. E CIRCLE (Ripple: anticipation overhead charge, slam overhead whip + crater + dome peak, impact, cooling embers)
    if (want("e_circle")) {
      await resetStage(3.8, 0.05, true);
      await burst(tab, join(OUT, "e_circle"), "e_circle", [10, 145, 225, 305, 420, 580, 820], () => castAt("ripple", "KeyE", "e", 69, spot.x + fwd * 3.8, spot.y + 0.05));
      stripPicks.e_circle = [0, 2, 3, 6];
      await sleep(260);
    }

    // 7. R ULTIMATE (Pulse: cut-in + crown anticipation, interwoven orbital spiral dome peak, enemy starbursts, glowing embers aftermath!)
    if (want("r_ultimate")) {
      await resetStage(2.25, 0.15, true, true);
      await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.8}, ${spot.y}, ${CAM_M}, false)`);
      await sleep(220);
      await burst(tab, join(OUT, "r_ultimate"), "r_ultimate", [65, 185, 245, 315, 410, 560, 760, 960], () => pressKey(tab, "KeyR", "r", 82));
      stripPicks.r_ultimate = [0, 2, 4, 6];
      await sleep(340);
    }

    // The ultimate in a full fight: all eight Operatives of the largest mode and two lane Drones stand inside or at
    // the edge of its radius. This is the frame the readability of rings, bodies and bars is judged on.
    if (want("r_teamfight")) {
      await resetStage(2.25, 0.15, false, false);
      await stage("teamfight positions", (m) => {
        const me = selfE(m);
        const allies: [number, number][] = [[-1.6, -1.2], [-1.9, 1.3], [0.4, -2.0]];
        const foes: [number, number][] = [[1.8, -1.0], [2.2, 0.9], [0.9, 1.9], [-0.4, 2.3]];
        let ai = 0;
        let fi = 0;
        for (const r of info.roster) {
          if (r.seat === info.seat) continue;
          const e = getEntity(m.world, m.world.players[r.seat].entityId);
          if (!e) continue;
          const [dx, dy] = r.team === mine ? allies[ai++ % allies.length] : foes[fi++ % foes.length];
          e.hp = e.maxHp = 8000;
          e.atkReadyTick = m.world.tick + 50000;
          put(e, spot.x + fwd * dx, spot.y + dy);
        }
        const foeTeam = me.team === 0 ? 1 : 0;
        for (const [kind, dx, dy] of [["melee", 2.7, -2.2], ["ranged", -2.7, 0.3]] as const) {
          const d = createDrone(m.ctx, m.world, foeTeam, 0, kind, spot.x + fwd * dx, spot.y + dy);
          d.atkReadyTick = m.world.tick + 50000;
        }
      });
      await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.4}, ${spot.y}, ${CAM_M}, false)`);
      await sleep(400);
      await burst(tab, join(OUT, "r_teamfight"), "r_teamfight", [65, 185, 245, 315, 410, 560, 760, 960, 1300], () => pressKey(tab, "KeyR", "r", 82));
      stripPicks.r_teamfight = [0, 2, 4, 6];
      await stage("teamfight cleanup", (m) => {
        for (const r of info.roster) {
          if (r.seat === info.seat || r.seat === enemySeat || r.seat === enemySeat2) continue;
          const e = getEntity(m.world, m.world.players[r.seat].entityId);
          if (e) put(e, side(215), 28.7);
        }
      });
      await sleep(340);
    }

    // 8. F TARGET (Contact: 3D lock-on brackets anticipation, helical tether snap peak, X-slash impact, aftermath)
    if (want("f_target")) {
      await resetStage(4.0, 0.05);
      const targetAlias = await stage("f alias", (m) => foeE(m).alias[selfE(m).team === 0 ? 0 : 1]);
      await burst(tab, join(OUT, "f_target"), "f_target", [45, 135, 195, 265, 360, 520, 700], () => tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${targetAlias}},"script")`));
      stripPicks.f_target = [0, 2, 3, 6];
      await sleep(260);
    }

    // 9. UPLINK + TELEPORTS (clean lane with ZERO enemy drones so full 5s channel -> depart beam -> base arrival completes!)
    if (want("uplink") || want("teleports")) {
      await resetStage(16.0, 0.0);
      await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, ${CAM_M}, false)`);
      await sleep(250);
      const uFiles = await burst(tab, join(OUT, "uplink"), "uplink", [450, 2300, 4650, 5020], () => pressKey(tab, "KeyB", "b", 66));
      await tab.waitFor(`Math.hypot(${g}.latest.self.x - ${spot.x}, ${g}.latest.self.y - ${spot.y}) > 20`, "teleport arrive", 2500);
      await tab.eval(`(() => { const s = ${g}.latest.self; ${g}.debugCamera(s.x, s.y, ${CAM_M}, false); })()`);
      const arrFiles = await burst(tab, join(OUT, "teleports"), "teleports", [20, 170, 360, 680]);
      makeStrip([uFiles[0], uFiles[1], uFiles[2], uFiles[3]], join(OUT, "uplink_strip_full.png"), join(OUT, "uplink_strip_480.png"));
      makeStrip([uFiles[2], uFiles[3], arrFiles[0], arrFiles[2]], join(OUT, "teleports_strip_full.png"), join(OUT, "teleports_strip_480.png"));
    }

    // 10. TAKING A HIT
    if (want("take_hit")) {
      await resetStage(4.4, 0.05);
      await stage("enemy hits the figure", (m) => {
        const me = selfE(m);
        const f1 = foeE(m);
        f1.atkReadyTick = m.world.tick;
        submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: me.alias[f1.team === 0 ? 0 : 1] });
      });
      await burst(tab, join(OUT, "take_hit"), "take_hit", [140, 300, 430, 560, 680, 800, 920]);
      stripPicks.take_hit = [2, 4, 5, 6];
      await sleep(250);
    }

    // 11. KILL ("Ticket closed!")
    if (want("kill")) {
      await resetStage(4.2, 0.05);
      const killAlias = await stage("low hp foe", (m) => {
        const f1 = foeE(m);
        f1.hp = 35;
        return f1.alias[selfE(m).team === 0 ? 0 : 1];
      });
      await burst(tab, join(OUT, "kill"), "kill", [180, 320, 385, 455, 550, 740, 960], () => tab.eval(`${g}.foreignCommand({type:"attack",target:${killAlias}},"script")`));
      stripPicks.kill = [0, 2, 3, 6];
      await sleep(300);
    }

    // 12. DEATH & RE-ENTRY (RESPAWN)
    if (want("death") || want("respawn")) {
      await resetStage(4.2, 0.05);
      await killSelf();
      await tab.eval(`document.querySelectorAll('.recap,.damage-recap').forEach(e => e.style.display = 'none')`);
      await burst(tab, join(OUT, "death"), "death", [35, 110, 210, 360, 580, 820]);
      stripPicks.death = [0, 1, 2, 5];
      await tab.eval(`document.querySelector('.recap-close,.hud-close')?.click()`);
      await tab.waitFor(`${g}.latest?.self.alive === true`, "sudo respawn", 8000);
      await tab.eval(`(() => { const s = ${g}.latest.self; ${g}.debugCamera(s.x, s.y, ${CAM_M}, false); })()`);
      await burst(tab, join(OUT, "respawn"), "respawn", [0, 120, 260, 440, 680, 920]);
      stripPicks.respawn = [0, 1, 2, 5];
    }

    for (const [sub, picks] of Object.entries(stripPicks)) {
      const dir = join(OUT, sub);
      if (!existsSync(dir)) continue;
      const imgs = spawnSync("ls", [dir], { encoding: "utf8" }).stdout.trim().split("\n").filter((f) => f.endsWith(".png")).map((f) => join(dir, f));
      const chosen = picks.map((idx) => imgs[Math.min(imgs.length - 1, idx)]).filter(Boolean);
      if (chosen.length >= 4) makeStrip(chosen, join(OUT, `${sub}_strip_full.png`), join(OUT, `${sub}_strip_480.png`));
    }

    writeFileSync(join(OUT, "summary.json"), JSON.stringify({ mode: MODE, tag: TAG, pageErrors, longestFrame }, null, 2));
    console.log("DONE:", OUT, "errors:", pageErrors.length);
    return pageErrors.length ? 1 : 0;
  } finally {
    if (chrome && chrome.exitCode === null) {
      try { process.kill(-chrome.pid!, "SIGKILL"); } catch {}
    }
    await server?.close();
    cleanup();
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
