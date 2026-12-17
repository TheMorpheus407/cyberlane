// The smoke run's script passes (SMOKE_ONLY=scripts npm run smoke, or node packages/client/scripts/smoke-scripts.ts):
// scripts loaded into the client and playing in real matches, in headless Chromium. No window appears; everything
// it starts, it stops.
//
//   a  room "No movement" with the orbwalk assist: the script takes last hits while the hand walks, X pauses it
//   b  room "Fully scripted": a bot script plays a whole 1v1 to the destroyed Core, without a single hand input
//   c  a script with an endless loop is halted with a visible reason, and the hand goes on steering
//   d  a package above the room's level is refused with a clear message, in the room and in the match
//   e  a ten-line script written in the browser's editor (first with a mistake: the line is shown) runs
//   v  a video of 20 s: the script plays, the panel shows it, X pauses, the hand takes over
//   m  what the script costs: frame rate with the script running and paused, time per window, download
//
//   SMOKE_SCRIPT_PARTS=a,c,d,e,v,m,b   which passes, in this order (default: all; b takes 15 to 30 minutes)
//   SMOKE_GPU=1     render with the GPU (ANGLE/Vulkan) instead of SwiftShader
//   SMOKE_BUILD=0   serve the build that is already in packages/client/dist
//   SMOKE_SCRIPT_BOT   the bot script of pass b (default bot-needle)
//   SMOKE_SEED      the server's match seed (default 1)
//   CHROME          path of the Chromium binary
//
// Screenshots (60 to 79), the video and smoke-report-scripts.json go to packages/client/shots/. Every request of
// the page is recorded: one that leaves the match server fails the run.
import type { ChildProcess } from "node:child_process";
import { spawnSync } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { startServer } from "@cyberlane/server";
import { freePort, launchChrome, sleep, Tab } from "./cdp.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const SHOTS = process.env.SMOKE_SHOTS ?? join(clientDir, "shots");
const DIST = process.env.SMOKE_DIST ?? join(clientDir, "dist");
const GPU = process.env.SMOKE_GPU === "1";
const PARTS = (process.env.SMOKE_SCRIPT_PARTS ?? "a,c,d,e,v,m,b").split(",").map((p) => p.trim()).filter(Boolean);
const BOT = process.env.SMOKE_SCRIPT_BOT ?? "bot-needle";
/** The match seed of the server (bot personas, wave timing): fixed, so that a run can be repeated. */
const SEED = Number(process.env.SMOKE_SEED ?? 1);
const WIDTH = 1600;
const HEIGHT = 900;
const G = "window.__cyber.game()";
const S = "window.__cyber.scripts";

interface ScriptDebug {
  roomLevel: string;
  settled: boolean;
  problem: string | null;
  selection: { name: string; level: string; hash: string } | null;
  state: string | null;
  reason: string | null;
  place: { file: string | null; line: number | null; text: string } | null;
  paused: boolean;
  hand: string[];
  handSeconds: number;
  log: string[];
  standing: { type: string } | null;
  stats: Record<string, number> | null;
  panel: string | null;
}

interface SelfInfo {
  x: number;
  y: number;
  alive: boolean;
  tick: number;
  team: string;
  seat: number;
  lastHits: number;
  winner: string | null;
  drones: { x: number; y: number; team: string }[];
}

/** The ten lines of pass e, first with the mistake a tired author makes. */
const TEN_LINES_BROKEN = `-- Walks to the middle of the lane and says so.
local cl = require("cyberlane")
local a, b
function on_start(init)
  local w = init.map.lanes[1].waypoints; a, b = w[1], w[#w]
  print("ten lines: off to the middle of " .. init.map.name
end
function on_window(view)
  cl.move((a.x + b.x) / 2, (a.y + b.y) / 2)
end
`;
const TEN_LINES = TEN_LINES_BROKEN.replace("init.map.name\n", "init.map.name)\n");

/** Pass c: plays along for four seconds, then never comes back from a window. */
const ENDLESS = `-- Runs for a while, then loops for ever.
local n = 0
function on_window(view)
  n = n + 1
  if n % 10 == 0 then print("window " .. n .. ", still fine") end
  if n < 40 then return end
  print("entering a loop that never ends")
  while true do end
end
`;

