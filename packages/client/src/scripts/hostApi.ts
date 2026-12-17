// Everything of the script host the page needs, in one module that is loaded on demand (center.ts imports it
// dynamically): the package checks and the hash, the page's handle on a worker, the worker itself, the address of
// the Lua runtime's WebAssembly file, the example packages of content/scripts, and content for a trial start.
// A player who never opens the script section and has no package chosen loads none of this.
//
// Nothing here comes from another server: Vite copies glue.wasm into the build (the match server serves it) and
// bundles the worker and the examples.
import type { BalanceData, MapData, ModeData } from "@cyberlane/protocol";
import type { Port, ScriptInit, ScriptManifest, ScriptPackage } from "@cyberlane/script-host";
import { mergeBalance } from "@cyberlane/sim";
import wasmUri from "wasmoon/dist/glue.wasm?url";
import type { WorkerHandle } from "./runtime.ts";

const CONTENT = import.meta.glob(["../../../../content/balance.json", "../../../../content/modes.json", "../../../../content/maps/backstreet.json"], { eager: true, import: "default" }) as Record<string, unknown>;
const content = <T>(file: string): T => CONTENT[`../../../../content/${file}`] as T;

export { checkPackage, lock, ScriptWorker } from "@cyberlane/script-host";
export { wasmUri };

/** One worker for one script. The worker is a module of this build; it is never fetched from elsewhere. */
export function spawnWorker(): WorkerHandle {
  const worker = new Worker(new URL("./worker.ts", import.meta.url), { type: "module" });
  return { port: worker as unknown as Port, terminate: () => worker.terminate() };
}

const MANIFESTS = import.meta.glob("../../../../content/scripts/*/manifest.json", { eager: true, import: "default" }) as Record<string, ScriptManifest>;
const SOURCES = import.meta.glob("../../../../content/scripts/**/*.lua", { eager: true, query: "?raw", import: "default" }) as Record<string, string>;

/**
 * The packages of content/scripts, put together as the league's loader does (packages/script-host/src/node.ts):
 * a module that starts with "common/" and is not in the package's folder comes from the shared folder next to
 * it. Whatever its origin, it is part of the package and of its hash.
 */
function examples(): ScriptPackage[] {
  const out: ScriptPackage[] = [];
  for (const path of Object.keys(MANIFESTS).sort()) {
    const dir = path.slice(0, -"manifest.json".length);
    const root = dir.slice(0, dir.slice(0, -1).lastIndexOf("/") + 1);
    const manifest = MANIFESTS[path];
    const files: Record<string, string> = {};
    for (const name of [manifest.main ?? "main.lua", ...(manifest.modules ?? [])]) {
      const own = SOURCES[dir + name];
      const shared = name.startsWith("common/") ? SOURCES[root + name] : undefined;
      if (own !== undefined) files[name] = own;
      else if (shared !== undefined) files[name] = shared;
    }
    out.push({ manifest, files });
  }
  return out;
}

export const EXAMPLES: ScriptPackage[] = examples();

/**
 * What a script would be told at the start of a 1v1 on Backstreet, from the content this build was made with:
 * for the editor's "Check", which loads a package and runs its `on_start` before any match exists. The match's
 * own data come from the server at its start.
 */
export function trialInit(): ScriptInit {
  const mode = content<Record<string, ModeData>>("modes.json")["1v1"];
  const balance = content<BalanceData>("balance.json");
  const merged = mode.balanceOverrides ? mergeBalance(balance, mode.balanceOverrides) : balance;
  return { seat: 0, team: "A", slot: 0, teamSize: mode.teamSize, tickRate: merged.tickRate, windowTicks: mode.windowTicks, map: content<MapData>("maps/backstreet.json"), balance: merged, mode };
}
