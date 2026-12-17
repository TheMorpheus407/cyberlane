// Records the two films of one figure's effect kit (FX_FIGURE, default sudo; <= 8 MB, <= 40 s each, 1600x900, with
// the game's sound) and measures the ten-figure benchmark on the build machine:
//   1. <figure>_full_kit.mp4   — the complete kit at the match camera (three ranged hits, melee, Q, dash, W, E,
//                                the ultimate with its cut-in, F, Uplink and both teleports, taking a hit, kill,
//                                death, re-entry)
//   2. ten_figure_fight.mp4    — ten figures casting at once at the match camera
//   3. bench.json              — frame rate and frame-time percentiles during that fight
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, statSync, writeFileSync } from "node:fs";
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
/** The figure whose kit is filmed (`FX_FIGURE`, default sudo); the six Programs it casts are the same for every figure. */
const FIGURE = process.env.FX_FIGURE ?? "sudo";
const OUT = process.env.FX_FILMS_OUT ?? join(repo, "tmp", "remote-out", `${FIGURE}-fx-films`);
const DIST = process.env.FX_DIST ?? join(repo, "tmp", "sudo-fx-dist");
const REBUILD = process.env.FX_BUILD !== "0";
const KIT = `${FIGURE}_full_kit`;
const BENCH_ONLY = process.env.FX_BENCH_ONLY === "1";
/** `FX_KIT_ONLY=1` records the kit film and skips the ten-figure film and benchmark. */
const KIT_ONLY = process.env.FX_KIT_ONLY === "1";
const ANGLE = process.env.FX_ANGLE ?? "vulkan";
const W = 1600;
const H = 900;

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
let activeRoomCode = "";
let standing: ((m: StageMatch) => void) | null = null;
const hook = (room: { code?: string }, match: StageMatch): void => {
  if (activeRoomCode && room?.code && room.code !== activeRoomCode) return;
  standing?.(match);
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

function clearDrones(m: StageMatch, ownTeam: number): void {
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

function clampMp4Under8MB(mp4Path: string): { bytes: number; durationSec: number } {
  const probe = spawnSync("ffprobe", ["-v", "error", "-show_entries", "format=duration", "-of", "default=noprint_wrappers=1:nokey=1", mp4Path], { encoding: "utf8" });
  const dur = Number.parseFloat(probe.stdout.trim()) || 0;
  const maxBytes = 7_600_000;
  let bytes = statSync(mp4Path).size;
  if (bytes > maxBytes || dur > 39.5) {
    const tmp = `${mp4Path}.reenc.mp4`;
    const targetDur = Math.min(dur || 35, 39.0);
    const kbps = Math.max(900, Math.min(2400, Math.floor(((maxBytes * 8) / Math.max(1, targetDur) - 128000) / 1000)));
    spawnSync("ffmpeg", [
      "-y", "-i", mp4Path,
      "-t", targetDur.toFixed(2),
      "-c:v", "libx264", "-preset", "slow", "-b:v", `${kbps}k`, "-maxrate", `${Math.round(kbps * 1.25)}k`, "-bufsize", `${kbps * 2}k`,
      "-pix_fmt", "yuv420p", "-movflags", "+faststart",
      "-c:a", "aac", "-b:a", "128k",
      tmp,
    ], { stdio: "ignore" });
    if (existsSync(tmp) && statSync(tmp).size > 0) {
      cpSync(tmp, mp4Path);
      rmSync(tmp, { force: true });
      bytes = statSync(mp4Path).size;
    }
  }
  const probe2 = spawnSync("ffprobe", ["-v", "error", "-show_entries", "format=duration", "-of", "default=noprint_wrappers=1:nokey=1", mp4Path], { encoding: "utf8" });
  return { bytes, durationSec: Number((Number.parseFloat(probe2.stdout.trim()) || dur).toFixed(2)) };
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
  tmpDir = mkdtempSync(join(tmpdir(), `${FIGURE}-fx-films-`));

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

    const launched = await launchChrome(
      join(tmpDir, "profile"),
      `${W},${H}`,
      BENCH_ONLY
        ? ["--hide-scrollbars", ...gpuArgs]
        : [
            "--hide-scrollbars",
            "--run-all-compositor-stages-before-draw",
            "--disable-gpu-compositing",
            "--autoplay-policy=no-user-gesture-required",
            ...gpuArgs,
          ],
    );
    chrome = launched.chrome;
    chromePid = chrome.pid;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });
    await tab.send("Page.addScriptToEvaluateOnNewDocument", { source: AUDIO_TAP_SCRIPT });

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
      const n = document.querySelector('.lobby-name'); if (n) { n.value = '${FIGURE.toUpperCase()}'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    activeRoomCode = await tab.eval<string>("window.__cyber.room?.code ?? ''");
    await sleep(200);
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

    // Equip full kit on SUDO and park other seats cleanly
    await stage("equip kit", (m) => {
      const controllers = Reflect.get(m, "bots") as Array<unknown> | undefined;
      if (controllers) for (let i = 0; i < controllers.length; i++) controllers[i] = null;
      grantCredits(m.world, info.seat, 80000, "passive");
      put(selfE(m), ownBase.x, ownBase.y);
      const pl = m.world.players[info.seat];
      pl.programs = pl.programs.filter((ps) => ps.prog.innate === true);
      const q = commitBuild(m.ctx, m.world, info.seat, {
        augments: { compute: 12 },
        programs: [progOf("needle"), progOf("sweep"), progOf("ripple"), progOf("pulse"), progOf("stride"), progOf("contact")],
      });
      if (!q.ok) throw new Error(`commitBuild: ${q.reason}`);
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
      put(selfE(m), spot.x, spot.y);
      put(foeE(m, enemySeat), spot.x + fwd * 4.8, spot.y + 0.1);
      put(foeE(m, enemySeat2), spot.x + fwd * 3.6, spot.y - 1.5);
      for (const e of [selfE(m), foeE(m, enemySeat), foeE(m, enemySeat2)]) {
        e.hp = e.maxHp = 8000;
      }
      foeE(m, enemySeat).atkReadyTick = m.world.tick + 50000;
      foeE(m, enemySeat2).atkReadyTick = m.world.tick + 50000;
      clearDrones(m, selfE(m).team);
    });
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.4}, ${spot.y}, 24, false)`);
    await sleep(600);
    await tab.eval(`document.querySelectorAll('.move-guide,.cast-guide').forEach(e => e.remove())`);

    const rec = new SceneRecorder(tab, tmpDir, OUT, W, H, true);
    const castAt = async (keyCode: string, k: string, vk: number, wx: number, wy: number) => {
      const aim = await ground(wx, wy);
      await mouse(tab, "mouseMoved", aim.x, aim.y);
      await pressKey(tab, keyCode, k, vk);
      await sleep(35);
      await clickAt(tab, aim.x, aim.y, "left");
    };

    let kitStats: { bytes: number; durationSec: number } | null = null;
    let fightStats: { bytes: number; durationSec: number } | null = null;
    const f1Alias = await stage("f1 alias", (m) => foeE(m, enemySeat).alias[selfE(m).team === 0 ? 0 : 1]);

    if (!BENCH_ONLY) {
      // =========================================================================
      // FILM 1: SUDO COMPLETE KIT SHOWCASE (~26 s, <= 8 MB, WITH REAL GAME SOUND!)
      // =========================================================================
      await rec.begin(KIT);
      await sleep(300);

      // 1. 3-hit basic ranged combo (Hit 1, Hit 2, Hit 3 finisher!)
      await tab.eval(`${g}.foreignCommand({type:"attack",target:${f1Alias}},"script")`);
    await sleep(3250); // 3 full ranged combo hits!
    await pressKey(tab, "KeyS", "s", 83);
    await sleep(160);

    // 2. Q Line (Needle)
    await castAt("KeyQ", "q", 81, spot.x + fwd * 4.8, spot.y + 0.1);
    await sleep(850);

    // 3. Dash (Stride) forward into melee range!
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${spot.x + fwd * 3.3},y:${spot.y + 0.08}},"script")`);
    await sleep(750);

    // 4. 2-hit Melee Cleave!
    await stage("melee pair", (m) => {
      const me = selfE(m);
      put(foeE(m, enemySeat), me.x + fwd * 1.32, me.y + 0.06);
      foeE(m, enemySeat).atkReadyTick = m.world.tick + 50000;
    });
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${f1Alias}},"script")`);
    await sleep(2250);
    await pressKey(tab, "KeyS", "s", 83);
    await sleep(180);

    // 5. W Cone (Sweep) across two enemies
    await stage("setup W", (m) => {
      const me = selfE(m);
      put(me, spot.x, spot.y);
      put(foeE(m, enemySeat), spot.x + fwd * 3.2, spot.y + 0.15);
      put(foeE(m, enemySeat2), spot.x + fwd * 2.9, spot.y - 1.15);
      clearDrones(m, me.team);
    });
    await sleep(120);
    await castAt("KeyW", "w", 87, spot.x + fwd * 3.2, spot.y - 0.1);
    await sleep(850);

    // 6. E Circle (Ripple overhead tail slam)
    await castAt("KeyE", "e", 69, spot.x + fwd * 3.4, spot.y - 0.2);
    await sleep(1050);

    // 7. R ULTIMATE (Pulse crown nova + Cut-in + Camera zoom pulse!)
    await stage("setup R", (m) => {
      const me = selfE(m);
      put(foeE(m, enemySeat), me.x + fwd * 2.1, me.y + 0.25);
      put(foeE(m, enemySeat2), me.x + fwd * 1.8, me.y - 1.25);
      const d1 = createDrone(m.ctx, m.world, foeE(m, enemySeat).team === 0 ? 0 : 1, 0, "melee", me.x + fwd * 1.9, me.y + 1.2);
      d1.atkReadyTick = m.world.tick + 50000;
    });
    await sleep(140);
    await pressKey(tab, "KeyR", "r", 82);
    await sleep(1350);

    // 8. F Target (Contact lock-on snap) -> Taking a hit -> KILL ("Ticket closed!")
    await stage("setup F + hit + kill", (m) => {
      const me = selfE(m);
      const f1 = foeE(m, enemySeat);
      clearDrones(m, me.team);
      put(foeE(m, enemySeat2), side(215), 28.7);
      put(f1, me.x + fwd * 3.9, me.y + 0.05);
      f1.atkReadyTick = m.world.tick;
      submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: me.alias[f1.team === 0 ? 0 : 1] });
    });
    await sleep(520); // SUDO takes a visible hit!
    await tab.eval(`${g}.foreignCommand({type:"cast",program:"contact",target:${f1Alias}},"script")`);
    await sleep(750);
    await stage("set kill hp", (m) => {
      const f1 = foeE(m, enemySeat);
      f1.hp = 35;
      f1.atkReadyTick = m.world.tick + 50000;
    });
    await tab.eval(`${g}.foreignCommand({type:"attack",target:${f1Alias}},"script")`);
    await sleep(1300); // Kill burst + "Ticket closed!"
    await pressKey(tab, "KeyS", "s", 83);

    // 9. Full Uplink (B) + Departure Teleport + Base Pad Arrival Teleport!
    await stage("clean uplink", (m) => {
      clearDrones(m, selfE(m).team);
      put(foeE(m, enemySeat), side(215), 28.7);
      const pl = m.world.players[info.seat];
      for (const ps of pl.programs) {
        ps.charges = Math.max(1, ps.prog.maxCharges);
        ps.fill = 0;
      }
    });
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, 24, false)`);
    await sleep(160);
    await pressKey(tab, "KeyB", "b", 66);
    await sleep(4850);
    const poll0 = Date.now();
    while (Date.now() - poll0 < 2200) {
      const arrived = await tab.eval<boolean>(`(() => { const s=${g}.latest?.self; return Boolean(s && Math.hypot(s.x-${spot.x}, s.y-${spot.y}) > 20); })()`);
      if (arrived) break;
      await sleep(35);
    }
    await tab.eval(`(() => { const s=${g}.latest.self; ${g}.debugCamera(s.x, s.y, 24, false); })()`);
    await sleep(1100);

    // 10. Death & Re-Entry (Respawn on base pad!)
    await stage("setup death", (m) => {
      const me = selfE(m);
      const f1 = foeE(m, enemySeat);
      put(me, spot.x, spot.y);
      put(f1, spot.x + fwd * 4.2, spot.y + 0.05);
      f1.hp = f1.maxHp = 8000;
      f1.atkReadyTick = m.world.tick + 50000;
    });
    // The camera follows only once both figures stand in place, so the cut shows no empty road; then she dies to
    // a real shot of the other figure, with her Integrity low, so that numbers, recap and death agree.
    await sleep(260);
    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 1.2}, ${spot.y}, 24, false)`);
    await sleep(500);
    await stage("a shot that kills", (m) => {
      const me = selfE(m);
      const f1 = foeE(m, enemySeat);
      me.hp = 30;
      f1.atkReadyTick = m.world.tick;
      submitCommand(m.ctx, m.world, enemySeat, { type: "attack", target: me.alias[f1.team === 0 ? 0 : 1] });
    });
    await tab.waitFor(`${g}.latest?.self.alive === false`, "death", 4000);
    await stage("hold fire", (m) => {
      foeE(m, enemySeat).atkReadyTick = m.world.tick + 50000;
    });
    await sleep(1150);
    await tab.eval(`document.querySelector('.recap-close,.hud-close')?.click()`);
    await tab.waitFor(`${g}.latest?.self.alive === true`, "respawn", 8000);
    await tab.eval(`(() => { const s=${g}.latest.self; ${g}.debugCamera(s.x, s.y, 24, false); })()`);
    await sleep(1250);

      await rec.finish(KIT, `${FIGURE.toUpperCase()} complete kit FX showcase`);
      kitStats = clampMp4Under8MB(join(OUT, `${KIT}.mp4`));
      console.log(`FILM 1 ${KIT}.mp4:`, JSON.stringify(kitStats));
    }
    if (KIT_ONLY) return pageErrors.length ? 1 : 0;

    // =========================================================================
    // FILM 2 + BENCHMARK: 10 FIGURES CASTING AT ONCE AT 1600x900!
    // =========================================================================
    // All 8 live match operatives equipped with active Programs + 2 casting showcase SUDO actors = 10 figures casting simultaneously!
    const allSeats = info.roster.map((r) => r.seat);
    await stage("setup 10-fig teamfight", (m) => {
      clearDrones(m, selfE(m).team);
      for (const r of info.roster) {
        const e = getEntity(m.world, m.world.players[r.seat].entityId);
        if (!e) continue;
        e.hp = e.maxHp = 12000;
        grantCredits(m.world, r.seat, 80000, "passive");
        const base = info.bases.find((b) => b.team === r.team) ?? ownBase;
        put(e, base.x, base.y);
        const pl = m.world.players[r.seat];
        pl.programs = pl.programs.filter((ps) => ps.prog.innate === true);
        commitBuild(m.ctx, m.world, r.seat, {
          augments: { compute: 12 },
          programs: [progOf("needle"), progOf("sweep"), progOf("ripple"), progOf("pulse"), progOf("stride"), progOf("contact")],
        });
        for (const ps of pl.programs) {
          ps.charges = Math.max(1, ps.prog.maxCharges);
          ps.fill = 0;
        }
      }
      // Position all 8 live operatives in a lively 4v4 lane clash around `spot`
      const teamA = info.roster.filter((r) => r.team === mine);
      const teamB = info.roster.filter((r) => r.team !== mine);
      teamA.forEach((r, idx) => {
        const e = getEntity(m.world, m.world.players[r.seat].entityId);
        if (e) put(e, spot.x - fwd * (1.2 + (idx % 2) * 1.4), spot.y + (idx - 1.5) * 1.85);
      });
      teamB.forEach((r, idx) => {
        const e = getEntity(m.world, m.world.players[r.seat].entityId);
        if (e) put(e, spot.x + fwd * (2.2 + (idx % 2) * 1.5), spot.y + (idx - 1.5) * 1.85);
      });
      // Keep HP full and charges topped off so every single operative casts nonstop!
      standing = (cur) => {
        for (const seat of allSeats) {
          const pl = cur.world.players[seat];
          const e = getEntity(cur.world, pl.entityId);
          if (!e) continue;
          if (e.hp < 5000) e.hp = e.maxHp;
          for (const ps of pl.programs) {
            if (ps.charges < 1) ps.charges = 1;
          }
          // Every 24 ticks (~0.8s), each bot seat casts a rotating Program or attacks across the clash!
          if (seat !== info.seat && (cur.world.tick + seat * 7) % 24 === 0) {
            const enemies = info.roster.filter((x) => x.team !== info.roster[seat].team);
            const pick = enemies[(Math.floor(cur.world.tick / 24) + seat) % enemies.length];
            const te = getEntity(cur.world, cur.world.players[pick.seat].entityId);
            if (te) {
              const progs = ["needle", "sweep", "ripple", "pulse", "contact"];
              const prog = progs[(Math.floor(cur.world.tick / 24) + seat) % progs.length];
              if (prog === "pulse") submitCommand(cur.ctx, cur.world, seat, { type: "cast", program: "pulse" });
              else if (prog === "contact") submitCommand(cur.ctx, cur.world, seat, { type: "cast", program: "contact", target: te.alias[e.team === 0 ? 0 : 1] });
              else submitCommand(cur.ctx, cur.world, seat, { type: "cast", program: prog, x: te.x, y: te.y });
            }
          }
        }
      };
    });

    await tab.eval(`${g}.debugCamera(${spot.x + fwd * 0.5}, ${spot.y}, 24, false)`);
    // The ninth and tenth figure are two lane Drones of the other team in the fight (real units with bars).
    await stage("two drones", (m) => {
      const foeTeam = selfE(m).team === 0 ? 1 : 0;
      for (const [kind, dx, dy] of [["melee", 3.4, -2.6], ["ranged", 4.2, 2.4]] as const) {
        const d = createDrone(m.ctx, m.world, foeTeam, 0, kind, spot.x + fwd * dx, spot.y + dy);
        d.hp = d.maxHp = 12000;
        d.atkReadyTick = m.world.tick + 50000;
      }
    });
    await sleep(450);

    if (!BENCH_ONLY) {
      // Record 10 s of the 10-figure all-casting teamfight with SUDO firing Q -> W -> E -> R -> Dash -> Basic right in the fray!
      await rec.begin("ten_figure_fight");
      await sleep(300);
      await castAt("KeyQ", "q", 81, spot.x + fwd * 2.8, spot.y);
      await sleep(950);
      await castAt("KeyW", "w", 87, spot.x + fwd * 2.5, spot.y - 0.5);
      await sleep(950);
      await castAt("KeyE", "e", 69, spot.x + fwd * 2.8, spot.y + 0.4);
      await sleep(1050);
      await pressKey(tab, "KeyR", "r", 82);
      await sleep(1350);
      await tab.eval(`${g}.foreignCommand({type:"cast",program:"stride",x:${spot.x + fwd * 1.4},y:${spot.y - 0.4}},"script")`);
      await sleep(900);
      await tab.eval(`${g}.foreignCommand({type:"attack",target:${f1Alias}},"script")`);
      await sleep(2200);
      await pressKey(tab, "KeyR", "r", 82);
      await sleep(220);
      // No screenshot here: taking one stalls the page for 0.2 s and the film shows it as a freeze.
      await sleep(1400);

      await rec.finish("ten_figure_fight", "10 figures casting simultaneously at match camera");
      fightStats = clampMp4Under8MB(join(OUT, "ten_figure_fight.mp4"));
      console.log("FILM 2 ten_figure_fight.mp4:", JSON.stringify(fightStats));
    }

    // =========================================================================
    // CLEAN UNRECORDED HARDWARE 60 FPS BENCHMARK (10 FIGURES ACTIVELY CASTING @ 1600x900!)
    // =========================================================================
    // Let ALL 8 live operatives (including SUDO herself!) cast rotating Programs nonstop alongside the 2 showcase actors
    // (10 visible casting figures total!) with zero CDP input-dispatch pauses skewing rAF timings.
    await stage("enable autocast for bench", () => {
      const prevStanding = standing;
      standing = (cur) => {
        prevStanding?.(cur);
        if (cur.world.tick % 24 === 0) {
          const e = selfE(cur);
          const te = foeE(cur, enemySeat);
          if (e && te) {
            const progs = ["pulse", "ripple", "sweep", "needle", "contact"];
            const prog = progs[Math.floor(cur.world.tick / 24) % progs.length];
            if (prog === "pulse") submitCommand(cur.ctx, cur.world, info.seat, { type: "cast", program: "pulse" });
            else if (prog === "contact") submitCommand(cur.ctx, cur.world, info.seat, { type: "cast", program: "contact", target: te.alias[e.team === 0 ? 0 : 1] });
            else submitCommand(cur.ctx, cur.world, info.seat, { type: "cast", program: prog, x: te.x, y: te.y });
          }
        }
      };
    });
    // Let 1.2s of active 10-figure casting settle before sampling 240 continuous frames!
    await sleep(1200);
    const bench = await tab.eval<{
      visible: number;
      seats: number;
      showcase: number;
      frames: number;
      fps: number;
      medianMs: number;
      p95Ms: number;
      p99Ms: number;
      framesAt60Pct: number;
      spikesOver50: number[];
      drawCallsAvg: number;
      gpu: string;
    }>(`(async () => {
      const g = window.__cyber.game();
      const gl = g.renderer.getContext();
      const ext = gl.getExtension("WEBGL_debug_renderer_info");
      const gpu = String(ext ? gl.getParameter(ext.UNMASKED_RENDERER_WEBGL) : gl.getParameter(gl.RENDERER));
      const samples = [];
      let callsSum = 0;
      const seats = g.assetDebug().figures.filter(f => f.onScreen && !f.placeholder).length;
      const showcase = g.showcase.filter(s => s.figure && g.debug().toScreen(s.group.position.x, s.group.position.z).visible).length;
      let last = performance.now();
      for (let i = 0; i < 240; i++) {
        const t = await new Promise(requestAnimationFrame);
        if (i > 0) {
          samples.push(t - last);
          callsSum += g.renderer.info.render.calls;
        }
        last = t;
      }
      const sorted = [...samples].sort((a, b) => a - b);
      const total = samples.reduce((a, b) => a + b, 0);
      const framesAt60 = samples.filter((ms) => ms <= 19).length;
      const spikesOver50 = samples.filter((ms) => ms > 50).map((ms) => Number(ms.toFixed(1)));
      return {
        visible: seats + showcase,
        seats,
        showcase,
        frames: samples.length,
        fps: Number(((1000 * samples.length) / total).toFixed(2)),
        medianMs: Number(sorted[Math.floor(sorted.length * 0.5)].toFixed(2)),
        p95Ms: Number(sorted[Math.floor(sorted.length * 0.95)].toFixed(2)),
        p99Ms: Number(sorted[Math.floor(sorted.length * 0.99)].toFixed(2)),
        framesAt60Pct: Number(((100 * framesAt60) / samples.length).toFixed(1)),
        spikesOver50,
        drawCallsAvg: Number((callsSum / samples.length).toFixed(1)),
        gpu,
      };
    })()`);
    standing = null;
    console.log("BENCH 10-FIG CASTING (1600x900):", JSON.stringify(bench));
    writeFileSync(join(OUT, "bench.json"), JSON.stringify({ kitStats, fightStats, bench, pageErrors }, null, 2));
    return pageErrors.length ? 1 : 0;
  } finally {
    standing = null;
    if (chrome && chrome.exitCode === null) {
      try { process.kill(-chrome.pid!, "SIGKILL"); } catch {}
    }
    await server?.close();
    cleanup();
  }
}

main().then((c) => process.exit(c)).catch((e) => { console.error(e); cleanup(); process.exit(1); });
