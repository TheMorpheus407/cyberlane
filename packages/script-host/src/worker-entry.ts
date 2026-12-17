// Entry of the Web Worker that runs one script: `new Worker(new URL("@cyberlane/script-host/worker", import.meta.url),
// { type: "module" })`, then talk to it through a ScriptWorker. One worker, one script, one Lua state.
import type { Port } from "./worker.ts";
import { serveScriptHost } from "./worker.ts";

serveScriptHost(globalThis as unknown as Port);
