// The look pass's reference stills: ten fixed set-ups from the running game, staged the same way every run, plus
// a fight video and a frame-rate measurement. Headless Chromium on the GPU, no window, no sound.
//
//   node packages/client/scripts/look.ts
//   LOOK_TAG=before|pass1|...   folder under shots/look/ (default "now")
//   LOOK_ONLY=03,04             only these stills (numbers); the match is still played up to them
//   LOOK_SHOP_DEEP=stills|steps|sweep   deep sheet stills, deep transactions, or the full shop sweep
//   LOOK_OUT=dir                 destination for stills and report
//   LOOK_BUILD=0                serve the last build of LOOK_DIST without building
//   LOOK_VIDEO=0, LOOK_BENCH=0  skip the video / the benchmark
//   LOOK_GPU=0                  SwiftShader instead of the GPU
//   LOOK_UI=1                   only the interface stills (lobby, room, shop, editor, HUD, scoreboard), about a minute
//   LOOK_WIDTH=1920 LOOK_HEIGHT=1080   interface viewport (defaults to 1280 x 720)
//   LOOK_HUD=1                  capture additional HUD states
//   LOOK_UI=1 LOOK_TRANSIENT=1  capture transient text combinations at 1920 × 1080 and 1280 × 720
//   LOOK_TRANSIENT=backstreet   include the Backstreet onboarding states
//   LOOK_TRANSIENT_CHECK=1      fail on overlapping or missing transient text
//   LOOK_SCRIPT=0               leave the match without a loaded script
//   LOOK_SCRIPT=assist-combo    load that example package instead of assist-orbwalk
//   LOOK_KEY=Space              press this key (KeyboardEvent.code: Space or KeyA..KeyZ) just before the team-fight still
//   LOOK_WORLD_SURVEY=district|backstreet   record each road and yard at both zoom limits under LOOK_TAG
//   LOOK_POINTER=1              quick play and a real Pointer Lock interaction pass
//   LOOK_FULLSCREEN=1           fullscreen round trip and shop shortcuts
//   LOOK_SHOP_BUTTONS=1         the buttons inside the shop's rows, each pressed once, a still and the server's state after each
//   LOOK_FIGURE=lux             the Operative picked in the room (default hush)
//   LOOK_QUERY=light=bright     extra address parameters of the page
//   LOOK_AB=materials,shadows   each framed still also with these switched off (<name>-plain.png), same frame
//
// Staging goes through the match server's test hook at a window boundary (as scripts/smokeObjectives.ts does): the
// own Operative and the bots are put where the still needs them, waves are created with the core's own createDrone,
// Credits are granted with the core's grantCredits. Rules are untouched; the balance patch only moves the Relay's
// opening forward. What is staged is listed in report.json.
import type { ChildProcess } from "node:child_process";
import { spawn, spawnSync } from "node:child_process";
import { cpSync, existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { build } from "vite";
import { WebSocket } from "ws";
import type { Entity } from "@cyberlane/sim";
import { applyDamage, createDrone, dropPickup, getEntity, grantCredits } from "@cyberlane/sim";
import type { RunningServer } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { captureHudStates, type StageMatch } from "./lookHud.ts";
import { recordSurvey } from "./worldSurvey/record.ts";
import { subjectPosition } from "./worldSurvey/grid.ts";
import { lookPointer } from "./lookPointer.ts";
import { lookFullscreen } from "./lookFullscreen.ts";
import { captureTransientStates } from "./lookTransients.ts";
import { lookShopDeep } from "./lookShopDeep.ts";
import { lookShopButtons } from "./lookShopButtons.ts";
import { runShopSweep } from "./lookShopSweep.ts";

const here = dirname(fileURLToPath(import.meta.url));
const clientDir = join(here, "..");
const repo = join(clientDir, "..", "..");
const TAG = process.env.LOOK_TAG ?? "now";
const outDir = process.env.LOOK_OUT ?? join(clientDir, "shots", "look", TAG);
const DIST = process.env.LOOK_DIST ?? join(repo, "tmp", "look-dist");
const ONLY = process.env.LOOK_ONLY ? new Set(process.env.LOOK_ONLY.split(",")) : null;
const GPU = process.env.LOOK_GPU !== "0";
const W = 1600;
const H = 900;
const UW = Number(process.env.LOOK_WIDTH ?? 1280);
const UH = Number(process.env.LOOK_HEIGHT ?? 720);
const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

type Job = { fn: (m: StageMatch) => unknown; resolve: (v: unknown) => void; reject: (e: unknown) => void };
const jobs: Job[] = [];
const staged: string[] = [];
/** Runs every boundary until cleared: keeps a staged scene in place (e.g. a fight that should last for the video). */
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
  staged.push(what);
  return new Promise<T>((resolve, reject) => {
    const t = setTimeout(() => reject(new Error(`stage: no boundary within 10 s for "${what}"`)), 10000);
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

class Cdp {
  private id = 0;
  private readonly pending = new Map<number, { resolve: (v: unknown) => void; reject: (e: Error) => void }>();
  readonly listeners: ((method: string, params: Record<string, unknown>) => void)[] = [];
  session = "";
  readonly errors: string[] = [];
  private loaded = false;
  private readonly ws: WebSocket;
  private constructor(ws: WebSocket) {
    this.ws = ws;
    ws.once("close", () => {
      for (const request of this.pending.values()) request.reject(new Error("Chromium disconnected"));
      this.pending.clear();
    });
    ws.on("message", (data) => {
      const msg = JSON.parse(String(data)) as { id?: number; result?: unknown; error?: { message: string }; method?: string; params?: Record<string, unknown> };
      if (msg.id !== undefined) {
        const p = this.pending.get(msg.id);
        if (!p) return;
        this.pending.delete(msg.id);
        if (msg.error) p.reject(new Error(msg.error.message));
        else p.resolve(msg.result);
      } else if (msg.method) {
        const params = msg.params ?? {};
        if (msg.method === "Page.loadEventFired") this.loaded = true;
        if (msg.method === "Runtime.exceptionThrown") this.errors.push(JSON.stringify(params).slice(0, 400));
        if (msg.method === "Runtime.consoleAPICalled" && params.type === "error") this.errors.push((params.args as { value?: unknown; description?: string }[]).map((a) => a.value ?? a.description ?? "").join(" ").slice(0, 400));
        for (const l of this.listeners) l(msg.method, params);
      }
    });
  }
  static async open(url: string): Promise<Cdp> {
    const ws = new WebSocket(url, { perMessageDeflate: false, maxPayload: 256 * 1024 * 1024 });
    await new Promise<void>((resolve, reject) => {
      ws.once("open", () => resolve());
      ws.once("error", reject);
    });
    const c = new Cdp(ws);
    const { targetId } = await c.send<{ targetId: string }>("Target.createTarget", { url: "about:blank" });
    const { sessionId } = await c.send<{ sessionId: string }>("Target.attachToTarget", { targetId, flatten: true });
    c.session = sessionId;
    return c;
  }
  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}): Promise<T> {
    if (this.ws.readyState !== WebSocket.OPEN) return Promise.reject(new Error("Chromium disconnected"));
    const id = ++this.id;
    const msg: Record<string, unknown> = { id, method, params };
    if (this.session) msg.sessionId = this.session;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      this.ws.send(JSON.stringify(msg));
    });
  }
  async navigate(url: string): Promise<void> {
    this.loaded = false;
    await this.send("Page.navigate", { url });
    const until = Date.now() + 30000;
    while (!this.loaded) {
      if (Date.now() > until) throw new Error("page did not load");
      await sleep(50);
    }
  }
  async eval<T>(expression: string): Promise<T> {
    const r = await this.send<{ result: { value?: T }; exceptionDetails?: { text: string; exception?: { description?: string } } }>("Runtime.evaluate", { expression, returnByValue: true, awaitPromise: true, userGesture: true });
    if (r.exceptionDetails) throw new Error(`page: ${r.exceptionDetails.exception?.description ?? r.exceptionDetails.text}\n  in: ${expression.slice(0, 200)}`);
    return r.result.value as T;
  }
  async waitFor(expression: string, ms: number, what: string): Promise<boolean> {
    const until = Date.now() + ms;
    for (;;) {
      if (await this.eval<boolean>(`(() => { try { return !!(${expression}); } catch { return false; } })()`)) return true;
      if (Date.now() > until) {
        console.log(`  (timed out waiting for ${what})`);
        return false;
      }
      await sleep(120);
    }
  }
  async size(w: number, h: number): Promise<void> {
    await this.send("Emulation.setDeviceMetricsOverride", { width: w, height: h, deviceScaleFactor: 1, mobile: false });
    await this.eval("window.dispatchEvent(new Event('resize'))");
    await sleep(350);
  }
  async mouse(type: "mousePressed" | "mouseReleased" | "mouseMoved", x: number, y: number, button: "left" | "right" | "none" = "none"): Promise<void> {
    await this.send("Input.dispatchMouseEvent", { type, x, y, button, buttons: button === "left" ? 1 : button === "right" ? 2 : 0, clickCount: type === "mouseMoved" ? 0 : 1 });
  }
  async click(x: number, y: number, button: "left" | "right" = "left"): Promise<void> {
    await this.mouse("mouseMoved", x, y);
    await this.mouse("mousePressed", x, y, button);
    await this.mouse("mouseReleased", x, y, button);
  }
  async clickEl(selector: string): Promise<boolean> {
    const p = await this.eval<{ x: number; y: number } | null>(`(() => { const e = document.querySelector(${JSON.stringify(selector)}); if (!e) return null; e.scrollIntoView({ block: "center" }); const b = e.getBoundingClientRect(); return { x: b.left + b.width / 2, y: b.top + b.height / 2 }; })()`);
    if (!p) return false;
    await this.click(p.x, p.y);
    await sleep(120);
    return true;
  }
  async key(code: string, key: string, keyCode: number, type: "keyDown" | "keyUp" | "press" = "press"): Promise<void> {
    const ev = { code, key, windowsVirtualKeyCode: keyCode, nativeVirtualKeyCode: keyCode };
    if (type !== "keyUp") await this.send("Input.dispatchKeyEvent", { type: "keyDown", ...ev, ...(key === "Enter" ? { text: "\r" } : {}) });
    if (type !== "keyDown") await this.send("Input.dispatchKeyEvent", { type: "keyUp", ...ev });
  }
}

