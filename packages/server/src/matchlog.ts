// Command log of a live match, in the format of the headless runner (packages/league/src/log.ts), so that
// `npm run replay -- <file>` plays a match from the server exactly like one from `npm run match`.
// Lines are written as the match goes: the header at the start, one line per finished window, the end record last.
import { closeSync, mkdirSync, openSync, writeSync } from "node:fs";
import { dirname } from "node:path";
import type { LogEnd, LogHeader, LogWindow } from "@cyberlane/league";

export class MatchLogWriter {
  private fd: number | null;
  /** Set when a write failed; the match goes on without a log. */
  error: string | null = null;

  readonly path: string;

  constructor(path: string, header: LogHeader) {
    this.path = path;
    mkdirSync(dirname(path), { recursive: true });
    this.fd = openSync(path, "w");
    this.line(header);
  }

  window(entry: LogWindow): void {
    this.line(entry.c && entry.c.length > 0 ? entry : { w: entry.w, h: entry.h });
  }

  end(record: LogEnd): void {
    this.line(record);
    this.close();
  }

  close(): void {
    if (this.fd === null) return;
    try {
      closeSync(this.fd);
    } catch {
      // nothing left to do with a file that cannot be closed
    }
    this.fd = null;
  }

  private line(value: unknown): void {
    if (this.fd === null) return;
    try {
      writeSync(this.fd, JSON.stringify(value) + "\n");
    } catch (err) {
      this.error = err instanceof Error ? err.message : String(err);
      this.close();
    }
  }
}
