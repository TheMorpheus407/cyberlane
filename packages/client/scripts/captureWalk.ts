// A figure walking at the match camera in the four directions (away from the camera, to the right, toward the
// camera, to the left): does the walk read as walking forwards? In play two figures had looked as if they
// walked backwards. The figure is ordered to move as a player orders it and the game animates it as
// in play; per frame the drawn yaw is written beside the yaw of the leg walked (walk.json).
// Runs on any state of the tree (also on a released build, to see what a player saw).
//
// Usage:
//   WALK_FIGURE=volty WALK_OUT=tmp/remote-out/walk npx tsx packages/client/scripts/captureWalk.ts
import type { ChildProcess } from "node:child_process";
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

interface StageMatch {
  ctx: MatchContext;
  world: World;
}

interface WalkSample {
  sx: number;
  sy: number;
  x: number;
  y: number;
  yaw: number;
  clip: string;
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const OUT = process.env.WALK_OUT ?? join(repo, "tmp", "remote-out", "walk");
const DIST = join(repo, "tmp", "walk-dist");
const FIGURE = process.env.WALK_FIGURE ?? "volty";
const FRAMES = Number(process.env.WALK_FRAMES ?? 5);
const DISTANCE = Number(process.env.WALK_DISTANCE ?? 19);
const W = 1600;
const H = 900;
/** Crop around the figure, in pixels at 19 m. */
const CELL_AT_19 = 240;
/** Length of each leg in metres, centred on the figure's home spot. */
const LEG = 9;
/** Legs in map coordinates; the camera looks north from the south (+y is towards it). */
const LEGS: readonly (readonly [string, number, number])[] = [
  ["away", 0, -1],
  ["right", 1, 0],
  ["toward", 0, 1],
  ["left", -1, 0],
];

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
const hook = (_room: unknown, match: StageMatch): void => {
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

async function shot(tab: Tab, path: string, clip: { x: number; y: number; width: number; height: number }): Promise<void> {
  const res = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png", clip: { ...clip, scale: 1 } });
  writeFileSync(path, Buffer.from(res.data, "base64"));
}

async function main(): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  await build({ root: clientDir, base: "./", logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });

  const tmpDir = mkdtempSync(join(tmpdir(), "figure-walk-"));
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
    await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: 1, mobile: false });

    await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0&quality=high&mute=1` });
    await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", "lobby", 30000);
    await tab.eval(`(() => {
      const n = document.querySelector('.lobby-name'); if (n) { n.value = ${JSON.stringify(FIGURE.toUpperCase())}; n.dispatchEvent(new Event('input')); }
      const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
      const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
      document.querySelector('.lobby-create')?.click();
    })()`);
    await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 15000);
    await tab.eval(`document.querySelector('.figure-tile[data-figure="${FIGURE}"]')?.click()`);
    await sleep(600);
    const g = "window.__cyber.game()";
    await tab.eval("document.querySelector('.lobby-start')?.click()");
    await tab.waitFor(`window.__cyber.inGame && ${g}`, "match start", 30000);
    await tab.waitFor(`(() => {
      const a = ${g}.assetDebug();
      const me = a.figures.find(f => f.seat === ${g}.match.seat);
      return me && me.figure === ${JSON.stringify(FIGURE)} && !me.placeholder;
    })()`, "the figure", 45000);

    const info = await tab.eval<{ seat: number; others: number[] }>(
      `(() => { const m = ${g}.match; return { seat: m.seat, others: m.roster.filter(r => r.seat !== m.seat).map(r => r.seat) }; })()`,
    );
    // Its own base: open ground, no wave passes through it and no enemy reaches it while the capture runs.
    const spot = await stage("home", (m) => {
      const me = getEntity(m.world, m.world.players[info.seat].entityId)!;
      me.hp = me.maxHp = 5000;
      return { x: me.x, y: me.y };
    });
    // The match's opening (curtain, countdown) is over before anything is captured.
    await sleep(7000);
    await tab.eval(`${g}.debugCamera(${spot.x}, ${spot.y}, ${DISTANCE}, false)`);
    const cell = Math.round((CELL_AT_19 * 19) / DISTANCE / 2) * 2;
    const report: Record<string, { travelYaw: number; samples: WalkSample[] }> = {};

    for (const [name, dx, dy] of LEGS) {
      const dir = join(OUT, name);
      mkdirSync(dir, { recursive: true });
      await stage(`start ${name}`, (m) => {
        hold(getEntity(m.world, m.world.players[info.seat].entityId)!, spot.x - dx * LEG * 0.5, spot.y - dy * LEG * 0.5);
        // Bots keep walking back: everybody else is held far away before every leg.
        info.others.forEach((seat, i) => {
          const other = getEntity(m.world, m.world.players[seat].entityId);
          if (other) hold(other, 120 + (i % 2 === 0 ? -30 : 30), 60 + i * 3);
        });
      });
      // Placing him is a jump the game takes for a teleport; its effects are over before he is ordered to walk.
      await sleep(3000);
      // A right click on the road where the leg ends, as a player orders it: the own figure's facing then comes
      // from the client's own prediction of the click.
      const click = await tab.eval<{ x: number; y: number }>(`${g}.rig.toScreen(${spot.x + dx * LEG * 0.5}, 0, ${spot.y + dy * LEG * 0.5}, ${W}, ${H})`);
      for (const type of ["mouseMoved", "mousePressed", "mouseReleased"] as const) {
        const pressed = type === "mousePressed";
        await tab.send("Input.dispatchMouseEvent", { type, x: click.x, y: click.y, button: type === "mouseMoved" ? "none" : "right", buttons: pressed ? 2 : 0, clickCount: type === "mouseMoved" ? 0 : 1 });
      }
      await sleep(350);
      const samples: WalkSample[] = [];
      for (let k = 0; k < FRAMES; k++) {
        const s = await tab.eval<WalkSample>(`(() => {
          const game = ${g};
          const vis = [...game.units.visuals.values()].find(v => v.key === 'operative' && v.e.seat === ${info.seat});
          const at = game.assetDebug().figures.find(f => f.seat === ${info.seat});
          return { sx: at.sx, sy: at.sy, x: vis.x, y: vis.y, yaw: vis.yaw, clip: vis.figure.director.chosen };
        })()`);
        samples.push(s);
        await shot(tab, join(dir, `${String(k).padStart(2, "0")}.png`), { x: Math.round(s.sx - cell / 2), y: Math.round(s.sy - cell * 0.62), width: cell, height: cell });
      }
      // Facing against travel: the yaw the figure is drawn with beside the yaw of the leg it walks.
      report[name] = { travelYaw: Math.atan2(dx, dy), samples };
      console.log(`${name}: ${FRAMES} frames`);
    }
    writeFileSync(join(OUT, "walk.json"), JSON.stringify(report, null, 1));
  } finally {
    if (chrome) chrome.kill("SIGTERM");
    if (server) await server.close();
    // The browser may still be writing its profile while it exits.
    rmSync(tmpDir, { recursive: true, force: true, maxRetries: 8, retryDelay: 250 });
  }
}

main().catch((e) => {
  console.error(e);
  process.exit(1);
});
