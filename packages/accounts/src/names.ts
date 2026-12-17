// Display names: optional, chosen from a checked set of characters, unique without regard to case. An account that
// never chose one carries a generated name. A name is not an identity: it is shown, never used to find an account.
import { randomInt } from "node:crypto";

export const NAME_MIN_LENGTH = 3;
export const NAME_MAX_LENGTH = 16;

/**
 * Letters, digits, and single separators (space, dot, dash, underscore) inside the name. ASCII only: no look-alike
 * letters from other scripts, no invisible characters, nothing a terminal or a HTML page could misread.
 */
const NAME_PATTERN = /^[A-Za-z0-9](?:[A-Za-z0-9]|[ ._-](?=[A-Za-z0-9]))*$/;

/** Not available as (part of) a chosen name: words that suggest an official role. */
const RESERVED_PARTS = ["admin", "moderator", "official", "cyberlane", "system", "server", "support", "staff"];

export type NameCheck = { ok: true; name: string; key: string } | { ok: false; reason: "length" | "characters" | "reserved" };

/** Key under which a name is unique: lower case, separators removed, so "Neo", "neo" and "N.e-o" collide. */
export function nameKey(name: string): string {
  return name.toLowerCase().replace(/[ ._-]/g, "");
}

export function checkDisplayName(raw: unknown): NameCheck {
  if (typeof raw !== "string") return { ok: false, reason: "characters" };
  if (raw.length < NAME_MIN_LENGTH || raw.length > NAME_MAX_LENGTH) return { ok: false, reason: "length" };
  if (!NAME_PATTERN.test(raw)) return { ok: false, reason: "characters" };
  const key = nameKey(raw);
  if (key.length < NAME_MIN_LENGTH) return { ok: false, reason: "length" };
  if (RESERVED_PARTS.some((p) => key.includes(p)) || key.endsWith("bot")) return { ok: false, reason: "reserved" };
  return { ok: true, name: raw, key };
}

const FIRST = ["Quiet", "Neon", "Static", "Cold", "Late", "Hollow", "Amber", "Cobalt", "Brisk", "Dim", "Faint", "Glass", "Idle", "Lucid", "Mute", "Pale", "Rapid", "Sharp", "Stray", "Vivid"];
const SECOND = ["Relay", "Gate", "Drone", "Node", "Signal", "Cipher", "Vector", "Proxy", "Packet", "Socket", "Shard", "Trace", "Uplink", "Wire", "Pulse", "Core", "Patch", "Token", "Alley", "Kernel"];

/** A generated name such as "QuietRelay4821" (at most 16 characters). The caller retries on a collision. */
export function generateName(): string {
  return `${FIRST[randomInt(FIRST.length)]}${SECOND[randomInt(SECOND.length)]}${String(randomInt(10000)).padStart(4, "0")}`;
}

/** Label of a passkey, chosen by its owner to tell two passkeys apart ("phone", "key in the drawer"). */
export function checkPasskeyLabel(raw: unknown): string | null {
  if (typeof raw !== "string") return null;
  if (raw.length > 24) return null;
  if (raw !== "" && !NAME_PATTERN.test(raw)) return null;
  return raw;
}
