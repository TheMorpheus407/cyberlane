// A figure at the match camera, clip by clip: evidence for how the figure and its animation read at the sizes a
// player sees them (about 80 pixels tall at the closest zoom of 19 m, about 55 pixels at 28 m). Written for SUDO;
// CLIPS_FIGURE names another Operative.
//
// The figure stands alone on the lane; every clip her model carries is posed at evenly spaced times straight through the
// figure's animation layers, so each frame is an exact clip time drawn by the game's own renderer, shader, outline
// and springs. Works on any state of the tree whose figures expose `director.update` (the script is also run on a build to
// get the other half of the side-by-side strips).
//
// Usage:
//   CLIPS_OUT=tmp/remote-out/clips npx tsx packages/client/scripts/captureSudoClips.ts
//   CLIPS_FRAMES=8 CLIPS_DISTANCES=19,28 CLIPS_ONLY=idle,run ...
//   CLIPS_FIGURE=halo ... captures another figure the same way (default sudo).
import type { ChildProcess } from "node:child_process";
import { createHash } from "node:crypto";
import { cpSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { getEntity } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";
import { spoiledLaneFrame } from "./pngProbe.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.CLIPS_OUT ?? join(repo, "tmp", "remote-out", "clips");
const DIST = join(repo, "tmp", "clips-dist");
const FRAMES = Number(process.env.CLIPS_FRAMES ?? 8);
const DISTANCES = (process.env.CLIPS_DISTANCES ?? "19,28").split(",").map(Number);
const FIGURE = process.env.CLIPS_FIGURE ?? "sudo";
/** Clips per browser session (`CLIPS_BATCH`). */
const BATCH = Number(process.env.CLIPS_BATCH ?? 6);
const ONLY = process.env.CLIPS_ONLY ? new Set(process.env.CLIPS_ONLY.split(",")) : null;
const W = 1600;
const H = 900;
/** Crop around the figure, in pixels at 19 m; scaled with the distance so it fills the same share of every cell. */
const CELL_AT_19 = Number(process.env.CLIPS_CELL ?? 240);
/** Share of the cell above the figure's feet (a figure with tall props needs more headroom and a larger cell). */
const CELL_ABOVE = Number(process.env.CLIPS_ABOVE ?? 0.62);
/** The camera looks north from the south (+y is towards it); CLIPS_VIEW=back turns her away from it. */
const FACING = process.env.CLIPS_VIEW === "back" ? { x: 0.5, y: -0.866 } : { x: 0.5, y: 0.866 };

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
/** Runs on every server tick once set: keeps the stage as placed however long a cell takes on a loaded machine. */
let standing: ((m: StageMatch) => void) | null = null;
const hook = (_room: unknown, match: StageMatch): void => {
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

function hold(e: Entity, x: number, y: number): void {
  e.x = x;
  e.y = y;
  e.prevX = x;
  e.prevY = y;
  e.path.length = 0;
  e.pathIdx = 0;
}

/** Hashes of every frame written in this run: the lane is never the same twice (rain), so a repeat is a stalled canvas. */
const seenFrames = new Set<string>();

/** Writes one frame; false if the browser only delivers a frame it has delivered before (its canvas stands still). */
async function shot(tab: Tab, path: string, clip: { x: number; y: number; width: number; height: number }): Promise<boolean> {
  for (let take = 0; ; take++) {
    const res = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png", clip: { ...clip, scale: 1 } });
    const png = Buffer.from(res.data, "base64");
    const hash = createHash("md5").update(png).digest("hex");
    const stale = seenFrames.has(hash);
    if (take < 16 && (stale || spoiledLaneFrame(png))) {
      await sleep(stale ? 200 : 90);
      continue;
    }
    if (stale) return false;
    if (take > 0) console.log(`${path}: ${take} spoiled or stale take(s) before this one${spoiledLaneFrame(png) ? ", still spoiled" : ""}`);
    seenFrames.add(hash);
    writeFileSync(path, png);
    return true;
  }
}

/**
 * One browser session: the clips `skip .. skip + BATCH` at one camera distance. Sessions are kept short because on a
 * loaded GPU the page's graphics degrade after about two minutes (shader programs stop validating, frames stall).
 * Returns how many clips there are in all and how many this session finished: it ends early at a clip whose frames
 * stand still, and the next session starts with that clip.
 */
async function session(dist: number, skip: number, meta: { clips: Record<string, number> }): Promise<{ total: number; done: number }> {
  const tmpDir = mkdtempSync(join(tmpdir(), "sudo-clips-"));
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
      "--enable-gpu",
      "--use-gl=angle",
      "--use-angle=gl-egl",
      "--ozone-platform=x11",
      "--ignore-gpu-blocklist",
    ]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    // A page error or a lost graphics context spoils every frame after it: both go into the log with their time.
    const started = Date.now();
    tab.on((method, params) => {
      const stamp = `${((Date.now() - started) / 1000).toFixed(1)} s`;
      if (method === "Runtime.exceptionThrown") console.log(`page exception at ${stamp}: ${JSON.stringify(params).slice(0, 600)}`);
      else if (method === "Runtime.consoleAPICalled" && (params.type === "error" || params.type === "warning")) {
        const args = (params.args as { value?: string; description?: string }[] | undefined) ?? [];
        console.log(`page ${String(params.type)} at ${stamp}: ${args.map((a) => a.value ?? a.description ?? "").join(" ").slice(0, 400)}`);
      }
    });
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });

    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0&quality=high&mute=1` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 120000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = '${FIGURE.toUpperCase()}'; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="${FIGURE}"]')?.click()`);
    await sleep(600);
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 120000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === '${FIGURE}' && !me.placeholder;
    })()`, "her figure", 45000);

    const info = await tab.eval<{ seat: number; team: "A" | "B"; others: number[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, others: m.roster.filter(r => r.seat !== m.seat).map(r => r.seat) }; })()`,
    );
    // Her own base: no wave passes through it and no enemy reaches it while the capture runs.
    const spot = await stage("home", (m) => {
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      return { x: me.x, y: me.y };
    });
    // She stands alone on the lane, facing the camera three-quarters on; everybody else is held far away. Bots keep
    // walking back and a figure that is attacked or attacks holds its own pose against this script's, so the stage
    // is placed again on every tick.
    const place = (m: StageMatch): void => {
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      me.hp = me.maxHp = 5000;
      hold(me, spot.x, spot.y);
      me.facingX = FACING.x;
      me.facingY = FACING.y;
      info.others.forEach((seat, i) => {
        const other = getEntity(m.world, m.world.players[seat].entityId);
        if (other) hold(other, 120 + (i % 2 === 0 ? -30 : 30), 60 + i * 3);
      });
    };
    const settle = (): Promise<void> => stage("settle", place);
    // The match's opening (curtain, countdown) is over before anything is captured.
    await sleep(7000);
    await settle();
    await sleep(500);

    if (process.env.CLIPS_WALK === "1") {
      // The figure walks by a real move order in each of four directions; frames follow it, so the strip shows
      // whether body, feet and props read as walking forwards from every side of the match camera.
      const walkDir = join(OUT, "walk");
      mkdirSync(walkDir, { recursive: true });
      const size = 300;
      // Open road in the middle of the lane: the base has walls on two sides.
      const lane = { x: 112, y: 28.7 };
      for (const [name, dx, dy] of [["east", 1, 0], ["west", -1, 0], ["north", 0, -1], ["south", 0, 1]] as const) {
        await stage("walk start", (m) => {
          const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
          me.hp = me.maxHp = 9000;
          hold(me, lane.x - dx * 3, lane.y - dy * 3);
        });
        await tab.eval(`${g}.debugCamera(${lane.x}, ${lane.y}, 19, false)`);
        await sleep(700);
        const to = await tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${lane.x + dx * 6}, ${lane.y + dy * 4})`);
        for (const type of ["mouseMoved", "mousePressed", "mouseReleased"]) {
          await tab.send("Input.dispatchMouseEvent", { type, x: to.x, y: to.y, button: type === "mouseMoved" ? "none" : "right", buttons: type === "mousePressed" ? 2 : 0, clickCount: 1 });
        }
        // He turns and is at speed within a few frames; the shots begin there.
        await sleep(160);
        for (let k = 0; k < 8; k++) {
          const at = await tab.eval<{ sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${info.seat})`);
          await shot(tab, join(walkDir, `${name}_${String(k).padStart(2, "0")}.png`), { x: Math.round(at.sx - size / 2), y: Math.round(at.sy - size * 0.72), width: size, height: size });
          await sleep(40);
        }
      }
      writeFileSync(join(OUT, "meta.json"), JSON.stringify({ walk: ["east", "west", "north", "south"], frames: 8 }, null, 1));
      return { total: 0, done: 0 };
    }

    standing = place;
    // From here on her pose comes from this script: one clip at one time, full weight.
    // The game replaces a figure's visual when the unit re-enters, so the override is put back before every clip.
    const pose = (): Promise<{ name: string; duration: number }[]> => tab.eval(`(() => {
      const game = ${g};
      const vis = [...game.units.visuals.values()].find(v => v.key === 'operative' && v.e.seat === ${info.seat});
      const fig = vis.figure;
      window.__clipPose ??= { clip: 'idle', time: 0 };
      if (!fig.director.__posed) {
        fig.director.__posed = true;
        fig.director.update = () => {
          vis.yaw = ${Math.atan2(FACING.x, FACING.y)};
          return [{ clip: window.__clipPose.clip, time: window.__clipPose.time, weight: 1 }];
        };
      }
      return [...fig.actions.entries()].map(([name, a]) => ({ name, duration: a.getClip().duration }));
    })()`);
    const clips = await pose();
    const wanted = clips.filter((c) => !c.name.startsWith("stage_") && (!ONLY || ONLY.has(c.name)));
    {
      const dir = join(OUT, String(dist));
      mkdirSync(dir, { recursive: true });
      await settle();
      await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, ${dist}, false)`);
      await sleep(400);
      const cell = Math.round((CELL_AT_19 * 19) / dist / 2) * 2;
      const at = await tab.eval<{ sx: number; sy: number }>(`${g}.assetDebug().figures.find(f => f.seat === ${info.seat})`);
      const rect = { x: Math.round(at.sx - cell / 2), y: Math.round(at.sy - cell * CELL_ABOVE), width: cell, height: cell };
      await tab.eval(`window.__clipPose = { clip: 'idle', time: 0 }`);
      await sleep(300);
      const wide = Math.round((640 * 19) / dist / 2) * 2;
      if (skip === 0) await shot(tab, join(dir, "_lane.png"), { x: Math.round(at.sx - wide / 2), y: Math.round(at.sy - wide * 0.36), width: wide, height: Math.round(wide * 0.5625) });
      let done = 0;
      clips: for (const c of wanted.slice(skip, skip + BATCH)) {
        meta.clips[c.name] = c.duration;
        await settle();
        await pose();
        const lost = await tab.eval<boolean>(`[...document.querySelectorAll('canvas')].some(c => c.getContext('webgl2')?.isContextLost())`);
        if (lost) console.log(`graphics context lost before ${c.name} at ${dist} m`);
        await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, ${dist}, false)`);
        for (let k = 0; k < FRAMES; k++) {
          const time = (c.duration * k) / FRAMES;
          await tab.eval(`window.__clipPose = { clip: ${JSON.stringify(c.name)}, time: ${time} }`);
          // Springs and the tail's follow need a few frames to come to rest on the new pose.
          await sleep(k === 0 ? 950 : 260);
          if (!(await shot(tab, join(dir, `${c.name}_${String(k).padStart(2, "0")}.png`), rect))) {
            console.log(`the canvas stands still at ${c.name}, frame ${k}: this session ends here`);
            break clips;
          }
        }
        done++;
      }
      console.log(`distance ${dist}: ${done} clip(s) from ${skip + 1} of ${wanted.length}, cell ${cell}`);
      return { total: wanted.length, done };
    }
  } finally {
    if (chrome) chrome.kill("SIGTERM");
    if (server) await server.close();
    // The browser may still be writing its profile while it exits; a leftover temporary directory is no failure.
    try {
      rmSync(tmpDir, { recursive: true, force: true, maxRetries: 8, retryDelay: 250 });
    } catch (e) {
      console.log(`temporary directory not removed: ${String(e).slice(0, 120)}`);
    }
  }
}

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  await build({ root: clientDir, base: "./", logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
  const meta = { frames: FRAMES, distances: DISTANCES, clips: {} as Record<string, number> };
  for (const dist of DISTANCES) {
    // A session that fails to start, or finishes no clip, is taken again; four in a row end the run.
    for (let skip = 0, total = 1, misses = 0; skip < total; ) {
      try {
        const result = await session(dist, skip, meta);
        total = result.total;
        skip += result.done;
        misses = result.done > 0 ? 0 : misses + 1;
      } catch (e) {
        console.log(`session at ${dist} m from clip ${skip + 1} failed: ${String(e).slice(0, 160)}`);
        misses++;
      }
      if (misses >= 4) throw new Error(`no clip captured in four sessions at ${dist} m from clip ${skip + 1}`);
    }
  }
  writeFileSync(join(OUT, "meta.json"), JSON.stringify(meta, null, 1));
}

main().catch((e) => {
  console.error(e);
  process.exit(1);
});
