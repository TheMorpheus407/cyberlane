// Headless Chromium over the DevTools protocol, for the automated runs with a virtual authenticator
// (account-smoke.ts: the try-out page; smoke-accounts.ts: the game itself). No window ever appears.
import type { ChildProcess } from "node:child_process";
import { spawn } from "node:child_process";
import { existsSync, writeFileSync } from "node:fs";
import { createServer } from "node:net";
import { WebSocket } from "ws";

/** A virtual authenticator as a phone or laptop with a platform passkey would be (CTAP 2.1, resident keys, user verification). */
export const PLATFORM_AUTHENTICATOR = { protocol: "ctap2", ctap2Version: "ctap2_1", transport: "internal", hasResidentKey: true, hasUserVerification: true, isUserVerified: true, automaticPresenceSimulation: true };

/**
 * Starts headless Chromium with its own profile directory and returns the process and its DevTools address.
 * The caller kills the process group when done (`process.kill(-pid, "SIGKILL")`).
 */
export async function launchChrome(profileDir: string, size: string, extraArgs: string[] = []): Promise<{ chrome: ChildProcess; devtools: string }> {
  const chrome = spawn(
    findChrome(),
    ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${profileDir}`, "--no-first-run", "--no-default-browser-check", "--disable-extensions", "--mute-audio", `--window-size=${size}`, ...extraArgs, "about:blank"],
    { stdio: ["ignore", "ignore", "pipe"], detached: true },
  );
  const devtools = await new Promise<string>((resolve, reject) => {
    let buf = "";
    const t = setTimeout(() => reject(new Error("Chromium did not report its DevTools address")), 30000);
    chrome.stderr?.on("data", (d: Buffer) => {
      buf += String(d);
      const m = /DevTools listening on (ws:\/\/\S+)/.exec(buf);
      if (m) {
        clearTimeout(t);
        resolve(m[1]);
      }
    });
    chrome.once("exit", (code) => reject(new Error(`Chromium exited early (${code})`)));
  });
  return { chrome, devtools };
}

export function findChrome(): string {
  const candidates = [process.env.CHROME, "/run/current-system/sw/bin/chromium", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/google-chrome"];
  for (const c of candidates) if (c && existsSync(c)) return c;
  throw new Error("no Chromium found; set CHROME");
}

export const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

export function freePort(): Promise<number> {
  return new Promise((resolve, reject) => {
    const s = createServer();
    s.once("error", reject);
    s.listen(0, "127.0.0.1", () => {
      const a = s.address();
      const port = typeof a === "object" && a ? a.port : 0;
      s.close(() => resolve(port));
    });
  });
}

type Listener = (method: string, params: Record<string, unknown>) => void;

/** A DevTools protocol connection to one page (flat session). */
export class Tab {
  private id = 0;
  private readonly pending = new Map<number, { resolve: (v: unknown) => void; reject: (e: Error) => void }>();
  private readonly listeners: Listener[] = [];
  private session: string | undefined;
  private readonly ws: WebSocket;

  private constructor(ws: WebSocket) {
    this.ws = ws;
    ws.on("message", (data) => {
      const msg = JSON.parse(String(data)) as { id?: number; result?: unknown; error?: { message: string }; method?: string; params?: Record<string, unknown> };
      if (msg.id !== undefined) {
        const p = this.pending.get(msg.id);
        if (!p) return;
        this.pending.delete(msg.id);
        if (msg.error) p.reject(new Error(msg.error.message));
        else p.resolve(msg.result);
      } else if (msg.method) {
        for (const l of this.listeners) l(msg.method, msg.params ?? {});
      }
    });
  }

  static async open(devtoolsUrl: string): Promise<Tab> {
    const ws = new WebSocket(devtoolsUrl, { perMessageDeflate: false, maxPayload: 64 * 1024 * 1024 });
    await new Promise<void>((resolve, reject) => {
      ws.once("open", () => resolve());
      ws.once("error", reject);
    });
    const tab = new Tab(ws);
    const { targetId } = await tab.send<{ targetId: string }>("Target.createTarget", { url: "about:blank" });
    const { sessionId } = await tab.send<{ sessionId: string }>("Target.attachToTarget", { targetId, flatten: true });
    tab.session = sessionId;
    return tab;
  }

  send<T = Record<string, unknown>>(method: string, params: Record<string, unknown> = {}): Promise<T> {
    const id = ++this.id;
    const msg: Record<string, unknown> = { id, method, params };
    if (this.session) msg.sessionId = this.session;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      this.ws.send(JSON.stringify(msg));
    });
  }

  /** A command for another session of this connection: a worker of the page that was attached to (Target.setAutoAttach). */
  sendTo<T = Record<string, unknown>>(sessionId: string, method: string, params: Record<string, unknown> = {}): Promise<T> {
    const id = ++this.id;
    return new Promise<T>((resolve, reject) => {
      this.pending.set(id, { resolve: resolve as (v: unknown) => void, reject });
      this.ws.send(JSON.stringify({ id, method, params, sessionId }));
    });
  }

  on(fn: Listener): void {
    this.listeners.push(fn);
  }

  /**
   * Holds the next request of the page whose address matches the pattern, runs `during` while it is held, then lets
   * it go on. Resolves, once armed, to a promise that settles when the held request was released. Used to change
   * the virtual authenticators at a known point between two passkey dialogs of one action.
   */
  async holdNext(urlPattern: string, during: () => Promise<void>): Promise<{ released: Promise<void> }> {
    let handled = false;
    const released = new Promise<void>((resolve, reject) => {
      this.on((method, params) => {
        if (method !== "Fetch.requestPaused" || handled) return;
        handled = true;
        during()
          .then(() => this.send("Fetch.continueRequest", { requestId: params.requestId }))
          .then(() => this.send("Fetch.disable"))
          .then(() => resolve(), reject);
      });
    });
    await this.send("Fetch.enable", { patterns: [{ urlPattern }] });
    return { released };
  }

  /** Evaluates an expression in the page, as if the person had acted (a user gesture). */
  async eval<T>(expression: string): Promise<T> {
    const r = await this.send<{ result: { value?: T }; exceptionDetails?: { text: string; exception?: { description?: string } } }>("Runtime.evaluate", { expression, returnByValue: true, awaitPromise: true, userGesture: true });
    if (r.exceptionDetails) throw new Error(`page: ${r.exceptionDetails.exception?.description ?? r.exceptionDetails.text}`);
    return r.result.value as T;
  }

  async waitFor(expression: string, what: string, ms = 20000): Promise<void> {
    const deadline = Date.now() + ms;
    for (;;) {
      if (await this.eval<boolean>(`!!(${expression})`)) return;
      if (Date.now() > deadline) throw new Error(`timed out waiting for ${what}`);
      await sleep(100);
    }
  }

  click(action: string): Promise<void> {
    return this.eval(`(() => { const b = document.querySelector('[data-action="${action}"]'); if (!b) throw new Error('no control ${action}'); if (b.disabled) throw new Error('control ${action} is disabled'); b.click(); })()`);
  }

  type(input: string, text: string): Promise<void> {
    return this.eval(`(() => { const i = document.querySelector('[data-input="${input}"]'); if (!i) throw new Error('no input ${input}'); i.value = ${JSON.stringify(text)}; i.dispatchEvent(new Event('input', { bubbles: true })); i.dispatchEvent(new Event('change', { bubbles: true })); })()`);
  }

  text(name: string): Promise<string> {
    return this.eval(`document.querySelector('[data-text="${name}"]')?.textContent ?? ''`);
  }

  /** Waits until the panel is idle again after an action. */
  idle(): Promise<void> {
    return this.waitFor(`document.querySelector('.acc-panel')?.dataset.busy === '0'`, "the panel to finish");
  }

  async screenshot(file: string): Promise<void> {
    const { data } = await this.send<{ data: string }>("Page.captureScreenshot", { format: "png", captureBeyondViewport: true });
    writeFileSync(file, Buffer.from(data, "base64"));
  }

  close(): void {
    this.ws.close();
  }
}
