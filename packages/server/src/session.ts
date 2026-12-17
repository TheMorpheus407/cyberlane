// A player's session: survives a dropped connection for a grace period, so that a reconnect with the session
// token lands on the same seat. Rate limiting belongs to the connection (see server.ts), not the session.
import type { FigureId, ScriptClaim, ServerMessage, Snapshot } from "@cyberlane/protocol";
import { encodeMessage, ViewEncoder } from "@cyberlane/protocol";
import type { ViewEvent } from "@cyberlane/sim";
import type { WebSocket } from "ws";
import type { Room } from "./room.ts";

/** A connection whose send buffer holds more than this is skipped for views until it drains (then a full view). */
const MAX_BUFFERED_BYTES = 512 * 1024;

export interface TrafficStats {
  viewMessages: number;
  viewBytes: number;
  keyMessages: number;
  keyBytes: number;
  maxViewBytes: number;
  skippedViews: number;
}

export class Session {
  socket: WebSocket | null = null;
  room: Room | null = null;
  /** Timer that removes the session after its connection dropped and no reconnect came. */
  graceTimer: ReturnType<typeof setTimeout> | null = null;
  readonly encoder = new ViewEncoder();
  readonly traffic: TrafficStats = { viewMessages: 0, viewBytes: 0, keyMessages: 0, keyBytes: 0, maxViewBytes: 0, skippedViews: 0 };

  readonly token: string;
  /** For a guest: what the client typed (sanitised). For an account: the account's name as the server holds it. */
  name: string;
  /** The Operative this player chose in a room's lobby, or null (the seat then takes one from the rotation). */
  figure: FigureId | null = null;
  /**
   * The script package this player's client said it will run, or null. A statement of the client, not a proof:
   * the server shows it to the room and checks nothing but its form and its level against the room's.
   */
  script: ScriptClaim | null = null;
  /**
   * The account this session proved with a room ticket, or null for a guest. `sessionRef` is the handle of the
   * account session the ticket came from, so that signing out there ends this session too.
   */
  account: { id: string; sessionRef: string } | null = null;

  constructor(token: string, name: string) {
    this.token = token;
    this.name = name;
  }

  get connected(): boolean {
    return this.socket !== null && this.socket.readyState === 1;
  }

  send(msg: ServerMessage): void {
    const ws = this.socket;
    if (!ws || ws.readyState !== 1) return;
    ws.send(encodeMessage(msg));
  }

  /** Sends a window's view, delta-encoded against the last one this connection received. */
  sendView(snapshot: Snapshot, events: ViewEvent[]): void {
    const ws = this.socket;
    if (!ws || ws.readyState !== 1) {
      this.encoder.reset();
      return;
    }
    if (ws.bufferedAmount > MAX_BUFFERED_BYTES) {
      // A slow connection misses this view; the next one it gets is complete, so nothing is lost but time.
      this.encoder.reset();
      this.traffic.skippedViews++;
      return;
    }
    const msg = this.encoder.message(snapshot, events);
    const text = encodeMessage(msg);
    ws.send(text);
    const t = this.traffic;
    t.viewMessages++;
    t.viewBytes += text.length;
    if (msg.key) {
      t.keyMessages++;
      t.keyBytes += text.length;
    }
    if (text.length > t.maxViewBytes) t.maxViewBytes = text.length;
  }
}
