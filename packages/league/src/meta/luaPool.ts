// Matches of script packages on several processes, with a journal: the script league's counterpart to
// search/pool.ts. A process per worker (each script needs a WebAssembly instance of its own, and a process
// keeps a crash to itself), never more than eight; jobs go to whichever worker is free.
//
// The journal holds one line per finished match under the key of scriptLeague.pairingKey: the pairing, the
// builds it names, the content files and a fingerprint of the code. A run started again answers what it has
// from the file. Results come back in the order of the jobs.
import { fork } from "node:child_process";
import type { ChildProcess } from "node:child_process";
import { appendFileSync, existsSync, mkdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import type { MatchContent } from "../content.ts";
import { loadContent } from "../content.ts";
import type { MatchRecord, Pairing } from "../scriptLeague.ts";
import { pairingKey, playPairing } from "../scriptLeague.ts";
import type { BuildBook } from "../scripts.ts";
import { buildOf } from "../scripts.ts";

export const MAX_PROCESSES = 12;

export interface LuaJob extends Pairing {
  map: string;
  mode: string;
}

export interface LuaPoolStats {
  played: number;
  fromJournal: number;
  cpuSeconds: number;
  gameMinutes: number;
}

export interface LuaPool {
  /** Plays the jobs; `book` holds the builds that `gen:`, `ts:` and `ord:` types name. */
  run(jobs: LuaJob[], book: BuildBook, onProgress?: (done: number, total: number) => void): Promise<MatchRecord[]>;
  close(): Promise<void>;
  stats: LuaPoolStats;
  processes: number;
}

export interface LuaPoolOptions {
  /** Worker processes; 0 plays in this process. */
  processes?: number;
  journal?: string;
  maxMinutes?: number;
}

const contents = new Map<string, MatchContent>();

export function contentOf(map: string, mode: string): MatchContent {
  // The content of a run follows the two patches of the environment (content.ts). A pool's worker processes
  // inherit the environment they are started in, so a caller that changes a patch closes its pool and opens
  // a new one (meta/fit.ts does, vector by vector); the key keeps the patches apart here.
  const id = `${map}/${mode}/${process.env.CYBERLANE_PRICING ?? ""}/${process.env.CYBERLANE_BALANCE ?? ""}`;
  let c = contents.get(id);
  if (!c) {
    c = loadContent(map, mode);
    contents.set(id, c);
  }
  return c;
}

/** The part of a book that a pairing names: what a worker needs, and no more. */
function bookFor(p: Pairing, book: BuildBook): BuildBook {
  const out: BuildBook = {};
  for (const type of [p.a, p.b]) {
    const parts = type.split(":");
    for (const part of parts) if (book[part] !== undefined && buildOf(type, book) === book[part]) out[part] = book[part];
  }
  return out;
}

interface Slot {
  child: ChildProcess;
  busy: boolean;
}

export function createLuaPool(options: LuaPoolOptions = {}): LuaPool {
  const count = Math.max(0, Math.min(MAX_PROCESSES, options.processes ?? 8));
  const maxMinutes = options.maxMinutes ?? 60;
  const cache = new Map<string, MatchRecord>();
  const stats: LuaPoolStats = { played: 0, fromJournal: 0, cpuSeconds: 0, gameMinutes: 0 };
  if (options.journal !== undefined) {
    mkdirSync(dirname(options.journal), { recursive: true });
    if (existsSync(options.journal)) {
      for (const line of readFileSync(options.journal, "utf8").split("\n")) {
        if (line.length === 0) continue;
        try {
          const rec = JSON.parse(line) as { k: string; r: MatchRecord };
          cache.set(rec.k, rec.r);
        } catch {
          // A line cut off by an interruption: that match is simply played again.
        }
      }
    }
  }
  const remember = (key: string, r: MatchRecord): void => {
    cache.set(key, r);
    stats.played++;
    stats.cpuSeconds += r.wallSeconds;
    stats.gameMinutes += r.minutes;
    if (options.journal !== undefined) appendFileSync(options.journal, JSON.stringify({ k: key, r }) + "\n");
  };
  const slots: Slot[] = [];
  const pending = new Map<number, { resolve: (r: MatchRecord) => void; reject: (e: Error) => void; slot: Slot }>();
  const queue: (() => void)[] = [];
  let nextId = 1;
  let failed: Error | null = null;
  const pump = (): void => {
    while (queue.length > 0 && slots.some((s) => !s.busy)) (queue.shift() as () => void)();
  };
  const fail = (err: Error): void => {
    failed = err;
    for (const p of pending.values()) p.reject(err);
    pending.clear();
    while (queue.length > 0) (queue.shift() as () => void)();
  };
  const start = (): void => {
    while (slots.length < count) {
      const child = fork(join(dirname(fileURLToPath(import.meta.url)), "luaWorker.ts"), [], { stdio: ["ignore", "ignore", "inherit", "ipc"] });
      const slot: Slot = { child, busy: false };
      child.on("message", (msg: unknown) => {
        const m = msg as { id: number; record?: MatchRecord; error?: string };
        const p = pending.get(m.id);
        if (!p) return;
        pending.delete(m.id);
        p.slot.busy = false;
        if (m.record) p.resolve(m.record);
        else p.reject(new Error(m.error ?? "worker failed"));
        pump();
      });
      child.on("error", fail);
      child.on("exit", (code) => {
        if (code !== 0 && code !== null && !closing) fail(new Error(`a worker process ended with code ${code}`));
      });
      slots.push(slot);
    }
  };
  let closing = false;
  const play = (job: LuaJob, book: BuildBook): Promise<MatchRecord> => {
    if (count === 0) return playPairing(contentOf(job.map, job.mode), { a: job.a, b: job.b, seed: job.seed }, false, maxMinutes, book);
    start();
    return new Promise<MatchRecord>((resolve, reject) => {
      queue.push(() => {
        if (failed) {
          reject(failed);
          return;
        }
        const slot = slots.find((s) => !s.busy) as Slot;
        slot.busy = true;
        const id = nextId++;
        pending.set(id, { resolve, reject, slot });
        slot.child.send({ id, job, maxMinutes, book: bookFor(job, book) });
      });
      pump();
    });
  };
  return {
    stats,
    processes: count,
    async run(jobs, book, onProgress) {
      const out: MatchRecord[] = new Array<MatchRecord>(jobs.length);
      const tasks: Promise<void>[] = [];
      const inFlight = new Map<string, Promise<MatchRecord>>();
      let done = 0;
      for (let i = 0; i < jobs.length; i++) {
        const job = jobs[i];
        const key = pairingKey(contentOf(job.map, job.mode), { a: job.a, b: job.b, seed: job.seed }, false, maxMinutes, book);
        const have = cache.get(key);
        if (have !== undefined) {
          out[i] = have;
          stats.fromJournal++;
          done++;
          continue;
        }
        let p = inFlight.get(key);
        if (p === undefined) {
          p = play(job, book).then((r) => {
            remember(key, r);
            return r;
          });
          inFlight.set(key, p);
        }
        tasks.push(
          p.then((r) => {
            out[i] = r;
            done++;
            onProgress?.(done, jobs.length);
          }),
        );
      }
      await Promise.all(tasks);
      return out;
    },
    async close() {
      closing = true;
      for (const s of slots) s.child.kill();
      slots.length = 0;
    },
  };
}
