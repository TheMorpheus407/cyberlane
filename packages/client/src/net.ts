// The connection to the match server. Reconnects by itself with the session token, so a reload or a dropped
// connection lands on the same seat. Counts the size of every view message (the M2 measurement).
// Since M7 the hello carries a one-time ticket when an account is signed in on this page (src/account/).
import type { ClientMessage, Command, ServerMessage } from "@cyberlane/protocol";
import { decodeServerMessage, encodeMessage, PROTOCOL_VERSION } from "@cyberlane/protocol";
import { helloFields } from "./account/account.ts";

const TOKEN_KEY = "cyberlane.token";

export interface NetStats {
  viewMessages: number;
  viewBytes: number;
  keyBytes: number;
  keyMessages: number;
  maxViewBytes: number;
  /** Size of the last 100 view messages, for a rolling average. */
  recent: number[];
  rttMs: number;
}

export type NetStatus = "connecting" | "open" | "closed";

export class Net {
  status: NetStatus = "closed";
  token: string | null;
  name = "";
  /** True once the server welcomed this connection as an account's; the name shown is then the account's. */
  account = false;
  /** The name the server knows this connection by (an account's name, or the guest's own). */
  serverName = "";
  /**
   * The server closed the connection with code 4001: the account signed out, or connected from somewhere else.
   * The connection is not retried by itself then (two pages of one account would otherwise take the connection
   * from each other for ever); `reconnect()` or `syncAccount()` opens it again.
   */
  displaced = false;
  readonly stats: NetStats = { viewMessages: 0, viewBytes: 0, keyBytes: 0, keyMessages: 0, maxViewBytes: 0, recent: [], rttMs: 0 };
  private ws: WebSocket | null = null;
  private readonly listeners = new Set<(msg: ServerMessage) => void>();
  private readonly statusListeners = new Set<(s: NetStatus) => void>();
  private retryMs = 400;
  private stopped = false;
  private nextCommand = 0;
  private pingTimer: number | null = null;
  /** The hello of the current connection went out, and whether it carried an account's ticket. */
  private helloSent = false;
  private sentTicket = false;
  /** Messages given to send() before the hello went out; they follow it, in order. */
  private readonly waiting: ClientMessage[] = [];
  readonly url: string;

  constructor(url?: string) {
    const q = new URLSearchParams(location.search).get("server");
    this.url = url ?? q ?? `${location.protocol === "https:" ? "wss" : "ws"}://${location.host}/ws`;
    this.token = sessionStorage.getItem(TOKEN_KEY);
  }

  on(fn: (msg: ServerMessage) => void): () => void {
    this.listeners.add(fn);
    return () => this.listeners.delete(fn);
  }

  onStatus(fn: (s: NetStatus) => void): () => void {
    this.statusListeners.add(fn);
    return () => this.statusListeners.delete(fn);
  }

  connect(name: string): void {
    this.name = name;
    this.stopped = false;
    this.displaced = false;
    if (this.ws && this.ws.readyState === 1) {
      // A guest renames with a second hello. An account's name is the server's; there is nothing to say.
      if (this.helloSent && !this.account) this.send({ t: "hello", v: PROTOCOL_VERSION, name, ...(this.token ? { token: this.token } : {}) });
      return;
    }
    if (this.ws) return; // still connecting: the hello that follows carries the new name
    this.open();
  }

  /** Closes the connection, if there is one, and opens a new one at once (a new hello, with or without a ticket). */
  reconnect(): void {
    this.stopped = false;
    this.displaced = false;
    const ws = this.ws;
    if (ws) {
      ws.onclose = null;
      ws.onmessage = null;
      ws.close();
      this.closed();
    }
    this.open();
  }

  /**
   * The page's sign-in state changed (signed in, signed out, account deleted). If the connection says otherwise,
   * it is opened again, so that its hello carries a ticket or no longer does.
   */
  syncAccount(signedIn: boolean): void {
    if (this.ws && !this.helloSent) return; // the hello on its way asks for its own ticket
    if (!this.ws || this.displaced || this.sentTicket !== signedIn) this.reconnect();
  }

  private setStatus(s: NetStatus): void {
    this.status = s;
    for (const fn of this.statusListeners) fn(s);
  }

