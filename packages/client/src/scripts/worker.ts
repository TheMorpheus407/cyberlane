// The Web Worker that runs one script: the script host behind the worker's message port. One worker, one
// script, one Lua state; the page talks to it through a ScriptWorker (runtime.ts).
import type { Port } from "@cyberlane/script-host";
import { serveScriptHost } from "@cyberlane/script-host";

serveScriptHost(globalThis as unknown as Port);
