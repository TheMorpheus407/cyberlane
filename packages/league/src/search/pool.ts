// Plays many matches at once, on at most twelve worker threads, and remembers every result in a journal file.
//
// The journal is what makes long runs interruptible: a line per finished match, keyed by a fingerprint of the
// job and the content files. A run that is started again with the same journal answers every match it has
// already played from the file and continues where it stopped. Results come back in the order of the jobs,
// whatever order the workers finish in, so that everything built on top stays deterministic.
import { appendFileSync, existsSync, mkdirSync, readFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { dirname } from "node:path";
import { Worker } from "node:worker_threads";
import type { MatchJob, MatchOutcome } from "./jobs.ts";
import { jobKey, runJob } from "./jobs.ts";

/** The machine is shared: never more than this many matches at once, whatever is asked for. */
export const MAX_WORKERS = 12;
/** Without an explicit count a pool stays at eight; twelve are for the measuring machine. */
export const DEFAULT_WORKERS = 8;

export interface PoolOptions {
  /** Worker threads; 0 plays in this thread. Capped at MAX_WORKERS and at the processors available. */
  workers?: number;
  /** Journal file (JSON lines). Without it nothing is remembered. */
  journal?: string;
}

export interface PoolStats {
  played: number;
  fromJournal: number;
  /** Seconds of simulation summed over the workers, and game minutes played. */
  cpuSeconds: number;
  gameMinutes: number;
}

export interface Pool {
  run(jobs: MatchJob[], onProgress?: (done: number, total: number) => void): Promise<MatchOutcome[]>;
  close(): Promise<void>;
  stats: PoolStats;
  workers: number;
}

interface Slot {
  worker: Worker;
  busy: boolean;
}

export function workerCount(asked: number | undefined): number {
  const want = asked ?? DEFAULT_WORKERS;
  return Math.max(0, Math.min(MAX_WORKERS, want, Math.max(1, availableParallelism() - 1)));
}

export function createPool(options: PoolOptions = {}): Pool {
  const count = workerCount(options.workers);
  const cache = new Map<string, MatchOutcome>();
  const stats: PoolStats = { played: 0, fromJournal: 0, cpuSeconds: 0, gameMinutes: 0 };
  if (options.journal !== undefined) {
    mkdirSync(dirname(options.journal), { recursive: true });
    if (existsSync(options.journal)) {
      for (const line of readFileSync(options.journal, "utf8").split("\n")) {
        if (line.length === 0) continue;
        try {
          const rec = JSON.parse(line) as { k: string; r: MatchOutcome };
          cache.set(rec.k, rec.r);
        } catch {
          // A line cut off by an interruption: that match is simply played again.
        }
      }
    }
  }
  const remember = (key: string, outcome: MatchOutcome): void => {
    cache.set(key, outcome);
    stats.played++;
    stats.cpuSeconds += outcome.wallSeconds;
    stats.gameMinutes += outcome.minutes;
    if (options.journal !== undefined) appendFileSync(options.journal, JSON.stringify({ k: key, r: outcome }) + "\n");
  };
  const slots: Slot[] = [];
  const pending = new Map<number, { resolve: (o: MatchOutcome) => void; reject: (e: Error) => void; slot: Slot }>();
  let nextId = 1;
  let failed: Error | null = null;
  const queue: (() => void)[] = [];
  const pump = (): void => {
    while (queue.length > 0 && slots.some((s) => !s.busy)) (queue.shift() as () => void)();
  };
  for (let i = 0; i < count; i++) {
    const worker = new Worker(new URL("./worker.ts", import.meta.url));
    const slot: Slot = { worker, busy: false };
    worker.on("message", (msg: unknown) => {
      const m = msg as { id: number; outcome?: MatchOutcome; error?: string };
      const p = pending.get(m.id);
      if (!p) return;
      pending.delete(m.id);
      p.slot.busy = false;
      if (m.outcome) p.resolve(m.outcome);
      else p.reject(new Error(m.error ?? "worker failed"));
      pump();
    });
    worker.on("error", (err: Error) => {
      failed = err;
      for (const p of pending.values()) p.reject(err);
      pending.clear();
    });
    slots.push(slot);
  }
  const play = (job: MatchJob): Promise<MatchOutcome> => {
    if (count === 0) return Promise.resolve(runJob(job));
    return new Promise<MatchOutcome>((resolve, reject) => {
      queue.push(() => {
        if (failed) {
          reject(failed);
          return;
        }
        const slot = slots.find((s) => !s.busy) as Slot;
        slot.busy = true;
        const id = nextId++;
        pending.set(id, { resolve, reject, slot });
        slot.worker.postMessage({ id, job });
      });
      pump();
    });
  };
  return {
    stats,
    workers: count,
    async run(jobs: MatchJob[], onProgress?: (done: number, total: number) => void): Promise<MatchOutcome[]> {
      const out: MatchOutcome[] = new Array<MatchOutcome>(jobs.length);
      const tasks: Promise<void>[] = [];
      let done = 0;
      // Equal jobs inside one call are played once.
      const inFlight = new Map<string, Promise<MatchOutcome>>();
      for (let i = 0; i < jobs.length; i++) {
        const key = jobKey(jobs[i]);
        const have = cache.get(key);
        if (have !== undefined) {
          out[i] = have;
          stats.fromJournal++;
          done++;
          continue;
        }
        let p = inFlight.get(key);
        if (p === undefined) {
          p = play(jobs[i]).then((o) => {
            remember(key, o);
            return o;
          });
          inFlight.set(key, p);
        }
        tasks.push(
          p.then((o) => {
            out[i] = o;
            done++;
            onProgress?.(done, jobs.length);
          }),
        );
      }
      await Promise.all(tasks);
      return out;
    },
    async close(): Promise<void> {
      for (const s of slots) await s.worker.terminate();
      slots.length = 0;
    },
  };
}
