// npm run smoke: automated smoke test of the browser client without any visible window.
//
// Builds the client, starts a match server on 127.0.0.1 that also serves the build, drives headless Chromium over
// the DevTools protocol: lobby, create a room, start a match, real mouse and key input (right-click move, minimap,
// Tab, P, A + left click), checks that the own Operative moved and that the console stayed clean, writes
// screenshots to packages/client/shots/ and a report with the measurements. Everything it starts, it stops.
//
//   SMOKE_GPU=1     render with the GPU (ANGLE/Vulkan) instead of SwiftShader (CPU)
//   SMOKE_MODE, SMOKE_MAP   default 4v4 on district
//   SMOKE_TAG       prefix for screenshots and the report (comparison runs)
//   SMOKE_SHOTS     directory for screenshots, videos and the report (default packages/client/shots)
//   SMOKE_DIST, SMOKE_BUILD=0   build into another directory / serve an earlier build without building
//   SMOKE_ONLY=assets   only the figure picker, the figures, sound and loading (no shop, no Programs)
//   SMOKE_ONLY=scripts  the script passes of scripts/smoke-scripts.ts (SMOKE_SCRIPT_PARTS picks them)
//   SMOKE_FIGURE    the Operative the smoke player picks (default hush)
//   SMOKE_VIDEO=0   no fight video (default: recorded with Chromium, written with ffmpeg)
//   SMOKE_MISSING=1 asks for a figure, an effect and the match music that do not exist: the match must start anyway
//   CHROME          path of the Chromium binary
import type { ChildProcess } from "node:child_process";
import { spawn, spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { WebSocket } from "ws";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { getEntity } from "@cyberlane/sim";
import { minimapUnderLock } from "./smokeMinimapLock.ts";
import { checkFirstWave, checkLoading, LOADING_PROBE, reconnectDuringStart } from "./smokeLoading.ts";
import { worldPhase } from "./smokeWorld.ts";
import { fastObjectiveBalance, objectivesPhase, Stage } from "./smokeObjectives.ts";
import type { Target } from "./smokeTargets.ts";
import { keepAlive, removeTarget, stageMeeting, stageQueueTarget, stageTarget, stageUplink } from "./smokeTargets.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
/** SMOKE_SHOTS=dir: screenshots, videos and the report go there instead of packages/client/shots (repeated runs). */
const shotsDir = process.env.SMOKE_SHOTS ?? join(clientDir, "shots");
const GPU = process.env.SMOKE_GPU === "1";
const MODE = process.env.SMOKE_MODE ?? "4v4";
const MAP = process.env.SMOKE_MAP ?? "district";
/** SMOKE_END=1: only play until the match ends (use with SMOKE_SPEED, e.g. 1v1 on backstreet at 30x). */
const END_ONLY = process.env.SMOKE_END === "1";
const SPEED = Number(process.env.SMOKE_SPEED ?? 1);
/** SMOKE_MODELS=1: the same run with the world switched on explicitly (screenshots prefixed "models-"); SMOKE_WORLD=0: the graybox. */
const MODELS = process.env.SMOKE_MODELS === "1";
/** SMOKE_ONLY=assets: lobby with the figure picker, match start, figures, sound, loading, close-ups, fight video. */
const ASSETS_ONLY = process.env.SMOKE_ONLY === "assets";
/**
 * SMOKE_ONLY=world: the world phase (scripts/smokeWorld.ts): kit map, structures in their states, Drones, camps,
 * the base, before/after against the graybox, light, see-through, loading and the benchmark. Runs on a fast balance
 * (SMOKE_FAST=0 keeps the real one): structures with a fifth of their Integrity, the Gate back after 40 s.
 */
const WORLD_ONLY = process.env.SMOKE_ONLY === "world";
/**
 * SMOKE_ONLY=objectives: the objectives phase (scripts/smokeObjectives.ts): pickups, buffs, Sensors, the Relay, the
 * Wrecker and its mech on a fast test balance, with staged pickups through the server's test hook.
 */
const OBJECTIVES_ONLY = process.env.SMOKE_ONLY === "objectives";
const FIGURE = process.env.SMOKE_FIGURE ?? "hush";
const VIDEO = process.env.SMOKE_VIDEO !== "0";
/** SMOKE_MISSING=1: one figure (the picked one), one effect and the match music are asked for under a wrong name. */
const MISSING = process.env.SMOKE_MISSING === "1";
const ALL_FIGURES = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"];
/** SMOKE_TAG=name: screenshots prefixed "name-" and the report written as smoke-report-name.json (comparison runs). */
const TAG = process.env.SMOKE_TAG ?? "";
/** SMOKE_DIST=dir: build into (and serve from) another directory; SMOKE_BUILD=0 serves it without building again. */
const DIST = process.env.SMOKE_DIST ?? join(clientDir, "dist");
// The screenshots and match checks use absolute DevTools coordinates.
const INPUT_QUERY = "capture=0";
const WIDTH = 1600;
const HEIGHT = 900;

/** SMOKE_BROWSER=firefox: headless Firefox over WebDriver BiDi instead of Chromium over the DevTools protocol. */
const FIREFOX = process.env.SMOKE_BROWSER === "firefox";

function findChrome(): string {
  const candidates = [process.env.CHROME, "/run/current-system/sw/bin/chromium", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/google-chrome"];
  for (const c of candidates) if (c && existsSync(c)) return c;
  throw new Error("no Chromium found; set CHROME");
}

function findFirefox(): string {
  const candidates = [process.env.FIREFOX, "/run/current-system/sw/bin/firefox", "/usr/bin/firefox", "/usr/bin/firefox-esr"];
  for (const c of candidates) if (c && existsSync(c)) return c;
  throw new Error("no Firefox found; set FIREFOX (an installed Firefox 129 or newer, it speaks WebDriver BiDi)");
}

const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

// If this script is interrupted (Ctrl+C, a timeout), Chromium's process group goes down with it.
let chromePid: number | undefined;
let tmpDir: string | undefined;
for (const sig of ["SIGINT", "SIGTERM"] as const) {
  process.on(sig, () => {
    if (chromePid) {
      try {
        process.kill(-chromePid, "SIGKILL");
      } catch {
        // already gone
      }
    }
    if (tmpDir) rmSync(tmpDir, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
    process.exit(130);
  });
}

/** Minimal DevTools protocol client over one WebSocket, with flat sessions. */
class Cdp {
  private readonly ws: WebSocket;
  private id = 0;
  private readonly pending = new Map<number, { resolve: (v: unknown) => void; reject: (e: Error) => void }>();
  private readonly listeners: ((method: string, params: Record<string, unknown>, sessionId?: string) => void)[] = [];

  private constructor(ws: WebSocket) {
    this.ws = ws;
    ws.once("close", () => {
      for (const request of this.pending.values()) request.reject(new Error("Chromium disconnected"));
      this.pending.clear();
    });
    ws.on("message", (data) => {
      const msg = JSON.parse(String(data)) as { id?: number; result?: unknown; error?: { message: string }; method?: string; params?: Record<string, unknown>; sessionId?: string };
      if (msg.id !== undefined) {
        const p = this.pending.get(msg.id);
        if (!p) return;
        this.pending.delete(msg.id);
        if (msg.error) p.reject(new Error(msg.error.message));
        else p.resolve(msg.result);
      } else if (msg.method) {
        for (const l of this.listeners) l(msg.method, msg.params ?? {}, msg.sessionId);
      }
    });
  }

  static async connect(url: string): Promise<Cdp> {
    const ws = new WebSocket(url, { perMessageDeflate: false, maxPayload: 256 * 1024 * 1024 });
    await new Promise<void>((resolve, reject) => {
      ws.once("open", () => resolve());
      ws.once("error", reject);
    });
    return new Cdp(ws);
  }

  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}, sessionId?: string): Promise<T> {
    if (this.ws.readyState !== WebSocket.OPEN) return Promise.reject(new Error("Chromium disconnected"));
    const id = ++this.id;
    const msg: Record<string, unknown> = { id, method, params };
    if (sessionId) msg.sessionId = sessionId;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      this.ws.send(JSON.stringify(msg));
    });
  }

  on(fn: (method: string, params: Record<string, unknown>, sessionId?: string) => void): void {
    this.listeners.push(fn);
  }

  close(): void {
    this.ws.close();
  }
}

class Page {
  readonly cdp: Cdp;
  readonly session: string;
  readonly consoleErrors: string[] = [];
  readonly consoleWarnings: string[] = [];
  private loaded = false;

  constructor(cdp: Cdp, session: string) {
    this.cdp = cdp;
    this.session = session;
    cdp.on((method, params, sid) => {
      if (sid !== session) return;
      if (method === "Runtime.consoleAPICalled") {
        const args = (params.args as { value?: unknown; description?: string }[]).map((a) => a.value ?? a.description ?? "").join(" ");
        if (params.type === "error" || params.type === "assert") this.consoleErrors.push(args);
        else if (params.type === "warning") this.consoleWarnings.push(args);
      } else if (method === "Runtime.exceptionThrown") {
        const d = params.exceptionDetails as { text: string; exception?: { description?: string } };
        this.consoleErrors.push(`${d.text} ${d.exception?.description ?? ""}`);
      } else if (method === "Log.entryAdded") {
        const e = params.entry as { level: string; text: string; url?: string };
        if (e.level === "error") this.consoleErrors.push(`[log] ${e.text} ${e.url ?? ""}`);
      } else if (method === "Page.loadEventFired") {
        this.loaded = true;
      }
    });
  }

  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}): Promise<T> {
    return this.cdp.send<T>(method, params, this.session);
  }

  async navigate(url: string): Promise<void> {
    this.loaded = false;
    await this.send("Page.navigate", { url });
    const deadline = Date.now() + 30000;
    while (!this.loaded) {
      if (Date.now() > deadline) throw new Error("page did not load");
      await sleep(50);
    }
  }

  async eval<T>(expression: string): Promise<T> {
    const r = await this.send<{ result: { value?: T }; exceptionDetails?: { text: string; exception?: { description?: string } } }>("Runtime.evaluate", {
      expression,
      returnByValue: true,
      awaitPromise: true,
    });
    if (r.exceptionDetails) throw new Error(`evaluate failed: ${r.exceptionDetails.exception?.description ?? r.exceptionDetails.text}`);
    return r.result.value as T;
  }

  async waitFor(expression: string, ms: number, what: string): Promise<void> {
    const deadline = Date.now() + ms;
    for (;;) {
      if (await this.eval<boolean>(`!!(${expression})`)) return;
      if (Date.now() > deadline) throw new Error(`timed out waiting for ${what}`);
      await sleep(100);
    }
  }

  async shot(name: string): Promise<string> {
    const r = await this.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
    const file = join(shotsDir, (MODELS ? "models-" : "") + (TAG ? `${TAG}-` : "") + name);
    writeFileSync(file, Buffer.from(r.data, "base64"));
    return relative(clientDir, file);
  }

  async mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
    await this.send("Input.dispatchMouseEvent", { type, x, y, button, buttons: button === "left" ? 1 : button === "right" ? 2 : 0, clickCount: type === "mouseMoved" ? 0 : 1 });
  }

  async click(x: number, y: number, button: "left" | "right"): Promise<void> {
    await this.mouse("mouseMoved", x, y);
    await this.mouse("mousePressed", x, y, button);
    await this.mouse("mouseReleased", x, y, button);
  }

  async key(code: string, key: string, keyCode: number, type: "keyDown" | "keyUp" | "press" = "press"): Promise<void> {
    const ev = { code, key, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
    if (type === "press" || type === "keyDown") await this.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev });
    if (type === "press" || type === "keyUp") await this.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
  }
}

