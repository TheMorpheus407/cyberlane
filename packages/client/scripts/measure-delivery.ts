// Headless first-match/warm-visit measurement. No build, downloads, screenshots, or visible windows.
// node packages/client/scripts/measure-delivery.ts --dist packages/client/dist --out tmp/static/after.json
// For a saved baseline: --dist tmp/static/before --handler tmp/static/before-static.ts --out tmp/static/before.json
// --http-only measures a deterministic request inventory, NOT a browser match/cache measurement.
// --sizes-only reads encoded file sizes offline; it takes no network or cache measurements.
import { spawn } from "node:child_process";
import type { ChildProcess } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync, statSync, writeFileSync } from "node:fs";
import { createServer, request } from "node:http";
import { dirname, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { WebSocket } from "ws";
import { startServer } from "@cyberlane/server";
import { serveStatic } from "../../server/src/static.ts";

const args = process.argv.slice(2);
const option = (name: string, fallback: string): string => args.includes(name) ? args[args.indexOf(name) + 1] : fallback;
const workspace = resolve(import.meta.dirname, "../../..");
const localPath = (p: string): string => {
  const result = resolve(p);
  if (!result.startsWith(workspace + "/")) throw new Error("all paths must stay in this worktree");
  return result;
};
const dist = localPath(option("--dist", "packages/client/dist"));
const out = localPath(option("--out", "tmp/static/delivery.json"));
mkdirSync(dirname(out), { recursive: true });
const handler: typeof serveStatic = args.includes("--handler")
  ? (await import(pathToFileURL(localPath(option("--handler", ""))).href) as { serveStatic: typeof serveStatic }).serveStatic : serveStatic;
const figures = ["lux", "hush", "magpie", "halo", "afk", "oma", "opal", "volty", "mvp", "sudo"];
function category(url: string): string {
  const path = new URL(url, "http://127.0.0.1").pathname;
  const name = path.slice(path.lastIndexOf("/") + 1);
  if (path.includes("/portraits/")) return "portraits";
  if (/\.glb(?:-|$|\.gz)/.test(name)) return figures.some((f) => name.startsWith(f + "-")) ? "characters" : "world";
  if (/\.ogg$/.test(name)) return /^(menu_theme|match_loop)/.test(name) ? "music" : "effects";
  if (/\.mp3$/.test(name)) return "voices";
  if (/\.(js|css)$/.test(name)) return "code";
  if (/\.(png|jpe?g|svg|webp)$/.test(name)) return "icons/textures";
  return "html/other";
}
type Counts = Record<string, { requests: number; bodyBytes: number; wireBytes: number; cached: number }>;
function add(counts: Counts, url: string, body: number, wire: number, cached: boolean): void {
  const c = counts[category(url)] ??= { requests: 0, bodyBytes: 0, wireBytes: 0, cached: 0 };
  c.requests++; c.bodyBytes += body; c.wireBytes += wire; c.cached += Number(cached);
}
const server = createServer((req, res) => { if (!handler(dist, req, res)) res.writeHead(404).end(); });
let browser: ChildProcess | undefined;
let profile: string | undefined;
let game: Awaited<ReturnType<typeof startServer>> | undefined;
let cdp: Cdp | undefined;
let stopping: Promise<void> | undefined;
async function cleanup(): Promise<void> {
  return stopping ??= (async () => {
    cdp?.close();
    if (browser?.pid && browser.exitCode === null && browser.signalCode === null) {
      const exited = new Promise<void>((r) => browser!.once("exit", () => r()));
      browser.kill("SIGTERM");
      const timer = setTimeout(() => browser?.kill("SIGKILL"), 2000);
      await exited; clearTimeout(timer);
    }
    if (game) await game.close();
    server.closeAllConnections();
    if (server.listening) await new Promise<void>((r) => server.close(() => r()));
    if (profile) rmSync(profile, { recursive: true, maxRetries: 10, retryDelay: 300, force: true });
  })();
}
for (const signal of ["SIGINT", "SIGTERM"] as const) process.once(signal, () => { void cleanup().then(() => process.exit(130)); });
const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

class Cdp {
  private ws: WebSocket;
  private id = 0;
  private pending = new Map<number, { resolve: (v: never) => void; reject: (e: Error) => void; timer: ReturnType<typeof setTimeout> }>();
  readonly listeners: ((method: string, p: Record<string, unknown>) => void)[] = [];
  constructor(ws: WebSocket) {
    this.ws = ws;
    ws.on("message", (data) => {
      const m = JSON.parse(String(data)) as { id?: number; result: never; error?: { message: string }; method: string; params: Record<string, unknown> };
      const p = m.id === undefined ? undefined : this.pending.get(m.id);
      if (p) {
        clearTimeout(p.timer); this.pending.delete(m.id!);
        if (m.error) p.reject(new Error(m.error.message)); else p.resolve(m.result);
      } else if (m.method) for (const l of this.listeners) l(m.method, m.params);
    });
    ws.on("close", () => {
      for (const p of this.pending.values()) { clearTimeout(p.timer); p.reject(new Error("browser disconnected")); }
      this.pending.clear();
    });
  }
  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}): Promise<T> {
    const id = ++this.id;
    return new Promise<T>((resolve, reject) => {
      const timer = setTimeout(() => { this.pending.delete(id); reject(new Error(`CDP timeout: ${method}`)); }, 15000);
      this.pending.set(id, { resolve, reject, timer });
      this.ws.send(JSON.stringify({ id, method, params }));
    });
  }
  async evaluate<T>(expression: string): Promise<T> {
    const r = await this.send<{ result: { value: T }; exceptionDetails?: unknown }>("Runtime.evaluate", { expression, returnByValue: true, awaitPromise: true });
    if (r.exceptionDetails) throw new Error(JSON.stringify(r.exceptionDetails));
    return r.result.value;
  }
  async wait(expression: string, label: string): Promise<void> {
    const deadline = Date.now() + 90000;
    while (Date.now() < deadline) { if (await this.evaluate<boolean>(expression)) return; await sleep(250); }
    throw new Error(`timed out: ${label}`);
  }
  close(): void { this.ws.close(); }
}

