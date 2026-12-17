// The interface compared between the two clients: one HUSH match on District, staged the
// same way for the browser and for the Unreal game, so that their stills stand beside each other. The TypeScript
// match server runs with a staging hook; the schedule below is in seconds of the match clock and is the same for both
// halves (the game's half is an input script with the same times).
//
//   UIODDS_MODE=browser node packages/client/scripts/lookUiOdds.ts   the server and headless Chromium at 1920 x 1280
//                                                                    units at scale 2 (stills of 3840 x 2560 pixels)
//   UIODDS_MODE=serve UIODDS_PORT=8796 node packages/client/scripts/lookUiOdds.ts
//                                                                    the server alone: the game connects with
//                                                                    -CyberlaneServer=ws://127.0.0.1:8796/ws
//   UIODDS_OUT=dir (browser stills), UIODDS_BUILD=0 (serve the last build of UIODDS_DIST), UIODDS_GPU=0 (SwiftShader),
//   UIODDS_SCALE=1 (the same 1920 x 1280 units at one pixel each)
//
// What the hook stages, for the one human seat of every match: before its first view Ripple (circle) on Q, Buffer
// (self) on W, Needle on E and Pulse (nova, the ultimate's slot) on R, bought with granted Credits; the Operative put
// on a quiet spot of the top lane; while the schedule runs it keeps its Integrity, every other unit stays 16 m away
// from the spot (as recordUplink.ts keeps it clear), every charge is refilled until `stopRefill`, and three enemy
// Drones stand around it for the ultimate. Rules are untouched; nothing the clients draw is staged.
import type { ChildProcess } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import type { Entity, MatchContext, World } from "@cyberlane/sim";
import { commitBuild, createDrone, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { LiveMatch, startServer } from "@cyberlane/server";
import { launchChrome, sleep, Tab } from "./cdp.ts";

interface StageMatch {
  ctx: MatchContext;
  world: World;
  seats: { kind: string }[];
}

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const MODE = process.env.UIODDS_MODE ?? "browser";
const PORT = Number(process.env.UIODDS_PORT ?? (MODE === "serve" ? 8796 : 0));
const OUT = process.env.UIODDS_OUT ?? join(repo, "tmp", "uiodds", "browser");
const DIST = process.env.UIODDS_DIST ?? join(repo, "tmp", "uiodds-dist");
const GPU = process.env.UIODDS_GPU !== "0";
/** The browser's viewport in CSS units: the game's layout units at interface scale 2. */
const W = 1920;
const H = 1280;
/** Device pixels per unit: 2 gives 3840 x 2560; 1 draws the same units at one pixel each (as the shop's stills are). */
const SCALE = Number(process.env.UIODDS_SCALE ?? 2);

/** The schedule, in seconds of the match clock (the game's input script has the same times after `wait match`). */
export const SCHEDULE = {
  ring: 6, // a still of the own Operative standing: its ring
  circle: 9, // Q aimed 3 m ahead and released: Ripple's wind-up hangs HUSH's grille over the aim point
  circleAgain: 12, // the same once more, the still a little later in the wind-up
  self: 15, // W: Buffer, the self cast's five monoliths with a flame on each
  drones: 17.5, // three enemy Drones put around the spot
  ultimate: 18.5, // R: Pulse, the ultimate's nova; a flame over every Drone it hits
  stopRefill: 26, // from here on the charges come back as the rules give them
  spend: 28, // Q once more: Ripple's charge is spent
  empty: 30.5, // Q again without a charge: "Ripple ready in Ns" and the slot's countdown
  uplink: 34, // B: the Uplink's channel (4 s); the own bar's label during it
  uplinkMid: 36.2,
  arrived: 39.5, // home on the base pad
  end: 42,
} as const;

/** The quiet spot of the top lane the Uplink proof used (recordUplink.ts), for team A; team B's is mirrored. */
const SPOT = { x: 96, y: 26.2 };
const BASE_PAD = { x: 12, y: 70 };
const PROGRAMS = ["ripple", "buffer", "needle", "pulse"];

function put(e: Entity, x: number, y: number): void {
  e.x = e.prevX = e.goalX = x;
  e.y = e.prevY = e.goalY = y;
  e.path.length = 0;
  e.pathIdx = 0;
  e.order = 0;
  e.targetId = 0;
  e.amActive = false;
}

const catalogue = JSON.parse(readFileSync(join(repo, "content", "catalogue.json"), "utf8")) as { programs: { id: string; def: unknown }[] };
const kit = PROGRAMS.map((id) => {
  const found = catalogue.programs.find((p) => p.id === id);
  if (!found) throw new Error(`no catalogue Program ${id}`);
  return found.def;
});

interface Staged {
  seat: number;
  bought: boolean;
  drones: { e: Entity; x: number; y: number }[];
  log: string[];
}
const staged = new WeakMap<object, Staged>();
const side = (team: number, x: number): number => (team === 0 ? x : 240 - x);

/** The server's hook at every window boundary of every match: the schedule's part of the rules' world. */
function hook(_room: unknown, raw: unknown): void {
  const m = raw as StageMatch;
  let s = staged.get(m);
  if (!s) {
    s = { seat: m.seats.findIndex((seat) => seat.kind === "human"), bought: false, drones: [], log: [] };
    staged.set(m, s);
  }
  if (s.seat < 0) return;
  const t = m.world.tick / m.ctx.rules.tickRate;
  const me = getEntity(m.world, m.world.players[s.seat].entityId) as Entity | undefined;
  if (!me) return;
  const spot = { x: side(me.team, SPOT.x), y: SPOT.y };
  if (!s.bought) {
    grantCredits(m.world, s.seat, 50000, "passive");
    const quote = commitBuild(m.ctx, m.world, s.seat, { augments: { compute: 12 }, programs: kit as never });
    s.log.push(`t ${t.toFixed(2)}: kit ${PROGRAMS.join(", ")} ${quote.ok ? "bought" : `refused (${(quote as { reason?: string }).reason})`}`);
    put(me, spot.x, spot.y);
    s.bought = true;
    console.log(`[stage] seat ${s.seat} team ${me.team}: ${s.log.at(-1)}, put at ${spot.x}/${spot.y}`);
  }
  if (t > SCHEDULE.end) return;
  if (t < 4) put(me, spot.x, spot.y);
  if (me.alive) me.hp = me.maxHp;
  for (const p of m.world.players[s.seat].programs) {
    if (t < SCHEDULE.stopRefill || p.prog.id === "uplink") {
      p.charges = Math.max(1, p.prog.maxCharges);
      p.fill = 0;
    }
  }
  if (t >= SCHEDULE.drones && s.drones.length === 0) {
    const foe = (1 - me.team) as 0 | 1;
    for (const [dx, dy] of [[1.4, -0.9], [1.6, 0.9], [-0.4, 1.6]]) {
      const x = spot.x + dx;
      const y = spot.y + dy;
      s.drones.push({ e: createDrone(m.ctx, m.world, foe, 0, "melee", x, y), x, y });
    }
    console.log(`[stage] t ${t.toFixed(2)}: three Drones around the spot`);
  }
  const ours = new Set(s.drones.map((d) => d.e.id));
  for (const d of s.drones) if (d.e.alive && t < SCHEDULE.ultimate + 1.5) put(d.e, d.x, d.y);
  // Everything else stays clear of the spot while the Operative is there.
  for (const e of m.world.entities) {
    if (!e.alive || e.id === me.id || ours.has(e.id)) continue;
    if (e.kind !== "operative" && e.kind !== "drone" && e.kind !== "neutral") continue;
    if (Math.hypot(e.x - spot.x, e.y - spot.y) < 16) put(e, side(e.team === me.team ? me.team : 1 - me.team, e.team === me.team ? 40 : 170), 75);
  }
}

// The kit and the spot before the humans get their first view (room.ts sends it with showStart, before the clock and
// before the matchStart hook): a client's prediction starts where its first view says, and takes a server's move of a
// standing figure afterwards only as Uplinks and blinks (predict.ts onView), which a staged put is not.
const showStart = LiveMatch.prototype.showStart;
LiveMatch.prototype.showStart = function (this: LiveMatch, seat?: number): void {
  hook(null, this);
  showStart.call(this, seat);
};

async function key(tab: Tab, type: "keyDown" | "keyUp", code: string, k: string, keyCode: number): Promise<void> {
  await tab.send("Input.dispatchKeyEvent", { type, code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode });
}

async function tap(tab: Tab, code: string, k: string, keyCode: number): Promise<void> {
  await key(tab, "keyDown", code, k, keyCode);
  await sleep(45);
  await key(tab, "keyUp", code, k, keyCode);
}

async function mouse(tab: Tab, type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
  await tab.send("Input.dispatchMouseEvent", { type, x, y, button, buttons: button === "left" ? 1 : button === "right" ? 2 : 0, clickCount: type === "mouseMoved" ? 0 : 1 });
}

async function clickEl(tab: Tab, selector: string): Promise<void> {
  const p = await tab.eval<{ x: number; y: number } | null>(`(() => {
    const e = document.querySelector(${JSON.stringify(selector)});
    if (!e) return null;
    const b = e.getBoundingClientRect();
    return b.width > 0 ? { x: b.left + b.width / 2, y: b.top + b.height / 2 } : null;
  })()`);
  if (!p) throw new Error(`nothing to click at ${selector}`);
  await mouse(tab, "mouseMoved", p.x, p.y);
  await mouse(tab, "mousePressed", p.x, p.y, "left");
  await mouse(tab, "mouseReleased", p.x, p.y, "left");
  await sleep(150);
}

let chrome: ChildProcess | null = null;
let tmpDir = "";
function cleanup(): void {
  if (chrome?.pid && chrome.exitCode === null) {
    try {
      process.kill(-chrome.pid, "SIGKILL");
    } catch {
      // gone
    }
  }
  if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 6, retryDelay: 150 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

let page: Tab | null = null;

async function browserHalf(server: RunningServer): Promise<void> {
  mkdirSync(OUT, { recursive: true });
  // UIODDS_ANGLE=gl draws through GL/EGL as recordHushMatch.ts does; Vulkan by default.
  const angle = process.env.UIODDS_ANGLE === "gl" ? ["--enable-gpu", "--use-gl=angle", "--use-angle=gl-egl", "--ignore-gpu-blocklist"] : ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"];
  const gpu = GPU ? angle : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
  const launched = await launchChrome(join(tmpDir, "profile"), `${W},${H}`, ["--hide-scrollbars", "--disable-background-timer-throttling", "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows", ...gpu]);
  chrome = launched.chrome;
  const tab = await Tab.open(launched.devtools);
  page = tab;
  await tab.send("Runtime.enable");
  await tab.send("Page.enable");
  await tab.send("Emulation.setFocusEmulationEnabled", { enabled: true });
  await tab.send("Emulation.setDeviceMetricsOverride", { width: W, height: H, deviceScaleFactor: SCALE, mobile: false });
  await tab.send("Page.navigate", { url: `${server.httpUrl}?capture=0` });
  await tab.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", "lobby", 30000);
  // The name stays empty: the player is "Player", the default of both clients.
  await tab.eval(`(() => {
    const m = document.querySelector('.lobby-mode'); if (m) { m.value = '4v4'; m.dispatchEvent(new Event('change')); }
    const p = document.querySelector('.lobby-map'); if (p) { p.value = 'district'; p.dispatchEvent(new Event('change')); }
  })()`);
  await clickEl(tab, ".lobby-create");
  await tab.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", "room", 10000);
  await clickEl(tab, `.figure-tile[data-figure="hush"]`);
  await clickEl(tab, ".lobby-start");
  const g = "window.__cyber.game()";
  await tab.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 2`, "match start", 120000);
  await tab.waitFor(`(() => { const a = ${g}.assetDebug(); const me = a.figures.find(f => f.seat === ${g}.match.seat); return me && me.figure === 'hush' && !me.placeholder; })()`, "HUSH ready", 90000);
  const team = await tab.eval<string>(`${g}.match.team`);
  const spot = { x: team === "A" ? SPOT.x : 240 - SPOT.x, y: SPOT.y };
  const pad = { x: team === "A" ? BASE_PAD.x : 240 - BASE_PAD.x, y: BASE_PAD.y };
  const fwd = team === "A" ? 1 : -1;
  const at = async (seconds: number): Promise<void> => {
    await tab.waitFor(`${g}.debug().tick >= ${Math.round(seconds * 30)}`, `match second ${seconds}`, 60000);
  };
  const look = async (x: number, y: number): Promise<void> => {
    await tab.eval(`(() => { const game = ${g}; game.locked = false; game.rig.jumpTo(${x}, ${y}); })()`);
  };
  const pointAt = async (x: number, y: number): Promise<void> => {
    const p = await tab.eval<{ x: number; y: number }>(`${g}.debug().toScreen(${x}, ${y})`);
    await mouse(tab, "mouseMoved", p.x, p.y);
  };
  const shot = async (name: string): Promise<void> => {
    // A JPEG of the viewport: quick enough to keep to the schedule (a PNG of 3840 x 2560 takes seconds).
    const { data } = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "jpeg", quality: 94 });
    writeFileSync(join(OUT, `${name}.jpg`), Buffer.from(data, "base64"));
    const state = await tab.eval<{ lost: boolean }>(`(() => {
      const game = ${g}; const v = game.latest;
      const d = game.debug();
      const lost = [...document.querySelectorAll('canvas')].some((c) => { const gl = c.getContext('webgl2'); return !!gl && gl.isContextLost(); });
      return { tick: v?.tick, self: v ? { x: v.self.x, y: v.self.y } : null, predicted: d.predicted, figure: !!(v && game.units.figureOf(v.self.id)),
               toast: document.querySelector('.hud-toast.show')?.textContent ?? null, lost };
    })()`);
    console.log(`[still] ${name} ${JSON.stringify(state)}`);
    // A graphics card under load can take the page's graphics away; a run with a lost context proves nothing.
    if (state.lost) throw new Error(`the WebGL context was lost before the still ${name}`);
  };
  const cast = async (code: string, k: string, keyCode: number, hold: number, after: number, name: string): Promise<void> => {
    await key(tab, "keyDown", code, k, keyCode);
    await sleep(hold);
    await key(tab, "keyUp", code, k, keyCode);
    await sleep(after);
    await shot(name);
  };

  await look(spot.x, spot.y);
  await tab
    .waitFor(`(() => { const d = ${g}.debug(); return Math.hypot(d.predicted.x - ${spot.x}, d.predicted.y - ${spot.y}) < 1; })()`, "the prediction on the spot", 8000)
    .catch((e) => console.log(`[warn] ${String(e)}`));
  await at(SCHEDULE.ring);
  await look(spot.x, spot.y);
  await sleep(300);
  await shot("ring");
  await at(SCHEDULE.circle - 0.5);
  await pointAt(spot.x + fwd * 3, spot.y);
  await at(SCHEDULE.circle);
  await cast("KeyQ", "q", 81, 300, 60, "circle-a");
  await at(SCHEDULE.circleAgain - 0.5);
  await pointAt(spot.x + fwd * 3, spot.y);
  await at(SCHEDULE.circleAgain);
  await cast("KeyQ", "q", 81, 300, 130, "circle-b");
  await at(SCHEDULE.self);
  await cast("KeyW", "w", 87, 60, 380, "self");
  await at(SCHEDULE.ultimate);
  await cast("KeyR", "r", 82, 60, 330, "ultimate");
  await at(SCHEDULE.spend - 0.5);
  await pointAt(spot.x + fwd * 3, spot.y);
  await at(SCHEDULE.spend);
  await cast("KeyQ", "q", 81, 200, 0, "spend");
  await at(SCHEDULE.empty);
  await cast("KeyQ", "q", 81, 200, 250, "empty");
  await at(SCHEDULE.uplink);
  await tap(tab, "KeyB", "b", 66);
  await at(SCHEDULE.uplinkMid);
  await shot("uplink-mid");
  await look(pad.x, pad.y);
  await at(SCHEDULE.arrived);
  await look(pad.x, pad.y);
  await sleep(200);
  await shot("uplink-arrived");
}

async function main(): Promise<number> {
  tmpDir = mkdtempSync(join(tmpdir(), "cyberlane-uiodds-"));
  let server: RunningServer | null = null;
  try {
    if (process.env.UIODDS_BUILD !== "0") {
      console.log("building client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    const contentDir = join(tmpDir, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    server = await startServer({
      port: PORT,
      host: "127.0.0.1",
      speed: 1,
      staticDir: DIST,
      logDir: join(tmpDir, "logs"),
      log: () => {},
      contentDir,
      hooks: { boundary: hook as never },
    } as never);
    console.log(`match server on ${server.httpUrl} (ws ${server.httpUrl.replace(/^http/, "ws")}ws)`);
    if (MODE === "serve") {
      await new Promise<void>(() => {});
      return 0;
    }
    try {
      await browserHalf(server);
    } catch (err) {
      // What the page showed when a step failed: a still and its state.
      if (page) {
        await page.screenshot(join(OUT, "failure.png")).catch(() => {});
        const state = await page.eval<unknown>(`(() => ({ inGame: window.__cyber?.inGame, room: !!window.__cyber?.room, net: window.__cyber?.net?.status, text: document.body.innerText.slice(0, 600) }))()`).catch((e) => String(e));
        console.log(`[failure] ${JSON.stringify(state)}`);
      }
      throw err;
    }
    writeFileSync(join(OUT, "schedule.json"), JSON.stringify(SCHEDULE, null, 2));
    return 0;
  } finally {
    if (server) await server.close().catch(() => {});
    cleanup();
  }
}

main()
  .then((code) => process.exit(code))
  .catch((err) => {
    console.error(err);
    cleanup();
    process.exit(1);
  });