/** What the run needs of a page, the same for Chromium (DevTools protocol) and Firefox (WebDriver BiDi). */
interface BrowserPage {
  readonly consoleErrors: string[];
  readonly consoleWarnings: string[];
  navigate(url: string): Promise<void>;
  eval<T>(expression: string): Promise<T>;
  waitFor(expression: string, ms: number, what: string): Promise<void>;
  shot(name: string): Promise<string>;
  mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button?: "left" | "right" | "none"): Promise<void>;
  click(x: number, y: number, button: "left" | "right"): Promise<void>;
  key(code: string, key: string, keyCode: number, type?: "keyDown" | "keyUp" | "press"): Promise<void>;
}

/** Minimal WebDriver BiDi client over one WebSocket (Firefox's remote agent). */
class Bidi {
  private readonly ws: WebSocket;
  private id = 0;
  private readonly pending = new Map<number, { resolve: (v: unknown) => void; reject: (e: Error) => void }>();
  private readonly listeners: ((method: string, params: Record<string, unknown>) => void)[] = [];

  private constructor(ws: WebSocket) {
    this.ws = ws;
    ws.on("message", (data) => {
      const msg = JSON.parse(String(data)) as { id?: number; type?: string; result?: unknown; error?: string; message?: string; method?: string; params?: Record<string, unknown> };
      if (msg.id !== undefined) {
        const p = this.pending.get(msg.id);
        if (!p) return;
        this.pending.delete(msg.id);
        if (msg.type === "error") p.reject(new Error(`${msg.error}: ${msg.message}`));
        else p.resolve(msg.result);
      } else if (msg.method) {
        for (const l of this.listeners) l(msg.method, msg.params ?? {});
      }
    });
  }

  static async connect(url: string): Promise<Bidi> {
    const ws = new WebSocket(url, { perMessageDeflate: false, maxPayload: 256 * 1024 * 1024 });
    await new Promise<void>((resolve, reject) => {
      ws.once("open", () => resolve());
      ws.once("error", reject);
    });
    return new Bidi(ws);
  }

  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}): Promise<T> {
    const id = ++this.id;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      this.ws.send(JSON.stringify({ id, method, params }));
    });
  }

  on(fn: (method: string, params: Record<string, unknown>) => void): void {
    this.listeners.push(fn);
  }

  close(): void {
    this.ws.close();
  }
}

/** Special keys as WebDriver names them (the rest are their characters). */
const WEBDRIVER_KEYS: Record<string, string> = { Tab: "", Escape: "", Shift: "", Space: " " };

class BidiPage implements BrowserPage {
  readonly consoleErrors: string[] = [];
  readonly consoleWarnings: string[] = [];
  private readonly bidi: Bidi;
  private readonly context: string;
  private buttons = 0;

  constructor(bidi: Bidi, context: string) {
    this.bidi = bidi;
    this.context = context;
    bidi.on((method, params) => {
      if (method !== "log.entryAdded") return;
      const text = String(params.text ?? "");
      if (params.level === "error") this.consoleErrors.push(params.type === "javascript" ? `[js] ${text}` : text);
      else if (params.level === "warn") this.consoleWarnings.push(text);
    });
  }

  async navigate(url: string): Promise<void> {
    await this.bidi.send("browsingContext.navigate", { context: this.context, url, wait: "complete" });
  }

  async eval<T>(expression: string): Promise<T> {
    // The value travels as JSON text, as the DevTools protocol's returnByValue would hand it over.
    const r = await this.bidi.send<{ type: string; result?: { type: string; value?: string }; exceptionDetails?: { text: string } }>("script.evaluate", {
      expression: `(async () => { const v = await (${expression}); return v === undefined ? undefined : JSON.stringify(v); })()`,
      target: { context: this.context },
      awaitPromise: true,
      resultOwnership: "none",
    });
    if (r.type === "exception") throw new Error(`evaluate failed: ${r.exceptionDetails?.text ?? "exception"}`);
    const v = r.result;
    return (v && v.type === "string" && typeof v.value === "string" ? JSON.parse(v.value) : undefined) as T;
  }

  async waitFor(expression: string, ms: number, what: string): Promise<void> {
    const deadline = Date.now() + ms;
    for (;;) {
      if (await this.eval<boolean>(`!!(${expression})`)) return;
      if (Date.now() > deadline) throw new Error(`timed out waiting for ${what}`);
      await sleep(100);
    }
  }

  async shot(name: string): Promise<string> {
    const r = await this.bidi.send<{ data: string }>("browsingContext.captureScreenshot", { context: this.context });
    const file = join(shotsDir, (MODELS ? "models-" : "") + (TAG ? `${TAG}-` : "") + name);
    writeFileSync(file, Buffer.from(r.data, "base64"));
    return relative(clientDir, file);
  }

  private async pointer(actions: Record<string, unknown>[]): Promise<void> {
    await this.bidi.send("input.performActions", { context: this.context, actions: [{ type: "pointer", id: "mouse", parameters: { pointerType: "mouse" }, actions }] });
  }

  async mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
    const b = button === "right" ? 2 : 0;
    const move = { type: "pointerMove", x: Math.round(x), y: Math.round(y), origin: "viewport" };
    if (type === "mouseMoved") await this.pointer([move]);
    else if (type === "mousePressed") {
      this.buttons |= 1 << b;
      await this.pointer([move, { type: "pointerDown", button: b }]);
    } else {
      this.buttons &= ~(1 << b);
      await this.pointer([move, { type: "pointerUp", button: b }]);
    }
  }

  async click(x: number, y: number, button: "left" | "right"): Promise<void> {
    const b = button === "right" ? 2 : 0;
    await this.pointer([{ type: "pointerMove", x: Math.round(x), y: Math.round(y), origin: "viewport" }, { type: "pointerDown", button: b }, { type: "pointerUp", button: b }]);
  }

  async key(code: string, key: string, _keyCode: number, type: "keyDown" | "keyUp" | "press" = "press"): Promise<void> {
    const value = WEBDRIVER_KEYS[key] ?? WEBDRIVER_KEYS[code] ?? key;
    const actions: Record<string, unknown>[] = [];
    if (type === "press" || type === "keyDown") actions.push({ type: "keyDown", value });
    if (type === "press" || type === "keyUp") actions.push({ type: "keyUp", value });
    await this.bidi.send("input.performActions", { context: this.context, actions: [{ type: "key", id: "keyboard", actions }] });
  }
}

interface ProgramDebug {
  slots: (string | null)[];
  programs: { id: string; charges: number; maxCharges: number }[];
  aiming: number;
  lastAim: { reason: string | null; shapes: string[]; cmd: unknown } | null;
  shop: { open: boolean; draft: unknown; stats: { quotes: number; commits: number; purchases: number } };
  attack: { fired: number; confirmed: number; takenBack: number };
  cast?: { predicted: number; confirmed: number; takenBack: number; corrected: number; resumed: number };
  queued?: string | null;
  stages: Record<string, { stage: number; of: number; left: number }>;
  holograms: number;
  fogSources: number;
  recap: unknown;
  buildPrice: number;
  credits: number;
  canShop: boolean;
  selfEffects: string[];
  programHits: { program: string; amount: number; tick: number }[];
  build: string[];
  uplink: { id: string; bar: { key: string; charges: string; className: string; sweep: string; lock: string } | null; charges: number; maxCharges: number; fill: number } | null;
  ownChannel: "channel" | "uplink" | null;
  casting: { kind: string; program: string } | null;
  inBase: boolean;
}

interface DebugInfo {
  predicted: { x: number; y: number };
  server: { x: number; y: number; alive: boolean } | null;
  tick: number;
  team: string;
  credits: number;
  corrections: { corrections: number; largest: number; total: number };
  entities: { id: number; kind: string; subtype: string; team: string; x: number; y: number; sx: number; sy: number; onScreen: boolean }[];
}

