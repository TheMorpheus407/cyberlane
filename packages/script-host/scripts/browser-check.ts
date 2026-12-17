// node packages/script-host/scripts/browser-check.ts [--windows 3000] [--a bot-needle] [--b bot-bulwark]
//
// The script host in a real browser, without a window and without a server:
//   1. plays a Backstreet 1v1 of two example bots in Node, the hosts in the thread;
//   2. bundles the same match for a browser (Vite, into packages/script-host/tmp/browser-check), each script in
//      its own Web Worker, Lua's WebAssembly inlined;
//   3. opens the bundle from the file system in headless Chromium, driven through a pipe (no port is opened);
//   4. compares: the final state hash, the digest of all commands and the VM instruction counts must be equal;
//   5. checks that a script which never returns is stopped by the clock (the worker is terminated).
// Exit code 0 if all of that holds, 2 if not, 1 on an error. CHROME names another Chromium binary.
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { build } from "vite";
import { createScriptHost } from "../src/index.ts";
import { loadScript } from "../src/node.ts";
import type { DuelInput, DuelResult } from "./browser/duel.ts";
import { playDuel } from "./browser/duel.ts";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..", "..");
const outDir = join(here, "..", "tmp", "browser-check");

function option(name: string, fallback: string): string {
  const i = process.argv.indexOf("--" + name);
  return i >= 0 && process.argv[i + 1] ? process.argv[i + 1] : fallback;
}

function findChrome(): string {
  for (const c of [process.env.CHROME, "/run/current-system/sw/bin/chromium", "/usr/bin/chromium", "/usr/bin/chromium-browser", "/usr/bin/google-chrome"]) {
    if (c && existsSync(c)) return c;
  }
  throw new Error("no Chromium found; set CHROME");
}

const sleep = (ms: number): Promise<void> => new Promise((r) => setTimeout(r, ms));

interface PageResult {
  ok: boolean;
  error?: string;
  duel: DuelResult;
  duelMs: number;
  watchdog: { ms: number; halt: { kind: string; message: string } | null; terminated: boolean; commands: number };
}

/** Opens a file in headless Chromium and waits for window.__result. Talks DevTools protocol over a pipe. */
async function inBrowser(file: string, timeoutMs: number): Promise<{ result: PageResult; problems: string[]; version: string }> {
  const profile = mkdtempSync(join(tmpdir(), "cyberlane-browser-check-"));
  const child = spawn(
    findChrome(),
    ["--headless=new", "--disable-gpu", "--no-first-run", "--no-default-browser-check", "--allow-file-access-from-files", "--remote-debugging-pipe", `--user-data-dir=${profile}`, "about:blank"],
    { stdio: ["ignore", "ignore", "ignore", "pipe", "pipe"], detached: true },
  );
  const toBrowser = child.stdio[3] as unknown as { write(text: string): void };
  const fromBrowser = child.stdio[4] as unknown as { on(event: "data", listener: (chunk: Buffer) => void): void };
  let nextId = 1;
  const waiting = new Map<number, (message: { result?: Record<string, unknown>; error?: { message: string } }) => void>();
  const problems: string[] = [];
  let buffer = "";
  fromBrowser.on("data", (chunk) => {
    buffer += chunk.toString("utf8");
    for (;;) {
      const end = buffer.indexOf("\0");
      if (end < 0) break;
      const message = JSON.parse(buffer.slice(0, end)) as { id?: number; method?: string; params?: Record<string, unknown>; result?: Record<string, unknown>; error?: { message: string } };
      buffer = buffer.slice(end + 1);
      if (message.id !== undefined) {
        waiting.get(message.id)?.(message);
        waiting.delete(message.id);
      } else if (message.method === "Runtime.exceptionThrown") {
        const details = (message.params as { exceptionDetails: { text: string; exception?: { description?: string } } }).exceptionDetails;
        problems.push("exception: " + (details.exception?.description ?? details.text));
      } else if (message.method === "Runtime.consoleAPICalled") {
        const params = message.params as { type: string; args: { value?: unknown; description?: string }[] };
        if (params.type === "error" || params.type === "warning") problems.push(`console.${params.type}: ` + params.args.map((a) => String(a.value ?? a.description)).join(" "));
      } else if (message.method === "Log.entryAdded") {
        const entry = (message.params as { entry: { level: string; text: string; url?: string } }).entry;
        if (entry.level === "error") problems.push(`log: ${entry.text} ${entry.url ?? ""}`);
      }
    }
  });
  const send = (method: string, params: Record<string, unknown> = {}, sessionId?: string): Promise<Record<string, unknown>> =>
    new Promise((resolve, reject) => {
      const id = nextId++;
      waiting.set(id, (message) => (message.error ? reject(new Error(`${method}: ${message.error.message}`)) : resolve(message.result ?? {})));
      toBrowser.write(JSON.stringify({ id, method, params, ...(sessionId ? { sessionId } : {}) }) + "\0");
    });
  try {
    const version = String((await send("Browser.getVersion")).product);
    const { targetId } = (await send("Target.createTarget", { url: "about:blank" })) as { targetId: string };
    const { sessionId } = (await send("Target.attachToTarget", { targetId, flatten: true })) as { sessionId: string };
    await send("Runtime.enable", {}, sessionId);
    await send("Log.enable", {}, sessionId);
    await send("Page.enable", {}, sessionId);
    await send("Page.navigate", { url: pathToFileURL(file).href }, sessionId);
    const deadline = Date.now() + timeoutMs;
    for (;;) {
      const answer = (await send("Runtime.evaluate", { expression: "window.__result ? JSON.stringify(window.__result) : ''", returnByValue: true }, sessionId)) as { result: { value?: string } };
      if (answer.result.value) return { result: JSON.parse(answer.result.value) as PageResult, problems, version };
      if (Date.now() > deadline) throw new Error(`the page gave no result within ${timeoutMs} ms; problems so far: ${problems.join(" | ") || "none"}`);
      await sleep(200);
    }
  } finally {
    try {
      process.kill(-(child.pid as number), "SIGKILL");
    } catch {
      // already gone
    }
    await sleep(200);
    rmSync(profile, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 });
  }
}