async function browserVisits(base: string): Promise<unknown> {
  const chrome = [process.env.CHROME, "/run/current-system/sw/bin/chromium", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/google-chrome"].find((p) => p && existsSync(p));
  if (!chrome) throw new Error("No Chromium available; browser measurements not taken");
  mkdirSync(resolve(workspace, "tmp/static"), { recursive: true });
  profile = mkdtempSync(resolve(workspace, "tmp/static/profile-"));
  // Launched like the smoke runs: Chromium's own process model (its sandbox refuses --no-zygote). Never retry a
  // refused launch.
  browser = spawn(chrome, ["--headless=new", "--disable-breakpad", "--disable-crash-reporter",
    "--disable-background-networking", "--disable-component-update", "--disable-sync", "--disable-extensions",
    "--no-first-run", "--no-default-browser-check", "--mute-audio", "--remote-debugging-address=127.0.0.1", "--remote-debugging-port=0",
    "--proxy-server=http://127.0.0.1:9", "--proxy-bypass-list=127.0.0.1", `--user-data-dir=${profile}`, "about:blank"], { stdio: ["ignore", "ignore", "pipe"] });
  const endpoint = await new Promise<string>((r, reject) => {
    let log = "";
    const timer = setTimeout(() => reject(new Error("headless launch timed out; no retry")), 15000);
    browser!.stderr!.on("data", (d: Buffer) => {
      log = (log + d.toString()).slice(-8192);
      const match = /DevTools listening on (ws:\/\/127\.0\.0\.1:[^\s]+)/.exec(log);
      if (match) { clearTimeout(timer); r(match[1]); }
    });
    browser!.once("error", (e) => { clearTimeout(timer); reject(e); });
    browser!.once("exit", (code) => { clearTimeout(timer); reject(new Error(`headless launch refused/exited (${code}): ${log.slice(-1800)}`)); });
  });
  const port = new URL(endpoint).port;
  const targets = await (await fetch(`http://127.0.0.1:${port}/json/list`, { signal: AbortSignal.timeout(5000) })).json() as { type: string; webSocketDebuggerUrl: string }[];
  const target = targets.find((t) => t.type === "page"); if (!target) throw new Error("no headless page");
  const ws = new WebSocket(target.webSocketDebuggerUrl);
  await new Promise<void>((r, reject) => { ws.once("open", r); ws.once("error", reject); });
  cdp = new Cdp(ws);
  await cdp.send("Page.enable"); await cdp.send("Runtime.enable"); await cdp.send("Network.enable");
  await cdp.send("Network.setCacheDisabled", { cacheDisabled: false });
  // The loopback-only proxy above blocks nonlocal traffic. Request interception is deliberately
  // absent: interception can alter Chromium's HTTP-cache behaviour and invalidate a warm visit.
  let counts: Counts = {};
  let lastActivity = Date.now();
  const active = new Map<string, { url: string; cached: boolean; wireSoFar: number }>();
  const failures: string[] = [];
  cdp.listeners.push((method, p) => {
    const id = String(p.requestId);
    if (method === "Network.requestWillBeSent") {
      const url = (p.request as { url: string }).url;
      active.set(id, { url, cached: false, wireSoFar: 0 }); lastActivity = Date.now();
      if (/^https?:/.test(url) && new URL(url).hostname !== "127.0.0.1") failures.push(`nonlocal URL (blocked by loopback proxy): ${url}`);
    }
    if (method === "Network.requestServedFromCache" && active.has(id)) active.get(id)!.cached = true;
    if (method === "Network.responseReceived" && active.has(id)) {
      const response = p.response as { encodedDataLength: number; fromDiskCache?: boolean; status: number };
      const r = active.get(id)!; r.wireSoFar = response.encodedDataLength; r.cached ||= Boolean(response.fromDiskCache);
      if (response.status >= 400) failures.push(`${r.url}: HTTP ${response.status}`);
    }
    if (method === "Network.dataReceived" && active.has(id)) active.get(id)!.wireSoFar += Number(p.encodedDataLength);
    if (method === "Network.loadingFinished") {
      const r = active.get(id); if (r && r.url.startsWith(base)) add(counts, r.url, 0, Number(p.encodedDataLength), r.cached);
      active.delete(id); lastActivity = Date.now();
    }
    if (method === "Network.loadingFailed") {
      const r = active.get(id); if (r && r.url.startsWith(base)) add(counts, r.url, 0, r.wireSoFar, r.cached);
      failures.push(`${r?.url ?? id}: ${p.errorText}`); active.delete(id); lastActivity = Date.now();
    }
  });
  game = await startServer({ host: "127.0.0.1", port: 0, logDir: null, seed: 3, log: () => {} });
  const url = `${base}?server=${encodeURIComponent(game.wsUrl)}`;
  const visits = [];
  for (const visit of ["first", "warm"]) {
    await cdp.send("Page.navigate", { url: "about:blank" }); await sleep(100);
    counts = {}; failures.length = 0; active.clear();
    await cdp.send("Page.navigate", { url });
    await cdp.wait("!!(window.__cyber?.net.status === 'open' && document.querySelector('.lobby-create'))", "lobby");
    await cdp.evaluate(`(() => { localStorage.setItem('cyberlane.bots.v1', 'programs'); const m = document.querySelector('.lobby-mode'); m.value = '4v4'; m.dispatchEvent(new Event('change')); const p = document.querySelector('.lobby-map'); p.value = 'district'; document.querySelector('.lobby-create').click(); })()`);
    await cdp.wait("!!document.querySelector('.lobby-start')", "room");
    const point = await cdp.evaluate<{ x: number; y: number }>("(() => { const b = document.querySelector('.figure-tile[data-figure=hush]').getBoundingClientRect(); return { x: b.x+b.width/2, y: b.y+b.height/2 }; })()");
    for (const type of ["mousePressed", "mouseReleased"]) await cdp.send("Input.dispatchMouseEvent", { type, ...point, button: "left", clickCount: 1 });
    await cdp.wait("window.__cyber.room.seats[window.__cyber.room.you].figure === 'hush'", "hush selected");
    await cdp.evaluate("document.querySelector('.lobby-start').click()");
    await cdp.wait("!!(window.__cyber?.inGame && window.__cyber.game()?.debug().tick > 30)", "match");
    await cdp.wait("(() => { const a = window.__cyber.game().assetDebug(); return a.library && Object.keys(a.library).length >= 8 && Object.values(a.library).every(f => f.state === 'ready'); })()", "eight characters");
    for (const type of ["keyDown", "keyUp"]) await cdp.send("Input.dispatchKeyEvent", { type, key: "p", code: "KeyP", windowsVirtualKeyCode: 80 });
    const deadline = Date.now() + 90000;
    while (active.size || Date.now() - lastActivity < 3000) { if (Date.now() > deadline) throw new Error("assets did not settle"); await sleep(250); }
    const bodies = await cdp.evaluate<{ url: string; bytes: number }[]>("[...performance.getEntriesByType('resource'), ...performance.getEntriesByType('navigation')].map(e => ({ url: e.name, bytes: e.encodedBodySize }))");
    for (const b of bodies) if (b.url.startsWith(base)) { const cat = category(b.url); if (counts[cat]) counts[cat].bodyBytes += b.bytes; }
    const assets = await cdp.evaluate<{ figures: unknown; world: { failed: string[] }; audio: { failed: string[]; unlocked: boolean } }>("({ figures: window.__cyber.game().assetDebug().library, world: window.__cyber.game().worldDebug().glb, audio: window.__cyber.audio.report() })");
    if (!assets.audio.unlocked || assets.world.failed.length || assets.audio.failed.length) throw new Error(`incomplete asset load: ${JSON.stringify(assets)}`);
    visits.push({ visit, counts, failures: [...failures], assets });
  }
  return { method: "headless Chromium, real District 4v4, hush + seven distinct bots, shop opened; same profile and URLs on warm visit", metric: "wireBytes = CDP loadingFinished encodedDataLength (HTTP headers + encoded body; cache hits zero); bodyBytes from Resource Timing includes cached entities", visits };
}

// Repeatable HTTP inventory for codec/cache diagnostics when a browser cannot run. It deliberately
// includes all emitted icons, so it must never be reported as the game's first-match measurement.
function inventoryFiles(): string[] {
  const roster = figures.slice(0, 8);
  return ["index.html", ...readdirSync(resolve(dist, "portraits")).map((f) => "portraits/" + f),
    ...readdirSync(resolve(dist, "assets")).filter((f) => {
      if (/\.(br|gz)$/.test(f) && !/\.glb-[\w-]+\.gz$/.test(f)) return false;
      if (/\.glb$/.test(f) && figures.some((id) => f.startsWith(id + "-"))) return roster.some((id) => f.startsWith(id + "-"));
      if (/\.mp3$/.test(f)) return roster.some((id) => f.startsWith(id + "_")) && !/(_sample|_dry)-/.test(f);
      return !/^menu_theme_b-/.test(f);
    }).map((f) => "assets/" + f)];
}
function offlineInventory(): unknown {
  const counts: Record<string, { files: number; encodedBytes: number }> = {};
  const files = inventoryFiles();
  for (const file of files) {
    const path = resolve(dist, file);
    const variant = args.includes("--handler") ? path : [path + ".br", path + ".gz", path].find(existsSync)!;
    const c = counts[category(file)] ??= { files: 0, encodedBytes: 0 };
    c.files++; c.encodedBytes += statSync(variant).size;
  }
  return { method: "offline inventory of eight characters, all emitted icons, all world files, selected voices, menu A + match music. Sizes on disk of chosen br/gzip/identity representations. NOT a measured first match; no HTTP headers, ranges or cache behaviour measured", files: files.length, counts };
}
async function httpInventory(base: string): Promise<unknown> {
  const files = inventoryFiles();
  const cache = new Map<string, { etag?: string; fresh: boolean }>();
  const visits = [];
  for (const visit of ["first", "warm"]) {
    const counts: Counts = {};
    for (const file of files) {
      const url = base + file;
      const cached = cache.get(url);
      if (visit === "warm" && cached?.fresh) { add(counts, url, 0, 0, true); continue; }
      const headers: Record<string, string> = { "accept-encoding": "br, gzip" };
      if (visit === "warm" && cached?.etag) headers["if-none-match"] = cached.etag;
      const r = await new Promise<{ bytes: number; wire: number; etag?: string; fresh: boolean; status: number }>((r, reject) => {
        const req = request(url, { headers, agent: false }, (res) => {
          let bytes = 0; res.on("data", (b: Buffer) => { bytes += b.length; });
          res.on("end", () => r({ bytes, wire: bytes + Buffer.byteLength(`HTTP/${res.httpVersion} ${res.statusCode} ${res.statusMessage}\r\n` + res.rawHeaders.reduce((s, h, i) => s + h + (i % 2 ? "\r\n" : ": "), "") + "\r\n"), etag: res.headers.etag, fresh: /max-age=[1-9]/.test(res.headers["cache-control"] ?? ""), status: res.statusCode! }));
          res.on("error", reject);
        }); req.on("error", reject); req.setTimeout(15000, () => req.destroy(new Error("HTTP inventory timeout"))); req.end();
      });
      if (r.status !== 200 && r.status !== 304) throw new Error(`${file}: HTTP ${r.status}`);
      add(counts, url, r.bytes, r.wire, r.status === 304);
      if (r.status === 200) cache.set(url, { etag: r.etag, fresh: r.fresh });
    }
    visits.push({ visit, counts });
  }
  return { method: "HTTP inventory, eight-character roster, all world assets and emitted icons, selected voices; simulated immediate warm cache; NOT a browser first-match measurement", metric: "raw encoded response body and HTTP/1.1 response header bytes; no TCP/TLS overhead", files: files.length, visits };
}

const report: Record<string, unknown> = { dist, baselineHandler: args.includes("--handler"), at: new Date().toISOString() };
try {
  if (!existsSync(resolve(dist, "index.html"))) throw new Error("build missing; build it first");
  if (args.includes("--sizes-only")) report.result = offlineInventory();
  else {
    await new Promise<void>((r, reject) => {
      server.once("error", reject);
      server.listen(0, "127.0.0.1", () => { server.removeListener("error", reject); r(); });
    });
    const base = `http://127.0.0.1:${(server.address() as { port: number }).port}/`;
    report.result = args.includes("--http-only") ? await httpInventory(base) : await browserVisits(base);
  }
} catch (error) {
  report.blocked = error instanceof Error ? error.message : String(error);
  report.measurements = "not taken"; process.exitCode = 1;
} finally {
  await cleanup(); writeFileSync(out, JSON.stringify(report, null, 2) + "\n");
  console.log(JSON.stringify(report, null, 2));
}