let chromePid: number | undefined;
let tmp: string | undefined;
function cleanup(): void {
  if (chromePid) {
    try {
      process.kill(-chromePid, "SIGKILL");
    } catch {
      // gone
    }
  }
  if (tmp) rmSync(tmp, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
}
for (const sig of ["SIGINT", "SIGTERM"] as const) process.on(sig, () => (cleanup(), process.exit(130)));

function findChrome(): string {
  for (const c of [process.env.CHROME, "/run/current-system/sw/bin/chromium", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/google-chrome"]) if (c && existsSync(c)) return c;
  throw new Error("no Chromium found; set CHROME");
}

async function run(): Promise<number> {
  mkdirSync(outDir, { recursive: true });
  tmp = mkdtempSync(join(tmpdir(), "shop-look-"));
  const report: Record<string, unknown> = { tag: TAG, renderer: GPU ? "ANGLE/Vulkan" : "SwiftShader", stills: {} as Record<string, string> };
  const stills = report.stills as Record<string, string>;
  let server: RunningServer | null = null;
  let chrome: ChildProcess | null = null;
  try {
    if (process.env.LOOK_BUILD !== "0") {
      console.log("building ...");
      await build({ configFile: join(clientDir, "vite.config.ts"), logLevel: "warn", build: { outDir: DIST, emptyOutDir: true } });
    }
    // The Relay opens at 0:40 and takes 14 s to capture, so one run reaches it; nothing else differs from content/.
    const contentDir = join(tmp, "content");
    cpSync(join(repo, "content"), contentDir, { recursive: true });
    const balPath = join(contentDir, "balance.json");
    const bal = JSON.parse(readFileSync(balPath, "utf8")) as { objectives: { relay: Record<string, unknown> } };
    bal.objectives.relay.firstSeconds = 40;
    bal.objectives.relay.captureSeconds = 14;
    writeFileSync(balPath, JSON.stringify(bal, null, 2));
    report.balancePatch = { relayFirstSeconds: 40, relayCaptureSeconds: 14 };
    server = await startServer({ port: 0, speed: 1, staticDir: DIST, logDir: join(tmp, "logs"), log: message => { if (message.includes("internal error")) console.error(message); }, contentDir, hooks: { boundary: hook as never } });

    const gpuArgs = GPU ? ["--enable-gpu", "--use-angle=vulkan", "--enable-features=Vulkan", "--ignore-gpu-blocklist"] : ["--use-angle=swiftshader", "--enable-unsafe-swiftshader"];
    chrome = spawn(
      findChrome(),
      ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${join(tmp, "profile")}`, "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--mute-audio", "--hide-scrollbars", "--disable-background-timer-throttling", "--disable-renderer-backgrounding", "--disable-backgrounding-occluded-windows", `--window-size=${W},${H}`, ...gpuArgs, "about:blank"],
      { stdio: ["ignore", "ignore", "pipe"], detached: true },
    );
    chromePid = chrome.pid;
    const wsUrl = await new Promise<string>((resolve, reject) => {
      let buf = "";
      const t = setTimeout(() => reject(new Error("Chromium did not report its DevTools address")), 30000);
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
    const page = await Cdp.open(wsUrl);
    await page.send("Runtime.enable");
    await page.send("Page.enable");
    await page.send("Emulation.setFocusEmulationEnabled", { enabled: true });
    await page.send("Emulation.setDeviceMetricsOverride", { width: UW, height: UH, deviceScaleFactor: 1, mobile: false });

    const shot = async (name: string): Promise<void> => {
      const num = name.slice(0, 2);
      if (ONLY && !ONLY.has(num)) return;
      const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
      const file = join(outDir, `${name}.png`);
      writeFileSync(file, Buffer.from(r.data, "base64"));
      stills[name] = relative(clientDir, file);
      console.log(`  ${name}.png`);
    };
    const g = "window.__cyber.game()";
    const cam = (x: number, y: number, d: number | null = null): Promise<void> => page.eval(`${g}.debugCamera(${x}, ${y}, ${d === null ? "null" : d})`);
    const framed = async (name: string,x: number,y: number) => {
      // The relocation camera may glide after the server acknowledges a staged teleport.
      await cam(x,y);
      await page.eval("new Promise(r => requestAnimationFrame(() => requestAnimationFrame(r)))");
      const ab = (process.env.LOOK_AB ?? "").split(",").filter(Boolean).map(what => what === "shadows" ? "debugShadows" : "debugMaterials");
      if (ab.length && (!ONLY || ONLY.has(name.slice(0, 2)))) {
        // Both halves show one moment: with the frame callbacks held, the canvas is drawn twice within one task (no
        // server message can arrive between them) and each drawing is laid over the canvas for its still.
        await page.eval(`(() => {
          const raf = window.requestAnimationFrame;
          const held = [];
          window.requestAnimationFrame = cb => held.push(cb);
          window.__lookHold = { held, raf };
        })()`);
        await sleep(120);
        await page.eval(`(() => {
          const game = ${g}, hold = window.__lookHold, canvas = game.renderer.domElement;
          const draw = on => {
            for (const hook of ${JSON.stringify(ab)}) game[hook](on);
            const stamp = performance.now();
            for (const cb of hold.held.splice(0)) cb(stamp);
            return canvas.toDataURL("image/png");
          };
          // The page clock stands still for the pair, or encoding the first drawing would let the match run on.
          const clock = performance.now, at = performance.now();
          performance.now = () => at;
          hold.frames = [draw(false), draw(true)];
          performance.now = clock;
          const box = canvas.getBoundingClientRect();
          const still = document.createElement("img");
          still.style.cssText = "position:fixed;pointer-events:none;left:" + box.left + "px;top:" + box.top + "px;width:" + box.width + "px;height:" + box.height + "px";
          canvas.parentNode.insertBefore(still, canvas.nextSibling);
          hold.still = still;
        })()`);
        for (const [i, file] of [`${name}-plain`, name].entries()) {
          await page.eval(`new Promise(done => { const s = window.__lookHold.still; s.onload = () => done(true); s.src = window.__lookHold.frames[${i}]; })`);
          await sleep(150);
          await shot(file);
        }
        await page.eval(`(() => {
          const hold = window.__lookHold;
          hold.still.remove();
          window.requestAnimationFrame = hold.raf;
          for (const cb of hold.held.splice(0)) window.requestAnimationFrame(cb);
        })()`);
        return;
      }
      await shot(name);
    };

    // ---- 01 lobby, 02 room with the figure picker (1280 x 720)
    const pointerPass = process.env.LOOK_POINTER === "1";
    const transientPass = process.env.LOOK_TRANSIENT;
    const survey = process.env.LOOK_WORLD_SURVEY;
    if (survey) await page.send("Page.addScriptToEvaluateOnNewDocument", {
      source: "performance.setResourceTimingBufferSize(16000)",
    });
    const onboarding = transientPass === "backstreet";
    await page.navigate(`${server.httpUrl}?mute=1${process.env.LOOK_QUERY ? `&${process.env.LOOK_QUERY}` : ""}`);
    await page.waitFor("window.__cyber && window.__cyber.net.status === 'open' && document.querySelector('.lobby-create') && document.querySelector('.lobby-mode option')", 20000, "lobby");
    await page.eval(`(() => {
      const n = document.querySelector('.lobby-name'); n.value = 'Kestrel'; n.dispatchEvent(new Event('input'));
      const m = document.querySelector('.lobby-mode'); m.value = '${onboarding || survey === "backstreet" ? "2v2" : "4v4"}'; m.dispatchEvent(new Event('change'));
      const p = document.querySelector('.lobby-map'); p.value = '${onboarding || survey === "backstreet" ? "backstreet" : "district"}'; p.dispatchEvent(new Event('change'));
    })()`);
    await sleep(500);
    await shot("01-lobby");
    const scriptExpected = process.env.LOOK_SCRIPT !== "0";
    if (scriptExpected) {
      await page.clickEl(".scripts-summary");
      const example = `[data-script-use="example:${process.env.LOOK_SCRIPT || "assist-orbwalk"}"]`;
      if (!await page.waitFor(`document.querySelector('${example}')`, 30000, "the script list")) throw new Error(`${example} missing`);
      await page.clickEl(example);
      await sleep(400);
      await page.eval("document.querySelector('.scripts-summary')?.scrollIntoView({ block: 'start' })");
      await shot("13-lobby-scripts");
      await page.clickEl(".scripts-summary");
    }
    if (pointerPass) {
      report.checks = await lookPointer(page, shot, scriptExpected);
      report.pageErrors = page.errors;
      writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
      return page.errors.length ? 1 : 0;
    }
    await page.clickEl(".menu-tile-settings summary");
    await page.eval("document.querySelector('.menu-tile-settings')?.scrollIntoView({ block: 'end' })");
    await shot("17-lobby-settings");
    // The match stills below use absolute DevTools coordinates.
    await page.eval("(() => { const capture = document.querySelector('.menu-tile-settings input'); if (capture.checked) capture.click(); })()");
    await page.clickEl(".menu-tile-settings summary");
    await page.clickEl(".menu-tile-keys summary");
    await page.eval("document.querySelector('.menu-tile-keys')?.scrollIntoView({ block: 'end' })");
    await shot("17-lobby-keys");
    await page.clickEl(".menu-tile-keys summary");
    await page.eval("document.querySelector('.lobby-create').click()");
    await page.waitFor("window.__cyber.room && document.querySelector('.lobby-start')", 8000, "room");
    await page.waitFor("document.querySelectorAll('.figure-tile').length === 10 && [...document.querySelectorAll('.figure-portrait')].every((i) => i.complete && i.naturalWidth > 0)", 15000, "portraits");
    await page.clickEl(`.figure-tile[data-figure="${process.env.LOOK_FIGURE ?? "hush"}"]`);
    await sleep(500);
    if (await page.eval<boolean>("document.querySelector('.figure-scene')?.dataset.stageMode !== 'art' || !!document.querySelector('.figure-scene canvas')")) {
      throw new Error("Room stage must render stage painting with no 3D canvas while stage3d is off");
    }
    await page.eval("(() => { window.scrollTo(0, 0); const l = document.querySelector('.lobby'); if (l) l.scrollTop = 0; })()");
    await sleep(300);
    await shot("02-room-figures");

    // ---- the match
    await page.eval("document.querySelector('.lobby-start').click()");
    await page.waitFor(`window.__cyber.inGame && ${g} && ${g}.debug().tick > 10`, 120000, "match");
    const info = await page.eval<{ seat: number; team: "A" | "B"; roster: { seat: number; team: "A" | "B" }[] }>(`(() => { const m = ${g}.match; return { seat: m.seat, team: m.team, roster: m.roster.map((r) => ({ seat: r.seat, team: r.team })) }; })()`);
    const mine = info.team;
    const myTeam = mine === "A" ? 0 : 1;
    const side = (x: number): number => (mine === "A" ? x : 240 - x);
    const fwd = mine === "A" ? 1 : -1;
    const self = (m: StageMatch): Entity => getEntity(m.world, m.world.players[info.seat].entityId) as Entity;
    const op = (m: StageMatch, seat: number): Entity => getEntity(m.world, m.world.players[seat].entityId) as Entity;
    // Everyone can afford Programs from the first second: the fights of the stills then have casts in them.
    await stage("2,500 Credits for every seat at the start (the bots buy their Programs at once)", (m) => {
      for (const p of m.world.players) grantCredits(m.world, p.seat, 2500, "passive");
    }).catch((e) => console.log(`  (credits not granted: ${String(e).slice(0, 120)})`));
    await page.waitFor(`(() => { const a = ${g}.assetDebug(); return a.library === null || (Object.keys(a.library).length > 0 && Object.values(a.library).every((f) => f.state === 'ready' || f.state === 'failed')); })()`, 90000, "figures");
    await page.waitFor(`${g}.worldDebug().kit !== null`, 60000, "the kit map");
    await sleep(1200);

    if (survey) {
      const { map, grid } = await stage("survey map", m => ({ map: m.ctx.map, grid: m.ctx.grid }));
      if (map.id !== survey) throw new Error("Unexpected survey map " + map.id);
      let focus = subjectPosition(grid, map.bases[0].x, map.bases[0].y);
      standing = m => {
        const actor = self(m);
        actor.vulnerable = false;
        // The pit chapter shows its resident while keeping the same archived route and both camera heights.
        const pit = m.world.wrecker;
        if (pit.entityId && pit.respawnTick > m.world.tick) pit.respawnTick = m.world.tick;
        put(actor, focus.x, focus.y);
        for (const entity of m.world.entities) {
          if (entity.subtype === "core") entity.hp = entity.maxHp;
        }
      };
      await recordSurvey(map,page,join(outDir,map.id), async (x,y,zoom) => {
        focus = subjectPosition(grid,x,y);
        await cam(x,y,zoom);
        return focus;
      });
      return 0;
    }

    if (process.env.LOOK_FULLSCREEN) {
      report.fullscreen = await lookFullscreen(page, shot, UW, UH, process.env.LOOK_FULLSCREEN === "baseline");
      report.pageErrors = page.errors;
      writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
      return page.errors.length ? 1 : 0;
    }

    // ---- 08 character-sheet shop, 09 editor, 10 match HUD with the script panel
    await page.key("KeyP", "p", 80);
    await page.waitFor("document.querySelector('.shop') && !document.querySelector('.shop').classList.contains('hidden')", 4000, "shop");
    if (!await page.waitFor("document.querySelector('.character-stage img')?.naturalWidth > 0", 10000, "operative stage image")) throw new Error("Shop stage image missing");
    if (await page.eval<string>("document.querySelector('.character-stage')?.dataset.stageMode ?? ''") !== "art") {
      throw new Error("Shop stage must stay on static stage image while stage3d is off");
    }
    await shot("08-shop-character");
    if (process.env.LOOK_SHOP_BUTTONS === "1") {
      const server = () => stage("the seat's Credits and build", (m) => {
        const p = m.world.players[info.seat];
        return { credits: p.credits, programs: p.build.programs.map((d) => d.id), augments: Object.fromEntries(Object.entries(p.build.augments).filter(([, n]) => n > 0)) };
      });
      report.shopButtons = await lookShopButtons(page, shot, server, g);
      writeFileSync(join(outDir, "report.json"), JSON.stringify({ ...report, errors: page.errors }, null, 2));
      return page.errors.length ? 1 : 0;
    }
    if (process.env.LOOK_SHOP_DEEP) {
      // The full catalogue can outlast a bot match. Keep the bases standing throughout the purchase checks.
      standing = m => {
        for (const structure of m.world.structures) if (structure.alive) structure.hp = structure.maxHp;
      };
      if (process.env.LOOK_SHOP_DEEP === "sweep") {
        const sweep = await runShopSweep(page, g, async () => {
          await stage("fund catalogue sweep", m => { m.world.players[info.seat].credits = 100000; });
        });
        if (sweep.failures.length) throw new Error(sweep.failures.join("\n"));
        report.shopSweep = sweep;
      }
      await lookShopDeep(page, stage, info.seat, shot, ["sweep", "steps"].includes(process.env.LOOK_SHOP_DEEP));
      writeFileSync(join(outDir, "report.json"), JSON.stringify({ ...report, errors: page.errors }, null, 2));
      return page.errors.length ? 1 : 0;
    }
    if (process.env.LOOK_UI === "1" && transientPass !== "1" && !onboarding && process.env.LOOK_SHOP_SWEEP !== "0") {
      const sweep = await runShopSweep(page, g, async () => {
        await stage("sweep credits", m => { m.world.players[info.seat].credits = Math.max(m.world.players[info.seat].credits, 6000); });
      });
      report.shopSweep = sweep;
      if (sweep.failures.length > 0) throw new Error("Shop sweep failed:\n" + sweep.failures.join("\n"));
      await stage("reset sweep credits for shop comparison", m => { m.world.players[info.seat].credits = 3000; });
      await sleep(150);
    }
    const targetSlot = process.env.LOOK_UI === "1" ? 3 : 0;
    await page.clickEl(`[data-focus="empty-${targetSlot}-up"]`);
    await page.waitFor("document.querySelector('[data-offer=needle]:not(:disabled)')", 4000, "starter choices");
    await page.clickEl('[data-offer="needle"]');
    if (!await page.waitFor(`${g}.programDebug().build.includes('needle') &&
      document.querySelector('.shop-status:not(.bad)')?.textContent.includes('installed')`, 6000, "starter purchase confirmation")) {
      throw new Error("Starter purchase was not confirmed");
    }
    if (process.env.LOOK_UI === "1") {
      if (await page.eval<string>(`${g}.programDebug().slots[3]`) !== "needle") throw new Error("starter installed on a different key");
      // Buy Weapon power via keyboard (+) on the Body row and Contact on Q so scaling readouts show live math.
      await page.eval(`document.querySelector('[data-row-key="stat:weapon"]').focus()`);
      await page.key("Equal", "+", 187);
      if (!await page.waitFor(`document.querySelector('[data-focus="stat-weapon-up"]')?.title.includes('65 → 80')`, 5000, "keyboard stat purchase")) {
        throw new Error("keyboard purchase did not increase Weapon power");
      }
      await page.clickEl('[data-focus="empty-0-up"]');
      await page.waitFor("document.querySelector('[data-offer=contact]:not(:disabled)')", 4000, "contact starter");
      await page.clickEl('[data-offer="contact"]');
      await page.waitFor(`${g}.programDebug().build.includes('contact')`, 5000, "contact purchase");
      await page.clickEl('[data-focus="slot-0"]');
      await page.waitFor(`document.querySelector('[data-row-key="eff:contact:root.do[0].effects[0]"]')`, 4000, "expanded contact effects");
      await page.clickEl('[data-row-key="eff:contact:root.do[0].effects[0]"]');
      await page.waitFor(`document.querySelector('[data-row-key="step:contact:root.do[0].effects[0]|amount.flat"]')`, 4000, "expanded contact damage effect");
      const dmgUp = '[data-row-key="step:contact:root.do[0].effects[0]|amount.flat"] [data-offer="prog:contact:root.do[0].effects[0]:amount.flat:up"]';
      await page.clickEl(dmgUp);
      if (!await page.waitFor(`document.querySelector(${JSON.stringify(dmgUp)})?.title.includes('35 → 50')`, 5000, "damage purchase")) {
        throw new Error("damage did not increase");
      }
      // Install and expand Split Fire in Passives so the sheet shows Body + expanded Program + expanded Passive.
      await page.clickEl(".passive-add-btn");
      await page.waitFor("document.querySelector('[data-offer=splitfire]:not(:disabled)')", 4000, "passive choices");
      await page.clickEl('[data-offer="splitfire"]');
      await page.waitFor(`${g}.programDebug().build.includes('splitfire')`, 5000, "splitfire purchase");
      await page.waitFor("document.querySelector('[data-focus=\"passive-splitfire\"]')", 4000, "installed splitfire row");
      await page.clickEl('[data-focus="passive-splitfire"]');
      await page.waitFor(`document.querySelector('[data-row-key^="step:splitfire:"]')`, 4000, "expanded splitfire steps");
      // Hover Split Fire's minus button so the refund tooltip is visible in the comparison still.
      const minusPos = await page.eval<{ x: number; y: number } | null>(`(() => {
        const e = document.querySelector('[data-focus="prog-splitfire-down"]');
        if (!e) return null;
        const r = e.getBoundingClientRect();
        return { x: r.left + r.width / 2, y: r.top + r.height / 2 };
      })()`);
      if (minusPos) await page.mouse("mouseMoved", minusPos.x, minusPos.y);
      await sleep(300);
      await shot("08-shop-upgrades");
      if (transientPass === "1" || onboarding) {
        const transients = await captureTransientStates(page, shot);
        report.transients = transients;
        report.staged = staged;
        report.pageErrors = page.errors.slice(0, 20);
        writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
        if (process.env.LOOK_TRANSIENT_CHECK === "1" && transients.failures.length) {
          console.error(transients.failures.join("\n"));
          return 1;
        }
        return page.errors.length ? 1 : 0;
      }
      const saved = await stage("low balance for disabled shop controls", m => {
        const player = m.world.players[info.seat];
        const credits = player.credits;
        player.credits = 1;
        return credits;
      });
      await page.waitFor("document.querySelector('.btn-plus.short:disabled .plus-miss')", 3000, "missing Credits");
      await shot("08-shop-low-credits");
      await stage("restore the wallet for the editor", m => { m.world.players[info.seat].credits += saved - 1; });
    } else {
      await page.clickEl('[data-focus="slot-0"]');
      await page.mouse("mouseMoved", 5, 300);
      await sleep(400);
      await shot("08-shop-upgrades");
    }
    await page.clickEl(".editor-link");
    await page.waitFor("document.querySelector('.shop-new')", 4000, "build page");
    await page.clickEl(".shop-new");
    await page.waitFor("document.querySelector('.shop-editor .ed-card')", 4000, "editor");
    await page.eval("(() => { const e = document.querySelector('.shop-editor .ed'); if (e) e.scrollTop = 0; })()");
    await page.mouse("mouseMoved", 5, 300);
    await sleep(700);
    await shot("09-shop-editor");
    await page.key("KeyP", "p", 80);
    await sleep(400);
    // Keep the camera and purchases comparable with previous HUD captures.
    const base = { x: side(23), y: 75 };
    await cam(side(17), 75);
    await page.mouse("mouseMoved", UW / 2, UH / 3);
    await sleep(900);
    await shot("10-hud-script-panel");
    await page.key("Tab", "Tab", 9, "keyDown");
    await sleep(500);
    await shot("11-scoreboard");
    await page.key("Tab", "Tab", 9, "keyUp");

    if (process.env.LOOK_HUD === "1") {
      report.hud = await captureHudStates({
        page, shot, stage, hold: (setup) => { standing = setup; }, cam, put, self, op,
        width: UW, height: UH, roster: info.roster, mine, scriptExpected,
      });
    }

    if (process.env.LOOK_UI === "1") {
      report.staged = staged;
      report.pageErrors = page.errors.slice(0, 20);
      if (page.errors.length > 0) console.log(`  page errors: ${page.errors.slice(0, 5).join(" | ")}`);
      writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
      return page.errors.length ? 1 : 0;
    }

    // ---- 03 base with Core and shop (1600 x 900 from here)
    await page.size(W, H);
    await stage("the own Operative on the shop mark, two allies beside the Core", (m) => {
      put(self(m), side(13.5), 73.5);
    });
    await cam(side(19), 70.5);
    await page.mouse("mouseMoved", 800, 200);
    await sleep(1800);
    await framed("03-base-core-shop",side(19),70.5);
    void base;

    // ---- 04 lane fight at the own outer Node (top lane): an enemy wave arrives, the own wave and the Operative hold
    // The own Operative stays on its feet through the staged stills (Integrity topped up at every boundary).
    standing = (m) => {
      const e = self(m);
      if (e && e.alive && e.hp < e.maxHp * 0.7) e.hp = e.maxHp * 0.7;
    };
    staged.push("stills 04, 06, 07: the own Operative's Integrity is kept above 70 %");
    const node = { x: side(88), y: 26.2 };
    await stage("lane fight at the own top outer Node: an enemy wave of 3 melee, 3 ranged and a siege Drone 9 m in front of it, an own wave at the Node, the own Operative behind its wave", (m) => {
      const enemy = (1 - myTeam) as 0 | 1;
      const own = myTeam as 0 | 1;
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemy, 0, "melee", node.x + fwd * 7.5, node.y - 2.4 + i * 2.4);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, enemy, 0, "ranged", node.x + fwd * 10.5, node.y - 2.4 + i * 2.4);
      createDrone(m.ctx, m.world, enemy, 0, "siege", node.x + fwd * 12.5, node.y);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, own, 0, "melee", node.x + fwd * 3.5, node.y - 2.4 + i * 2.4);
      for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, own, 0, "ranged", node.x - fwd * 0.5, node.y - 3 + i * 3);
      put(self(m), node.x + fwd * 1.5, node.y + 3.6);
    });
    await cam(node.x + fwd * 4, node.y + 1.5);
    await sleep(900);
    // The hand attacks the nearest enemy Drone (a real right click) and casts the Needle at it.
    const attackNearest = async (): Promise<void> => {
      const t = await page.eval<{ sx: number; sy: number } | null>(`(() => { const d = ${g}.debug(); const es = d.entities.filter((e) => (e.kind === 'drone' || e.kind === 'operative' || e.kind === 'neutral') && e.team !== d.team && e.onScreen && e.sy > 90 && e.sy < ${H - 260}); es.sort((a, b) => Math.hypot(a.x - d.predicted.x, a.y - d.predicted.y) - Math.hypot(b.x - d.predicted.x, b.y - d.predicted.y)); return es[0] ? { sx: es[0].sx, sy: es[0].sy } : null; })()`);
      if (!t) return;
      await page.mouse("mouseMoved", t.sx, t.sy);
      await sleep(160);
      await page.click(t.sx, t.sy, "right");
      await page.key("KeyQ", "q", 81, "keyDown");
      await sleep(90);
      await page.key("KeyQ", "q", 81, "keyUp");
      await sleep(60);
      await page.mouse("mouseMoved", 300, 500);
    };
    await attackNearest();
    await sleep(900);
    await attackNearest();
    await sleep(450);
    await framed("04-lane-fight-node",node.x+fwd*4,node.y+1.5);

    // ---- frame rate: this lane fight with the ten figures cycling their clips beside it (the world phase's benchmark)
    if (process.env.LOOK_BENCH !== "0") {
      const figures = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"];
      // The room loads only its roster. A missing showcase model would silently draw a capsule.
      const models = await page.eval<number>(`Promise.all(${JSON.stringify(figures)}.map(id => window.__cyber.figures.request(id))).then(models => models.filter(Boolean).length)`);
      if (models !== figures.length) throw new Error(`benchmark loaded ${models} of ${figures.length} models`);
      const previousStanding = standing;
      const wave = await stage("benchmark: keep three melee, three ranged and one siege Drone in camera for the entire sample", (m) => {
        const drones = (["melee", "ranged", "siege"] as const).flatMap((type, rank) =>
          Array.from({ length: rank === 2 ? 1 : 3 }, (_, i) => {
            const x = node.x + fwd * (5 - rank * 2.2);
            const y = node.y - (rank === 2 ? 2.2 : i * 1.9);
            return { drone: createDrone(m.ctx, m.world, myTeam, 0, type, x, y), x, y };
          }));
        standing = (match) => {
          previousStanding?.(match);
          for (const { drone, x, y } of drones) {
            drone.hp = drone.maxHp;
            put(drone, x, y);
          }
        };
        return drones.map(({ drone }) => drone);
      });
      const visibleWave = (): Promise<number> => {
        const handles = wave.map(drone => drone.alias[myTeam]);
        return page.eval(`${g}.debug().entities.filter(e => e.kind === "drone" && e.onScreen && ${JSON.stringify(handles)}.includes(e.id)).length`);
      };
      await page.eval(`${g}.debugGpuTimer(true)`);
      await page.eval(`${g}.debugShowcase(${JSON.stringify(figures)}, ${node.x + fwd * 4}, ${node.y + 5.2}, 1.5, true)`);
      // A complete run/attack/cast/idle cycle binds every clip before the steady-state sample.
      await sleep(7000);
      if (await visibleWave() !== wave.length) throw new Error("benchmark wave outside the initial view");
      const perf = (): Promise<Record<string, number>> => page.eval(`({ ...${g}.perf })`);
      const a = await perf();
      const t0 = Date.now();
      await sleep(6000);
      const b = await perf();
      const elapsed = (Date.now() - t0) / 1000;
      const visibleDronesInWave = await visibleWave();
      if (visibleDronesInWave !== wave.length) throw new Error("benchmark wave outside the final view");
      const n = Math.max(1, b.frames - a.frames);
      const gf = b.gpuFrames - a.gpuFrames;
      report.benchmark = {
        fps: Number((n / elapsed).toFixed(1)),
        models,
        visibleDronesInWave,
        jsMsPerFrame: Number(((b.frameMs - a.frameMs) / n).toFixed(2)),
        renderCallMs: Number(((b.renderMs - a.renderMs) / n).toFixed(2)),
        gpuMsPerFrame: gf > 0 ? Number(((b.gpuMs - a.gpuMs) / gf).toFixed(2)) : null,
        drawCalls: Math.round((b.calls - a.calls) / n),
        triangles: Math.round((b.triangles - a.triangles) / n),
        load: readFileSync("/proc/loadavg", "utf8").split(" ").slice(0, 3).join(" "),
      };
      console.log(`  benchmark ${JSON.stringify(report.benchmark)}`);
      await shot("12-benchmark");
      await page.eval(`${g}.debugShowcase(null)`);
      await page.eval(`${g}.debugGpuTimer(false)`);
      standing = previousStanding;
    }

    // ---- 06 camp in the jungle: the own Operative fights the Strays of the own top side
    const camp = { x: side(73.5), y: 60 };
    await page.waitFor(`${g}.debug().tick > 32 * 30`, 60000, "the camps to spawn");
    await stage("the own Operative at the disc swarm's camp of its top jungle", (m) => {
      const e = self(m);
      e.hp = e.maxHp;
      put(e, camp.x - fwd * 3.2, camp.y + 2.8);
    });
    await cam(camp.x, camp.y + 1);
    await sleep(900);
    await attackNearest();
    await sleep(1700);
    await attackNearest();
    await sleep(450);
    await framed("06-camp-jungle",camp.x,camp.y+1);

    // ---- 07 Relay: the own Operative captures it (open from 0:40 in this run)
    const relay = { x: 120, y: 47 };
    await page.waitFor(`${g}.debug().tick > 41 * 30`, 60000, "the Relay to open");
    await stage("the own Operative inside the Relay's circle, an enemy Operative walking in from the far side", (m) => {
      const e = self(m);
      e.hp = e.maxHp;
      put(e, relay.x - fwd * 3.2, relay.y + 2.2);
    });
    await cam(relay.x, relay.y + 0.5);
    await page.waitFor(`(() => { const r = ${g}.objectivesDebug().relay; return r && r.progress !== null && r.progress > 0.42; })()`, 14000, "a capture in progress");
    await shot("07-relay-capture");

    // ---- effect strips: three moments of one event, cut around the middle of the frame and set side by side
    const strip = async (name: string, delays: number[], crop = "760:520:420:150"): Promise<void> => {
      if (ONLY && !ONLY.has(name.slice(0, 2))) return;
      const files: string[] = [];
      let waited = 0;
      for (const [i, d] of delays.entries()) {
        await sleep(Math.max(0, d - waited));
        waited = d;
        const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
        const f = join(tmp as string, `${name}-${i}.png`);
        writeFileSync(f, Buffer.from(r.data, "base64"));
        files.push(f);
      }
      const out = join(outDir, `${name}.png`);
      const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", ...files.flatMap((f) => ["-i", f]), "-filter_complex", `${files.map((_, i) => `[${i}:v]crop=${crop}[c${i}]`).join(";")};${files.map((_, i) => `[c${i}]`).join("")}hstack=inputs=${files.length}`, out], { encoding: "utf8" });
      if (ff.status !== 0) console.log(`  (strip ${name}: ${ff.stderr.slice(0, 200)})`);
      else {
        stills[name] = relative(clientDir, out);
        console.log(`  ${name}.png`);
      }
    };
    // 16: a buff picked up (the core's dropPickup at the own Operative's feet).
    await stage("effect strip: a fresh OVERCLOCK at the own Operative's feet", (m) => {
      const e = self(m);
      e.hp = e.maxHp;
      dropPickup(m.ctx, m.world, "OVERCLOCK", e.x, e.y, 0, -1);
    });
    await page.waitFor(`${g}.vfx.counts.pickup > 0`, 4000, "the pickup effect");
    await strip("16-effect-pickup", [60, 220, 420]);
    // 14: the own top Gate goes down (the core's applyDamage, as much as its Integrity).
    const gate = { x: side(53), y: 31.2 };
    await stage("effect strip: the own Operative beside its top Gate", (m) => put(self(m), gate.x - fwd * 4, gate.y + 4.5));
    await cam(gate.x, gate.y + 2.5);
    await sleep(900);
    const before = await page.eval<number>(`${g}.vfx.counts.structureDown ?? 0`);
    await stage("effect strip: the own top Gate takes damage equal to its Integrity (down)", (m) => {
      const s = m.world.structures[mine === "A" ? 1 : 6];
      s.vulnerable = true;
      applyDamage(m.ctx, m.world, s, { targetId: s.id, amount: s.hp + 5000, type: "kinetic", sourceKind: "basicAttack", attackerId: -1, attackerTeam: (1 - myTeam) as 0 | 1, attackerSeat: -1, programId: null, tick: m.world.tick } as never);
    }).catch((e) => console.log(`  (gate not staged: ${String(e).slice(0, 160)})`));
    await page.waitFor(`(${g}.vfx.counts.structureDown ?? 0) > ${before}`, 5000, "the Gate's effect");
    await strip("14-effect-gate-down", [80, 300, 620], "900:620:350:60");
    standing = null;

    // ---- 05 team fight: all eight Operatives and a wave each in the middle of the bottom lane
    const mid = { x: 120, y: 125 };
    const placeFight = (m: StageMatch, heal: boolean): void => {
      const count = { A: 0, B: 0 };
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        const i = count[r.team]++;
        const dir = r.team === "A" ? -1 : 1;
        if (heal) {
          put(e, mid.x + dir * (4.2 + (i % 2) * 3.4), mid.y - 4.2 + i * 2.8);
          e.hp = e.maxHp;
        }
      }
    };
    await stage("team fight: the eight Operatives face each other 6 to 12 m apart in the middle of the bottom lane, a wave each behind them", (m) => {
      placeFight(m, true);
      for (const t of [0, 1] as const) {
        const dir = t === 0 ? -1 : 1;
        for (let i = 0; i < 3; i++) createDrone(m.ctx, m.world, t, 1, "melee", mid.x + dir * 1.6, mid.y - 1.6 + i * 2.4);
        for (let i = 0; i < 2; i++) createDrone(m.ctx, m.world, t, 1, "ranged", mid.x + dir * 10.5, mid.y - 1.2 + i * 2.4);
      }
    });
    // The fight stays where it was set: an Operative that leaves the 11 m around the middle is put back on its
    // side, and nobody drops below 60 % Integrity before the still is taken.
    const holdFight = (m: StageMatch): void => {
      for (const r of info.roster) {
        const e = op(m, r.seat);
        if (!e || !e.alive) continue;
        if (Math.hypot(e.x - mid.x, e.y - mid.y) > 11) put(e, mid.x + (r.team === "A" ? -5 : 5), mid.y + ((r.seat % 4) - 1.5) * 2.4);
        if (e.hp < e.maxHp * 0.6) e.hp = e.maxHp * 0.6;
      }
    };
    standing = holdFight;
    staged.push("team fight: Operatives that leave the 11 m around the middle are put back; Integrity kept above 60 % until the still");
    await cam(mid.x, mid.y + 0.5);
    await sleep(700);
    await attackNearest();
    await sleep(1300);
    await attackNearest();
    const lookKey = process.env.LOOK_KEY;
    if (lookKey) await page.key(lookKey, lookKey === "Space" ? " " : lookKey.slice(3).toLowerCase(), lookKey === "Space" ? 32 : lookKey.charCodeAt(3));
    await sleep(700);
    await framed("05-team-fight",mid.x,mid.y+0.5);
    // 15: an enemy Operative goes offline in the middle of the fight (the core's applyDamage by the own Operative).
    {
      const victim = await stage("effect strip: the enemy Operative nearest to the middle takes damage equal to its Integrity from the own Operative", (m) => {
        const me = self(m);
        const foes = info.roster.filter((r) => r.team !== mine).map((r) => op(m, r.seat)).filter((e) => e && e.alive);
        foes.sort((a, b) => Math.hypot(a.x - mid.x, a.y - mid.y) - Math.hypot(b.x - mid.x, b.y - mid.y));
        const v = foes[0];
        if (!v) return null;
        put(v, mid.x + fwd * 2.5, mid.y + 0.5);
        applyDamage(m.ctx, m.world, v, { targetId: v.id, amount: v.hp + 5000, type: "kinetic", sourceKind: "basicAttack", attackerId: me.id, attackerTeam: me.team, attackerSeat: me.seat, programId: null, tick: m.world.tick } as never);
        return { x: v.x, y: v.y };
      }).catch(() => null);
      if (victim) {
        await page.waitFor(`${g}.vfx.counts.operativeDeath > 0`, 4000, "the offline effect");
        await strip("15-effect-operative-offline", [60, 260, 520], "760:520:420:190");
      }
    }
    standing = null;
    // The camera comparison (LOOK_CAMS="name:pitch:fov:distance,..."): the same fight in each pose.
    if (process.env.LOOK_CAMS) {
      let last = 0;
      standing = (m) => {
        if (m.world.tick - last < 30) return;
        last = m.world.tick;
        for (const r of info.roster) {
          const e = op(m, r.seat);
          if (e && e.alive && e.hp < e.maxHp * 0.6) e.hp = e.maxHp * 0.6;
        }
      };
      for (const c of process.env.LOOK_CAMS.split(",")) {
        const [name, pitch, fov, dist] = c.split(":");
        await page.eval(`${g}.debugCamera(${mid.x}, ${mid.y + 0.5}, null); ${g}.debugPose(${pitch}, ${fov}, ${dist})`);
        await attackNearest();
        await sleep(900);
        const r = await page.send<{ data: string }>("Page.captureScreenshot", { format: "png" });
        writeFileSync(join(outDir, `cam-${name}.png`), Buffer.from(r.data, "base64"));
        console.log(`  cam-${name}.png`);
      }
      await page.eval(`${g}.debugPose(null)`);
      standing = null;
    }

    // ---- the video: 24 s of that fight; the Operatives are kept on their feet (Integrity topped up to 55 % every
    // 2 s) so the fight lasts, and the camera glides with the own Operative.
    if (process.env.LOOK_VIDEO !== "0" && (!ONLY || ONLY.has("vid"))) {
      let last = 0;
      standing = (m) => {
        // The own Operative stays on its feet throughout (an offline screen would cover a third of the video).
        const me = self(m);
        if (me && me.alive && me.hp < me.maxHp * 0.6) me.hp = me.maxHp * 0.6;
        if (m.world.tick - last < 60) return;
        last = m.world.tick;
        for (const r of info.roster) {
          const e = op(m, r.seat);
          if (!e || !e.alive) continue;
          if (e.hp < e.maxHp * 0.45) e.hp = e.maxHp * 0.45;
          if (Math.hypot(e.x - mid.x, e.y - mid.y) > 13) put(e, mid.x + (r.team === "A" ? -5 : 5), mid.y + ((r.seat % 4) - 1.5) * 2.4);
        }
      };
      staged.push("video: every 2 s each Operative's Integrity is topped up to 45 % and one that left the 13 m around the middle is put back, so the fight lasts 24 s (they can still go offline between top-ups)");
      const frames: { data: string; t: number }[] = [];
      let recording = true;
      page.listeners.push((method, params) => {
        if (!recording || method !== "Page.screencastFrame") return;
        frames.push({ data: params.data as string, t: (params.metadata as { timestamp: number }).timestamp });
        void page.send("Page.screencastFrameAck", { sessionId: params.sessionId });
      });
      await page.send("Page.startScreencast", { format: "jpeg", quality: 90, maxWidth: W, maxHeight: H, everyNthFrame: 1 });
      const end = Date.now() + 24000;
      let n = 0;
      while (Date.now() < end) {
        const p = await page.eval<{ x: number; y: number; alive: boolean }>(`(() => { const d = ${g}.debug(); return { x: d.predicted.x, y: d.predicted.y, alive: !!(d.server && d.server.alive) }; })()`);
        if (p.alive) await page.eval(`${g}.debugCamera(${(p.x * 0.6 + mid.x * 0.4).toFixed(2)}, ${(p.y * 0.6 + (mid.y + 0.5) * 0.4).toFixed(2)}, null, true)`);
        await attackNearest();
        if (n % 3 === 1) {
          // Step sideways as a player would between attacks.
          await page.click(W / 2 + (n % 2 === 0 ? -90 : 90) * fwd, H / 2 - 40 + (n % 4) * 30, "right");
        }
        n++;
        await sleep(650);
      }
      await page.send("Page.stopScreencast");
      recording = false;
      standing = null;
      const dir = join(tmp, "video");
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
      const out = join(outDir, "fight.mp4");
      const ff = spawnSync("ffmpeg", ["-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", join(dir, "list.txt"), "-vf", "fps=30,format=yuv420p", "-c:v", "libx264", "-preset", "medium", "-crf", "19", "-movflags", "+faststart", out], { encoding: "utf8" });
      const seconds = frames.length > 1 ? frames[frames.length - 1].t - frames[0].t : 0;
      report.video = { file: relative(clientDir, out), frames: frames.length, seconds: Number(seconds.toFixed(1)), ffmpeg: ff.status === 0 ? "ok" : (ff.stderr || String(ff.error)).slice(0, 300) };
      console.log(`  video ${JSON.stringify(report.video)}`);
    }

    // ---- 00 the whole map
    await cam(120, 77, 205);
    await sleep(1500);
    await shot("00-overview");

    report.staged = staged;
    report.pageErrors = page.errors.slice(0, 20);
    if (page.errors.length > 0) console.log(`  page errors: ${page.errors.slice(0, 5).join(" | ")}`);
    writeFileSync(join(outDir, "report.json"), JSON.stringify(report, null, 2));
    return 0;
  } finally {
    await server?.close().catch(() => {});
    cleanup();
    void chrome;
  }
}

run().then(
  (code) => process.exit(code),
  (err) => {
    console.error(err);
    cleanup();
    process.exit(1);
  },
);
