// One speech channel for MERIDIAN and the figures (pure). The fault: when several voices came, one was sometimes
// cut off; at the start of a match "Thank you for holding" was all that was heard. So nothing cuts a line
// that has started. Lines that come while one is spoken wait; when it has ended and a breath has passed, the
// announcer's calls go first (AnnouncerQueue orders them and drops what waited too long), then the figures' lines
// by priority and arrival. A figure's line that has waited past its stale time is dropped, not played late.
import type { AnnouncerPlay, AnnouncerQueue } from "./announcerModel.ts";

export interface SpeechEvent {
  at: number;
  kind: "start" | "end" | "drop";
  line: string;
}

export type NextLine<T> = { kind: "announcer"; call: AnnouncerPlay } | { kind: "voice"; line: string; payload: T };

interface Waiting<T> {
  line: string;
  priority: number;
  seq: number;
  staleAt: number;
  payload: T;
}

/** Events kept for the audio report. */
const HISTORY = 60;

export class SpeechChannel<T> {
  /** Rest between two lines, seconds. */
  readonly breath: number;
  private speaking: string | null = null;
  private freeAt = 0;
  private seq = 0;
  private readonly waiting: Waiting<T>[] = [];
  /** What started, ended and was dropped, with times (the latest only). */
  readonly history: SpeechEvent[] = [];

  constructor(breath = 0.3) {
    this.breath = breath;
  }

  /** A figure's line waits for the channel until `staleAt`. */
  wait(line: string, priority: number, staleAt: number, payload: T): void {
    this.waiting.push({ line, priority, seq: this.seq++, staleAt, payload });
  }

  /** The line to start now, or null while a line is spoken, during the breath after it, or when nothing waits. */
  next(now: number, announcer: AnnouncerQueue): NextLine<T> | null {
    for (const call of announcer.expire(now)) this.note(now, "drop", call.file);
    for (let i = this.waiting.length - 1; i >= 0; i--) {
      if (this.waiting[i].staleAt < now) this.note(now, "drop", this.waiting.splice(i, 1)[0].line);
    }
    // A microsecond of slack: an end time plus the breath must not miss the frame that lands on it by rounding.
    if (this.speaking !== null || now < this.freeAt - 1e-6) return null;
    const call = announcer.next(now);
    if (call) return { kind: "announcer", call };
    // A call held back by the announcer's own rest still goes before the figures.
    if (announcer.pendingCount() > 0 || this.waiting.length === 0) return null;
    this.waiting.sort((a, b) => b.priority - a.priority || a.seq - b.seq);
    const first = this.waiting.shift() as Waiting<T>;
    return { kind: "voice", line: first.line, payload: first.payload };
  }

  started(now: number, line: string): void {
    this.speaking = line;
    this.note(now, "start", line);
  }

  ended(now: number): void {
    if (this.speaking === null) return;
    this.note(now, "end", this.speaking);
    this.speaking = null;
    this.freeAt = now + this.breath;
  }

  /** Forgets the figures' waiting lines (the match has ended). */
  dropWaiting(now: number): void {
    for (const w of this.waiting.splice(0)) this.note(now, "drop", w.line);
  }

  reset(): void {
    this.speaking = null;
    this.freeAt = 0;
    this.waiting.length = 0;
  }

  private note(at: number, kind: SpeechEvent["kind"], line: string): void {
    this.history.push({ at: Math.round(at * 100) / 100, kind, line });
    if (this.history.length > HISTORY) this.history.shift();
  }
}
