// Records every one of the 10 Operatives attacking in a clean 1v1 duel with AudioWorklet Web Audio capture,
// zero wave drone clutter, and clean scene boundaries, stitched into one showcase video + audio track.
//
//   DUELS_OUT=tmp/remote-out/duels node packages/client/scripts/recordFigureDuels.ts
//   DUELS_FIGURES=sudo,hush,lux,...  optional subset
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { getEntity } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { AUDIO_TAP_SCRIPT, SceneRecorder, stitchReel, type SceneResult } from "./soundCapture.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const ALL_FIGURES = ["sudo", "hush", "lux", "magpie", "volty", "halo", "afk", "oma", "opal", "mvp"] as const;
const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const outDir = resolve(process.env.DUELS_OUT ?? join(repo, "tmp", "captures", "evidence", "duels"));
const DIST = process.env.SOUND_DIST ?? join(repo, "tmp", "sound-dist");
const GPU = process.env.SOUND_GPU !== "0";
const FIGURES = process.env.DUELS_FIGURES ? process.env.DUELS_FIGURES.split(",") : [...ALL_FIGURES];
const W = 1280;
const H = 720;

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
  e.x = e.prevX = x;
  e.y = e.prevY = y;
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

async function run(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  const tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-duels-"));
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
    // Delay wave 1 & objectives so the 1v1 figure duel showcase stays completely free of wave drones and unrelated announcer chatter.
    const balPath = join(contentDir, "balance.json");
    const bal = JSON.parse(readFileSync(balPath, "utf8")) as {
      waves?: { firstSeconds?: number; intervalSeconds?: number };
      objectives: { relay: Record<string, number>; wrecker: Record<string, unknown> };
    };
    if (bal.waves) {
      bal.waves.firstSeconds = 600;
      bal.waves.intervalSeconds = 600;
    }
    bal.objectives.relay.firstSeconds = 600;
    bal.objectives.wrecker.firstSpawnSeconds = 600;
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

    // Configure 1v1 Backstreet room once, then cycle through all 10 figures cleanly.
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = 'Duelist'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '1v1'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'backstreet'; p.dispatchEvent(new Event('change')); }
    })()`);
    await clickEl(tab, ".lobby-create");
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);

    const recorder = new SceneRecorder(tab, tmpDir, outDir, W, H);
    const scenes: SceneResult[] = [];
    const g = "window.__cyber.game()";

    for (const fig of FIGURES) {
      await clickEl(tab, `.figure-tile[data-figure="${fig}"]`);
      await sleep(250);
      await clickEl(tab, ".lobby-start");
      await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 4`, `match ${fig}`, 60000);
      const info = await tab.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B"; figure: string }[] }>(
        `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map(r => ({ seat: r.seat, team: r.team, figure: r.figure })) }; })()`,
      );
      const foeSeat = info.roster.find((r) => r.seat !== info.seat)?.seat ?? 1;
      const mid = { x: 80, y: 32 };
      const fwd = info.team === "A" ? 1 : -1;

      // Wait cleanly past opening horn, match_start, own intro bark, AND first_wave ("Drones deployed." at 10s)
      // so zero stray announcer or intro lines spill into the 1v1 weapon showcase!
      await sleep(13800);
      const waitIdle = async (maxMs = 4500): Promise<void> => {
        const tWait = Date.now();
        while (Date.now() - tWait < maxMs) {
          const busy = await tab.eval<boolean>(`(() => {
            const a = window.__cyber?.audio;
            if (!a) return false;
            const now = a.currentTime;
            return Boolean(a.announcer?.isBusy?.(now) || a.announcer?.pendingCount?.() > 0 || (a.voices?.remainingSpeech?.(now) ?? 0) > 0.05);
          })()`);
          if (!busy) {
            await sleep(250);
            return;
          }
          await sleep(150);
        }
      };
      await waitIdle(4500);

      standing = (m) => {
        const me = getEntity(m.world, m.world.players[info.seat].entityId) as Entity | undefined;
        const foe = getEntity(m.world, m.world.players[foeSeat].entityId) as Entity | undefined;
        if (me && me.alive && me.hp < me.maxHp * 0.7) me.hp = me.maxHp;
        if (foe && foe.alive && foe.hp < foe.maxHp * 0.7) foe.hp = foe.maxHp;
        // Keep enemy bot's Programs drained & clear nearby lane Drones so each Operative's weapon shot rings out unobstructed.
        for (const ps of m.world.players[foeSeat]?.programs ?? []) ps.charges = 0;
        for (const e of m.world.entities) {
          if (e.kind === "drone" && e.alive) e.hp = 0, e.alive = false;
        }
      };
      await stage(`stage 1v1 duel for ${fig}`, (m) => {
        const me = getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
        const foe = getEntity(m.world, m.world.players[foeSeat].entityId) as Entity;
        me.hp = me.maxHp;
        foe.hp = foe.maxHp;
        put(me, mid.x - fwd * 2.4, mid.y);
        put(foe, mid.x + fwd * 2.4, mid.y);
      });
      await tab.eval(`${g}.debugCamera(${mid.x}, ${mid.y}, 21)`);
      await sleep(350);

      console.log(`recording duel_${fig} ...`);
      await recorder.begin(`duel_${fig}`);
      for (let shot = 0; shot < 4; shot++) {
        const pos = await tab.eval<{ sx: number; sy: number } | null>(`(() => {
          const d = ${g}.debug();
          const e = d.entities.find(x => x.kind === 'operative' && x.team !== d.team && x.onScreen);
          return e ? { sx: e.sx, sy: e.sy } : null;
        })()`);
        if (pos) await clickAt(tab, pos.sx, pos.sy, "right");
        await sleep(820);
      }
      // Wait for any triggered Operative voice bark (e.g. HUSH beforeHit / MAGPIE hitTaken) to finish cleanly — zero cuts!
      await waitIdle(3600);
      const res = await recorder.finish(`duel_${fig}`, `${fig.toUpperCase()} 1v1 duel attacks`);
      scenes.push(res);
      console.log(`  done duel_${fig}: ${res.loudness.durationSec}s | I=${res.loudness.integratedLufs} LUFS | TP=${res.loudness.truePeakDbtp} | mode=${res.loudness.captureMode} | drift=${res.loudness.audioDriftMs}ms`);
      standing = null;

      // Leave match cleanly back to room for next Operative.
      await tab.send("Input.dispatchKeyEvent", { type: "keyDown", code: "Escape", key: "Escape", windowsVirtualKeyCode: 27, nativeVirtualKeyCode: 27 });
      await tab.send("Input.dispatchKeyEvent", { type: "keyUp", code: "Escape", key: "Escape", windowsVirtualKeyCode: 27, nativeVirtualKeyCode: 27 });
      await sleep(250);
      await clickEl(tab, "section.game-menu button.danger");
      await tab.waitFor("!window.__cyber.inGame && document.querySelector('.lobby-start, .lobby-create')", "back to lobby", 15000);
      const hasStart = await tab.eval<boolean>("!!document.querySelector('.lobby-start')");
      if (!hasStart) {
        await clickEl(tab, ".lobby-create");
        await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "recreate room", 10000);
      }
    }

    const reel = scenes.length > 1 ? stitchReel(scenes, tmpDir, outDir) : null;
    // Also burn a crisp top-left figure label onto the stitched duel showcase for instant viewing clarity.
    if (reel) {
      const labeledMp4 = join(outDir, "figure_duels.mp4");
      const labeledOgg = join(outDir, "figure_duels.ogg");
      spawnSync("cp", [join(outDir, reel.ogg), labeledOgg]);
      const drawExprs = reel.chapters.map(
        (c) => `drawtext=text='${c.label}':x=24:y=22:fontsize=26:fontcolor=white:box=1:boxcolor=black@0.65:boxborderw=8:enable='between(t,${c.startSec},${c.endSec})'`,
      );
      const burn = spawnSync(
        "ffmpeg",
        ["-y", "-loglevel", "error", "-i", join(outDir, reel.mp4), "-vf", drawExprs.join(","), "-c:v", "libx264", "-preset", "veryfast", "-crf", "23", "-c:a", "copy", "-movflags", "+faststart", labeledMp4],
        { encoding: "utf8" },
      );
      if (burn.status !== 0) {
        // Fallback if drawtext filter lacks fontconfig on remote host: copy clean stitched reel.
        spawnSync("cp", [join(outDir, reel.mp4), labeledMp4]);
      }
    }
    writeFileSync(join(outDir, "report.json"), JSON.stringify({ scenes, reel, pageErrors }, null, 2));
    return pageErrors.length > 0 ? 1 : 0;
  } finally {
    await server?.close().catch(() => {});
    if (chrome?.pid) {
      try {
        process.kill(-chrome.pid, "SIGKILL");
      } catch {
        // gone
      }
    }
    rmSync(tmpDir, { recursive: true, force: true, maxRetries: 6, retryDelay: 150 });
  }
}

run().then(
  (c) => process.exit(c),
  (e) => {
    console.error(e);
    process.exit(1);
  },
);