  /**
   * The first message of a connection. With an account signed in on this page it carries a fresh one-time ticket
   * (asked for right now: it lasts a minute and works once), otherwise it is a guest's hello as before.
   */
  private async hello(ws: WebSocket): Promise<void> {
    let fields: { ticket?: string } = {};
    try {
      fields = await helloFields();
    } catch {
      // The account interface cannot be reached: play as a guest; the lobby offers to reconnect.
    }
    if (this.ws !== ws || ws.readyState !== 1) return;
    this.sentTicket = fields.ticket !== undefined;
    ws.send(encodeMessage({ t: "hello", v: PROTOCOL_VERSION, name: this.name, ...(this.token ? { token: this.token } : {}), ...fields }));
    this.helloSent = true;
    for (const msg of this.waiting.splice(0)) ws.send(encodeMessage(msg));
  }

  private readonly onVisibility = (): void => {
    if (typeof document === "undefined") return;
    if (document.hidden) {
      this.stopPing();
    } else if (this.ws && this.ws.readyState === 1) {
      this.send({ t: "ping", c: performance.now() });
      this.startPing();
    }
  };

  private startPing(): void {
    if (this.pingTimer !== null) return;
    if (typeof document !== "undefined" && document.hidden) return;
    this.pingTimer = window.setInterval(() => {
      if (typeof document !== "undefined" && document.hidden) {
        this.stopPing();
        return;
      }
      this.send({ t: "ping", c: performance.now() });
    }, 2000);
  }

  private stopPing(): void {
    if (this.pingTimer !== null) {
      window.clearInterval(this.pingTimer);
      this.pingTimer = null;
    }
  }

  private closed(): void {
    this.stopPing();
    if (typeof document !== "undefined") document.removeEventListener("visibilitychange", this.onVisibility);
    this.ws = null;
    this.helloSent = false;
    this.account = false;
    this.waiting.length = 0;
    this.setStatus("closed");
  }

  private open(): void {
    this.setStatus("connecting");
    const ws = new WebSocket(this.url);
    this.ws = ws;
    ws.onopen = () => {
      this.retryMs = 400;
      this.setStatus("open");
      void this.hello(ws);
      if (typeof document !== "undefined") document.addEventListener("visibilitychange", this.onVisibility);
      this.startPing();
    };
    ws.onmessage = (ev: MessageEvent) => {
      if (typeof ev.data !== "string") return;
      const msg = decodeServerMessage(ev.data);
      if (!msg) return;
      if (msg.t === "view") this.countView(ev.data.length, msg.key);
      if (msg.t === "welcome") {
        this.token = msg.token;
        sessionStorage.setItem(TOKEN_KEY, msg.token);
        this.account = msg.account === true;
        this.serverName = msg.name;
      }
      if (msg.t === "pong") this.stats.rttMs = performance.now() - msg.c;
      if (msg.t === "error" && msg.code === "version") this.stopped = true;
      for (const fn of this.listeners) fn(msg);
    };
    ws.onclose = (ev: CloseEvent) => {
      if (this.ws !== ws) return;
      if (ev.code === 4001) {
        this.stopped = true;
        this.displaced = true;
      }
      this.closed();
      if (this.stopped) return;
      const wait = this.retryMs;
      this.retryMs = Math.min(5000, this.retryMs * 2);
      window.setTimeout(() => {
        if (!this.stopped && !this.ws) this.open();
      }, wait);
    };
  }

  private countView(bytes: number, key: boolean): void {
    const s = this.stats;
    s.viewMessages++;
    s.viewBytes += bytes;
    if (key) {
      s.keyMessages++;
      s.keyBytes += bytes;
    }
    if (bytes > s.maxViewBytes) s.maxViewBytes = bytes;
    s.recent.push(bytes);
    if (s.recent.length > 100) s.recent.shift();
  }

  send(msg: ClientMessage): void {
    if (!this.ws || this.ws.readyState !== 1) return;
    // The hello waits for the ticket; whatever is sent meanwhile follows it, in order.
    if (!this.helloSent) this.waiting.push(msg);
    else this.ws.send(encodeMessage(msg));
  }

  /** Sends a command and returns its number, which the server's acknowledgement echoes. */
  command(cmd: Command): number {
    const n = this.nextCommand++;
    this.send({ t: "cmd", n, cmd });
    return n;
  }

  /** A command number for a command that is sent later (commandAs); the server only echoes numbers. */
  reserve(): number {
    return this.nextCommand++;
  }

  commandAs(n: number, cmd: Command): void {
    this.send({ t: "cmd", n, cmd });
  }

  close(): void {
    this.stopped = true;
    this.ws?.close();
  }
}
