// The connection to the match server, without a browser: the reference of native/client/session/connection.
//
// What packages/client/src/net.ts does, with three things turned inside out so that nothing here waits or is
// called back: the socket is a Transport that is polled, timers are times compared with the clock the caller
// hands in, and the session token is kept by a Store (a file in the user directory) instead of sessionStorage.
// Every number is net.ts's: first retry after 400 ms, doubling up to 5000 ms; a ping every 2000 ms; close code
// 4001 means the account signed out or connected elsewhere, and the connection is then not retried by itself.
import type { ClientMessage, Command, ServerMessage } from "@cyberlane/protocol";
import { decodeServerMessage, encodeMessage, PROTOCOL_VERSION } from "@cyberlane/protocol";

/** What a socket did since it was last asked (native/net: `poll`). */
export type TransportEvent = { kind: "open" } | { kind: "message"; text: string } | { kind: "close"; code: number };

/** One WebSocket at a time, never blocking (what this file assumes of native/net). */
export interface Transport {
  /** Starts connecting; an earlier socket is dropped without a close event. */
  open(url: string): void;
  send(text: string): void;
  /** Closes the socket; no close event follows. */
  close(): void;
  /** Everything that happened since the last call, in order. */
  poll(): TransportEvent[];
}

/** Small values that outlive the process (the user directory). */
export interface Store {
  get(key: string): string | null;
  set(key: string, value: string): void;
}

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

const TOKEN_KEY = "cyberlane.token";
const RETRY_FIRST_MS = 400;
const RETRY_MAX_MS = 5000;
const PING_MS = 2000;
/** The server's close code for "the account signed out or connected from somewhere else". */
const CLOSE_DISPLACED = 4001;

export class Connection {
  status: NetStatus = "closed";
  token: string | null;
  name = "";
  /** True once the server welcomed this connection as an account's; the name shown is then the account's. */
  account = false;
  /** The name the server knows this connection by (an account's name, or the guest's own). */
  serverName = "";
  /** Closed with 4001: not retried by itself; `reconnect()` or `syncAccount()` opens it again. */
  displaced = false;
  readonly stats: NetStats = { viewMessages: 0, viewBytes: 0, keyBytes: 0, keyMessages: 0, maxViewBytes: 0, recent: [], rttMs: 0 };
  readonly url: string;
  /** Every message handed to the transport, in order (the oracle compares them). */
  readonly sent: ClientMessage[] = [];

  private readonly transport: Transport;
  private readonly store: Store;
  /** The ticket of the signed-in account for the next hello, or null for a guest (session/account asks for it). */
  private readonly ticket: () => string | null;
  private socket = false;
  private socketOpen = false;
  private retryMs = RETRY_FIRST_MS;
  private retryAt: number | null = null;
  private stopped = true;
  private nextCommand = 0;
  private nextPingAt: number | null = null;
  private helloSent = false;
  private sentTicket = false;
  /** Messages given to send() before the hello went out; they follow it, in order. */
  private readonly waiting: ClientMessage[] = [];

  constructor(url: string, transport: Transport, store: Store, ticket: () => string | null = () => null) {
    this.url = url;
    this.transport = transport;
    this.store = store;
    this.ticket = ticket;
    this.token = store.get(TOKEN_KEY);
  }

  connect(name: string, now: number): void {
    this.name = name;
    this.stopped = false;
    this.displaced = false;
    if (this.socket && this.socketOpen) {
      // A guest renames with a second hello. An account's name is the server's; there is nothing to say.
      if (this.helloSent && !this.account) this.send({ t: "hello", v: PROTOCOL_VERSION, name, ...(this.token ? { token: this.token } : {}) });
      return;
    }
    if (this.socket) return; // still connecting: the hello that follows carries the new name
    this.open(now);
  }

  /** Closes the connection, if there is one, and opens a new one at once (a new hello, with or without a ticket). */
  reconnect(now: number): void {
    this.stopped = false;
    this.displaced = false;
    if (this.socket) {
      this.transport.close();
      this.closed();
    }
    this.open(now);
  }

  /** The sign-in state changed: if the connection says otherwise, it is opened again with a hello that fits. */
  syncAccount(signedIn: boolean, now: number): void {
    if (this.socket && !this.helloSent) return;
    if (!this.socket || this.displaced || this.sentTicket !== signedIn) this.reconnect(now);
  }

  /**
   * Takes what arrived, keeps the connection alive, and returns the server's messages in order. `foreground` is
   * false while the game's window is hidden: no pings then (net.ts, visibilitychange).
   */
  poll(now: number, foreground = true): ServerMessage[] {
    const out: ServerMessage[] = [];
    if (!this.socket && !this.stopped && this.retryAt !== null && now >= this.retryAt) this.open(now);
    for (const ev of this.transport.poll()) {
      if (!this.socket) continue;
      if (ev.kind === "open") {
        this.socketOpen = true;
        this.retryMs = RETRY_FIRST_MS;
        this.status = "open";
        this.hello();
        this.nextPingAt = now + PING_MS;
      } else if (ev.kind === "message") {
        const msg = decodeServerMessage(ev.text);
        if (!msg) continue;
        if (msg.t === "view") this.countView(ev.text.length, msg.key);
        if (msg.t === "welcome") {
          this.token = msg.token;
          this.store.set(TOKEN_KEY, msg.token);
          this.account = msg.account === true;
          this.serverName = msg.name;
        }
        if (msg.t === "pong") this.stats.rttMs = now - msg.c;
        if (msg.t === "error" && msg.code === "version") this.stopped = true;
        out.push(msg);
      } else {
        if (ev.code === CLOSE_DISPLACED) {
          this.stopped = true;
          this.displaced = true;
        }
        this.closed();
        if (this.stopped) continue;
        this.retryAt = now + this.retryMs;
        this.retryMs = Math.min(RETRY_MAX_MS, this.retryMs * 2);
      }
    }
    if (this.socketOpen && foreground && this.nextPingAt !== null && now >= this.nextPingAt) {
      this.send({ t: "ping", c: now });
      this.nextPingAt = now + PING_MS;
    }
    return out;
  }

  send(msg: ClientMessage): void {
    if (!this.socket || !this.socketOpen) return;
    // Whatever is sent before the hello follows it, in order.
    if (!this.helloSent) this.waiting.push(msg);
    else this.write(msg);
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
    if (this.socket) {
      this.transport.close();
      this.closed();
    }
  }

  private write(msg: ClientMessage): void {
    this.sent.push(msg);
    this.transport.send(encodeMessage(msg));
  }

  /** The first message of a connection: with an account's fresh one-time ticket, otherwise a guest's hello. */
  private hello(): void {
    const ticket = this.ticket();
    this.sentTicket = ticket !== null;
    this.write({ t: "hello", v: PROTOCOL_VERSION, name: this.name, ...(this.token ? { token: this.token } : {}), ...(ticket !== null ? { ticket } : {}) });
    this.helloSent = true;
    for (const msg of this.waiting.splice(0)) this.write(msg);
  }

  private closed(): void {
    this.nextPingAt = null;
    this.socket = false;
    this.socketOpen = false;
    this.helloSent = false;
    this.account = false;
    this.waiting.length = 0;
    this.status = "closed";
  }

  private open(now: number): void {
    void now;
    this.status = "connecting";
    this.retryAt = null;
    this.socket = true;
    this.socketOpen = false;
    this.transport.open(this.url);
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
}
