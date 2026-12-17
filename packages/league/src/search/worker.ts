// Worker thread of the league's pool: receives jobs, plays them, answers with the outcome. No state besides the
// loaded content; a job's result depends only on the job.
import { parentPort } from "node:worker_threads";
import type { MatchJob } from "./jobs.ts";
import { runJob } from "./jobs.ts";

if (parentPort !== null) {
  const port = parentPort;
  port.on("message", (msg: unknown) => {
    const { id, job } = msg as { id: number; job: MatchJob };
    try {
      port.postMessage({ id, outcome: runJob(job) });
    } catch (err) {
      port.postMessage({ id, error: err instanceof Error ? (err.stack ?? err.message) : String(err) });
    }
  });
}