async function main(): Promise<number> {
  const content = (name: string): unknown => JSON.parse(readFileSync(join(root, "content", name), "utf8"));
  const modes = content("modes.json") as Record<string, DuelInput["mode"]>;
  const input: DuelInput = {
    map: content("maps/backstreet.json") as DuelInput["map"],
    balance: content("balance.json") as DuelInput["balance"],
    mode: modes["1v1"],
    pricing: content("pricing.json") as DuelInput["pricing"],
    packages: [loadScript(option("a", "bot-needle")), loadScript(option("b", "bot-bulwark"))],
    seed: 4,
    windows: Number(option("windows", "3000")),
  };

  const t0 = Date.now();
  const node = await playDuel(input, async (_seat, options) => {
    const host = await createScriptHost(options);
    if (host.haltReason) throw new Error(host.haltReason.detail);
    return { window: async (view) => ({ commands: host.onWindow(view).commands, halt: host.haltReason }), stats: () => host.stats };
  });
  const nodeMs = Date.now() - t0;
  console.log(`Node ${process.version}: ${node.windows} windows, ${node.commands} commands, state ${node.hash}, commands ${node.digest}, ${node.instructions.join(" + ")} instructions, ${nodeMs} ms`);

  mkdirSync(outDir, { recursive: true });
  await build({
    root: join(here, "browser"),
    base: "./",
    configFile: false,
    logLevel: "error",
    define: { __INPUT__: JSON.stringify(input) },
    worker: { format: "es" },
    build: { outDir, emptyOutDir: true, assetsInlineLimit: 100_000_000, target: "es2022", minify: false },
  });

  if (process.argv.includes("--build-only")) {
    console.log(`bundle written to ${outDir}; not opened`);
    return 0;
  }

  const { result, problems, version } = await inBrowser(join(outDir, "index.html"), 120_000);
  if (!result.ok) {
    console.log(`the page failed: ${result.error}`);
    for (const p of problems) console.log("  " + p);
    return 2;
  }
  const web = result.duel;
  console.log(`${version}, two Web Workers: ${web.windows} windows, ${web.commands} commands, state ${web.hash}, commands ${web.digest}, ${web.instructions.join(" + ")} instructions, ${Math.round(result.duelMs)} ms`);
  const w = result.watchdog;
  console.log(`endless script: halted after ${Math.round(w.ms)} ms (${w.halt?.kind}: ${w.halt?.message}), worker terminated: ${w.terminated}`);
  const failures: string[] = [];
  if (web.hash !== node.hash) failures.push("the final state differs");
  if (web.digest !== node.digest || web.commands !== node.commands) failures.push("the commands differ");
  if (web.instructions.join() !== node.instructions.join()) failures.push("the instruction counts differ");
  if (web.halts.some((h) => h !== null) || node.halts.some((h) => h !== null)) failures.push("a script was halted: " + [...web.halts, ...node.halts].filter(Boolean).join(" | "));
  if (!(w.halt?.kind === "budget" && w.terminated && w.ms >= 350 && w.ms < 2000 && w.commands === 0)) failures.push("the endless script was not stopped by the clock as expected");
  for (const p of problems) failures.push("browser " + p);
  if (failures.length > 0) {
    for (const f of failures) console.log("FAILED: " + f);
    return 2;
  }
  console.log("identical in Node and in the browser's workers; the clock stops a script that does not return");
  return 0;
}

main().then(
  (code) => {
    process.exitCode = code;
  },
  (err: unknown) => {
    console.error(err instanceof Error ? (err.stack ?? err.message) : String(err));
    process.exitCode = 1;
  },
);
