// Worker process of meta/luaPool.ts: receives one pairing at a time, plays it with the script host, answers
// with the record. No state besides the loaded content; a job's result depends only on the job.
import type { BuildBook } from "../scripts.ts";
import { playPairing } from "../scriptLeague.ts";
import type { LuaJob } from "./luaPool.ts";
import { contentOf } from "./luaPool.ts";

/** This process as a child with a message channel: the two calls packages/node-min.d.ts does not declare. */
const channel = process as unknown as { on(event: "message", listener: (value: unknown) => void): void; send?(value: unknown): boolean };

channel.on("message", (msg: unknown) => {
  const { id, job, maxMinutes, book } = msg as { id: number; job: LuaJob; maxMinutes: number; book: BuildBook };
  playPairing(contentOf(job.map, job.mode), { a: job.a, b: job.b, seed: job.seed }, false, maxMinutes, book).then(
    (record) => channel.send?.({ id, record }),
    (err: unknown) => channel.send?.({ id, error: err instanceof Error ? (err.stack ?? err.message) : String(err) }),
  );
});