export async function scriptsSmoke(): Promise<number> {
  const failures: string[] = [];
  const report: Record<string, unknown> = { renderer: GPU ? "gpu" : "swiftshader", parts: PARTS, date: new Date().toISOString() };
  const check = (what: string, ok: boolean, detail?: string): boolean => {
    console.log(`${ok ? "ok  " : "FAIL"} ${what}${detail ? `: ${detail}` : ""}`);
    if (!ok) failures.push(`${what}${detail ? ` (${detail})` : ""}`);
    return ok;
  };

  if (process.env.SMOKE_BUILD !== "0") await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn" });
  mkdirSync(SHOTS, { recursive: true });
  const tmp = mkdtempSync(join(tmpdir(), "cyberlane-smoke-scripts-"));
  const port = await freePort();
  const origin = `http://127.0.0.1:${port}`;
  const serverLog: string[] = [];
  const server = await startServer({ port, host: "127.0.0.1", staticDir: DIST, logDir: null, speed: 1, seed: SEED, log: (line) => serverLog.push(line) });
  let chrome: ChildProcess | null = null;
  const stop = (): void => {
    if (chrome?.pid) {
      try {
        process.kill(-chrome.pid, "SIGKILL");
      } catch {
        // already gone
      }
    }
  };
  for (const sig of ["SIGINT", "SIGTERM"] as const) {
    process.on(sig, () => {
      stop();
      rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
      process.exit(130);
    });
  }

  try {
    const gpuArgs = GPU ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"] : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
    const launched = await launchChrome(join(tmp, "profile"), `${WIDTH},${HEIGHT}`, [...gpuArgs, "--autoplay-policy=no-user-gesture-required"]);
    chrome = launched.chrome;
    const tab = await Tab.open(launched.devtools);
    await tab.send("Page.enable");
    await tab.send("Runtime.enable");
    await tab.send("Network.enable");
    await tab.send("Emulation.setDeviceMetricsOverride", { width: WIDTH, height: HEIGHT, deviceScaleFactor: 1, mobile: false });
    const consoleErrors: string[] = [];
    const requests: string[] = [];
    tab.on((method, params) => {
      if (method === "Runtime.exceptionThrown") consoleErrors.push(JSON.stringify((params.exceptionDetails as { exception?: { description?: string }; text?: string })?.exception?.description ?? params.exceptionDetails).slice(0, 400));
      if (method === "Runtime.consoleAPICalled" && params.type === "error") consoleErrors.push(JSON.stringify((params.args as { value?: unknown; description?: string }[]).map((a) => a.value ?? a.description)).slice(0, 400));
      if (method === "Network.requestWillBeSent") requests.push((params.request as { url: string }).url);
      if (method === "Network.webSocketCreated") requests.push(params.url as string);
      // A worker of the page (the script host): it is held until its requests and errors are recorded too.
      if (method === "Target.attachedToTarget") {
        const session = params.sessionId as string;
        workers.push((params.targetInfo as { url: string }).url);
        void tab
          .sendTo(session, "Network.enable")
          .then(() => tab.sendTo(session, "Runtime.enable"))
          .catch(() => undefined)
          .then(() => tab.sendTo(session, "Runtime.runIfWaitingForDebugger"))
          .catch(() => undefined);
      }
    });
    const workers: string[] = [];
    await tab.send("Target.setAutoAttach", { autoAttach: true, waitForDebuggerOnStart: true, flatten: true });

    // ---- helpers ------------------------------------------------------------------------------------------------
    const ev = <T>(expr: string): Promise<T> => tab.eval<T>(expr);
    const shot = async (name: string): Promise<string> => {
      const r = await tab.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
      writeFileSync(join(SHOTS, name), Buffer.from(r.data, "base64"));
      return `shots/${name}`;
    };
    const mouse = (type: string, x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<unknown> =>
      tab.send("Input.dispatchMouseEvent", { type, x, y, button, buttons: button === "left" ? 1 : button === "right" ? 2 : 0, clickCount: type === "mouseMoved" ? 0 : 1 });
    const click = async (x: number, y: number, button: "left" | "right" = "left"): Promise<void> => {
      await mouse("mouseMoved", x, y);
      await mouse("mousePressed", x, y, button);
      await mouse("mouseReleased", x, y, button);
    };
    const key = async (code: string, k: string, keyCode: number): Promise<void> => {
      const e = { code, key: k, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
      await tab.send("Input.dispatchKeyEvent", { type: "keyDown", ...e });
      await tab.send("Input.dispatchKeyEvent", { type: "keyUp", ...e });
    };
    const pressX = (): Promise<void> => key("KeyX", "x", 88);
    /** A real click on the middle of an element of the page. */
    const clickOn = async (selector: string): Promise<void> => {
      const r = await ev<{ x: number; y: number } | null>(
        `(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) return null; e.scrollIntoView({ block: "center" }); const b = e.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()`,
      );
      if (!r) throw new Error(`nothing on the page matches ${selector}`);
      await click(r.x, r.y);
      await sleep(80);
    };
    /** Types into a field as a person would: click it, select what is there, type. */
    const typeInto = async (selector: string, text: string): Promise<void> => {
      await clickOn(selector);
      await ev(`(() => { const e = document.querySelector(${JSON.stringify(selector)}); e.focus(); e.select(); })()`);
      await tab.send("Input.insertText", { text });
      await sleep(80);
    };
    const choose = async (selector: string, value: string): Promise<void> => {
      await ev(`(() => { const s = document.querySelector(${JSON.stringify(selector)}); if (!s) throw new Error("no ${selector}"); s.value = ${JSON.stringify(value)}; s.dispatchEvent(new Event("change", { bubbles: true })); })()`);
    };
    const sdbg = (): Promise<ScriptDebug> => ev<ScriptDebug>(`JSON.parse(JSON.stringify(${S}.current ? ${S}.current.debug() : null))`);
    const self = (): Promise<SelfInfo> =>
      ev<SelfInfo>(
        `(() => { const g = ${G}; const v = g.latest; const s = v.self; return { x: s.x, y: s.y, alive: s.alive, tick: v.tick, team: v.team, seat: v.seat, lastHits: (v.players.find((p) => p.seat === v.seat) || {}).lastHits || 0, winner: v.winner, drones: v.entities.filter((e) => e.kind === "drone").map((e) => ({ x: e.x, y: e.y, team: e.team })) }; })()`,
      );
    const toScreen = (x: number, y: number): Promise<{ x: number; y: number }> => ev(`${G}.debug().toScreen(${x}, ${y})`);
    /** A right click on the ground at a world point, kept inside the part of the screen that is ground. */
    const walkTo = async (x: number, y: number): Promise<void> => {
      const p = await toScreen(x, y);
      await click(Math.max(380, Math.min(WIDTH - 260, p.x)), Math.max(110, Math.min(HEIGHT - 300, p.y)), "right");
    };
    const pageLoad = async (): Promise<void> => {
      await tab.send("Page.navigate", { url: `${origin}/?mute=1&capture=0` });
      await tab.waitFor(`window.__cyber && window.__cyber.net.status === "open" && document.querySelectorAll(".lobby-mode option").length > 1`, "the lobby");
    };
    const openScripts = async (): Promise<void> => {
      if (!(await ev<boolean>(`document.querySelector(".scripts-box").open`))) await clickOn(".scripts-summary");
      await tab.waitFor(`${S}.library !== null && document.querySelector('[data-script-use="none"]') !== null`, "the script section", 30000);
    };
    const useScript = async (id: string): Promise<void> => {
      await openScripts();
      await clickOn(`[data-script-use="${id}"]`);
      await tab.waitFor(`(${S}.library.selected ? ${S}.library.selected.id : "none") === ${JSON.stringify(id)}`, `the choice ${id}`);
    };
    const createRoom = async (mode: string, map: string, level: string | null): Promise<void> => {
      await choose(".lobby-mode", mode);
      await choose(".lobby-map", map);
      await clickOn(".lobby-create");
      await tab.waitFor(`window.__cyber.room !== null && window.__cyber.room.state === "lobby"`, "the room");
      if (level) {
        await choose(".lobby-automation", level);
        await tab.waitFor(`window.__cyber.room.automation === ${JSON.stringify(level)}`, `the level ${level}`);
      }
      await sleep(300);
    };
    const startMatch = async (): Promise<void> => {
      await clickOn(".lobby-start");
      await tab.waitFor(`window.__cyber.inGame && ${G}.latest !== null && ${G}.latest.tick > 0`, "the match", 60000);
      await tab.waitFor(`${S}.current && ${S}.current.debug().settled && ${S}.current.debug().state !== "starting"`, "the script side of the match", 30000);
      // The camera follows the own Operative (Y), so that what the script does is on screen.
      await key("KeyY", "y", 89);
    };
    const leaveMatch = async (): Promise<void> => {
      await ev(`(() => { window.__cyber.net.send({ t: "leave" }); })()`);
      await sleep(300);
    };
    const laneMiddle = (): Promise<{ x: number; y: number; ax: number; ay: number }> =>
      ev(
        `(() => { const m = ${G}.match; const w = m.map.lanes[0].waypoints; const a = m.team === "A" ? w[0] : w[w.length - 1]; const b = m.team === "A" ? w[w.length - 1] : w[0]; return { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, ax: a.x, ay: a.y }; })()`,
      );
    const perf = (): Promise<{ frames: number; frameMs: number }> => ev(`(() => { const p = ${G}.perf; return { frames: p.frames, frameMs: p.frameMs }; })()`);
    const measure = async (seconds: number): Promise<{ fps: number; jsMsPerFrame: number }> => {
      const a = await perf();
      const t0 = Date.now();
      await sleep(seconds * 1000);
      const b = await perf();
      const frames = b.frames - a.frames;
      return { fps: Number((frames / ((Date.now() - t0) / 1000)).toFixed(1)), jsMsPerFrame: Number(((b.frameMs - a.frameMs) / Math.max(1, frames)).toFixed(2)) };
    };
    const round = (o: Record<string, number> | null): Record<string, number> | null => (o ? Object.fromEntries(Object.entries(o).map(([k, v]) => [k, Number(v.toFixed(2))])) : null);
    /** Writes a package through the editor: New script, name, level, the text, Save and use. */
    const writeInEditor = async (name: string, level: string, source: string): Promise<void> => {
      await openScripts();
      await clickOn(".script-new");
      await typeInto(".script-editor-name", name);
      await choose(".script-editor-level", level);
      await typeInto(".script-editor-text", source);
    };

    // ---- a: No movement, the orbwalk assist, the hand walks -------------------------------------------------------
    const partA = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.a = out;
      await pageLoad();
      out.lobby = await shot("60-lobby-scripts-closed.png");
      await useScript("example:assist-orbwalk");
      out.lobbyChosen = await shot("61-lobby-script-chosen.png");
      await createRoom("1v1", "backstreet", "noMovement");
      await tab.waitFor(`document.querySelector(".seat-script") !== null`, "the claim on the seat");
      const seatText = await ev<string>(`document.querySelector(".seat-script").innerText`);
      check("a: the room shows the package of the seat, labelled as a statement of the client", /assist-orbwalk/.test(seatText) && /No movement/.test(seatText) && /unverified/.test(seatText), seatText.replace(/\s+/g, " "));
      const roomText = await ev<string>(`document.querySelector(".lobby-level").innerText`);
      check("a: the room says what its level is worth against a modified client", /modified client/.test(roomText) && /No movement/.test(roomText));
      out.room = await shot("62-room-no-movement.png");
      await startMatch();
      let d = await sdbg();
      check("a: the orbwalk assist runs in the room No movement", d.state === "running" && d.selection?.name === "assist-orbwalk", JSON.stringify({ state: d.state, reason: d.reason }));
      check("a: the package is locked for the match", await ev<boolean>(`${S}.library.locked && ${S}.library.select(null).ok === false && ${S}.library.save({ manifest: { name: "late", api: 1, automation: "full" }, files: { "main.lua": "" } }).ok === false`));
      const mid = await laneMiddle();
      // The hand walks: to the lane, then to and fro behind the own wave. Every walk is a real right click.
      let clicks = 0;
      let handShot = false;
      let hitShot = false;
      let moved = 0;
      let last = await self();
      const started = Date.now();
      const patrol = async (): Promise<void> => {
        const s = await self();
        moved += Math.hypot(s.x - last.x, s.y - last.y);
        last = s;
        if (!s.alive) return;
        const own = s.drones.filter((e) => e.team === s.team);
        const dirX = mid.x - mid.ax;
        const dirY = mid.y - mid.ay;
        const len = Math.hypot(dirX, dirY) || 1;
        const ux = dirX / len;
        const uy = dirY / len;
        // The foremost own Drone along the lane; without one, a point short of the middle.
        let front = -Infinity;
        for (const e of own) front = Math.max(front, (e.x - mid.ax) * ux + (e.y - mid.ay) * uy);
        const along = Number.isFinite(front) ? front - 3.5 : len * 0.7;
        const side = (clicks % 2 === 0 ? 1 : -1) * 2.6;
        await walkTo(mid.ax + ux * along - uy * side, mid.ay + uy * along + ux * side);
        clicks++;
      };
      while (Date.now() - started < 200000) {
        await patrol();
        if (!handShot) {
          d = await sdbg();
          if (d.hand.length > 0) {
            out.handPriority = await shot("64-hand-has-priority.png");
            out.handPriorityPanel = d.panel;
            handShot = true;
          }
        }
        // Between two clicks of the hand: more than a second, so the script gets its turn while the hand's walk lasts.
        for (let i = 0; i < 9; i++) {
          await sleep(300);
          d = await sdbg();
          if (!hitShot && (d.stats?.commands ?? 0) >= 2 && (await self()).lastHits >= 1) {
            out.lastHit = await shot("63-orbwalk-last-hit-while-walking.png");
            hitShot = true;
          }
        }
        const s = await self();
        if (hitShot && handShot && s.lastHits >= 3 && Date.now() - started > 45000) break;
      }
      d = await sdbg();
      const afterWalk = await self();
      out.lastHits = afterWalk.lastHits;
      out.handClicks = clicks;
      out.metresWalked = Number(moved.toFixed(1));
      out.stats = round(d.stats);
      check("a: the script took last hits while the hand walked", afterWalk.lastHits >= 2 && (d.stats?.commands ?? 0) >= 2, `${afterWalk.lastHits} last hits, ${d.stats?.commands} script commands, ${clicks} clicks of the hand, ${moved.toFixed(0)} m walked`);
      check("a: the hand kept walking", moved > 25, `${moved.toFixed(1)} m`);
      check("a: the hand's priority was shown", handShot);
      // X pauses: nothing of the script's goes out, the hand still walks.
      await pressX();
      await tab.waitFor(`${S}.current.debug().paused === true`, "the pause");
      await sleep(400);
      const pausedAt = (await sdbg()).stats?.commands ?? 0;
      const p0 = await self();
      let pausedMoved = 0;
      let prev = p0;
      for (let i = 0; i < 4; i++) {
        await patrol();
        await sleep(1500);
        const s = await self();
        pausedMoved += Math.hypot(s.x - prev.x, s.y - prev.y);
        prev = s;
      }
      d = await sdbg();
      out.paused = await shot("65-paused-with-x.png");
      out.pausedPanel = d.panel;
      check("a: X pauses the script: no command of its goes out", d.paused && d.state === "paused" && (d.stats?.commands ?? 0) === pausedAt, `${pausedAt} before, ${d.stats?.commands} after six seconds`);
      check("a: the hand walks while the script is paused", pausedMoved > 5 || !prev.alive, `${pausedMoved.toFixed(1)} m`);
      check("a: the panel says paused", /paused/.test(d.panel ?? ""), (d.panel ?? "").replace(/\s+/g, " ").slice(0, 160));
      await pressX();
      await tab.waitFor(`${S}.current.debug().paused === false && ${S}.current.debug().state === "running"`, "the resume");
      // The panel's own controls, with real clicks: the Attack switch off and on, the pause button. A click on the
      // panel is not a click on the ground.
      const standing = JSON.stringify((await sdbg()).standing);
      await clickOn(".hud-script-chip");
      await clickOn('.script-panel-switch input[data-domain="attack"]');
      await tab.waitFor(`${S}.current.debug().switches.attack === false`, "the attack switch off");
      const offAt = (await sdbg()).stats?.commands ?? 0;
      await sleep(4000);
      d = await sdbg();
      out.switchOff = await shot("65b-attack-switch-off.png");
      check("a: the Attack switch off drops the script's attacks", d.state === "running" && (d.stats?.commands ?? 0) === offAt, `${offAt} before, ${d.stats?.commands} after four seconds`);
      check("a: a click on the panel gave the Operative no order", JSON.stringify(d.standing) === standing, `${standing} -> ${JSON.stringify(d.standing)}`);
      await clickOn('.script-panel-switch input[data-domain="attack"]');
      await tab.waitFor(`${S}.current.debug().switches.attack === true`, "the attack switch on");
      await clickOn(".script-panel-pause");
      await tab.waitFor(`${S}.current.debug().paused === true`, "the pause by the button");
      await clickOn(".script-panel-pause");
      await tab.waitFor(`${S}.current.debug().paused === false`, "the resume by the button");
      check("a: the pause button does what X does", true);
      await leaveMatch();
    };

    // ---- b: Fully scripted, a whole match -------------------------------------------------------------------------------
    const partB = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.b = out;
      await pageLoad();
      await useScript(`example:${BOT}`);
      await createRoom("1v1", "backstreet", "full");
      out.room = await shot("70-room-fully-scripted.png");
      await ev(`(() => { window.__cyber.pointers.length = 0; window.__smokeKeys = 0; window.addEventListener("keydown", () => window.__smokeKeys++, true); })()`);
      // The one click that starts the match is the last input of the run (the camera lock is set through the page, not a key).
      await clickOn(".lobby-start");
      await tab.waitFor(`window.__cyber.inGame && ${G}.latest !== null && ${G}.latest.tick > 0`, "the match", 60000);
      await tab.waitFor(`${S}.current && ${S}.current.debug().settled && ${S}.current.debug().state !== "starting"`, "the script side of the match", 30000);
      await ev(`(() => { ${G}.locked = true; window.__cyber.pointers.length = 0; })()`);
      const t0 = Date.now();
      let d = await sdbg();
      check("b: the bot script runs in the room Fully scripted", d.state === "running" && d.selection?.name === BOT, JSON.stringify({ state: d.state, reason: d.reason, problem: d.problem }));
      out.hash = d.selection?.hash;
      const marks: Record<string, string> = {};
      const samples: Record<string, unknown>[] = [];
      let winner: string | null = null;
      let lastLog = 0;
      // Up to 50 minutes of real time; a 1v1 on Backstreet takes 15 to 30.
      while (Date.now() - t0 < 50 * 60000) {
        await sleep(5000);
        const s = await self();
        d = await sdbg();
        const minutes = (Date.now() - t0) / 60000;
        if (d.state !== "running") {
          check("b: the script kept running", false, `${d.state}: ${d.reason} ${JSON.stringify(d.place)}`);
          break;
        }
        for (const [at, name] of [[0.5, "71-full-match-00m30.png"], [3, "72-full-match-03m.png"], [8, "73-full-match-08m.png"], [14, "74-full-match-14m.png"]] as const) {
          if (minutes >= at && !marks[name]) marks[name] = await shot(name);
        }
        if (Date.now() - lastLog > 60000) {
          lastLog = Date.now();
          const sample = { minute: Number(minutes.toFixed(1)), tick: s.tick, alive: s.alive, lastHits: s.lastHits, commands: d.stats?.commands, onTime: d.stats?.onTime, missed: d.stats?.missed, late: d.stats?.lateAnswers, answerMsMedian: Number((d.stats?.answerMsMedian ?? 0).toFixed(2)), instructionsPeak: d.stats?.instructionsPeak };
          samples.push(sample);
          console.log(`  b: ${JSON.stringify(sample)}`);
        }
        if (s.winner !== null) {
          winner = s.winner;
          break;
        }
      }
      await sleep(1500);
      out.end = await shot("75-full-match-core-destroyed.png");
      d = await sdbg();
      const fin = await self();
      const core = await ev<{ id: string; status: string }[]>(`${G}.latest.structures.map((s, i) => ({ id: ${G}.match.map.structures[i].id, status: s.status })).filter((s) => /core/.test(s.id))`);
      const inputs = await ev<{ pointers: number; keys: number }>(`({ pointers: window.__cyber.pointers.length, keys: window.__smokeKeys })`);
      out.minutes = Number(((Date.now() - t0) / 60000).toFixed(1));
      out.matchSeconds = Number((fin.tick / 30).toFixed(0));
      out.winner = winner;
      out.team = fin.team;
      out.cores = core;
      out.inputs = inputs;
      out.shots = marks;
      out.samples = samples;
      out.stats = round(d.stats);
      out.lastHits = fin.lastHits;
      check("b: the match ran to a destroyed Core", winner !== null && core.some((c) => c.status === "destroyed"), `winner ${winner}, own team ${fin.team}, ${JSON.stringify(core)}, ${out.matchSeconds} s of match`);
      check("b: no hand input during the match", inputs.pointers === 0 && inputs.keys === 0, JSON.stringify(inputs));
      const st = d.stats ?? {};
      const acked = (st.onTime ?? 0) + (st.missed ?? 0);
      check("b: the script's commands reached the window they were decided for", acked > 200 && (st.onTime ?? 0) >= acked * 0.97, `${st.onTime} of ${acked} (late answers ${st.lateAnswers}, dropped ${st.dropped})`);
      await ev(`document.querySelector(".end-back, .hud-end button")?.click()`);
      await sleep(500);
      await leaveMatch();
    };

    // ---- c: an endless loop -------------------------------------------------------------------------------------------
    const partC = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.c = out;
      await pageLoad();
      await writeInEditor("endless", "full", ENDLESS);
      await clickOn(".script-save-use");
      await tab.waitFor(`${S}.library.selected && ${S}.library.selected.id === "own:endless"`, "the saved package");
      await createRoom("1v1", "backstreet", "full");
      await startMatch();
      await tab.waitFor(`${S}.current.debug().state === "running"`, "the script to run", 20000);
      await sleep(1500);
      out.running = await shot("66-endless-before.png");
      await tab.waitFor(`${S}.current.debug().state === "halted"`, "the halt", 20000);
      await sleep(400);
      const message = await ev<string>(`document.querySelector(".hud-toast.show")?.textContent ?? ""`);
      check("c: the halt speaks above the Programs", /Script halted:.*line 8/.test(message), message);
      await clickOn(".hud-script-chip");
      const d = await sdbg();
      out.halted = await shot("67-endless-halted-with-reason.png");
      out.panel = d.panel;
      out.reason = d.reason;
      out.place = d.place;
      check("c: the endless loop was halted with a reason in plain words", d.state === "halted" && /used more than 2000000 instructions in one command window/.test(d.reason ?? "") && d.place?.line === 8, `${d.reason} ${JSON.stringify(d.place)}`);
      check("c: the panel shows the reason, the line and what the script printed", /halted/.test(d.panel ?? "") && /line 8/.test(d.panel ?? "") && /entering a loop/.test(d.panel ?? ""), (d.panel ?? "").replace(/\s+/g, " ").slice(0, 300));
      // The hand steers on.
      await clickOn(".hud-script-chip");
      const before = await self();
      const mid = await laneMiddle();
      for (let i = 0; i < 5; i++) {
        await walkTo(mid.x, mid.y);
        await sleep(900);
      }
      const after = await self();
      out.handMoved = Number(Math.hypot(after.x - before.x, after.y - before.y).toFixed(1));
      out.afterHand = await shot("68-endless-hand-steers-on.png");
      check("c: the hand steers on after the halt", Number(out.handMoved) > 8, `${out.handMoved} m`);
      await tab.waitFor(`!document.querySelector(".hud-toast.show")?.textContent?.includes("Script halted:")`, "the halt message to fade", 5500);
      await pressX();
      await sleep(300);
      check("c: X on a halted script changes nothing and breaks nothing", (await sdbg()).state === "halted");
      check("c: the halt reason is shown once", await ev<boolean>(`!document.querySelector(".hud-toast.show")?.textContent?.includes("Script halted:")`));
      await leaveMatch();
    };

    // ---- d: a package above the room's level ----------------------------------------------------------------------------
    const partD = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.d = out;
      await pageLoad();
      await useScript("example:bot-needle");
      await createRoom("1v1", "backstreet", "noMovement");
      await openScripts();
      await tab.waitFor(`document.querySelector(".script-refusal") !== null`, "the refusal in the room");
      const refusal = await ev<string>(`document.querySelector(".script-refusal").innerText`);
      out.refusal = refusal;
      await clickOn(".script-refusal");
      out.room = await shot("69-room-package-refused.png");
      check("d: the room says why the package will not run", /"bot-needle" asks for the level "Fully scripted"/.test(refusal) && /only up to "No movement"/.test(refusal), refusal);
      check("d: the room shows no claim for a package it does not permit", await ev<boolean>(`document.querySelector(".seat-script") === null && window.__cyber.room.seats.every((s) => !s.human || !s.human.script)`));
      await startMatch();
      const d = await sdbg();
      out.match = await shot("76-match-package-refused.png");
      out.panel = d.panel;
      check("d: the match keeps the script chip hidden for a refused package", d.state === "refused" && !d.panel && /asks for the level "Fully scripted"/.test(d.reason ?? ""), d.reason ?? "");
      check("d: no script command was sent", (d.stats?.commands ?? 0) === 0 && (d.stats?.windows ?? 0) === 0);
      await leaveMatch();
      // The same package in a room that permits it is announced.
      await pageLoad();
      await createRoom("1v1", "backstreet", "full");
      await tab.waitFor(`document.querySelector(".seat-script") !== null`, "the claim in a room that permits it");
      await ev(`window.__cyber.net.send({ t: "leave" })`);
      await sleep(300);
    };

    // ---- e: ten lines written in the editor ---------------------------------------------------------------------------------
    const partE = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.e = out;
      await pageLoad();
      await writeInEditor("ten-lines", "full", TEN_LINES_BROKEN);
      await clickOn(".script-check");
      await tab.waitFor(`document.querySelector(".script-status").dataset.kind === "bad" && /line/.test(document.querySelector(".script-status").textContent)`, "the error of the check", 30000);
      const error = await ev<{ status: string; marked: string | null }>(`({ status: document.querySelector(".script-status").textContent, marked: document.querySelector(".script-line-no.error")?.textContent ?? null })`);
      out.error = error;
      out.editorError = await shot("77-editor-error-with-line.png");
      check("e: a mistake is reported with its line when the package is loaded", /main\.lua, line 7/.test(error.status) && error.marked === "7", JSON.stringify(error));
      await typeInto(".script-editor-text", TEN_LINES);
      await clickOn(".script-check");
      await tab.waitFor(`document.querySelector(".script-status").dataset.kind === "ok"`, "the check to pass", 30000);
      out.checked = await ev<string>(`document.querySelector(".script-status").textContent`);
      await clickOn(".script-save-use");
      await tab.waitFor(`${S}.library.selected && ${S}.library.selected.id === "own:ten-lines"`, "the saved package");
      out.editor = await shot("78-editor-ten-lines-saved.png");
      const hash = await ev<string>(`${S}.library.claim().hash`);
      out.hash = hash;
      check("e: the saved package shows manifest, level and hash", await ev<boolean>(`(() => { const t = document.querySelector(".script-chosen").innerText; return t.includes("ten-lines") && t.includes("Fully scripted") && t.includes(${JSON.stringify(hash)}); })()`));
      // The browser keeps it: a fresh page load still has the package and the choice.
      await pageLoad();
      await tab.waitFor(`${S}.library !== null`, "the library after a reload", 30000);
      const kept = await ev<{ id: string | null; lines: number; hash: string | null }>(`(() => { const p = ${S}.library.selected; return { id: p ? p.id : null, lines: p ? p.files["main.lua"].trim().split("\\n").length : 0, hash: ${S}.library.claim()?.hash ?? null }; })()`);
      out.afterReload = kept;
      check("e: the package and the choice survive a reload", kept.id === "own:ten-lines" && kept.hash === hash && kept.lines === 10, JSON.stringify(kept));
      await createRoom("1v1", "backstreet", "full");
      await startMatch();
      await tab.waitFor(`${S}.current.debug().state === "running"`, "the script to run", 20000);
      const before = await self();
      await sleep(9000);
      const after = await self();
      const d = await sdbg();
      out.walked = Number(Math.hypot(after.x - before.x, after.y - before.y).toFixed(1));
      out.match = await shot("79-ten-lines-running.png");
      out.panel = d.panel;
      out.stats = round(d.stats);
      check("e: the ten lines run: the Operative walks to the middle of the lane and the script's line shows", Number(out.walked) > 15 && d.log.some((l) => l.startsWith("ten lines: off to the middle of")) && d.selection?.hash === hash, `${out.walked} m, log ${JSON.stringify(d.log)}`);
      await leaveMatch();
    };

    // ---- v: the video ---------------------------------------------------------------------------------------------------------
    const recordVideo = async (name: string, ms: number, script: (elapsed: () => number) => Promise<void>): Promise<Record<string, unknown>> => {
      const frames: { data: string; t: number }[] = [];
      let recording = true;
      tab.on((method, params) => {
        if (!recording || method !== "Page.screencastFrame") return;
        frames.push({ data: params.data as string, t: (params.metadata as { timestamp: number }).timestamp });
        void tab.send("Page.screencastFrameAck", { sessionId: params.sessionId });
      });
      await tab.send("Page.startScreencast", { format: "jpeg", quality: 88, maxWidth: WIDTH, maxHeight: HEIGHT, everyNthFrame: 1 });
      const t0 = Date.now();
      await script(() => Date.now() - t0);
      while (Date.now() - t0 < ms) await sleep(100);
      await tab.send("Page.stopScreencast");
      recording = false;
      const dir = join(tmp, `video-${name}`);
      mkdirSync(dir, { recursive: true });
      const list: string[] = [];
      frames.forEach((f, i) => {
        const file = join(dir, `f${String(i).padStart(5, "0")}.jpg`);
        writeFileSync(file, Buffer.from(f.data, "base64"));
        const next = frames[i + 1];
        list.push(`file '${file}'`, `duration ${next ? Math.max(0.001, next.t - f.t).toFixed(4) : "0.0333"}`);
      });
      if (frames.length > 0) list.push(`file '${join(dir, `f${String(frames.length - 1).padStart(5, "0")}.jpg`)}'`);
      writeFileSync(join(dir, "list.txt"), list.join("\n") + "\n");
      const file = join(SHOTS, name);
      const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", join(dir, "list.txt"), "-vf", "fps=30,format=yuv420p", "-c:v", "libx264", "-preset", "medium", "-crf", "20", "-movflags", "+faststart", file], { encoding: "utf8" });
      const seconds = frames.length > 1 ? frames[frames.length - 1].t - frames[0].t : 0;
      const info = { file: `shots/${name}`, frames: frames.length, seconds: Number(seconds.toFixed(1)), capturedFps: Number((frames.length / Math.max(0.001, seconds)).toFixed(1)), ffmpeg: ff.status === 0 ? "ok" : (ff.stderr || String(ff.error)).slice(0, 300) };
      check(`v: ffmpeg wrote ${name}`, ff.status === 0 && existsSync(file), JSON.stringify(info));
      return info;
    };

    /** A 1v1 with the bot script, played until it fights in the lane; shared by the video and the measurements. */
    const botInLane = async (): Promise<void> => {
      await pageLoad();
      await useScript(`example:${BOT}`);
      await createRoom("1v1", "backstreet", "full");
      await startMatch();
      await tab.waitFor(`${S}.current.debug().state === "running"`, "the script to run", 20000);
      // Until the waves have met and the bot stands at them.
      const t0 = Date.now();
      while (Date.now() - t0 < 150000) {
        const s = await self();
        if (s.alive && s.drones.filter((e) => e.team !== s.team && Math.hypot(e.x - s.x, e.y - s.y) < 12).length >= 2) break;
        await sleep(1000);
      }
    };

    const partV = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.v = out;
      await botInLane();
      const mid = await laneMiddle();
      let pausedSeen = false;
      let handMoved = 0;
      out.video = await recordVideo("80-script-plays-x-pauses-hand-takes-over.mp4", 21000, async (elapsed) => {
        // 0 to 8 s: the script plays. 8 s: X. 9 to 20 s: the hand walks back towards its base and out again.
        while (elapsed() < 8000) await sleep(100);
        await pressX();
        await sleep(600);
        pausedSeen = (await sdbg()).paused;
        const a = await self();
        let prev = a;
        const targets = [0.45, 0.2, 0.2, 0.5, 0.8, 0.8];
        for (const f of targets) {
          await walkTo(mid.ax + (mid.x - mid.ax) * 2 * f, mid.ay + (mid.y - mid.ay) * 2 * f);
          await sleep(1700);
          const s = await self();
          handMoved += Math.hypot(s.x - prev.x, s.y - prev.y);
          prev = s;
        }
      });
      const d = await sdbg();
      out.paused = pausedSeen;
      out.handMoved = Number(handMoved.toFixed(1));
      out.stats = round(d.stats);
      check("v: in the video the script plays, X pauses it and the hand walks", pausedSeen && handMoved > 10 && (d.stats?.commands ?? 0) > 20, `${handMoved.toFixed(1)} m by hand, ${d.stats?.commands} script commands before the pause`);
      await pressX();
      await leaveMatch();
    };

    // ---- m: what the script costs ---------------------------------------------------------------------------------------------
    const partM = async (): Promise<void> => {
      const out: Record<string, unknown> = {};
      report.m = out;
      await botInLane();
      // The same scene, the same camera, in turns: the script running and paused (not run at all; the Operative
      // stands, the fight around it goes on). Three rounds of ten seconds each.
      const running: { fps: number; jsMsPerFrame: number }[] = [];
      const paused: { fps: number; jsMsPerFrame: number }[] = [];
      for (let i = 0; i < 3; i++) {
        running.push(await measure(10));
        await pressX();
        await sleep(300);
        paused.push(await measure(10));
        await pressX();
        await sleep(300);
      }
      const avg = (list: { fps: number; jsMsPerFrame: number }[], k: "fps" | "jsMsPerFrame"): number => Number((list.reduce((a, b) => a + b[k], 0) / list.length).toFixed(2));
      const d = await sdbg();
      // How far the server pulled the predicted Operative while the script steered it (the hand's spam clicks give 0.1 to 0.2 m).
      out.prediction = await ev(`(() => { const c = ${G}.debug().corrections; return { corrections: c.corrections, largestMetres: Number(c.largest.toFixed(2)) }; })()`);
      // And with no script at all: its worker ended, no view handed over any more. Same scene, two rounds.
      await ev(`(() => { const s = ${S}.current; s.runtime.dispose(); s.runtime = null; })()`);
      const without: { fps: number; jsMsPerFrame: number }[] = [await measure(10), await measure(10)];
      out.frameRate = {
        running: { fps: avg(running, "fps"), jsMsPerFrame: avg(running, "jsMsPerFrame"), rounds: running },
        paused: { fps: avg(paused, "fps"), jsMsPerFrame: avg(paused, "jsMsPerFrame"), rounds: paused },
        noScript: { fps: avg(without, "fps"), jsMsPerFrame: avg(without, "jsMsPerFrame"), rounds: without },
      };
      out.stats = round(d.stats);
      // What the script adds to the download: the files the page fetched for it.
      const resources = await ev<{ name: string; transfer: number; decoded: number }[]>(
        `performance.getEntriesByType("resource").filter((r) => /hostApi|worker-|glue-|browser-external/.test(r.name)).map((r) => ({ name: r.name.split("/").pop(), transfer: r.transferSize, decoded: r.decodedBodySize }))`,
      );
      const onDisk = (pattern: RegExp): { file: string; bytes: number }[] => {
        const dir = join(DIST, "assets");
        return readdirSync(dir)
          .filter((f) => pattern.test(f))
          .map((f) => ({ file: f, bytes: statSync(join(dir, f)).size }));
      };
      out.download = { fetched: resources, files: onDisk(/^(hostApi|worker|glue|index)-.*\.(js|wasm|css)$/) };
      console.log(`  m: ${JSON.stringify(out.frameRate)} ${JSON.stringify(out.stats)}`);
      check("m: the page fetched the script host and its worker from the build", resources.some((r) => /^hostApi-/.test(r.name)) && resources.some((r) => /^worker-/.test(r.name)), JSON.stringify(resources));
      await leaveMatch();
    };

    const parts: Record<string, () => Promise<void>> = { a: partA, b: partB, c: partC, d: partD, e: partE, v: partV, m: partM };
    for (const p of PARTS) {
      const run = parts[p];
      if (!run) continue;
      console.log(`--- pass ${p}`);
      try {
        await run();
      } catch (err) {
        check(`${p}: the pass ran through`, false, err instanceof Error ? err.message : String(err));
        try {
          await shot(`error-pass-${p}.png`);
        } catch {
          // the page is gone
        }
      }
    }

    // Nothing may have been fetched from anywhere but the match server.
    const foreign = requests.filter((u) => !u.startsWith(origin) && !u.startsWith(`ws://127.0.0.1:${port}`) && !u.startsWith("data:") && !u.startsWith("blob:") && u !== "about:blank");
    report.requests = { total: requests.length, foreign, workers: workers.length, wasm: requests.filter((u) => u.endsWith(".wasm")).length };
    check("the script workers are modules of the build", workers.length > 0 && workers.every((u) => u.startsWith(`${origin}/assets/worker-`)), workers.slice(0, 3).join(", "));
    check("every request of the page went to the match server", foreign.length === 0, foreign.slice(0, 5).join(", "));
    check("the script host's WebAssembly file came from the match server", requests.some((u) => u.startsWith(origin) && /glue-.*\.wasm$/.test(u)));
    report.consoleErrors = consoleErrors;
    check("no console errors", consoleErrors.length === 0, consoleErrors.slice(0, 3).join(" | "));
    tab.close();
  } catch (err) {
    failures.push(`the run broke off: ${err instanceof Error ? (err.stack ?? err.message) : String(err)}`);
  } finally {
    stop();
    await server.close();
    try {
      rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
    } catch {
      // a file of the browser's profile is still held; the next run uses another folder
    }
  }
  report.failures = failures;
  report.serverLog = serverLog.slice(-40);
  const name = PARTS.length === 1 && PARTS[0] === "b" ? "smoke-report-scripts-match.json" : PARTS.includes("b") && PARTS.length > 1 ? "smoke-report-scripts.json" : PARTS.join("") === "acdevm" ? "smoke-report-scripts.json" : `smoke-report-scripts-${PARTS.join("")}.json`;
  writeFileSync(join(SHOTS, name), JSON.stringify(report, null, 2) + "\n");
  if (failures.length > 0) {
    console.log(`SCRIPT SMOKE FAILED: ${failures.join("; ")}`);
    return 1;
  }
  console.log("script smoke passed");
  return 0;
}

if (process.argv[1] && fileURLToPath(import.meta.url) === process.argv[1]) process.exitCode = await scriptsSmoke();
