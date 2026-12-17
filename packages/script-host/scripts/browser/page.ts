// The page of browser-check.ts: plays the duel with each script in its own Web Worker, then lets a script that
// never comes back run into the time limit. The result is left in window.__result for the check to read.
import wasmUri from "wasmoon/dist/glue.wasm?url";
import type { ScriptPackage } from "../../src/index.ts";
import { ScriptWorker } from "../../src/worker.ts";
import type { DuelInput } from "./duel.ts";
import { playDuel } from "./duel.ts";

declare const __INPUT__: DuelInput;
declare const window: { __result?: unknown };
declare const performance: { now(): number };
declare class Worker {
  constructor(url: URL, options: { type: "module" });
  postMessage(message: unknown): void;
  addEventListener(type: "message", listener: (event: { data: unknown }) => void): void;
  terminate(): void;
}

function spawn(timeoutMs: number): { script: ScriptWorker; terminated: () => boolean } {
  const worker = new Worker(new URL("../../src/worker-entry.ts", import.meta.url), { type: "module" });
  let gone = false;
  const script = new ScriptWorker(worker, {
    timeoutMs,
    terminate: () => {
      gone = true;
      worker.terminate();
    },
  });
  return { script, terminated: () => gone };
}

async function main(): Promise<unknown> {
  const input = __INPUT__;
  const t0 = performance.now();
  const duel = await playDuel(input, async (_seat, options) => {
    const { script } = spawn(5000);
    const started = await script.start({ ...options, wasmUri });
    if (started.halt) throw new Error(`a script did not start: ${started.halt.message} ${started.halt.detail}`);
    return { window: (view) => script.window(view), stats: () => script.stats };
  });
  const duelMs = performance.now() - t0;

  // A script that never returns, with an instruction budget too large to stop it in time: the clock stops it.
  const endless: ScriptPackage = {
    manifest: { name: "endless", api: 1, automation: "full", main: "main.lua" },
    files: { "main.lua": "function on_window() while true do end end" },
  };
  const { script, terminated } = spawn(400);
  const ctxInit = { seat: 0, team: "A" as const, slot: 0, teamSize: 1, tickRate: 30, windowTicks: 3, map: input.map, balance: input.balance, mode: input.mode, pricing: input.pricing };
  await script.start({ package: endless, init: ctxInit, limits: { instructionsPerWindow: 2_000_000_000 }, wasmUri });
  const { buildPlayerView, createContext, createWorld } = await import("@cyberlane/sim");
  const ctx = createContext(input.map, input.balance, input.mode, input.pricing);
  const view = buildPlayerView(ctx, createWorld(ctx, 1), 0);
  const t1 = performance.now();
  const answer = await script.window(view);
  const watchdog = { ms: performance.now() - t1, halt: answer.halt, terminated: terminated(), commands: answer.commands.length };

  return { ok: true, duel, duelMs, watchdog };
}

main().then(
  (result) => {
    window.__result = result;
  },
  (err: unknown) => {
    window.__result = { ok: false, error: err instanceof Error ? (err.stack ?? err.message) : String(err) };
  },
);