async function run(): Promise<number> {
  // SMOKE_ONLY=scripts: the script passes (scripts/smoke-scripts.ts): scripts loaded into the client and playing.
  if (process.env.SMOKE_ONLY === "scripts") return (await import("./smoke-scripts.ts")).scriptsSmoke();
  mkdirSync(shotsDir, { recursive: true });
  const tmp = mkdtempSync(join(tmpdir(), "shop-smoke-"));
  tmpDir = tmp;
  const serverLog: string[] = [];
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  let cdp: Cdp | null = null;
  let bidiClient: Bidi | null = null;
  const report: Record<string, unknown> = { gpu: GPU ? "ANGLE/Vulkan" : "SwiftShader (CPU)", mode: MODE, map: MAP, viewport: `${WIDTH}x${HEIGHT}` };
  const failures: string[] = [];
  try {
    if (process.env.SMOKE_BUILD !== "0") {
      console.log("building the client ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    let contentDir: string | undefined;
    if (WORLD_ONLY && process.env.SMOKE_FAST !== "0") {
      // A copy of content/ with smaller structure numbers, so that a Gate falls and recharges within the run.
      contentDir = join(tmp, "content");
      cpSync(join(clientDir, "..", "..", "content"), contentDir, { recursive: true });
      const balancePath = join(contentDir, "balance.json");
      const bal = JSON.parse(readFileSync(balancePath, "utf8")) as { structures: Record<string, { integrity?: number; downSeconds?: number }> };
      bal.structures.outer.integrity = 500;
      bal.structures.middle.integrity = 600;
      bal.structures.gate.integrity = 700;
      bal.structures.gate.downSeconds = 40;
      bal.structures.core.integrity = 20000;
      writeFileSync(balancePath, JSON.stringify(bal, null, 2));
      report.fastBalance = { outer: 500, middle: 600, gate: 700, gateDownSeconds: 40, core: 20000 };
    }
    // Work for the server's tick loop at a window boundary: the staged situations of the objectives phase and of the
    // Programs checks of the main run (smokeTargets.ts).
    const stage = new Stage();
    if (OBJECTIVES_ONLY && process.env.SMOKE_FAST !== "0") {
      // A copy of content/ with a fast test balance for the objectives (smokeObjectives.ts).
      contentDir = join(tmp, "content");
      cpSync(join(clientDir, "..", "..", "content"), contentDir, { recursive: true });
      const balancePath = join(contentDir, "balance.json");
      const bal = JSON.parse(readFileSync(balancePath, "utf8")) as Record<string, unknown>;
      report.fastBalance = fastObjectiveBalance(bal);
      writeFileSync(balancePath, JSON.stringify(bal, null, 2));
    }
    server = await startServer({
      port: 0,
      speed: SPEED,
      staticDir: DIST,
      logDir: join(tmp, "logs"),
      log: (l) => serverLog.push(l),
      ...(contentDir ? { contentDir } : {}),
      hooks: { boundary: stage.hook },
    });
    console.log(`server on ${server.httpUrl}`);

    let page: BrowserPage;
    let chromePage: Page | null = null;
    if (FIREFOX) {
      // Headless Firefox with a fresh profile of its own and no connection to a Firefox the user may have open
      // (--no-remote, --new-instance): nothing appears on screen, nothing touches the user's profile.
      const profile = join(tmp, "firefox-profile");
      mkdirSync(profile, { recursive: true });
      writeFileSync(
        join(profile, "user.js"),
        [
          'user_pref("browser.shell.checkDefaultBrowser", false);',
          'user_pref("browser.aboutwelcome.enabled", false);',
          'user_pref("datareporting.policy.dataSubmissionEnabled", false);',
          'user_pref("toolkit.telemetry.reportingpolicy.firstRun", false);',
          'user_pref("app.update.disabledForTesting", true);',
          'user_pref("webgl.force-enabled", true);',
          `user_pref("layout.css.devPixelsPerPx", "1.0");`,
          "",
        ].join("\n"),
      );
      chrome = spawn(findFirefox(), ["--headless", "--no-remote", "--new-instance", "--profile", profile, "--remote-debugging-port=0", `--window-size=${WIDTH},${HEIGHT}`, "about:blank"], {
        stdio: ["ignore", "pipe", "pipe"],
        detached: true,
        env: { ...process.env, MOZ_HEADLESS: "1", MOZ_NO_REMOTE: "1" },
      });
      chromePid = chrome.pid;
      const bidiUrl = await new Promise<string>((resolve, reject) => {
        let buf = "";
        const t = setTimeout(() => reject(new Error(`Firefox did not report its WebDriver BiDi address: ${buf.slice(-400)}`)), 30000);
        const take = (d: Buffer): void => {
          buf += String(d);
          const m = /WebDriver BiDi listening on (ws:\/\/\S+)/.exec(buf);
          if (m) {
            clearTimeout(t);
            resolve(m[1]);
          }
        };
        chrome?.stderr?.on("data", take);
        chrome?.stdout?.on("data", take);
        chrome?.once("exit", (code) => reject(new Error(`Firefox exited early (${code}): ${buf.slice(-400)}`)));
      });
      const bidi = await Bidi.connect(`${bidiUrl.replace(/\/$/, "")}/session`);
      bidiClient = bidi;
      const caps = await bidi.send<{ capabilities: { browserName: string; browserVersion: string } }>("session.new", { capabilities: {} });
      report.browser = `${caps.capabilities.browserName} ${caps.capabilities.browserVersion} (headless, WebDriver BiDi)`;
      report.gpu = "Firefox headless (its own WebGL backend)";
      const tree = await bidi.send<{ contexts: { context: string }[] }>("browsingContext.getTree", {});
      const context = tree.contexts[0].context;
      await bidi.send("browsingContext.setViewport", { context, viewport: { width: WIDTH, height: HEIGHT }, devicePixelRatio: 1 });
      await bidi.send("session.subscribe", { events: ["log.entryAdded"] });
      page = new BidiPage(bidi, context);
      await page.navigate(`${server.httpUrl}?${[INPUT_QUERY, MODELS ? "world=1" : "", process.env.SMOKE_WORLD === "0" ? "world=0" : "", MISSING ? `missing=${FIGURE},kinetic_hit,match_loop,wall_4m,camp_dock,gate,drone_ranged` : ""].filter((x) => x).join("&")}`);
      report.webgl = await page.eval<string>("(() => { const c = document.createElement('canvas'); const g = c.getContext('webgl2'); if (!g) return 'no WebGL2'; const d = g.getExtension('WEBGL_debug_renderer_info'); return d ? g.getParameter(d.UNMASKED_RENDERER_WEBGL) : g.getParameter(g.RENDERER); })()");
    } else {
      const gpuArgs = GPU ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"] : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
      chrome = spawn(
        findChrome(),
        [
          "--headless=new",
          "--remote-debugging-port=0",
          `--user-data-dir=${join(tmp, "profile")}`,
          "--no-first-run",
          "--no-default-browser-check",
          "--disable-extensions",
          "--mute-audio",
          "--hide-scrollbars",
          "--disable-background-timer-throttling",
          "--disable-renderer-backgrounding",
          "--disable-backgrounding-occluded-windows",
          `--window-size=${WIDTH},${HEIGHT}`,
          ...gpuArgs,
          "about:blank",
        ],
        { stdio: ["ignore", "ignore", "pipe"], detached: true },
      );
      chromePid = chrome.pid;
      const wsUrl = await new Promise<string>((resolve, reject) => {
        let buf = "";
        const t = setTimeout(() => reject(new Error("Chromium did not report its DevTools address")), 20000);
        chrome?.stderr?.on("data", (d: Buffer) => {
          buf += String(d);
          const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf);
          if (m) {
            clearTimeout(t);
            resolve(m[1]);
          }
        });
        chrome?.once("exit", (code) => reject(new Error(`Chromium exited early (${code})`)));
      });
      cdp = await Cdp.connect(wsUrl);
      const { targetId } = await cdp.send<{ targetId: string }>("Target.createTarget", { url: "about:blank" });
      const { sessionId } = await cdp.send<{ sessionId: string }>("Target.attachToTarget", { targetId, flatten: true });
      const cpage = new Page(cdp, sessionId);
      chromePage = cpage;
      await cpage.send("Runtime.enable");
      await cpage.send("Page.enable");
      await cpage.send("Log.enable");
      await cpage.send("Emulation.setDeviceMetricsOverride", { width: WIDTH, height: HEIGHT, deviceScaleFactor: 1, mobile: false });
      await cpage.send("Emulation.setFocusEmulationEnabled", { enabled: true });
      page = cpage;
      await page.navigate(`${server.httpUrl}?${[INPUT_QUERY, MODELS ? "world=1" : "", process.env.SMOKE_WORLD === "0" ? "world=0" : "", MISSING ? `missing=${FIGURE},kinetic_hit,match_loop,wall_4m,camp_dock,gate,drone_ranged` : ""].filter((x) => x).join("&")}`);
    }

    // Lobby
    await page.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create')", 15000, "lobby");
    await page.waitFor("document.querySelector('.lobby-mode option')", 5000, "mode list");
    await page.eval(`(() => {
      const n = document.querySelector('.lobby-name'); n.value = 'Smoke'; n.dispatchEvent(new Event('input'));
      const m = document.querySelector('.lobby-mode'); m.value = ${JSON.stringify(MODE)}; m.dispatchEvent(new Event('change'));
      const p = document.querySelector('.lobby-map'); p.value = ${JSON.stringify(MAP)};
    })()`);
    report.shotLobby = await page.shot("01-lobby.png");
    // The world phase plays against the Augment bots of M1: they have a jungler (the Program bots do not), so a camp
    // is fought within the run. SMOKE_BOTS=programs keeps the Program bots.
    if ((WORLD_ONLY || OBJECTIVES_ONLY) && process.env.SMOKE_BOTS !== "programs") await page.eval("localStorage.setItem('cyberlane.bots.v1', 'default')");
    report.bots = (WORLD_ONLY || OBJECTIVES_ONLY) && process.env.SMOKE_BOTS !== "programs" ? "default (Augment bots with a jungler)" : "programs";
    await page.eval("document.querySelector('.lobby-create').click()");
    await page.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", 5000, "room");
    report.shotRoom = await page.shot("02-room.png");
    // The figure picker (M6): ten portraits; a real click picks one, the own seat must show it.
    await page.waitFor("document.querySelectorAll('.figure-tile').length === 10 && [...document.querySelectorAll('.figure-portrait')].every((i) => i.complete && i.naturalWidth > 0)", 10000, "figure picker with portraits");
    {
      const tile = await page.eval<{ x: number; y: number } | null>(
        `(() => { const e = document.querySelector('.figure-tile[data-figure="${FIGURE}"]'); if (!e) return null; e.scrollIntoView({ block: "center" }); const b = e.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()`,
      );
      if (!tile) throw new Error(`no picker tile for ${FIGURE}`);
      await page.click(tile.x, tile.y, "left");
      await page.waitFor(
        `window.__cyber.room && window.__cyber.room.you !== null && window.__cyber.room.seats[window.__cyber.room.you].figure === "${FIGURE}" && document.querySelector('.figure-tile.chosen[data-figure="${FIGURE}"]')`,
        5000,
        "the picked figure on the own seat",
      );
      await page.eval("window.scrollTo(0, 0); document.querySelector('.lobby').scrollTop = 0");
      await sleep(150);
      report.figurePick = await page.eval<string[]>("window.__cyber.room.seats.map((s) => s.figure)");
      report.shotFigurePick = await page.shot("22-figure-pick.png");
    }
    const startClick = Date.now();
    await page.eval(LOADING_PROBE);
    await page.eval("document.querySelector('.lobby-start').click()");
    // The loading screen, then the countdown: the match clock runs only after both (smokeLoading.ts).
    await reconnectDuringStart(page, report);
    await page.waitFor("window.__cyber.inGame && window.__cyber.game() && window.__cyber.game().debug().tick > 30", 120000, "match");
    await checkLoading(page, report, failures);
    // Figures load while the match runs; the run waits until every seat's figure is there (or failed).
    await page.waitFor(
      "(() => { const a = window.__cyber.game().assetDebug(); return a.library === null || (Object.keys(a.library).length > 0 && Object.values(a.library).every((f) => f.state === 'ready' || f.state === 'failed')); })()",
      90000,
      "the match's figures",
    );
    report.figureLoad = { msFromStartClick: Date.now() - startClick, library: (await page.eval<{ library: unknown }>("JSON.parse(JSON.stringify(window.__cyber.game().assetDebug()))")).library };
    await sleep(2500);
    report.shotStart = await page.shot(END_ONLY ? "end-00-match-start.png" : "03-match-start.png");

    // Helpers shared by the assets and world phases.
    interface FigureDbg { id: number; seat: number; team: string; figure: string | null; clip: string | null; placeholder: boolean; x: number; y: number; sx: number; sy: number; onScreen: boolean }
    interface AssetDbg { figures: FigureDbg[]; frame: { posed: number; skipped: number; placeholders: number }; library: Record<string, { state: string }> | null; audio: Record<string, unknown> | null }
    const adbg = (): Promise<AssetDbg> => page.eval<AssetDbg>("JSON.parse(JSON.stringify(window.__cyber.game().assetDebug()))");
    const perfNow = (): Promise<{ frames: number; syncMs: number; renderMs: number; frameMs: number }> => page.eval("({ ...window.__cyber.game().perf })");
    /** Chromium's screencast for `ms`, written as an MP4 at 30 fps with the frames' own timing (ffmpeg). */
    const recordVideo = async (name: string, ms: number, tick: () => Promise<void>): Promise<Record<string, unknown>> => {
      const cp = chromePage;
      const c = cdp;
      if (!cp || !c) return { skipped: true };
      const frames: { data: string; t: number }[] = [];
      let recording = true;
      const session = cp.session;
      c.on((method, params, sid) => {
        if (!recording || sid !== session || method !== "Page.screencastFrame") return;
        frames.push({ data: params.data as string, t: (params.metadata as { timestamp: number }).timestamp });
        void c.send("Page.screencastFrameAck", { sessionId: params.sessionId }, session);
      });
      await cp.send("Page.startScreencast", { format: "jpeg", quality: 88, maxWidth: WIDTH, maxHeight: HEIGHT, everyNthFrame: 1 });
      const end = Date.now() + ms;
      while (Date.now() < end) {
        await sleep(700);
        await tick();
      }
      await cp.send("Page.stopScreencast");
      recording = false;
      const dir = join(tmp, `video-${name}`);
      mkdirSync(dir, { recursive: true });
      const list: string[] = [];
      frames.forEach((f, i) => {
        const file = join(dir, `f${String(i).padStart(5, "0")}.jpg`);
        writeFileSync(file, Buffer.from(f.data, "base64"));
        const next = frames[i + 1];
        list.push(`file '${relative(dir, file)}'`, `duration ${next ? Math.max(0.001, next.t - f.t).toFixed(4) : "0.0333"}`);
      });
      if (frames.length > 0) list.push(`file 'f${String(frames.length - 1).padStart(5, "0")}.jpg'`);
      writeFileSync(join(dir, "list.txt"), list.join("\n") + "\n");
      const out = join(shotsDir, `${TAG ? `${TAG}-` : ""}${name}`);
      const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", join(dir, "list.txt"), "-vf", "fps=30,format=yuv420p", "-c:v", "libx264", "-preset", "medium", "-crf", "20", "-movflags", "+faststart", out], { encoding: "utf8" });
      const seconds = frames.length > 1 ? frames[frames.length - 1].t - frames[0].t : 0;
      const info = { file: relative(clientDir, out), frames: frames.length, seconds: Number(seconds.toFixed(1)), capturedFps: Number((frames.length / Math.max(0.001, seconds)).toFixed(1)), ffmpeg: ff.status === 0 ? "ok" : (ff.stderr || String(ff.error)).slice(0, 300) };
      if (ff.status !== 0) failures.push(`ffmpeg could not write ${name}: ${JSON.stringify(info)}`);
      return info;
    };
    const measure = async (seconds: number): Promise<Record<string, number>> => {
      const a = await perfNow();
      const t0 = Date.now();
      await sleep(seconds * 1000);
      const b = await perfNow();
      const n = Math.max(1, b.frames - a.frames);
      const wall = (Date.now() - t0) / 1000;
      return {
        fps: Number((n / wall).toFixed(1)),
        frameMs: Number(((b.frameMs - a.frameMs) / n).toFixed(2)),
        figuresMs: Number(((b.syncMs - a.syncMs) / n).toFixed(2)),
        renderCallMs: Number(((b.renderMs - a.renderMs) / n).toFixed(2)),
      };
    };
    /** Figures, sound and loading (M6): bytes loaded, a fight still and video, a close-up of every figure, the benchmark. */
    const assetsPhase = async (): Promise<void> => {
      // What the first match loaded, by kind (fresh profile: everything came over the network).
      report.loaded = await page.eval(`(() => {
        const figs = ${JSON.stringify(ALL_FIGURES)};
        const cat = (u) => {
          const f = u.split('?')[0].split('/').pop();
          if (/\\.glb$/.test(f)) return figs.some((id) => f.startsWith(id + '-') || f === id + '.glb') ? 'figures' : 'unit models';
          if (/\\.ogg$/.test(f)) return /^(menu_theme|match_loop)/.test(f) ? 'music' : 'effects';
          if (/\\.mp3$/.test(f)) return 'voices';
          if (u.includes('/portraits/')) return 'portraits';
          if (/\\.(js|css)$/.test(f)) return 'code';
          if (/\\.(png|svg|jpg|webp)$/.test(f)) return 'images';
          return 'other';
        };
        const out = {};
        for (const e of performance.getEntriesByType('resource')) {
          const c = cat(e.name);
          const o = (out[c] ??= { files: 0, bytes: 0, transferred: 0, firstStartMs: 1e9, lastEndMs: 0 });
          o.files++;
          o.bytes += e.encodedBodySize || 0;
          o.transferred += e.transferSize || 0;
          o.firstStartMs = Math.min(o.firstStartMs, Math.round(e.startTime));
          o.lastEndMs = Math.max(o.lastEndMs, Math.round(e.responseEnd));
        }
        const nav = performance.getEntriesByType('navigation')[0];
        return { byKind: out, html: nav ? nav.encodedBodySize : 0, domContentLoadedMs: nav ? Math.round(nav.domContentLoadedEventEnd) : 0, audio: window.__cyber.audio.report() };
      })()`);
      const a0 = await adbg();
      report.figuresInMatch = a0.figures.map((f) => ({ seat: f.seat, team: f.team, figure: f.figure, placeholder: f.placeholder }));
      const own = a0.figures.find((f) => f.seat === (report.figurePick ? (report.figurePick as string[]).indexOf(FIGURE) : -1));
      if (MISSING) {
        if (own && !own.placeholder) failures.push("the missing figure was drawn as a figure, not as the placeholder");
      } else if (a0.library && Object.values(a0.library).some((f) => f.state === "failed")) {
        failures.push(`a figure failed to load: ${JSON.stringify(a0.library)}`);
      }

      // A fight: figures of both teams close to each other, seen with the game camera (25 m).
      // Taken from the current positions only: four or more figures with both teams at once, or after a while any
      // two of different teams close together.
      type Cluster = { x: number; y: number; n: number; teams: number; waitedMs: number };
      let best: Cluster | null = null;
      const fightFrom = Date.now();
      const fightUntil = fightFrom + (ASSETS_ONLY ? 150000 : 60000);
      // Staged if the match brings none (smokeTargets.ts): 20 s before the end, an Operative of the own team is set
      // down next to the nearest enemy Operative. Whether two figures meet within a minute was the match's luck.
      let meetingStaged = false;
      while (Date.now() < fightUntil) {
        if (!meetingStaged && Date.now() > fightUntil - 20000) {
          meetingStaged = true;
          const mySeat = await page.eval<number>("window.__cyber.game().match.seat");
          report.fightMeetingStaged = (await stageMeeting(stage, mySeat)) ?? "no pair of Operatives online";
        }
        const a = await adbg();
        const figs = a.figures.filter((f) => !f.placeholder);
        let now: Cluster | null = null;
        for (const f of figs) {
          const near = figs.filter((g) => Math.hypot(g.x - f.x, g.y - f.y) < 9);
          const teams = new Set(near.map((g) => g.team)).size;
          const cx = near.reduce((sum, g) => sum + g.x, 0) / near.length;
          const cy = near.reduce((sum, g) => sum + g.y, 0) / near.length;
          if (teams === 2 && (!now || near.length > now.n)) now = { x: cx, y: cy, n: near.length, teams, waitedMs: Date.now() - fightFrom };
        }
        const patient = Date.now() < fightUntil - 30000;
        if (now && (now.n >= 4 || (!patient && now.n >= 2))) {
          best = now;
          break;
        }
        await sleep(400);
      }
      report.fightCluster = best;
      if (!best) failures.push("no moment with figures of both teams near each other");
      else {
        await page.eval(`window.__cyber.game().debugCamera(${best.x}, ${best.y}, null)`);
        await sleep(500);
        report.shotFightFigures = await page.shot("24-fight-figures.png");
        report.fightFigures = (await adbg()).figures.filter((f) => f.onScreen).map((f) => ({ figure: f.figure, team: f.team, clip: f.clip }));
        if (VIDEO && chromePage) {
          // 15 s of the fight in the game camera, following the fight's centre.
          let centre = { x: best.x, y: best.y };
          report.video = await recordVideo("25-fight.mp4", 15000, async () => {
            const a = await adbg();
            const near = a.figures.filter((f) => !f.placeholder && Math.hypot(f.x - centre.x, f.y - centre.y) < 12);
            if (near.length > 0) {
              centre = { x: near.reduce((sum, g) => sum + g.x, 0) / near.length, y: near.reduce((sum, g) => sum + g.y, 0) / near.length };
              await page.eval(`window.__cyber.game().debugCamera(${centre.x}, ${centre.y}, null, true)`);
            }
          });
        }
      }
      await page.eval("window.__cyber.game().debugCamera(null, 0, null)");

      if (!MISSING) {
        // Every figure close up in the game (the camera at 7.5 m, the game's pitch): a row of two, team A and team B,
        // in the own base. A 4v4 match has eight of the ten figures on its seats, so the row is made for the close-ups.
        await page.eval(`Promise.all(${JSON.stringify(ALL_FIGURES)}.map((id) => window.__cyber.figures.request(id))).then((r) => r.filter((x) => x).length)`);
        const spot = await page.eval<{ x: number; y: number }>(
          "(() => { const m = window.__cyber.game().match; const b = m.map.bases.find((x) => x.team === m.team); const s = b.spawns[0]; return { x: s.x + (m.team === 'A' ? 7 : -7), y: s.y + 3 }; })()",
        );
        // The own Operative may be offline by now: its overlays (death timer, recap, banner) would cover the row.
        await page.eval(
          "(() => { const s = document.createElement('style'); s.id = 'smoke-quiet'; s.textContent = '.recap, .hud-death, .hud-banner, .hud-toast { visibility: hidden !important; }'; document.head.appendChild(s); })()",
        );
        const closeups: Record<string, string> = {};
        for (const id of ALL_FIGURES) {
          await page.eval(`window.__cyber.game().debugShowcase(["${id}", "${id}"], ${spot.x}, ${spot.y}, 2.0)`);
          await page.eval(`window.__cyber.game().debugCamera(${spot.x}, ${spot.y - 0.2}, 7.5)`);
          await sleep(350);
          closeups[id] = await page.shot(`23-figure-${id}.png`);
        }
        report.shotFigureCloseups = closeups;
        // The benchmark: ten figures in view cycling through run, attack, cast and idle, next to the fight (a wave
        // and the seats' figures in view too), against the same row as placeholder bodies.
        const at = best ?? spot;
        await page.eval(`window.__cyber.game().debugCamera(${at.x}, ${at.y}, null)`);
        await page.eval(`window.__cyber.game().debugShowcase(${JSON.stringify(ALL_FIGURES)}, ${at.x}, ${at.y + 3}, 1.5, true)`);
        await sleep(800);
        const withFigures = await measure(6);
        report.shotBenchmark = await page.shot("26-benchmark-ten-figures.png");
        const inView = (await adbg()).figures.filter((f) => f.onScreen).length;
        const unitsInView = await page.eval<number>("window.__cyber.game().debug().entities.filter((e) => e.onScreen && (e.kind === 'drone' || e.kind === 'neutral')).length");
        await page.eval(`window.__cyber.game().debugShowcase(${JSON.stringify(ALL_FIGURES)}, ${at.x}, ${at.y + 3}, 1.5, true, null, true)`);
        await sleep(800);
        const withPlaceholders = await measure(6);
        report.benchmark = { seatFiguresInView: inView, dronesAndNeutralsInView: unitsInView, tenFigures: withFigures, tenPlaceholders: withPlaceholders };
        // The clips in the game at 12 m, on the open lane: five figures run, attack, cast and stand in turn.
        if (VIDEO && chromePage) {
          await page.eval(`window.__cyber.game().debugShowcase(["lux", "hush", "volty", "afk", "sudo"], ${at.x}, ${at.y + 1}, 1.9, true)`);
          await page.eval(`window.__cyber.game().debugCamera(${at.x}, ${at.y + 0.8}, 12)`);
          await sleep(300);
          report.videoClips = await recordVideo("27-figure-clips.mp4", 9000, async () => {});
        }
        await page.eval("window.__cyber.game().debugShowcase(null)");
        await page.eval("document.getElementById('smoke-quiet')?.remove()");
        await page.eval("window.__cyber.game().debugCamera(null, 0, null)");
      }
      report.audio = await page.eval("JSON.parse(JSON.stringify(window.__cyber.audio.report()))");
      const audio = report.audio as { unlocked: boolean; played: Record<string, number>; lines: unknown[] };
      if (!audio.unlocked) failures.push("the audio context never started (it starts on the first input)");
      if (!MISSING && Object.keys(audio.played).length < 5) failures.push(`few effects played: ${JSON.stringify(audio.played)}`);
    };

    // eslint-disable-next-line no-labels
    play: {
    if (ASSETS_ONLY) {
      await sleep(2500);
      report.shotStart = await page.shot("03-match-start.png");
      await assetsPhase();
      break play;
    }
    if (WORLD_ONLY) {
      await worldPhase({ page, shotsDir, tag: TAG, map: MAP, report, failures, startClick, recordVideo, measure });
      break play;
    }
    if (OBJECTIVES_ONLY && stage) {
      await objectivesPhase({ page, shotsDir, tag: TAG, report, failures, stage, recordVideo });
      break play;
    }
    if (END_ONLY) {
      // Fast server clock: the bot side wins against the idle player; check the end screen and the way back.
      // A Gate falling is a good moment for a still of the running match at speed.
      // The idle player is taken offline sooner or later: the death recap (best effort at this clock speed).
      try {
        await page.waitFor("document.querySelector('.recap') && !document.querySelector('.recap').classList.contains('hidden')", 120000, "death recap");
        report.shotRecap = await page.shot("end-00-recap.png");
        report.recap = await page.eval("JSON.parse(JSON.stringify(window.__cyber.game().programDebug().recap))");
      } catch {
        report.recapMissed = true;
      }
      await page.waitFor("[...document.querySelectorAll('.pip.down, .pip.destroyed')].length > 0", 240000, "a structure falling");
      report.shotStructure = await page.shot("end-01-structure-down.png");
      await page.waitFor("document.querySelector('.hud-end') && !document.querySelector('.hud-end').classList.contains('hidden')", 240000, "end screen");
      await sleep(400);
      report.shotEnd = await page.shot("end-02-end-screen.png");
      await page.eval("document.querySelector('.end-back').click()");
      await page.waitFor("document.querySelector('.lobby-start')", 5000, "lobby after the match");
      report.shotAfter = await page.shot("end-03-lobby-after.png");
      break play;
    }

    const dbg = (): Promise<DebugInfo> => page.eval<DebugInfo>("(() => { const d = window.__cyber.game().debug(); delete d.toScreen; return d; })()");
    const toScreen = (x: number, y: number): Promise<{ x: number; y: number }> => page.eval(`window.__cyber.game().debug().toScreen(${x}, ${y})`);
    const pdbg = (): Promise<ProgramDebug> => page.eval<ProgramDebug>("JSON.parse(JSON.stringify(window.__cyber.game().programDebug()))");
    /** A real mouse click on the centre of a DOM element. */
    const clickEl = async (selector: string, what: string): Promise<void> => {
      const r = await page.eval<{ x: number; y: number } | null>(
        `(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) return null; e.scrollIntoView({ block: "center" }); const r = e.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; })()`,
      );
      if (!r) throw new Error(`no element for ${what} (${selector})`);
      await page.click(r.x, r.y, "left");
    };

    // Open the character sheet, open slot Q's starter choices, buy Needle, then build a custom Program in the editor.
    const innateUplink = (await pdbg()).uplink;
    report.innateUplink = innateUplink?.id ?? null;
    await page.key("KeyP", "p", 80);
    await page.waitFor("document.querySelector('[data-focus=\"empty-0-up\"]:not(:disabled)')", 6000, "character sheet shop");
    report.shotCharacter = await page.shot("12-shop-character.png");
    await clickEl('[data-focus="empty-0-up"]', "Open starter choices for Q");
    await page.waitFor("document.querySelector('[data-offer=needle]:not(:disabled)')", 6000, "starter shop");
    const creditsBeforeBuy = (await pdbg()).credits;
    await clickEl('[data-offer="needle"]', "Buy Needle");
    await page.waitFor(`window.__cyber.game().programDebug().build.includes('needle') &&
      document.querySelector('.shop-status:not(.bad)')?.textContent.includes('Needle installed')`, 6000, "the Needle purchase confirmed by the shop");
    const afterBuy = await pdbg();
    report.boughtStarter = { build: afterBuy.build, slotQ: afterBuy.slots[0], paid: creditsBeforeBuy - afterBuy.credits, buildPrice: afterBuy.buildPrice, shop: afterBuy.shop.stats };
    if (afterBuy.slots[0] !== "needle" || afterBuy.shop.stats.commits !== 1 || afterBuy.shop.stats.quotes !== 1 || afterBuy.shop.stats.purchases !== 1) {
      failures.push("starter did not install on Q in one confirmed purchase");
    }
    if (innateUplink) {
      const offered = await page.eval<boolean>("!!document.querySelector('[data-offer=uplink], .innate-slot button')");
      if (offered || afterBuy.build.includes(innateUplink.id)) failures.push("innate Uplink offered for sale");
      if (!afterBuy.programs.some(p => p.id === innateUplink.id)) failures.push("innate Uplink missing after purchase");
    }
    await clickEl(".editor-link", "Advanced editor");
    await page.waitFor("document.querySelector('.shop-new')", 3000, "build page");
    await clickEl(".shop-new", "New Program");
    await page.waitFor("document.querySelector('.shop-editor .ed-card')", 3000, "editor");
    const setNumber = (path: string, param: string, value: number): Promise<void> =>
      page.eval(`(() => {
        const n = document.querySelector('.shop-editor .ed-card[data-path="${path}"] .ed-param[data-param="${param}"] input.ed-num');
        n.value = '${value}'; n.dispatchEvent(new Event('input', { bubbles: true })); n.dispatchEvent(new Event('change', { bubbles: true }));
      })()`);
    const readEditor = (): Promise<{ name: string; range: string | null }> =>
      page.eval(`(() => ({ name: document.querySelector('.shop-editor .ed-name').value, range: document.querySelector('.shop-editor .ed-card[data-path="root.do[0]"] .ed-param[data-param="range"] input.ed-num')?.value ?? null }))()`);
    await page.eval(`(() => {
      const name = document.querySelector('.shop-editor .ed-name');
      name.value = 'Smoke Bolt'; name.dispatchEvent(new Event('input', { bubbles: true })); name.dispatchEvent(new Event('change', { bubbles: true }));
    })()`);
    await sleep(900);
    await setNumber("root.do[0]", "range", 9);
    await sleep(300);
    // Undo and redo: the buttons, then Z and Y with the focus in the editor.
    const undoRedo: Record<string, unknown> = { edited: await readEditor() };
    await clickEl(".shop-editor .ed-undo", "Undo");
    undoRedo.afterUndoButton = await readEditor();
    await clickEl(".shop-editor .ed-redo", "Redo");
    undoRedo.afterRedoButton = await readEditor();
    await page.key("KeyZ", "z", 90);
    await page.key("KeyZ", "z", 90);
    undoRedo.afterTwoZ = await readEditor();
    await page.key("KeyY", "y", 89);
    await page.key("KeyY", "y", 89);
    undoRedo.afterTwoY = await readEditor();
    report.editorUndo = undoRedo;
    const ur = undoRedo as Record<string, { name: string; range: string | null }>;
    if (ur.afterUndoButton.range !== "11" || ur.afterRedoButton.range !== "9") failures.push(`editor undo/redo buttons: ${JSON.stringify(undoRedo)}`);
    if (ur.afterTwoZ.name !== "New Program" || ur.afterTwoZ.range !== "11" || ur.afterTwoY.name !== "Smoke Bolt" || ur.afterTwoY.range !== "9") failures.push(`editor Z/Y: ${JSON.stringify(undoRedo)}`);
    // Make it a targeted Program with a short range (the queued cast walks into range), and give it a recast: a
    // second stage that hastes the caster (the bar shows the open stage).
    await page.eval(`(() => {
      const sel = document.querySelector('.shop-editor .ed-card[data-path="root.do[0]"] select.ed-type');
      sel.value = 'del.target_enemy'; sel.dispatchEvent(new Event('change', { bubbles: true }));
    })()`);
    await sleep(200);
    await setNumber("root.do[0]", "range", 6);
    await clickEl('.shop-editor .ed-card[data-path="root"] > .ed-slot[data-slot="recast"] .ed-add-btn', "add recast");
    await page.waitFor(`document.querySelector('.shop-editor .ed-card[data-path="root.recast.stages[0]"]')`, 3000, "recast stage");
    let haste: { x: number; y: number } | null = null;
    for (let k = 0; k < 4 && !haste; k++) {
      await sleep(250);
      const open = await page.eval<boolean>("!!document.querySelector('.shop-editor .ed-menu-item')");
      if (!open) await clickEl('.shop-editor .ed-card[data-path="root.recast.stages[0]"] .ed-slot[data-slot="do"] .ed-add-btn', "add to the stage");
      await sleep(250);
      haste = await page.eval<{ x: number; y: number } | null>(
        `(() => { const i = [...document.querySelectorAll('.shop-editor .ed-menu-item')].find((b) => b.querySelector('.ed-menu-name')?.textContent === 'Haste'); if (!i) return null; i.scrollIntoView({ block: 'center' }); const r = i.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; })()`,
      );
    }
    if (!haste) throw new Error("no Haste in the stage's menu");
    await page.click(haste.x, haste.y, "left");
    await sleep(700);
    // The recast window: 10 s instead of the 3 s the editor starts with. The run takes a still of the open stage
    // before it casts it, and on a loaded machine the still alone outlasted three seconds.
    const recastWindow = await page.eval<string | null>(`(() => {
      const n = document.querySelector('.shop-editor .ed-card[data-path="root.recast"] .ed-param[data-param="window"] input.ed-num');
      if (!n) return null;
      n.value = '10'; n.dispatchEvent(new Event('input', { bubbles: true })); n.dispatchEvent(new Event('change', { bubbles: true }));
      return n.value;
    })()`);
    report.recastWindowSeconds = recastWindow;
    if (recastWindow !== "10") failures.push(`the editor's recast window could not be set to 10 s (field: ${JSON.stringify(recastWindow)})`);
    await sleep(300);
    report.editorInert = await page.eval<string[]>("[...document.querySelectorAll('.shop-editor details.ed-inert')].map((d) => d.closest('.ed-card').dataset.path + ': ' + d.querySelector('summary').textContent)");
    await page.eval("(() => { const e = document.querySelector('.shop-editor .ed'); if (e) e.scrollTop = 0; document.querySelector('.shop-editor .ed-header')?.scrollIntoView({ block: 'start' }); })()");
    report.shotEditor = await page.shot("13-editor.png");
    await page.eval(`(() => { const d = document.querySelector('.shop-editor .ed-card[data-path="root.do[0].effects[0]"] > details.ed-inert'); if (d) { d.open = true; d.scrollIntoView({ block: 'center' }); } })()`);
    await sleep(150);
    report.shotEditorInert = await page.shot("13-editor-inert.png");
    let customBought = false;
    for (let k = 0; k < 150 && !customBought; k++) {
      // Passive income may have to cover the rest; the Buy button stays the same transaction.
      const can = await page.eval<boolean>("!document.querySelector('.shop-buy').disabled");
      if (can) await clickEl(".shop-buy", "Buy custom");
      await sleep(1500);
      customBought = (await pdbg()).build.some((id) => id.startsWith("custom"));
    }
    const afterCustom = await pdbg();
    report.boughtCustom = { bought: customBought, build: afterCustom.build, buildPrice: afterCustom.buildPrice };
    if (!customBought) failures.push("the Program built in the editor could not be bought");
    report.shotBoughtCustom = await page.shot("14-bought-custom.png");
    await page.key("KeyP", "p", 80);

    // Move: a real right click on the ground 8 m away.
    const before = await dbg();
    const start = before.server ?? before.predicted;
    const dir = before.team === "A" ? 1 : -1;
    const goal = { x: start.x + 7 * dir, y: start.y - 4 };
    const target = await toScreen(goal.x, goal.y);
    await page.click(target.x, target.y, "right");
    await sleep(60);
    report.shotClick = await page.shot("04-click-marker.png");
    // The server's position more than 3 m on, waited for (10 s at most): a loaded machine is slower, not wrong.
    const clickedAt = Date.now();
    await sleep(2400);
    let after = await dbg();
    const movedNow = (d: DebugInfo): number => (d.server ? Math.hypot(d.server.x - start.x, d.server.y - start.y) : 0);
    while (movedNow(after) < 3 && Date.now() - clickedAt < 10000) {
      await sleep(250);
      after = await dbg();
    }
    const moved = movedNow(after);
    report.moveGoal = goal;
    report.movedMetres = Number(moved.toFixed(2));
    report.movedAfterMs = Date.now() - clickedAt;
    report.serverPosition = after.server;
    report.predictedPosition = after.predicted;
    if (moved < 3) failures.push(`own Operative moved only ${moved.toFixed(2)} m after a right click (expected > 3 m)`);
    report.shotMoved = await page.shot("05-moved.png");

    // Spam clicks, as LoL players do: eight right clicks 90 ms apart around the Operative. Afterwards the
    // prediction must sit where the server says, and the corrections on the way must stay small.
    const c0 = (await dbg()).corrections;
    for (let k = 0; k < 8; k++) {
      const d = await dbg();
      const p = await toScreen(d.predicted.x + Math.cos(k * 1.7) * 5, d.predicted.y + Math.sin(k * 1.7) * 3);
      await page.click(p.x, p.y, "right");
      await sleep(90);
    }
    await sleep(1500);
    const spam = await dbg();
    report.spamClicks = {
      corrections: spam.corrections.corrections - c0.corrections,
      largestCorrectionMetres: Number(spam.corrections.largest.toFixed(3)),
      finalGapMetres: spam.server ? Number(Math.hypot(spam.server.x - spam.predicted.x, spam.server.y - spam.predicted.y).toFixed(3)) : null,
    };

    // Scoreboard (Tab held) and shop (P).
    await page.key("Tab", "Tab", 9, "keyDown");
    await sleep(150);
    report.shotBoard = await page.shot("06-scoreboard.png");
    await page.key("Tab", "Tab", 9, "keyUp");
    await page.key("KeyP", "p", 80);
    await sleep(150);
    report.shotShop = await page.shot("07-shop.png");
    await page.key("KeyP", "p", 80);

    // Walk to the lane through a right click on the minimap, camera locked on the Operative (Y).
    const mm = await page.eval<{ x: number; y: number; w: number; h: number }>(
      "(() => { const r = document.querySelector('.minimap').getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height }; })()",
    );
    // The middle of the bottom lane, where the first waves meet.
    const laneGoal = MAP === "district" ? { x: before.team === "A" ? 108 : 132, y: 124 } : { x: before.team === "A" ? 110 : 130, y: 42 };
    const mapSize = MAP === "district" ? { w: 240, h: 150 } : { w: 240, h: 82 };
    await page.click(mm.x + (laneGoal.x / mapSize.w) * mm.w, mm.y + (laneGoal.y / mapSize.h) * mm.h, "right");
    await page.key("KeyY", "y", 89);
    const f0 = await page.eval<number>("window.__cyber.game().stats.frames");
    const t0 = Date.now();
    const deadline = Date.now() + 40000;
    let reached = false;
    while (Date.now() < deadline) {
      await sleep(1000);
      const d = await dbg();
      if (d.server && Math.hypot(d.server.x - laneGoal.x, d.server.y - laneGoal.y) < 3) {
        reached = true;
        break;
      }
    }
    const f1 = await page.eval<number>("window.__cyber.game().stats.frames");
    report.fpsAverage = Number(((f1 - f0) / ((Date.now() - t0) / 1000)).toFixed(1));
    report.reachedLane = reached;
    if (!reached) failures.push("the minimap move order did not bring the Operative to the lane");
    report.shotLane = await page.shot("08-lane.png");
    // The same minimap under a captured mouse, with Firefox's coordinates (headless Firefox refuses Pointer Lock).
    if (!FIREFOX) {
      const lockFailures = await minimapUnderLock(page, laneGoal, { x: WIDTH / 2, y: HEIGHT / 2 - 120 });
      report.minimapUnderLock = lockFailures.length ? lockFailures : "ok";
      failures.push(...lockFailures);
    }

    // Staged situations (smokeTargets.ts): training targets where a check needs an enemy Drone, placed ahead of the
    // own Operative (towards the enemy side, on screen with the camera locked on it), and taken away after the check.
    const seat = await page.eval<number>("window.__cyber.game().match.seat");
    const ahead = (await dbg()).team === "A" ? 1 : -1;
    type Seen = DebugInfo["entities"][number];
    const inView = (e: Seen): boolean => e.sx > 150 && e.sx < WIDTH - 40 && e.sy > 120 && e.sy < HEIGHT - 260;
    const staged: Record<string, unknown>[] = [];
    report.staged = staged;
    // Each target 1.5 m off the last one's line (0, +1.5, -1.5, ...): a target placed where the one before was taken
    // away was mistaken for the dying one, which the client still showed there.
    let placedCount = 0;
    const placeTarget = async (dx: number, what: string, offsetY?: number): Promise<Target | null> => {
      const usualOffset = [0, 1.5, -1.5][placedCount++ % 3];
      const dy = offsetY ?? usualOffset;
      const t = await stageTarget(stage, seat, dx, dy, what);
      staged.push({ what, target: t });
      return t;
    };
    /** The staged target as the client shows it: an enemy Drone where the server placed it, on screen. */
    const showTarget = async (t: Target | null, ms = 10000, alias?: number): Promise<Seen | undefined> => {
      if (!t) return undefined;
      const until = Date.now() + ms;
      while (Date.now() < until) {
        const d = await dbg();
        const e = d.entities.find((x) => inView(x) && (alias === undefined
          ? x.kind === "drone" && x.team !== d.team && x.team !== "N" && Math.hypot(x.x - t.x, x.y - t.y) < 1
          : x.id === alias));
        if (e) return e;
        await sleep(150);
      }
      return undefined;
    };
    /** Takes a training target away and waits (5 s at most) until the client no longer shows a Drone there. */
    const takeAway = async (t: Target | null): Promise<void> => {
      if (!t) return;
      await removeTarget(stage, t);
      const until = Date.now() + 5000;
      while (Date.now() < until && (await dbg()).entities.some((x) => x.kind === "drone" && Math.hypot(x.x - t.x, x.y - t.y) < 1)) await sleep(150);
    };
    /** Waits for `pred` (polled), at most `ms`; true if it held. */
    const waitUntil = async (pred: () => Promise<boolean>, ms: number, every = 200): Promise<boolean> => {
      const until = Date.now() + ms;
      for (;;) {
        if (await pred()) return true;
        if (Date.now() >= until) return false;
        await sleep(every);
      }
    };

    // Stop the minimap walk and use a durable Drone for A + left click. A live wave can move or die while
    // Chromium captures the aiming screenshot, leaving the click on empty ground.
    await page.key("KeyS", "s", 83);
    await page.waitFor("window.__cyber.game().latest.self.order === 'none'", 5000, "the minimap walk to stop");
    const fightTarget = await placeTarget(8 * ahead, "for the attack-move");
    const enemy = await showTarget(fightTarget);
    report.attackMoveOnto = enemy ? "a staged training target" : "nothing";
    if (enemy) {
      const creditsBefore = (await dbg()).credits;
      await page.key("KeyA", "a", 65);
      await page.mouse("mouseMoved", enemy.sx, enemy.sy);
      report.shotAttackMoveAim = await page.shot("09-attack-move-aim.png");
      const sight = await page.eval<boolean>("document.querySelector('.game-canvas').classList.contains('cursor-amove') || !!document.querySelector('.match-cursor.attack-move')");
      if (!sight) failures.push("the attack-move cursor did not show while A waited for its click");
      const pressesBefore = ((await page.eval<{ presses: number[] }>("window.__cyber.game().debug()")).presses ?? []).slice();
      let target: Seen | undefined;
      const aimed = await waitUntil(async () => {
        target = (await dbg()).entities.find((e) => e.id === enemy.id && inView(e));
        if (!target) return false;
        await page.mouse("mouseMoved", target.sx, target.sy);
        return page.eval<boolean>(`new Promise(resolve => requestAnimationFrame(() => resolve(window.__cyber.game().hovered?.id === ${enemy.id})))`);
      }, 5000, 100);
      if (!aimed || !target) throw new Error(`could not aim the attack-move cursor at training Drone ${enemy.id}`);
      const clickedAt = Date.now();
      await page.click(target.sx, target.sy, "left");
      const ac = await page.eval<{ aMode: boolean; presses: number[]; mode: string }>("(() => { const d = window.__cyber.game().debug(); return { aMode: d.aMode, presses: d.presses, mode: d.mode }; })()");
      report.attackMoveClick = { ...ac, pressesBefore, pointers: await page.eval<string[]>("window.__cyber.pointers.slice(-4)") };
      if (ac.aMode) failures.push("A + left click did not leave attack-move aiming");
      const attacking = await waitUntil(() => page.eval<boolean>(`(() => {
        const self = window.__cyber.game().latest.self;
        return self.attackMove !== null && self.order === 'attack' && self.targetId === ${enemy.id};
      })()`), 10000, 100);
      report.attackStarted = attacking;
      report.attackStartedAfterMs = Date.now() - clickedAt;
      report.aliveAfterAttackMove = (await dbg()).server?.alive ?? false;
      if (!attacking) failures.push(`attack-move did not lead to a server-confirmed attack on Drone ${enemy.id} within 10 s (mode ${ac.mode})`);
      await sleep(900);
      report.shotFight = await page.shot("10-fight.png");
      // Stay in the fight with attack-move clicks onto the own position, as a player would; a few stills on the way.
      for (let k = 0; k < 3; k++) {
        await sleep(1500);
        const d = await dbg();
        const p = await toScreen(d.predicted.x, d.predicted.y);
        await page.key("KeyA", "a", 65);
        await page.click(p.x, p.y - 4, "left");
        await sleep(500);
        report[`shotFight${k + 1}`] = await page.shot(`11-fight-${k + 1}.png`);
      }
      report.creditsDuringFight = (await dbg()).credits - creditsBefore;
      // The attack-move click: Shift + right click orders an attack-move without the key first.
      await page.key("KeyS", "s", 83);
      await page.waitFor("window.__cyber.game().latest.self.attackMove === null", 5000, "the attack-move to end with the stop");
      const here = await dbg();
      const at = await toScreen(here.predicted.x, here.predicted.y);
      await page.key("ShiftLeft", "Shift", 16, "keyDown");
      // Several metres along the lane: the walk outlasts a few views, so a loaded machine still sees the attack-move.
      await page.click(at.x + 260, at.y, "right");
      await page.key("ShiftLeft", "Shift", 16, "keyUp");
      const clickOrdered = await waitUntil(() => page.eval<boolean>("window.__cyber.game().latest.self.attackMove !== null"), 5000, 100);
      report.attackMoveClickOrdered = clickOrdered;
      if (!clickOrdered) failures.push("Shift + right click did not order an attack-move");
    } else {
      report.noEnemySeen = true;
      failures.push("the training Drone for the attack-move did not show on screen");
    }
    await takeAway(fightTarget);

    // ---- Programs. From here to the death recap the own Operative is kept alive (healed at every window boundary),
    // and every cast gets a staged training target at the distance its check needs; the keys, the aiming, the queue,
    // the bar and the hits are the client's and the server's own.
    const stopKeepAlive = keepAlive(stage, seat);
    try {
      const online = await waitUntil(async () => (await dbg()).server?.alive === true, 90000, 500);
      report.onlineForPrograms = online;
      if (!online) failures.push("the own Operative was not online within 90 s for the Program checks");
      // End the lane fight's attack-move before placing targets relative to the Operative and its following camera.
      if (online) {
        await page.key("KeyS", "s", 83);
        await page.waitFor("window.__cyber.game().latest.self.order === 'none'", 5000, "the lane attack-move to stop");
      }
      /** A charge of `program`, with the Operative online (60 s at most). */
      const charged = (program: string): Promise<boolean> =>
        waitUntil(async () => ((await pdbg()).programs.find((x) => x.id === program)?.charges ?? 0) > 0 && (await dbg()).server?.alive === true, 60000, 300);

      // ---- Cast: hold the key over an enemy Drone (preview), release (confirmation in the same frame), check the hit.
      const castAt = async (code: string, key: string, keyCode: number, program: string, shotPrefix: string | null, distance: number, afterHit?: () => Promise<void>): Promise<Record<string, unknown>> => {
        const out: Record<string, unknown> = { program };
        for (let attempt = 0; attempt < 4; attempt++) {
          // A charge, then a training target `distance` metres ahead, on screen.
          if (!(await charged(program))) {
            out.noCharge = true;
            return out;
          }
          const placed = await placeTarget(distance * ahead, `for ${program}, attempt ${attempt + 1}`);
          const target = await showTarget(placed);
          if (!target) {
            out.noTarget = placed ? "placed, but not on screen within 10 s" : "the Operative was offline";
            await takeAway(placed);
            return out;
          }
          const hitsBefore = (await pdbg()).programHits.filter((h) => h.program === program).length;
          const aimAt = (await showTarget(placed, 3000)) ?? target; // where it is on screen now
          await page.mouse("mouseMoved", aimAt.sx, aimAt.sy);
          await sleep(40);
          await page.key(code, key, keyCode, "keyDown");
          await sleep(160);
          const aim = (await pdbg()).lastAim;
          out.aim = aim;
          if (shotPrefix && attempt === 0) out.shotAim = await page.shot(`${shotPrefix}-aim.png`);
          await page.key(code, key, keyCode, "keyUp");
          if (shotPrefix && attempt === 0) out.shotSent = await page.shot(`${shotPrefix}-sent.png`);
          // A targeted cast out of range walks into range first (queued cast).
          const pAfter = await pdbg();
          out.queued = pAfter.queued;
          if (shotPrefix && attempt === 0 && pAfter.queued) {
            await sleep(250);
            out.shotQueued = await page.shot("21-queued-cast.png");
          } else if (shotPrefix && attempt === 0) {
            // The predicted shot in flight, ahead of the server's.
            await sleep(120);
            out.shotFlight = await page.shot(`${shotPrefix}-flight.png`);
          }
          const hitUntil = Date.now() + 10000;
          let hit = false;
          while (Date.now() < hitUntil && !hit) {
            await sleep(150);
            hit = (await pdbg()).programHits.filter((h) => h.program === program).length > hitsBefore;
          }
          if (hit) {
            await afterHit?.();
            if (shotPrefix) out.shotHit = await page.shot(`${shotPrefix}-hit.png`);
          }
          await takeAway(placed);
          out.attempts = attempt + 1;
          out.hit = hit;
          out.targetMetres = Number(placed?.distance.toFixed(1));
          if (hit) return out;
        }
        return out;
      };
      const castFailure = (what: string, r: Record<string, unknown>): string | null =>
        r.noCharge ? `${what}: no charge within 60 s` : r.noTarget ? `${what}: the staged training target: ${String(r.noTarget)}` : !r.hit ? `${what} hit nothing in ${String(r.attempts)} casts at a training target` : null;
      // The starter Needle (a line, 8 m) at a target 7 m ahead.
      const castNeedle = await castAt("KeyQ", "q", 81, "needle", "15-cast-needle", 7);
      report.castNeedle = castNeedle;
      const needleFailure = castFailure("the Needle", castNeedle);
      if (needleFailure) failures.push(needleFailure);
      const customId = (await pdbg()).build.find((id) => id.startsWith("custom"));
      const customSlot = customId ? (await pdbg()).slots.indexOf(customId) : -1;
      const slotKeys: [string, string, number][] = [
        ["KeyQ", "q", 81],
        ["KeyW", "w", 87],
        ["KeyE", "e", 69],
        ["KeyR", "r", 82],
      ];
      if (customId && customSlot >= 0 && customSlot < slotKeys.length) {
        const [code, key, kc] = slotKeys[customSlot];
        // Recast as soon as the hit confirms the first cast. Capturing its hit still and removing the
        // training Drone can consume the remaining 10-second recast window on a slow browser.
        const checkRecast = async (): Promise<void> => {
          const p = await pdbg();
          const stage = p.stages[customId];
          if (!stage?.stage) {
            failures.push("the recast stage of the custom Program never showed on the bar");
            return;
          }
          const recast: Record<string, unknown> = { open: true, stage };
          recast.bar = await page.eval<string>("[...document.querySelectorAll('.abar-stage')].filter((e) => !e.classList.contains('hidden')).map((e) => e.textContent).join(' | ')");
          report.shotRecast = await page.shot("20-recast-open.png");
          await page.key(code, key, kc);
          const hasted = await waitUntil(async () => (await pdbg()).selfEffects.includes("haste"), 8000, 100);
          recast.hasted = hasted;
          recast.after = (await pdbg()).stages[customId];
          report.recast = recast;
          if (!hasted) failures.push("the recast stage (haste) did not take effect");
        };
        // The custom Program (targeted, 6 m) at a target 4.5 m ahead: in range, cast at once.
        const castCustom = await castAt(code, key, kc, customId, "16-cast-custom", 4.5, checkRecast);
        report.castCustom = castCustom;
        const customFailure = castFailure("the Program built in the editor", castCustom);
        if (customFailure) failures.push(customFailure);

        // Each phase starts on a clear approach outside cast range. Stopping on release must cancel
        // the first order, while the second must approach and cast on the same visible Drone.
        const queue: Record<string, unknown> = {};
        for (let phase = 0; phase < 2; phase++) {
          const name = phase === 0 ? "cancelTest" : "walkTest";
          if (!(await charged(customId))) {
            queue[name] = "no charge within 60 s";
            failures.push(`queued cast (${name}): no charge of the custom Program within 60 s`);
            continue;
          }
          const placed = await stageQueueTarget(stage, seat);
          if (!await page.eval<boolean>("window.__cyber.game().locked")) await page.key("KeyY", "y", 89);
          let alias = 0;
          if (placed) {
            await waitUntil(async () => {
              alias = await stage.run("first visible handle of queued target", ({ world }) =>
                getEntity(world, placed.id)?.alias[world.players[seat].team] ?? 0);
              return alias > 0;
            }, 5000, 100);
          }
          const target = await showTarget(placed, 10000, alias);
          if (!target) {
            queue[name] = placed ? "the training target was placed, but not on screen within 10 s" : "the Operative was offline";
            failures.push(`queued cast (${name}): ${String(queue[name])}`);
            await takeAway(placed);
            continue;
          }
          const castsBefore = (await pdbg()).cast?.predicted ?? 0;
          const hitsBefore = (await pdbg()).programHits.filter((h) => h.program === customId).length;
          await page.key(code, key, kc, "keyDown");
          // A network view can already contain the Drone while the rendered frame used for picking still lags behind.
          // Track it with the mouse until the preview identifies it as a valid target beyond cast range.
          const aimed = await waitUntil(async () => {
            const seen = (await dbg()).entities.find((e) => e.id === target.id && inView(e));
            if (!seen) return false;
            await page.mouse("mouseMoved", seen.sx, seen.sy);
            return page.eval<boolean>(`(() => { const a = window.__cyber.game().lastAim; return a?.target?.id === ${target.id} && a.reason === 'outOfRange'; })()`);
          }, 5000);
          const aim = (await pdbg()).lastAim;
          await page.key(code, key, kc, "keyUp");
          const queuedNow = (await pdbg()).queued;
          if (!aimed) failures.push(`queued cast (${name}): no out-of-range preview for Drone ${target.id}: ${JSON.stringify(aim)}`);
          if (phase === 0) {
            await page.key("KeyS", "s", 83);
            await sleep(400);
            const after = await pdbg();
            queue.cancelTest = { targetMetres: Number(placed?.distance.toFixed(1)), queuedAfterRelease: queuedNow, queuedAfterStop: after.queued, castsSent: (after.cast?.predicted ?? 0) - castsBefore, aim };
            if (queuedNow !== customId || after.queued !== null || (after.cast?.predicted ?? 0) !== castsBefore) failures.push(`queued cast and S: ${JSON.stringify(queue.cancelTest)}`);
          } else {
            await sleep(200);
            report.shotQueued = await page.shot("21-queued-cast.png");
            let hit = false;
            await waitUntil(async () => (hit = (await pdbg()).programHits.filter((h) => h.program === customId).length > hitsBefore), 15000, 150);
            const p = await pdbg();
            queue.walkTest = { targetMetres: Number(placed?.distance.toFixed(1)), queuedAfterRelease: queuedNow, castsSent: (p.cast?.predicted ?? 0) - castsBefore, hit, aim };
            if (queuedNow !== customId || !hit) failures.push(`queued cast did not walk into range and hit: ${JSON.stringify(queue.walkTest)}`);
          }
          await takeAway(placed);
        }
        report.queuedCast = queue;
      }
      // ---- Basic attack prediction: right clicks on enemy Drones that are in range, so the shot can leave at once.
      let rightClicks = 0;
      const rcUntil = Date.now() + 30000;
      while (rightClicks < 4 && Date.now() < rcUntil) {
        // Stop first and let the attack get ready, so that a click on a Drone in range can fire at once.
        await page.key("KeyS", "s", 83);
        await sleep(1100);
        const d = await dbg();
        const near = d.server?.alive
          ? d.entities.find((e) => e.team !== d.team && e.team !== "N" && e.kind === "drone" && Math.hypot(e.x - d.predicted.x, e.y - d.predicted.y) < 6.2 && e.sx > 150 && e.sx < WIDTH - 40 && e.sy > 120 && e.sy < HEIGHT - 260)
          : undefined;
        if (!near) {
          await sleep(250);
          continue;
        }
        await page.click(near.sx, near.sy, "right");
        rightClicks++;
        if (rightClicks === 1) {
          await sleep(30);
          report.shotPredictedShot = await page.shot("17-predicted-shot.png");
        }
        await sleep(400);
      }
      report.rightClickAttacks = rightClicks;
      // ---- More casts for the release-to-effect measurements: the Needle and the custom Program whenever one of
      // them has a charge, at an enemy Drone on screen or else 6 m ahead of the Operative, for up to 40 s.
      {
        const castable: [string, string, string, number][] = [];
        for (const id of ["needle", customId ?? ""]) {
          const slot = id ? (await pdbg()).slots.indexOf(id) : -1;
          if (slot >= 0 && slot < slotKeys.length) castable.push([id, ...slotKeys[slot]]);
        }
        const seriesUntil = Date.now() + 40000;
        let series = 0;
        while (series < 10 && Date.now() < seriesUntil && castable.length > 0) {
          const p = await pdbg();
          const d = await dbg();
          const ready = castable.find(([id]) => (p.programs.find((x) => x.id === id)?.charges ?? 0) > 0);
          if (!ready || !d.server?.alive) {
            await sleep(300);
            continue;
          }
          const drone = d.entities.find((e) => e.team !== d.team && e.team !== "N" && e.kind === "drone" && e.sx > 150 && e.sx < WIDTH - 40 && e.sy > 120 && e.sy < HEIGHT - 260);
          // The custom Program is targeted: it needs a Drone; the Needle may go at the ground.
          if (!drone && ready[0] !== "needle") {
            await sleep(300);
            continue;
          }
          const ground = drone ? null : await toScreen(d.predicted.x + (d.team === "A" ? 6 : -6), d.predicted.y);
          const tx = drone ? drone.sx : (ground as { x: number; y: number }).x;
          const ty = drone ? drone.sy : (ground as { x: number; y: number }).y;
          const [, code, key, kc] = ready;
          await page.mouse("mouseMoved", tx, ty);
          await sleep(30);
          await page.key(code, key, kc, "keyDown");
          await sleep(60);
          await page.key(code, key, kc, "keyUp");
          series++;
          await sleep(700);
        }
        report.castSeries = series;
      }
      // A still of Programs in play (zones, telegraphs, shots, wind-ups of the Program bots), when there are some.
      const holoUntil = Date.now() + 8000;
      while (Date.now() < holoUntil) {
        const p = await pdbg();
        if (p.holograms >= 2) {
          report.shotProgramsInPlay = await page.shot("18-programs-in-play.png");
          report.hologramsInStill = p.holograms;
          break;
        }
        await sleep(120);
      }
      // ---- The Uplink key (B), where every Operative holds the Uplink: a real key press in the match. Staged
      // (smokeTargets.ts, stageUplink): its charge if it has none, and a place 30 m or more from the base with no enemy
      // near, so that nothing breaks the channel by luck. The key, the prediction, the bar, the channel, the figure's
      // clip and the teleport are the client's and the core's own. Three tries at most.
      if (innateUplink) {
        const up: Record<string, unknown> = { id: innateUplink.id };
        const tries: Record<string, unknown>[] = [];
        up.tries = tries;
        let home = false;
        for (let attempt = 0; attempt < 3 && !home; attempt++) {
          const t: Record<string, unknown> = {};
          tries.push(t);
          const spot = await stageUplink(stage, seat, innateUplink.id);
          t.spot = spot;
          if (!spot) {
            t.result = "no place without enemies, or the Operative offline";
            await sleep(3000);
            continue;
          }
          // The client shows the set-down and the charge (the bar's slot without a sweep).
          const ready = await waitUntil(async () => {
            const [d, p] = await Promise.all([dbg(), pdbg()]);
            return !!d.server && Math.hypot(d.server.x - spot.x, d.server.y - spot.y) < 1.5 && (p.uplink?.charges ?? 0) >= 1 && p.uplink?.bar?.sweep === "" && p.casting === null;
          }, 6000, 100);
          const before = await pdbg();
          t.barReady = before.uplink?.bar;
          if (!ready) {
            t.result = "the set-down or the charge did not show within 6 s";
            continue;
          }
          if (attempt === 0) up.shotReady = await page.shot("28-uplink-slot.png");
          const from = (await dbg()).server ?? { x: spot.x, y: spot.y };
          await page.key("KeyB", "b", 66);
          // The key starts the prediction immediately, but the action bar draws the spent charge in the next frame.
          await page.eval("new Promise(resolve => requestAnimationFrame(resolve))");
          const after = await pdbg();
          // In the frames after the key: the own channel is predicted as the Uplink, its slot shows the charge spent.
          t.predicted = after.ownChannel;
          t.barAfterKey = after.uplink?.bar;
          if (attempt === 0) up.shotChannel = await page.shot("28-uplink-channel.png");
          let serverChannel = false;
          await waitUntil(async () => {
            const c = (await pdbg()).casting;
            return (serverChannel = c !== null && c.kind === "channel" && c.program === innateUplink.id);
          }, 3000, 60);
          t.serverChannel = serverChannel;
          const own = (await page.eval<{ figures: { seat: number; clip: string | null; placeholder: boolean }[] }>("JSON.parse(JSON.stringify(window.__cyber.game().assetDebug()))")).figures.find((f) => f.seat === seat);
          t.figureClip = own ? (own.placeholder ? "placeholder body" : own.clip) : null;
          home = await waitUntil(async () => (await pdbg()).inBase, 9000, 150);
          const end = await dbg();
          t.home = home;
          t.movedMetres = end.server ? Number(Math.hypot(end.server.x - from.x, end.server.y - from.y).toFixed(1)) : null;
          t.result = home ? "home" : (await pdbg()).casting === null ? "the channel ended without the teleport (interrupted?)" : "still channelling after 9 s";
        }
        report.uplinkKey = up;
        const last = tries[tries.length - 1] ?? {};
        if (!home) failures.push(`the Uplink key did not take the Operative home in ${tries.length} tries: ${JSON.stringify(last)}`);
        else {
          if (last.predicted !== "uplink") failures.push(`the Uplink key: the own channel was not predicted as the Uplink (${String(last.predicted)})`);
          // The flash lasts 260 ms and is only recorded; the spent charge stays until the server's state catches up.
          const bar = last.barAfterKey as { charges?: string; className?: string } | undefined;
          if (!bar || bar.charges !== "0") failures.push(`the Uplink key: its slot did not show the charge spent (${JSON.stringify(bar)})`);
          if (!last.serverChannel) failures.push("the Uplink key: the server never showed the channel of the Uplink");
          if (last.figureClip !== "uplink" && last.figureClip !== "placeholder body") failures.push(`the Uplink key: the own figure played ${String(last.figureClip)}, not the Uplink clip`);
          if (typeof last.movedMetres !== "number" || last.movedMetres < 20) failures.push(`the Uplink key: the Operative moved only ${String(last.movedMetres)} m`);
        }
      } else {
        report.uplinkKey = "innate Uplink disabled for this match";
      }
      report.programState = await pdbg();
    } finally {
      // The Operative is on its own again (the death recap below needs that), and no training target is left.
      stopKeepAlive();
      for (const s of staged) await removeTarget(stage, s.target as Target | null);
      report.stageLog = stage.log.slice();
    }

    // ---- Figures, sound and loading (M6).
    await assetsPhase();
    await checkFirstWave(page, report, failures);

    // ---- Death recap: walk into the enemy base until the defences take the Operative offline.
    {
      const d0 = await dbg();
      const enemyCore = MAP === "district" ? { x: d0.team === "A" ? 228 : 12, y: 75 } : { x: d0.team === "A" ? 232 : 8, y: 41 };
      const mm2 = await page.eval<{ x: number; y: number; w: number; h: number }>(
        "(() => { const r = document.querySelector('.minimap').getBoundingClientRect(); return { x: r.left, y: r.top, w: r.width, h: r.height }; })()",
      );
      const size = MAP === "district" ? { w: 240, h: 150 } : { w: 240, h: 82 };
      const recapUntil = Date.now() + 90000;
      let recapSeen = false;
      while (Date.now() < recapUntil && !recapSeen) {
        await page.click(mm2.x + (enemyCore.x / size.w) * mm2.w, mm2.y + (enemyCore.y / size.h) * mm2.h, "right");
        for (let k = 0; k < 20 && !recapSeen; k++) {
          await sleep(150);
          recapSeen = await page.eval<boolean>("!!document.querySelector('.recap') && !document.querySelector('.recap').classList.contains('hidden')");
          // On the way the enemy's Programs come at the Operative: a still of the first holograms in play.
          if (!report.shotProgramsInPlay) {
            const n = (await pdbg()).holograms;
            if (n >= 1) {
              report.shotProgramsInPlay = await page.shot("18-programs-in-play.png");
              report.hologramsInStill = n;
            }
          }
        }
      }
      report.recapSeen = recapSeen;
      if (recapSeen) {
        await sleep(200);
        report.shotRecap = await page.shot("19-death-recap.png");
        report.recap = (await pdbg()).recap;
      }
    }

    const stats = await page.eval<Record<string, unknown>>("JSON.parse(JSON.stringify(window.__cyber.game().stats))");
    const net = await page.eval<Record<string, unknown>>("JSON.parse(JSON.stringify(window.__cyber.net.stats))");
    report.clientStats = stats;
    report.corrections = (await dbg()).corrections;
    const recent = (net.recent as number[]) ?? [];
    report.viewMessages = {
      count: net.viewMessages,
      averageBytes: Math.round((net.viewBytes as number) / Math.max(1, net.viewMessages as number)),
      recentAverageBytes: Math.round(recent.reduce((a, b) => a + b, 0) / Math.max(1, recent.length)),
      maxBytes: net.maxViewBytes,
      keyframes: net.keyMessages,
      keyframeBytes: net.keyBytes,
    };
    const median = (xs: number[]): number => {
      const s = xs.slice().sort((a, b) => a - b);
      return s.length ? Number(s[Math.floor(s.length / 2)].toFixed(1)) : NaN;
    };
    const inputToFrame = stats.inputToFrame as number[];
    const summary = (xs: number[]): { median: number; max: number; samples: number } => ({ median: median(xs), max: xs.length ? Number(Math.max(...xs).toFixed(1)) : NaN, samples: xs.length });
    report.latency = {
      inputToFrameMs: { median: median(inputToFrame), max: Number(Math.max(...inputToFrame).toFixed(1)), samples: inputToFrame.length },
      ackMs: { median: median(stats.ackMs as number[]) },
      inputToServerMoveMs: (stats.inputToServerMove as number[]).map((x) => Number(x.toFixed(1))),
      castKeyToPreviewMs: summary(stats.castKeyToPreview as number[]),
      castReleaseToConfirmMs: summary(stats.castReleaseToConfirm as number[]),
      castReleaseToServerEventMs: summary(stats.castReleaseToServer as number[]),
      castReleaseToDrawnMs: summary(stats.castReleaseToDrawn as number[]),
      castReleaseToEffectMs: summary(stats.castReleaseToEffect as number[]),
      castReleaseToObjectMs: summary(stats.castReleaseToObject as number[]),
      attackClickToPredictedShotMs: summary(stats.attackClickToShot as number[]),
      attackClickToServerShotMs: summary(stats.attackClickToServerShot as number[]),
    };
    } // play
    report.consoleErrors = page.consoleErrors;
    report.consoleWarnings = page.consoleWarnings;
    report.serverLog = serverLog;
    const errors = MISSING ? page.consoleErrors.filter((e) => !/missing\/|404/.test(e)) : page.consoleErrors;
    if (errors.length > 0) failures.push(`${errors.length} console error(s)`);
    if (MISSING) {
      report.missingWarnings = page.consoleWarnings.filter((w) => /unavailable/.test(w));
      if ((report.missingWarnings as string[]).length < 2) failures.push(`expected one console line per missing file: ${JSON.stringify(page.consoleWarnings)}`);
    }
    await page.eval("window.__cyber.net.close()");
  } catch (err) {
    failures.push(err instanceof Error ? err.message : String(err));
  } finally {
    try {
      await cdp?.send("Browser.close");
      await Promise.race([bidiClient?.send("browser.close"), sleep(3000)]);
    } catch {
      // the process is killed below anyway
    }
    cdp?.close();
    bidiClient?.close();
    // Chromium runs in its own process group: the whole group (GPU, renderer, crash handler) is stopped, not just
    // the browser process, so nothing keeps running or writing into the profile after the run.
    const group = (signal: NodeJS.Signals): void => {
      if (!chrome?.pid) return;
      try {
        process.kill(-chrome.pid, signal);
      } catch {
        // already gone
      }
    };
    if (chrome) {
      if (chrome.exitCode === null) await Promise.race([new Promise((r) => chrome?.once("exit", r)), sleep(3000)]);
      group("SIGTERM");
      await sleep(500);
      group("SIGKILL");
    }
    await server?.close();
    try {
      rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
    } catch (err) {
      failures.push(`could not remove ${tmp}: ${err instanceof Error ? err.message : String(err)}`);
    }
  }
  report.failures = failures;
  report.serverLog = serverLog;
  const reportName = TAG ? `smoke-report-${TAG}.json` : OBJECTIVES_ONLY ? `smoke-report-objectives${GPU ? "-gpu" : ""}.json` : WORLD_ONLY ? `smoke-report-world${MAP === "district" ? "" : `-${MAP}`}${GPU ? "-gpu" : ""}.json` : MISSING ? "smoke-report-missing.json" : ASSETS_ONLY ? (GPU ? "smoke-report-assets-gpu.json" : "smoke-report-assets.json") : END_ONLY ? "smoke-report-end.json" : MODELS ? "smoke-report-models.json" : FIREFOX ? "smoke-report-firefox.json" : GPU ? "smoke-report-gpu.json" : "smoke-report.json";
  writeFileSync(join(shotsDir, reportName), JSON.stringify(report, null, 2) + "\n");
  console.log(JSON.stringify({ ...report, serverLog: undefined, consoleWarnings: (report.consoleWarnings as string[] | undefined)?.length }, null, 2));
  if (failures.length > 0) {
    console.log(`SMOKE FAILED: ${failures.join("; ")}`);
    return 1;
  }
  console.log("smoke passed");
  return 0;
}

process.exitCode = await run();
if (!process.exitCode && !process.env.SMOKE_ONLY && !END_ONLY && !MISSING && !FIREFOX) {
  const shop = spawnSync(process.execPath, [join(here, "look.ts")], {
    stdio: "inherit",
    env: { ...process.env, LOOK_UI: "1", LOOK_SHOP_DEEP: "sweep", LOOK_BUILD: "0", LOOK_DIST: DIST,
      LOOK_OUT: join(shotsDir, "shop"), LOOK_ONLY: "08", LOOK_GPU: GPU ? "1" : "0", LOOK_SCRIPT: "0" },
  });
  process.exitCode = shop.status ?? 1;
}
