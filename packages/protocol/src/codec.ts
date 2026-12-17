// Encoding: JSON text, one message per WebSocket frame. A compact binary form can replace this later behind the
// same types (docs/architecture.md, section 7).
import type { ClientMessage, ServerMessage } from "./messages.ts";

export function encodeMessage(msg: ServerMessage | ClientMessage): string {
  return JSON.stringify(msg);
}

/** Client side. The server is trusted for content, but a frame that is not a message object is dropped. */
export function decodeServerMessage(text: string): ServerMessage | null {
  try {
    const v = JSON.parse(text) as unknown;
    if (typeof v !== "object" || v === null || typeof (v as { t?: unknown }).t !== "string") return null;
    return v as ServerMessage;
  } catch {
    return null;
  }
}

/** Tick at which a command accepted into window `w` takes effect. */
export function effectTick(w: number, windowTicks: number): number {
  return (w + 1) * windowTicks;
}
