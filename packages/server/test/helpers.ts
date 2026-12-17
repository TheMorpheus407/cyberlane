// A scripted WebSocket client for the server tests: records every frame it receives, raw and parsed, and keeps
// the reconstructed view up to date the way the browser client does.
import type { MatchLoading, MatchStart, PlayerView, RoomInfo, ServerMessage, ViewMessage } from "@cyberlane/protocol";
import { PROTOCOL_VERSION, ViewDecoder } from "@cyberlane/protocol";
import { WebSocket } from "ws";

export interface Received {
  raw: string;
  msg: ServerMessage;
}

export class TestClient {
  readonly ws: WebSocket;
  readonly received: Received[] = [];
  readonly views: PlayerView[] = [];
  readonly decoder = new ViewDecoder();
  token = "";
  room: RoomInfo | null = null;
  start: MatchStart | null = null;
  /** Where the match's start stands (the last `loading` message). */
  loading: MatchLoading | null = null;
  /** Says `ready` as soon as a match starts, as a client that has nothing to load. */
  autoReady = true;
  closed = false;
  closeCode = 0;
  private waiters: (() => void)[] = [];
  private n = 0;

  constructor(url: string) {
    this.ws = new WebSocket(url);
    this.ws.on("message", (data, isBinary) => {
      const raw = isBinary ? "<binary>" : String(data);
      const msg = JSON.parse(raw) as ServerMessage;
      this.received.push({ raw, msg });
      if (msg.t === "welcome") this.token = msg.token;
      if (msg.t === "room") this.room = msg.room;
      if (msg.t === "lobby") this.room = null;
      if (msg.t === "start") {
        this.start = msg.match;
        this.decoder.reset();
        if (this.autoReady) this.send({ t: "ready" });
      }
      if (msg.t === "loading") this.loading = msg.loading;
      if (msg.t === "view") {
        const v = this.decoder.apply(msg as ViewMessage);
        if (v) this.views.push(v);
      }
      this.wake();
    });
    this.ws.on("close", (code) => {
      this.closed = true;
      this.closeCode = code;
      this.wake();
    });
    this.ws.on("error", () => this.wake());
  }

  private wake(): void {
    const w = this.waiters;
    this.waiters = [];
    for (const f of w) f();
  }

  opened(): Promise<void> {
    if (this.ws.readyState === 1) return Promise.resolve();
    return new Promise((resolve, reject) => {
      this.ws.once("open", () => resolve());
      this.ws.once("error", reject);
    });
  }

  sendRaw(data: string | Buffer, binary = false): void {
    this.ws.send(data, { binary });
  }

  send(msg: object): void {
    this.ws.send(JSON.stringify(msg));
  }

  /** Sends a command and returns the number it was sent under. */
  cmd(cmd: object): number {
    const n = this.n++;
    this.send({ t: "cmd", n, cmd });
    return n;
  }

  /** Resolves when `pred` holds for the client's state, or rejects after `ms`. */
  async until(pred: () => boolean, ms = 10000, what = "condition"): Promise<void> {
    const deadline = Date.now() + ms;
    while (!pred()) {
      const left = deadline - Date.now();
      if (left <= 0) throw new Error(`timed out waiting for ${what}`);
      await new Promise<void>((resolve) => {
        const t = setTimeout(resolve, left);
        this.waiters.push(() => {
          clearTimeout(t);
          resolve();
        });
      });
    }
  }

  /** True once the match clock runs (every player was ready, or the time limit passed, and the countdown is over). */
  get running(): boolean {
    return this.loading?.phase === "running";
  }

  /** Commands sent with `cmd`, and those the server has answered (an ack, or an error naming the command). */
  get sentCommands(): number {
    return this.n;
  }

  answeredCommands(): number {
    return this.received.filter((r) => r.msg.t === "ack" || (r.msg.t === "error" && r.msg.n !== undefined)).length;
  }

  /**
   * A round trip: resolves with the server's match tick once the pong is back, so everything the server sent before
   * it has arrived too.
   */
  async flush(ms = 30000): Promise<number> {
    const c = ++this.pings;
    this.send({ t: "ping", c });
    await this.until(() => this.received.some((r) => r.msg.t === "pong" && r.msg.c === c), ms, `pong ${c}`);
    const pong = this.received.find((r) => r.msg.t === "pong" && r.msg.c === c)?.msg as { tick: number };
    return pong.tick;
  }

  private pings = 0;

  last<T extends ServerMessage["t"]>(t: T): Extract<ServerMessage, { t: T }> | undefined {
    for (let i = this.received.length - 1; i >= 0; i--) if (this.received[i].msg.t === t) return this.received[i].msg as Extract<ServerMessage, { t: T }>;
    return undefined;
  }

  count(t: ServerMessage["t"]): number {
    return this.received.filter((r) => r.msg.t === t).length;
  }

  errors(): string[] {
    return this.received.filter((r) => r.msg.t === "error").map((r) => (r.msg as { code: string }).code);
  }

  get view(): PlayerView | undefined {
    return this.views[this.views.length - 1];
  }

  close(): void {
    this.ws.close();
  }
}

/** `ready` false: the client does not say `ready` by itself when a match starts (the loading tests do). */
export async function connect(url: string, name = "Tester", token?: string, ready = true): Promise<TestClient> {
  const c = new TestClient(url);
  c.autoReady = ready;
  await c.opened();
  c.send(token ? { t: "hello", v: PROTOCOL_VERSION, name, token } : { t: "hello", v: PROTOCOL_VERSION, name });
  await c.until(() => c.token !== "", 5000, "welcome");
  return c;
}

export function sleep(ms: number): Promise<void> {
  return new Promise((resolve) => setTimeout(resolve, ms));
}
