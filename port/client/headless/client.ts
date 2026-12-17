// The client behind the seam, without a browser: the reference of native/client/session/client (Client::create).
// `send(intent)` any number of times, then `advance(seconds)` for the frame, as native/client/view/client.h says.
// Everything is a function of what is handed in: the transport's events, the intents and the seconds. The clock is
// the sum of the seconds; nothing reads the machine's time (clientNow() below is what the three translated files
// that call performance.now() get).
import type { ClientMessage } from "@cyberlane/protocol";
import { Connection, type Store, type Transport } from "./connection.ts";
import { Session, type PlayerIntent } from "./session.ts";

let clock = 0;

/** The client's clock in milliseconds: the time of the frame being built. */
export function clientNow(): number {
  return clock;
}

export interface ClientOptions {
  serverUrl: string;
  transport: Transport;
  store: Store;
  name?: string;
}

export class HeadlessClient {
  readonly net: Connection;
  readonly session: Session;
  private now = 0;
  private started = false;
  private readonly intents: PlayerIntent[] = [];
  private sentBefore = 0;

  constructor(opts: ClientOptions) {
    this.net = new Connection(opts.serverUrl, opts.transport, opts.store);
    this.session = new Session(this.net, opts.store);
    if (opts.name) this.session.name = opts.name;
  }

  /** Something the player did; it takes effect in the next advance(). */
  send(intent: PlayerIntent): void {
    this.intents.push(intent);
  }

  /** Steps the client by `seconds` of real time and returns the frame to draw. */
  advance(seconds: number): Record<string, unknown> {
    this.now += seconds * 1000;
    clock = this.now;
    if (!this.started) {
      this.started = true;
      this.net.connect(this.session.name.trim() || "Player", this.now);
    }
    for (const msg of this.net.poll(this.now)) this.session.onMessage(msg, this.now);
    for (const i of this.intents.splice(0)) this.session.intent(i, this.now);
    return this.session.frame(this.now, seconds);
  }

  /** The messages handed to the transport since the last call (the oracle's "commands out"). */
  takeSent(): ClientMessage[] {
    const out = this.net.sent.slice(this.sentBefore);
    this.sentBefore = this.net.sent.length;
    return out;
  }
}
