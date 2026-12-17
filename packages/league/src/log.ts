// Command log of a match: enough to play it again without bots. JSON Lines, one line per command window.
import type { Command, CommandEnvelope } from "@cyberlane/sim";

// Format 2 (M3): the header also carries the fingerprint of content/pricing.json, and commands include casts,
// quotes and builds with Programs.
export const LOG_FORMAT = 2;

export interface LogHeader {
  type: "header";
  format: number;
  map: string;
  mode: string;
  seed: number;
  tickRate: number;
  windowTicks: number;
  content: { map: string; balance: string; mode: string; pricing: string };
}

/** State hash at the start of window `w`, and the commands that arrived during it as [seat, seq, command]. */
export interface LogWindow {
  w: number;
  h: string;
  c?: [number, number, Command][];
}

export interface LogEnd {
  type: "end";
  tick: number;
  h: string;
  winner: string | null;
  aborted: boolean;
}

export interface MatchLog {
  header: LogHeader;
  windows: LogWindow[];
  end: LogEnd;
}

export function logWindow(w: number, hash: string, envelopes: CommandEnvelope[]): LogWindow {
  const entry: LogWindow = { w, h: hash };
  if (envelopes.length > 0) entry.c = envelopes.map((e) => [e.seat, e.seq, e.cmd]);
  return entry;
}

export function serialiseLog(log: MatchLog): string {
  const lines = [JSON.stringify(log.header)];
  for (const w of log.windows) lines.push(JSON.stringify(w));
  lines.push(JSON.stringify(log.end));
  return lines.join("\n") + "\n";
}

export function parseLog(text: string): MatchLog {
  const lines = text.split("\n").filter((l) => l.length > 0);
  if (lines.length < 2) throw new Error("log is empty");
  const header = JSON.parse(lines[0]) as LogHeader;
  if (header.type !== "header" || header.format !== LOG_FORMAT) throw new Error("not a Cyberlane command log of format " + LOG_FORMAT);
  const end = JSON.parse(lines[lines.length - 1]) as LogEnd;
  if (end.type !== "end") throw new Error("log has no end record (match did not finish writing)");
  const windows: LogWindow[] = [];
  for (let i = 1; i < lines.length - 1; i++) windows.push(JSON.parse(lines[i]) as LogWindow);
  return { header, windows, end };
}
