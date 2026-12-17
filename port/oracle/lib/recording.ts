// The recording of one match: a text file of lines, written here and read by native/oracle/recording.cpp and by the
// explainer. The format is described in native/oracle/README.md; this file and recording.cpp are its two readers.
//
//   cyberlane-recording 1
//   H <json>                 the header: core, map, mode, seed, patches, content version, seats and who plays them
//   I <hash>                 the state hash of the world as it was created
//   W <window> <tick>        a window boundary; what follows happens at it, in this order
//   E <count> <hash>         the authoritative events of the window that just ended
//   V <seat> <hash>          the view of the seat, built now
//   S <seat> <json>          a command the seat's player answered with, submitted now: after its V and before the
//                            next V, or, for a seat whose commands arrive late, after one of the window's T lines
//   T <hash>                 one tick was stepped; the state hash after it
//   X <tick> <hash> <winner> the end: final tick, final state hash, "A", "B", "draw" or "-" (stopped by the limit)
//
// A boundary block is written at every window boundary and once more at the end (events and views of the last
// window, no commands). Hashes are 16 hex digits.
import { closeSync, openSync, readFileSync, writeSync } from "node:fs";
import { execFileSync } from "node:child_process";
import type { MatchSetup } from "./core.ts";
import type { PlayerSpec } from "./players.ts";

export const RECORDING_MAGIC = "cyberlane-recording 1";

export interface RecordingHeader extends MatchSetup {
  name: string;
  /** See contentVersion() in core.ts. */
  content: string;
  seats: number;
  teamSize: number;
  tickRate: number;
  windowTicks: number;
  /** Ticks after which the recorder stops a match that has not ended. */
  maxTicks: number;
  /** Per seat, resolved. */
  players: PlayerSpec[];
}

export class RecordingWriter {
  private fd: number;
  private pending: string[] = [];
  private size = 0;
  lines = 0;

  constructor(path: string, header: RecordingHeader) {
    this.fd = openSync(path, "w");
    this.line(RECORDING_MAGIC);
    this.line("H " + JSON.stringify(header));
  }

  line(text: string): void {
    if (text.includes("\n")) throw new Error("recording: a line break inside a line");
    this.pending.push(text);
    this.size += text.length + 1;
    this.lines++;
    if (this.size > 1 << 20) this.flush();
  }

  private flush(): void {
    if (this.pending.length === 0) return;
    writeSync(this.fd, this.pending.join("\n") + "\n");
    this.pending = [];
    this.size = 0;
  }

  close(): void {
    this.flush();
    closeSync(this.fd);
  }
}

export interface Boundary {
  window: number;
  tick: number;
  events: { count: number; hash: string } | null;
  /** In file order: views and the submissions that followed them. */
  steps: ({ kind: "V"; seat: number; hash: string } | { kind: "S"; seat: number; command: unknown })[];
  /** State hashes of the ticks stepped after this boundary. */
  ticks: string[];
  /** Commands that arrived inside the window: submitted after `after` of its ticks were stepped. */
  late: { after: number; seat: number; command: unknown }[];
}

export interface Recording {
  header: RecordingHeader;
  /** State hash before the first tick. */
  initial: string;
  boundaries: Boundary[];
  end: { tick: number; hash: string; winner: string | null } | null;
}

/** Reads a recording, plain or compressed with xz. */
export function readRecording(path: string): Recording {
  const text = path.endsWith(".xz") ? execFileSync("xz", ["-dc", path], { maxBuffer: 1 << 30 }).toString("utf8") : readFileSync(path, "utf8");
  const lines = text.split("\n");
  if (lines[0] !== RECORDING_MAGIC) throw new Error(`${path}: not a recording (first line is not "${RECORDING_MAGIC}")`);
  if (!lines[1]?.startsWith("H ")) throw new Error(`${path}: no header`);
  const rec: Recording = { header: JSON.parse(lines[1].slice(2)) as RecordingHeader, initial: "", boundaries: [], end: null };
  let cur: Boundary | null = null;
  for (let i = 2; i < lines.length; i++) {
    const l = lines[i];
    if (l === "") continue;
    const tag = l[0];
    const rest = l.slice(2);
    if (tag === "I") {
      rec.initial = rest;
    } else if (tag === "W") {
      const [w, t] = rest.split(" ");
      cur = { window: Number(w), tick: Number(t), events: null, steps: [], ticks: [], late: [] };
      rec.boundaries.push(cur);
    } else if (tag === "X") {
      const [t, h, w] = rest.split(" ");
      rec.end = { tick: Number(t), hash: h, winner: w === "-" ? null : w };
    } else if (cur === null) {
      throw new Error(`${path}:${i + 1}: "${tag}" before the first window`);
    } else if (tag === "E") {
      const [n, h] = rest.split(" ");
      cur.events = { count: Number(n), hash: h };
    } else if (tag === "V") {
      const [s, h] = rest.split(" ");
      cur.steps.push({ kind: "V", seat: Number(s), hash: h });
    } else if (tag === "S") {
      const sp = rest.indexOf(" ");
      const command = JSON.parse(rest.slice(sp + 1)) as unknown;
      if (cur.ticks.length > 0) cur.late.push({ after: cur.ticks.length, seat: Number(rest.slice(0, sp)), command });
      else cur.steps.push({ kind: "S", seat: Number(rest.slice(0, sp)), command });
    } else if (tag === "T") {
      cur.ticks.push(rest);
    } else {
      throw new Error(`${path}:${i + 1}: unknown line "${tag}"`);
    }
  }
  return rec;
}
