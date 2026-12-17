// Scripts in the client, without a browser: the package library (storage, lock at match start), the levels, the
// runtime against the real script host (pause, switches, the hand's priority, a halted script, late answers),
// the view and the command windows against the real match server, and the hand's order next to an assist script
// against the real rules core.
import assert from "node:assert/strict";
import { test } from "node:test";
import type { Command, PlayerView, ServerMessage, ViewMessage } from "@cyberlane/protocol";
import { PROTOCOL_VERSION, toPlayerView, ViewDecoder, ViewEncoder, wireView } from "@cyberlane/protocol";
import type { Port, ScriptPackage } from "@cyberlane/script-host";
import { checkPackage, createScriptHost, lock, ScriptWorker, serveScriptHost, START_TIMEOUT_MS } from "@cyberlane/script-host";
import { loadScript } from "@cyberlane/script-host/node";
import type { LiveMatch } from "@cyberlane/server";
import { startServer } from "@cyberlane/server";
import { BUILDS } from "@cyberlane/botclient";
import type { ProgramDef } from "@cyberlane/sim";
import { buildPlayerView, step, submitCommand } from "@cyberlane/sim";
import { WebSocket } from "ws";
import type { Scene } from "../../sim/test/helpers.ts";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import { equip } from "../../sim/test/programs.ts";
import { initFor } from "../../script-host/test/helpers.ts";
import { ManualClock } from "../../server/test/clock.ts";
import { ProgramBook } from "../src/programs/model.ts";
import { HandOrder } from "../src/scripts/handOrder.ts";
import { fitsRoom, hostAutomation, levelRefusal } from "../src/scripts/levels.ts";
import type { KeyValueStore } from "../src/scripts/library.ts";
import { errorPlace, packageFromFiles, ScriptLibrary, STORAGE_KEY } from "../src/scripts/library.ts";
import type { RuntimeOptions, WorkerHandle } from "../src/scripts/runtime.ts";
import { median, ScriptRuntime } from "../src/scripts/runtime.ts";

// ---- fixtures --------------------------------------------------------------------------------------------------

class MemoryStore implements KeyValueStore {
  readonly data = new Map<string, string>();
  full = false;
  getItem(key: string): string | null {
    return this.data.get(key) ?? null;
  }
  setItem(key: string, value: string): void {
    if (this.full) throw new Error("QuotaExceededError");
    this.data.set(key, value);
  }
}

const CHECKS = { checkPackage, lock };

function pkg(name: string, level: "base" | "noMovement" | "full", main: string, modules: Record<string, string> = {}): ScriptPackage {
  return { manifest: { name, description: `${name} for tests`, api: 1, automation: level, main: "main.lua", ...(Object.keys(modules).length > 0 ? { modules: Object.keys(modules) } : {}) }, files: { "main.lua": main, ...modules } };
}

const tick = (): Promise<void> => new Promise((r) => setImmediate(r));

/**
 * Yields to the event loop until `pred` holds. The deadline is a safety net with a clear message, not part of what
 * is tested: the script host runs in this thread, and on a loaded machine one window of Lua can take seconds.
 */
async function until(pred: () => boolean, what: string, ms = 120_000): Promise<void> {
  const deadline = Date.now() + ms;
  while (!pred()) {
    if (Date.now() > deadline) throw new Error(`no ${what} within ${ms / 1000} s`);
    await tick();
  }
}

/**
 * Timers for the ScriptWorker's time limit that fire only when the test says so. The worker of these tests runs in
 * the test's own thread, so a window of Lua blocks the clock it is timed by; with real timers a busy machine halted
 * scripts "for not answering". The limit itself is checked on purpose: `fire` is the time running out.
 */
class ManualTimers {
  private readonly waiting = new Set<{ fn: () => void; ms: number }>();
  readonly set = (fn: () => void, ms: number): unknown => {
    const t = { fn, ms };
    this.waiting.add(t);
    return t;
  };
  readonly clear = (handle: unknown): void => {
    this.waiting.delete(handle as { fn: () => void; ms: number });
  };
  /** The limits of the questions still open, in milliseconds. */
  get pending(): number[] {
    return [...this.waiting].map((t) => t.ms);
  }
  /** The time runs out for every question still open. */
  fire(): void {
    for (const t of [...this.waiting]) {
      this.waiting.delete(t);
      t.fn();
    }
  }
}

/** Two ends that speak like a Worker and its global scope: structured clones, delivered asynchronously, in order. */
function portPair(hold?: { replies: (() => void)[] | null }, seen?: PlayerView[]): { page: Port; worker: Port } {
  const listeners: { page: ((e: { data: unknown }) => void)[]; worker: ((e: { data: unknown }) => void)[] } = { page: [], worker: [] };
  const deliver = (to: "page" | "worker", message: unknown): void => {
    const data = structuredClone(message);
    const run = (): void => {
      for (const fn of listeners[to]) fn({ data });
    };
    if (to === "page" && hold?.replies) hold.replies.push(run);
    else setImmediate(run);
  };
  return {
    page: { postMessage: (m) => deliver("worker", m), addEventListener: (_t, fn) => void listeners.page.push(fn) },
    worker: {
      postMessage: (m) => deliver("page", m),
      addEventListener: (_t, fn) =>
        void listeners.worker.push((e) => {
          const d = e.data as { type?: string; view?: PlayerView };
          if (seen && d.type === "window" && d.view) seen.push(d.view);
          fn(e);
        }),
    },
  };
}

interface Rig {
  runtime: ScriptRuntime;
  sent: Command[];
  spawned: number;
  /** What the worker's side received as views. */
  seen: PlayerView[];
  hold: { replies: (() => void)[] | null };
  now: { ms: number };
  /** The worker's time limit (see ManualTimers). */
  timers: ManualTimers;
}

function rig(s: Scene, p: ScriptPackage, extra: Partial<RuntimeOptions> = {}): Rig {
  const sent: Command[] = [];
  const seen: PlayerView[] = [];
  const hold: { replies: (() => void)[] | null } = { replies: null };
  const now = { ms: 0 };
  const timers = new ManualTimers();
  const r: Rig = { sent, seen, hold, now, timers, spawned: 0, runtime: null as unknown as ScriptRuntime };
  let n = 0;
  const report = new ScriptLibrary(new MemoryStore(), CHECKS, []).report(p);
  r.runtime = new ScriptRuntime({
    package: p,
    hash: report.hash ?? "",
    level: p.manifest.automation,
    roomLevel: "full",
    init: initFor(s, 0),
    spawn: (): WorkerHandle => {
      r.spawned++;
      const pair = portPair(hold, seen);
      serveScriptHost(pair.worker);
      return { port: pair.page, terminate: () => undefined };
    },
    createWorker: (port, options) => new ScriptWorker(port, { ...options, timers }),
    sink: {
      submit: (command) => {
        sent.push(command);
        return n++;
      },
    },
    now: () => now.ms,
    ...extra,
  });
  return r;
}

/** The view a client rebuilds from the server's message for seat 0. */
function wire(s: Scene): PlayerView {
  const { snapshot, events } = wireView(buildPlayerView(s.ctx, s.world, 0));
  return toPlayerView(snapshot, events);
}

/** One window: the view goes to the runtime, its answer is awaited, the commands go to the core, three ticks pass. */
async function window(s: Scene, r: Rig): Promise<Command[]> {
  const before = r.sent.length;
  const answers = r.runtime.stats.answers;
  const windows = r.runtime.stats.windows;
  const view = wire(s);
  r.runtime.onView(view, r.now.ms);
  if (r.runtime.stats.windows > windows) await until(() => r.runtime.stats.answers !== answers, `answer of the script to the view of tick ${view.tick}`);
  const commands = r.sent.slice(before);
  for (const c of commands) submitCommand(s.ctx, s.world, 0, c);
  for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  r.now.ms += 100;
  return commands;
}

const WALK_AND_SHOOT = `
local cl = require("cyberlane")
function on_start(init) print("started on seat " .. init.seat) end
function on_window(view)
  local me = view.self
  cl.move(me.x + 4, me.y)
  local foe = cl.enemies("operative")[1]
  if foe then cl.attack(foe) end
  if view.window % 10 == 0 then print("window " .. view.window) end
end`;

function duel(): Scene {
  const s = scene();
  place(s, operative(s, 0), 30, 20);
  place(s, operative(s, 1), 8, 24);
  place(s, operative(s, 2), 34, 20);
  place(s, operative(s, 3), 72, 24);
  return s;
}

// ---- levels ----------------------------------------------------------------------------------------------------

test("levels: a package runs only in a room whose level permits it, and the refusal says why", () => {
  assert.equal(fitsRoom("full", "full"), true);
  assert.equal(fitsRoom("noMovement", "full"), true);
  assert.equal(fitsRoom("base", "noMovement"), true);
  assert.equal(fitsRoom("full", "noMovement"), false);
  assert.equal(fitsRoom("noMovement", "base"), false);
  for (const level of ["base", "noMovement", "full"] as const) assert.equal(fitsRoom(level, "human"), false, "no script at the human level");
  assert.equal(levelRefusal("assist-orbwalk", "noMovement", "noMovement"), null);
  const refusal = levelRefusal("bot-needle", "full", "noMovement") ?? "";
  assert.match(refusal, /"bot-needle" asks for the level "Fully scripted"/);
  assert.match(refusal, /only up to "No movement"/);
  assert.match(levelRefusal("assist-shop", "base", "human") ?? "", /played by hand/);
  // What the script host is told: the words of content/modes.json.
  assert.equal(hostAutomation("full"), "scripted");
  assert.equal(hostAutomation("noMovement"), "noMovement");
  assert.equal(hostAutomation("human"), "human");
});

// ---- the library -----------------------------------------------------------------------------------------------

test("library: own packages and the choice survive in the browser's storage; examples are read-only", () => {
  const store = new MemoryStore();
  const examples = [loadScript("assist-orbwalk"), loadScript("bot-needle")];
  const lib = new ScriptLibrary(store, CHECKS, examples);
  assert.deepEqual(lib.list().map((p) => p.id), ["example:assist-orbwalk", "example:bot-needle"]);
  assert.equal(lib.selected, null);

  // The hash is the script host's own.
  const report = lib.report(lib.get("example:bot-needle")!);
  assert.deepEqual(report.problems, []);
  assert.equal(report.hash, lock(loadScript("bot-needle")).hash);
  assert.equal(report.level, "full");

  const mine = pkg("my-first", "noMovement", "function on_window(view) end");
  const saved = lib.save(mine);
  assert.deepEqual(saved, { ok: true, id: "own:my-first" });
  assert.equal(lib.select("own:my-first").ok, true);
  assert.deepEqual(lib.claim(), { name: "my-first", level: "noMovement", hash: lock(mine).hash });
  // Parameters are part of the package and of its hash.
  lib.save({ ...mine, params: { lane: "mid" } });
  assert.equal(lib.claim()?.hash, lock(mine, { lane: "mid" }).hash);
  assert.notEqual(lock(mine, { lane: "mid" }).hash, lock(mine).hash);

  // A second library on the same storage (the page was reloaded) has the package and the choice.
  const again = new ScriptLibrary(store, CHECKS, examples);
  assert.deepEqual(again.list().map((p) => p.id), ["example:assist-orbwalk", "example:bot-needle", "own:my-first"]);
  assert.equal(again.selected?.id, "own:my-first");
  assert.equal(again.selected?.files["main.lua"], "function on_window(view) end");
  assert.deepEqual(again.selected?.params, { lane: "mid" });

  // Examples cannot be overwritten or removed; a copy can be edited.
  assert.equal(again.remove("example:bot-needle").ok, false);
  const copy = again.duplicate("example:bot-needle");
  assert.deepEqual(copy, { ok: true, id: "own:my-bot-needle" });
  assert.equal(again.get("own:my-bot-needle")?.files["common/pilot.lua"], loadScript("bot-needle").files["common/pilot.lua"], "modules come along");
  assert.equal(again.get("example:bot-needle")?.manifest.name, "bot-needle");
  // Renaming replaces the old entry and keeps the choice.
  again.select("own:my-bot-needle");
  const renamed = again.save({ ...again.get("own:my-bot-needle")!, manifest: { ...again.get("own:my-bot-needle")!.manifest, name: "needle-two" } }, "own:my-bot-needle");
  assert.deepEqual(renamed, { ok: true, id: "own:needle-two" });
  assert.equal(again.get("own:my-bot-needle"), null);
  assert.equal(again.selected?.id, "own:needle-two");
  assert.equal(again.remove("own:needle-two").ok, true);
  assert.equal(again.selected, null);

  // A broken package is kept (work in progress) but cannot be claimed.
  const broken = pkg("broken", "full", "x", { "helper.lua": "return {}" });
  delete broken.files["helper.lua"];
  again.save(broken);
  again.select("own:broken");
  assert.match(again.report(again.selected!).problems.join(";"), /"helper.lua" is declared in the manifest but is not in the package/);
  assert.equal(again.claim(), null);
  assert.equal(again.save({ manifest: { ...mine.manifest, name: "Not A Name" }, files: mine.files }).ok, false);

  // Storage that refuses: the change lasts for the page and the player is told.
  store.full = true;
  assert.equal(again.save(pkg("volatile", "base", "")).ok, true);
  assert.match(again.storageProblem ?? "", /did not store/);
  assert.ok(again.get("own:volatile"));
  assert.equal(new ScriptLibrary(store, CHECKS, examples).get("own:volatile"), null);
  // Unreadable storage does not break the library.
  store.full = false;
  store.setItem(STORAGE_KEY, "{not json");
  assert.deepEqual(new ScriptLibrary(store, CHECKS, examples).list().length, 2);
});

test("library: the match start locks the chosen package; nothing can be loaded, changed or chosen until the match ends", () => {
  const store = new MemoryStore();
  const lib = new ScriptLibrary(store, CHECKS, [loadScript("assist-orbwalk")]);
  const mine = pkg("my-first", "full", "function on_window(view) end");
  lib.save(mine);
  lib.select("own:my-first");
  let changes = 0;
  lib.onChange(() => changes++);

  const { selection, problem } = lib.lockForMatch();
  assert.equal(problem, null);
  assert.ok(selection);
  assert.equal(lib.locked, true);
  assert.equal(changes, 1, "the interface is told");
  assert.equal(selection.hash, lock(mine).hash);
  assert.equal(selection.level, "full");
  assert.deepEqual(lib.claim(), { name: "my-first", level: "full", hash: lock(mine).hash }, "the hash stays visible");

  // Every way to change what runs is refused with the reason.
  const edited = { ...mine, files: { "main.lua": "function on_window(view) return { { type = 'stop' } } end" } };
  for (const r of [lib.save(edited), lib.save(pkg("other", "full", "")), lib.select("example:assist-orbwalk"), lib.select(null), lib.remove("own:my-first"), lib.duplicate("own:my-first")]) {
    assert.equal(r.ok, false);
    assert.match(r.ok ? "" : r.message, /locked until it ends/);
  }
  assert.equal(lib.get("own:my-first")?.files["main.lua"], "function on_window(view) end");
  assert.equal(lib.selected?.id, "own:my-first");
  // The locked copy is detached from the library: what the match runs is what was hashed.
  lib.get("own:my-first")!.files["main.lua"] = "tampered";
  assert.equal(selection.package.files["main.lua"], "function on_window(view) end");
  assert.equal(lock(selection.package, selection.params).hash, selection.hash);

  lib.unlock();
  assert.equal(lib.locked, false);
  assert.equal(lib.lockedPackage, null);
  assert.equal(lib.save(edited).ok, true);

  // No choice: the match is played by hand. A broken choice: the same, with the reason.
  lib.select(null);
  assert.deepEqual(lib.lockForMatch(), { selection: null, problem: null });
  lib.unlock();
  lib.save({ manifest: { ...mine.manifest, name: "broken", modules: ["gone.lua"] }, files: mine.files });
  lib.select("own:broken");
  const locked = lib.lockForMatch();
  assert.equal(locked.selection, null);
  assert.match(locked.problem ?? "", /"broken" cannot be loaded: "gone.lua" is declared/);
});

test("library: packages from files, with and without a manifest; errors with file and line", () => {
  const manifest = JSON.stringify({ name: "from-disk", api: 1, automation: "noMovement", main: "main.lua", modules: ["lib/util.lua"] });
  const loaded = packageFromFiles([
    { path: "from-disk/manifest.json", text: manifest },
    { path: "from-disk/main.lua", text: "local u = require('lib.util')" },
    { path: "from-disk/lib/util.lua", text: "return {}" },
    { path: "from-disk/README.md", text: "notes" },
  ]);
  assert.deepEqual(Object.keys(loaded.package?.files ?? {}).sort(), ["lib/util.lua", "main.lua"]);
  assert.equal(loaded.package?.manifest.name, "from-disk");
  assert.deepEqual(checkPackage(loaded.package as ScriptPackage), []);
  assert.match(loaded.notes.join(" "), /README.md.*left out/);

  const single = packageFromFiles([{ path: "My Orbwalker.lua", text: "function on_window() end" }]);
  assert.equal(single.package?.manifest.name, "my-orbwalker");
  assert.equal(single.package?.manifest.main, "my-orbwalker.lua".replace("my-orbwalker", "My Orbwalker"));
  assert.match(single.notes.join(" "), /No manifest.json/);
  // The host's file-name rule then says what is wrong with the name; nothing is silently renamed.
  assert.match(checkPackage(single.package as ScriptPackage).join(";"), /not a valid file name/);

  const folder = packageFromFiles([
    { path: "bot/main.lua", text: "" },
    { path: "bot/kit.lua", text: "" },
  ]);
  assert.deepEqual(folder.package?.manifest, { name: "bot", version: "0.1.0", description: "", api: 1, automation: "full", main: "main.lua", modules: ["kit.lua"] });
  assert.deepEqual(checkPackage(folder.package as ScriptPackage), []);
  assert.equal(packageFromFiles([{ path: "manifest.json", text: "{oops" }]).package, null);
  assert.equal(packageFromFiles([{ path: "a.lua", text: "" }, { path: "b.lua", text: "" }]).package, null);
  assert.equal(packageFromFiles([{ path: "notes.txt", text: "" }]).package, null);

  const files = ["main.lua", "common/pilot.lua"];
  assert.deepEqual(errorPlace("main:2: unexpected symbol near '='\nstack traceback:\n\t[C]: in function 'error'", files), { file: "main.lua", line: 2, text: "unexpected symbol near '='" });
  assert.deepEqual(errorPlace("common.pilot:40: attempt to index a nil value\nstack traceback:\n\tmain:3: in local 'on_window'", files), { file: "common/pilot.lua", line: 40, text: "attempt to index a nil value" });
  assert.deepEqual(errorPlace("instruction budget exceeded\nstack traceback:\n\tmain:7: in local 'on_window'\n\thost.prelude:428: in function <host.prelude:394>", files), { file: "main.lua", line: 7, text: "instruction budget exceeded" });
  assert.deepEqual(errorPlace("not enough memory", files), { file: null, line: null, text: "not enough memory" });
});

// ---- the runtime -----------------------------------------------------------------------------------------------

test("runtime: the script gets the server's view as it was sent, and its commands go to the command path", async () => {
  const s = duel();
  const r = rig(s, pkg("walker", "full", WALK_AND_SHOOT));
  assert.equal(await r.runtime.start(), "running");
  assert.equal(r.spawned, 1);
  // The wire: the server encodes each view against the last one, the client decodes; the script must receive
  // exactly the server's view of that window, not something the client derived.
  const encoder = new ViewEncoder();
  const decoder = new ViewDecoder();
  const truth: PlayerView[] = [];
  for (let w = 0; w < 30; w++) {
    const { snapshot, events } = wireView(buildPlayerView(s.ctx, s.world, 0));
    truth.push(structuredClone(toPlayerView(snapshot, events)));
    const message = JSON.parse(JSON.stringify(encoder.message(snapshot, events))) as ViewMessage;
    const view = decoder.apply(message);
    assert.ok(view);
    const before = r.sent.length;
    const answers = r.runtime.stats.answers;
    r.runtime.onView(view, r.now.ms);
    await until(() => r.runtime.stats.answers !== answers, `answer to the view of window ${w}`);
    for (const c of r.sent.slice(before)) submitCommand(s.ctx, s.world, 0, c);
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  assert.equal(r.seen.length, 30);
  assert.ok(truth.some((v) => v.events.length > 0), "the scene produced events");
  for (let i = 0; i < 30; i++) assert.deepEqual(r.seen[i], truth[i], `view of window ${i}`);
  assert.ok(r.sent.some((c) => c.type === "move") && r.sent.some((c) => c.type === "attack"));
  const view = r.runtime.view();
  assert.equal(view.state, "running");
  assert.equal(view.name, "walker");
  assert.match(view.hash, /^[0-9a-f]{64}$/);
  assert.ok(view.log.includes("started on seat 0") && view.log.includes("window 10"), view.log.join("|"));
  assert.ok(view.stats.instructionsLast > 0 && view.stats.instructionsLast < 2_000_000);
  assert.equal(view.stats.workerMs.length, 30);
  r.runtime.dispose();
});

test("runtime: master pause, switches per domain and one second of priority for the hand", async () => {
  const s = duel();
  const r = rig(s, pkg("walker", "full", WALK_AND_SHOOT));
  await r.runtime.start();
  const types = async (): Promise<string[]> => (await window(s, r)).map((c) => c.type).sort();
  assert.deepEqual(await types(), ["attack", "move"]);

  // Pause: the script is not run and sends nothing; resume: it goes on.
  assert.equal(r.runtime.togglePause(), true);
  for (let i = 0; i < 5; i++) assert.deepEqual(await types(), []);
  assert.equal(r.runtime.view().state, "paused");
  assert.equal(r.runtime.togglePause(), false);
  assert.deepEqual(await types(), ["attack", "move"]);
  assert.equal(r.runtime.view().state, "running");

  // A switch that is off drops the commands of its domain only.
  r.runtime.setSwitch("movement", false);
  assert.deepEqual(await types(), ["attack"]);
  r.runtime.setSwitch("attack", false);
  assert.deepEqual(await types(), []);
  r.runtime.setSwitch("movement", true);
  assert.deepEqual(await types(), ["move"]);
  r.runtime.setSwitch("attack", true);
  assert.deepEqual(r.runtime.view().switches, { movement: true, attack: true, programs: true, shop: true });

  r.runtime.noteManual({ type: "move" });
  const shown = r.runtime.view();
  assert.deepEqual(shown.hand, ["movement"], "shown at once");
  assert.ok(shown.handSeconds > 0.9 && shown.handSeconds <= 1);
  let held = 0;
  for (let i = 0; i < 9; i++) if ((await types()).join() === "attack") held++;
  assert.equal(held, 9, "nine windows inside the second: attack only");
  for (let i = 0; i < 3; i++) await types();
  assert.deepEqual(await types(), ["attack", "move"]);
  assert.deepEqual(r.runtime.view().hand, []);
  r.runtime.noteManual({ type: "cast", program: "pulse" });
  assert.deepEqual(r.runtime.view().hand, ["programs"]);
  r.runtime.dispose();
});

test("runtime: a script that loops for ever or fails is halted with a reason and a line; the hand's path is untouched", async () => {
  const s = duel();
  const endless = rig(s, pkg("endless", "full", "local n = 0\nfunction on_window(view)\n  n = n + 1\n  if n < 3 then return { { type = 'stop' } } end\n  print('entering the loop')\n  while true do end\nend"));
  assert.equal(await endless.runtime.start(), "running");
  assert.equal((await window(s, endless)).length, 1);
  assert.equal((await window(s, endless)).length, 1);
  assert.equal((await window(s, endless)).length, 0);
  let view = endless.runtime.view();
  assert.equal(view.state, "halted");
  assert.match(view.reason ?? "", /used more than 2000000 instructions in one command window/);
  assert.deepEqual({ file: view.place?.file, line: view.place?.line }, { file: "main.lua", line: 6 });
  assert.ok(view.log.includes("entering the loop"), "what it printed before it stopped is kept");
  // It stays halted; later views cost nothing and change nothing.
  const windows = endless.runtime.stats.windows;
  for (let i = 0; i < 3; i++) assert.equal((await window(s, endless)).length, 0);
  assert.equal(endless.runtime.stats.windows, windows);
  // Pause, switches and manual commands are still safe to call (the panel and the hand keep working).
  endless.runtime.togglePause();
  endless.runtime.setSwitch("attack", false);
  endless.runtime.noteManual({ type: "move" });
  assert.equal(endless.runtime.view().state, "halted");

  const failing = rig(s, pkg("failing", "full", "function on_window(view)\n  local t = nil\n  return t.x\nend"));
  await failing.runtime.start();
  await window(s, failing);
  view = failing.runtime.view();
  assert.equal(view.state, "halted");
  assert.equal(view.reason, "The script stopped with an error.");
  assert.deepEqual(view.place, { file: "main.lua", line: 3, text: "attempt to index a nil value (local 't')" });

  // A syntax error shows when the package is started, with its line.
  const syntax = rig(s, pkg("syntax", "full", "function on_window(view)\n  local x = = 3\nend"));
  assert.equal(await syntax.runtime.start(), "halted");
  assert.deepEqual(syntax.runtime.view().place, { file: "main.lua", line: 2, text: "unexpected symbol near '='" });

  // A worker that never answers is given up after the time limit: it runs while the limit lasts, and is halted
  // when it runs out.
  const silent = rig(s, pkg("silent", "full", "function on_window(view) end"), { timeoutMs: 500 });
  await silent.runtime.start();
  silent.hold.replies = [];
  silent.runtime.onView(wire(s), 0);
  await until(() => silent.hold.replies?.length === 1, "the held answer of the silent script");
  assert.deepEqual(silent.timers.pending, [500], "the question is timed with the limit of 500 ms");
  assert.equal(silent.runtime.view().state, "running", "no answer yet, and the limit has not run out");
  silent.timers.fire();
  await until(() => silent.runtime.view().state !== "running", "the halt after the limit ran out");
  assert.equal(silent.runtime.view().state, "halted");
  assert.match(silent.runtime.view().reason ?? "", /did not answer within 500 ms/);
  assert.deepEqual(silent.timers.pending, [], "nothing is left waiting");
});

test("runtime: the start has a time limit of its own, longer than a window's two seconds", async () => {
  // In the browser the start is timed from the moment the worker is created: the worker's module and the Lua
  // runtime's WebAssembly are fetched and compiled inside it, at the match start, next to the match's figures. With
  // the window's two seconds, a slow line or machine had the player's script refused ("did not answer within
  // 2000 ms") before it ever ran. A window keeps its two seconds.
  const s = duel();
  const r = rig(s, pkg("walker", "full", WALK_AND_SHOOT));
  r.hold.replies = [];
  const starting = r.runtime.start();
  const held = r.hold;
  await until(() => (held.replies?.length ?? 0) === 1, "the held answer to the start");
  assert.deepEqual(r.timers.pending, [START_TIMEOUT_MS], "the start is timed with the start's limit");
  assert.ok(START_TIMEOUT_MS >= 15000);
  r.timers.fire();
  assert.equal(await starting, "refused", "a worker that never answers the start is given up all the same");
  assert.match(r.runtime.view().reason ?? "", /did not answer within 20000 ms/);

  const ok = rig(s, pkg("walker", "full", WALK_AND_SHOOT));
  ok.hold.replies = [];
  const okStarting = ok.runtime.start();
  const okHeld = ok.hold;
  await until(() => (okHeld.replies?.length ?? 0) === 1, "the held answer to the start");
  const replies = okHeld.replies ?? [];
  ok.hold.replies = null;
  for (const run of replies) run();
  assert.equal(await okStarting, "running");
  ok.hold.replies = [];
  ok.runtime.onView(wire(s), 0);
  await until(() => (okHeld.replies?.length ?? 0) === 1, "the held answer to a window");
  assert.deepEqual(ok.timers.pending, [2000], "a window keeps its two seconds");
  ok.runtime.dispose();
});

test("runtime: a package above the room's level is refused before any worker exists; the host refuses what is malformed", async () => {
  const s = duel();
  const high = rig(s, pkg("bot", "full", WALK_AND_SHOOT), { roomLevel: "noMovement" });
  assert.equal(await high.runtime.start(), "refused");
  assert.equal(high.spawned, 0);
  assert.match(high.runtime.view().reason ?? "", /"bot" asks for the level "Fully scripted", and this room permits scripts only up to "No movement"/);
  assert.equal((await window(s, high)).length, 0);
  const human = rig(s, pkg("assist", "base", ""), { roomLevel: "human" });
  assert.equal(await human.runtime.start(), "refused");
  assert.equal(human.spawned, 0);

  // At its own level the host holds the package to it: a no-movement package's move never leaves the host.
  const assist = rig(s, pkg("assist", "noMovement", WALK_AND_SHOOT), { roomLevel: "noMovement" });
  assert.equal(await assist.runtime.start(), "running");
  for (let i = 0; i < 5; i++) assert.ok((await window(s, assist)).every((c) => c.type !== "move"));
  assert.deepEqual(assist.runtime.view().domains, { movement: false, attack: true, programs: true, shop: true });

  const malformed = rig(s, { manifest: { name: "bad", api: 1, automation: "full", modules: ["missing.lua"] }, files: { "main.lua": "" } });
  assert.equal(await malformed.runtime.start(), "refused");
  assert.match(malformed.runtime.view().reason ?? "", /"missing.lua" is declared in the manifest but is not in the package/);

  // The host hashes what it runs; if that is not the locked hash, nothing runs.
  const swapped = rig(s, pkg("swapped", "full", WALK_AND_SHOOT), { hash: "0".repeat(64) });
  assert.equal(await swapped.runtime.start(), "halted");
  assert.match(swapped.runtime.view().reason ?? "", /hashes differ/);
});

test("runtime: an answer one window late is still sent, two windows late is dropped; acknowledgements say whether a command met its window", async () => {
  const s = duel();
  const r = rig(s, pkg("walker", "full", WALK_AND_SHOOT));
  await r.runtime.start();
  await window(s, r);
  const sentBefore = r.sent.length;
  // Three views arrive before the first answer is back (the page was busy, or the script slow).
  r.hold.replies = [];
  let last = wire(s);
  for (let k = 0; k < 3; k++) {
    last = wire(s);
    r.runtime.onView(last, k * 100);
    for (let i = 0; i < s.ctx.windowTicks; i++) step(s.ctx, s.world);
  }
  const held = r.hold;
  await until(() => (held.replies?.length ?? 0) >= 3, "three held answers");
  for (let i = 0; i < 20; i++) await tick();
  assert.equal(r.hold.replies.length, 3);
  const replies = r.hold.replies;
  r.hold.replies = null;
  const answers = r.runtime.stats.answers;
  for (const run of replies) run();
  await until(() => r.runtime.stats.answers === answers + 3, "the three answers on the page");
  assert.equal(r.runtime.stats.lateAnswers, 2, "two answers came after their window");
  assert.equal(r.runtime.stats.dropped, 2, "two windows late: the move and the attack were not sent");
  assert.equal(r.sent.length - sentBefore, 4, "one window late and on time: sent");

  // The acknowledgement names the window the server put the command into.
  const n = r.sent.length - 1;
  assert.equal(r.runtime.owns(n), true);
  r.runtime.onAck(n, last.window);
  r.runtime.onAck(n - 2, last.window);
  assert.equal(r.runtime.stats.onTime, 1, "the newest answer's command met its window");
  assert.equal(r.runtime.stats.missed, 1, "the late answer's command landed one window on");
  assert.equal(r.runtime.owns(n), true, "still known when a rejection names it later");
  assert.equal(r.runtime.owns(9999), false);
  assert.equal(median([5, 1, 9]), 5);
});

test("runtime and the innate Uplink: a script finds it in the balance the client hands over, casts it by its id, and goes home", async () => {
  // The client gives a script the match's balance as the server sent it (session.ts); with the switch on the
  // Uplink is in no build, and the helper library finds it there (retreat.uplink). Nothing in the client stands
  // between: the cast goes out as the script wrote it, and the client knows the Program to predict the cast.
  const s = scene({ uplink: true });
  const me = operative(s, 0);
  place(s, me, 37.5, 20);
  place(s, operative(s, 1), 8, 24);
  place(s, operative(s, 2), 74, 16);
  place(s, operative(s, 3), 74, 24);
  run(s, 40 * 30 + 3);
  const GO_HOME = `
local cl = require("cyberlane")
local retreat = require("cyberlane.retreat")
local track = require("cyberlane.track")
local tracker = track.new(cl.init)
function on_start(init) print("innate " .. tostring(retreat.innate_uplink())) end
function on_window(view)
  tracker:update(view)
  local id = retreat.uplink(view)
  if view.window % 10 == 0 then print("uplink " .. tostring(id) .. " in build " .. #view.self.build.programs) end
  retreat.go_home(view, tracker)
end`;
  const r = rig(s, pkg("go-home", "full", GO_HOME));
  assert.equal(await r.runtime.start(), "running");
  const casts: Command[] = [];
  for (let w = 0; w < 70; w++) for (const c of await window(s, r)) if (c.type === "cast") casts.push(c);
  const log = r.runtime.view().log;
  assert.ok(log.includes("innate uplink"), log.join("|"));
  assert.ok(log.some((l) => l.startsWith("uplink uplink in build 0")), log.join("|"));
  assert.deepEqual(casts, [{ type: "cast", program: "uplink" }], "one cast of the innate Uplink, by its id");
  assert.ok(Math.abs(me.x - 37.5) > 20, `home after the channel: x = ${me.x}`);
  // What Game.foreignCast predicts the script's cast with: the innate Uplink, though no build lists it.
  const book = new ProgramBook(s.ctx.balance);
  const v = wire(s);
  assert.deepEqual(v.self.build.programs, []);
  assert.equal(book.held(v.self.build.programs, "uplink"), book.uplink);
  assert.equal(book.uplink?.recall, true);
  r.runtime.dispose();
});

test("keys: in a scripted match, the engage key of assist-combo sends its Programs and its attack at the nearest enemy Operative", async () => {
  const s = scene();
  const line = (id: string): ProgramDef => (BUILDS.poke.opening.find((x) => "program" in x && x.program.id === id) as { program: ProgramDef }).program;
  equip(s, 0, [line("needle"), line("lance")]);
  place(s, operative(s, 0), 30, 20);
  // In sight, in reach of the longer shot only: the engage has to walk up for the other one.
  place(s, operative(s, 2), 43.6, 20);
  place(s, operative(s, 1), 8, 24);
  place(s, operative(s, 3), 72, 24);
  run(s, 3);
  const foe = operative(s, 2);
  const r = rig(s, loadScript("assist-combo"));
  assert.equal(await r.runtime.start(), "running");
  for (let w = 0; w < 10; w++) assert.deepEqual(await window(s, r), [], "nothing without the key: no enemy is held, so the combo does not open");
  const before = foe.hp;
  const at = { ...foe };
  r.runtime.key("engage", true);
  r.runtime.key("engage", false);
  const sent: Command[] = [];
  for (let w = 0; w < 50; w++) sent.push(...(await window(s, r)));
  const casts = sent.filter((c) => c.type === "cast").map((c) => (c as { program: string }).program);
  assert.ok(casts.includes("lance") && casts.includes("needle"), `both Programs went out: ${casts.join(",")}`);
  assert.ok(sent.some((c) => c.type === "attack"), "the attack closes in between the casts");
  assert.ok(foe.hp < before, "the target lost Integrity");
  assert.ok(Math.hypot(operative(s, 0).x - at.x, operative(s, 0).y - at.y) < 13, "the Operative walked up to it");
  r.runtime.dispose();
});

// ---- against the real match server -----------------------------------------------------------------------------

test("server: the script sees the server's views field for field, and its commands are stamped with the window of their view", async () => {
  const seat = 0;
  const truth = new Map<number, PlayerView>();
  // The match clock is the test's (ManualClock): the match moves one command window at a time, and only once the
  // script has answered the last view and the server has answered every command. So every command must land in the
  // window of the view it was decided on, whatever the machine's load. What happens to an answer that comes after
  // the next view is the test "an answer one window late ..." above.
  const clock = new ManualClock();
  const timers = new ManualTimers();
  const server = await startServer({
    port: 0,
    log: () => undefined,
    clock,
    loading: { countdownMs: 0 },
    seed: 5,
    hooks: {
      boundary: (_room, match: LiveMatch) => {
        const { snapshot, events } = wireView(buildPlayerView(match.ctx, match.world, seat));
        truth.set(snapshot.tick, structuredClone(toPlayerView(snapshot, events)));
      },
    },
  });
  const ws = new WebSocket(server.wsUrl);
  let runtime: ScriptRuntime | null = null;
  try {
    await new Promise<void>((resolve, reject) => {
      ws.on("open", () => resolve());
      ws.on("error", reject);
    });
    const send = (m: object): void => ws.send(JSON.stringify(m));
    const decoder = new ViewDecoder();
    const seen: PlayerView[] = [];
    let n = 0;
    let answered = 0;
    let lastTick = -1;
    let tickMs = 0;
    let started = false;
    let running = false;
    ws.on("message", (data) => {
      const msg = JSON.parse(String(data)) as ServerMessage;
      if (msg.t === "welcome") send({ t: "create", mode: "1v1", map: "backstreet", bots: "programs" });
      else if (msg.t === "room" && msg.room.state === "lobby" && !started) {
        started = true;
        send({ t: "start" });
      } else if (msg.t === "loading") {
        running = msg.loading.phase === "running";
      } else if (msg.t === "start") {
        send({ t: "ready" });
        const m = msg.match;
        assert.equal(m.automation, "full");
        assert.equal(m.windowTicks, 3);
        tickMs = 1000 / m.tickRate;
        const p = loadScript("bot-baseline");
        runtime = new ScriptRuntime({
          package: p,
          params: { lane: "mid" },
          hash: lock(p, { lane: "mid" }).hash,
          level: "full",
          roomLevel: m.automation,
          init: { seat: m.seat, team: m.team, slot: m.seat % m.mode.teamSize, teamSize: m.mode.teamSize, tickRate: m.tickRate, windowTicks: m.windowTicks, map: m.map, balance: m.balance, mode: m.mode, pricing: m.pricing },
          spawn: () => {
            const pair = portPair(undefined, seen);
            serveScriptHost(pair.worker);
            return { port: pair.page, terminate: () => undefined };
          },
          createWorker: (port, options) => new ScriptWorker(port, { ...options, timers }),
          sink: {
            submit: (cmd) => {
              send({ t: "cmd", n, cmd });
              return n++;
            },
          },
          now: () => performance.now(),
        });
        void runtime.start();
      } else if (msg.t === "view") {
        const view = decoder.apply(msg);
        if (view) {
          lastTick = view.tick;
          runtime?.onView(view, performance.now());
        }
      } else if (msg.t === "ack") {
        answered++;
        runtime?.onAck(msg.n, msg.w);
      } else if (msg.t === "error" && msg.n !== undefined) {
        answered++;
        runtime?.onRefused(msg.n);
      }
    });
    send({ t: "hello", v: PROTOCOL_VERSION, name: "Script" });
    await until(() => runtime !== null && runtime.state !== "starting" && lastTick === 0 && running, "start of the match and of the script");
    const rt = runtime as ScriptRuntime | null;
    assert.ok(rt, "the match started");
    assert.equal(rt.state, "running", rt.view().reason ?? "");
    // Thirty seconds of the match, window by window: the bot leaves the base, buys, and walks down the lane. The
    // clock first moves half a tick, so that every step ends between two ticks, never on one.
    clock.advance(tickMs / 2);
    for (let w = 1; w <= 300; w++) {
      clock.advance(3 * tickMs);
      await until(
        () => lastTick === 3 * w && rt.stats.answers === rt.stats.windows && answered === n,
        `view of window ${w}, the script's answer to it and the server's answers to its commands (view ${lastTick}, ${rt.stats.answers}/${rt.stats.windows} answers, ${answered}/${n} commands answered)`,
      );
    }
    const st = rt.stats;
    assert.equal(rt.state, "running", rt.view().reason ?? "");
    assert.deepEqual(
      seen.filter((v) => v.tick > 0).map((v) => v.tick),
      Array.from({ length: 300 }, (_, i) => 3 * (i + 1)),
      "the script saw the view of every window once, in order",
    );
    for (const v of seen) assert.deepEqual(v, truth.get(v.tick), `the script's view of tick ${v.tick} is the server's`);
    // Thirty seconds of a script without Programs: a purchase, the walk out, a handful of attack orders.
    assert.ok(st.commands >= 5, `the bot acted: ${st.commands} commands`);
    console.log(
      `  script against the server: ${st.windows} views, ${st.commands} commands, ${st.onTime}/${st.onTime + st.missed} in their window; view to commands sent ${median(st.answerMs).toFixed(2)} ms median (max ${Math.max(...st.answerMs).toFixed(1)}), in the host ${median(st.workerMs).toFixed(2)} ms median, ${st.instructionsPeak} instructions at most`,
    );
    // Every answer was back before the next view, so every command is stamped with the window of its view.
    assert.equal(st.lateAnswers, 0);
    assert.equal(st.dropped, 0, "no command was refused or dropped");
    assert.equal(st.onTime, st.commands, `commands in the window of their view: ${st.onTime} of ${st.commands} (${st.missed} later)`);
    assert.equal(st.missed, 0);
  } finally {
    (runtime as ScriptRuntime | null)?.dispose();
    ws.close();
    await server.close();
  }
});

// ---- the hand next to an assist script, against the rules core ------------------------------------------------------

interface Patrol {
  lastHits: number;
  /** Orders of the hand, and how many of them the Operative completed (it stood at the point when the next one came). */
  orders: number;
  arrived: number;
  /** Commands the client gave again for the hand, and stops that ended a script's attack. */
  resumed: number;
  stops: number;
  scriptTypes: Set<string>;
  /** Ticks the Operative stood although the hand's order was not done. */
  stuckTicks: number;
}

/**
 * Three minutes on the small lane with waves. The hand walks: every three seconds it orders a walk to another
 * point behind the own wave. The orbwalk assist (level "No movement") takes last hits. With `resume` the client
 * gives the hand's order again after each of the script's shots, as the game does.
 */
async function patrol(resume: boolean): Promise<Patrol> {
  const s = scene({ waves: true });
  const me = operative(s, 0);
  place(s, me, 34, 18);
  place(s, operative(s, 1), 8, 24);
  place(s, operative(s, 2), 72, 16);
  place(s, operative(s, 3), 72, 24);
  const host = await createScriptHost({ package: loadScript("assist-orbwalk"), params: { deny: false, harass: false }, init: initFor(s, 0), modeAutomation: "noMovement" });
  const hand = new HandOrder(s.ctx.rules.tickRate, true);
  const out: Patrol = { lastHits: 0, orders: 0, arrived: 0, resumed: 0, stops: 0, scriptTypes: new Set(), stuckTicks: 0 };
  let goal: { x: number; y: number } | null = null;
  for (let w = 0; w < 1800; w++) {
    const view = wire(s);
    if (resume) {
      const again = hand.onView(view);
      if (again) {
        submitCommand(s.ctx, s.world, 0, again);
        if (again.type === "stop") out.stops++;
        else out.resumed++;
      }
    }
    if (w % 30 === 0) {
      // The hand: a point three to seven metres behind the foremost own Drone, alternating across the lane.
      let front = -1;
      for (const e of view.entities) if (e.kind === "drone" && e.team === "A" && e.x > front) front = e.x;
      if (front > 0) {
        if (goal) {
          out.orders++;
          if (Math.hypot(goal.x - me.x, goal.y - me.y) < 0.8) out.arrived++;
        }
        const k = Math.floor(w / 30);
        goal = { x: front - 3 - (k % 3) * 2, y: k % 2 === 0 ? 17 : 23 };
        const cmd: Command = { type: "move", x: goal.x, y: goal.y };
        submitCommand(s.ctx, s.world, 0, cmd);
        host.noteManual(cmd, view.tick);
        hand.hand(cmd);
      }
    }
    const result = host.onWindow(view);
    assert.equal(host.haltReason, null, host.haltReason?.detail ?? "");
    for (const cmd of result.commands) {
      out.scriptTypes.add(cmd.type);
      submitCommand(s.ctx, s.world, 0, cmd);
      hand.script(cmd, view.tick);
    }
    for (let i = 0; i < 3; i++) {
      const x = me.x;
      const y = me.y;
      step(s.ctx, s.world);
      if (goal && me.alive && Math.hypot(goal.x - me.x, goal.y - me.y) > 0.8 && Math.hypot(me.x - x, me.y - y) < 1e-6) out.stuckTicks++;
    }
  }
  out.lastHits = s.world.players[0].lastHits;
  return out;
}

test("hand and assist: the orbwalker takes last hits while the hand walks, and the walk is always finished", async () => {
  const withResume = await patrol(true);
  const without = await patrol(false);
  console.log(`  patrol with the orbwalk assist, 3 minutes: with the hand's order given again ${JSON.stringify({ ...withResume, scriptTypes: [...withResume.scriptTypes] })}; without ${JSON.stringify({ ...without, scriptTypes: [...without.scriptTypes] })}`);
  assert.deepEqual([...withResume.scriptTypes], ["attack"], "the script itself only attacks");
  // The numbers move with the balance (a balancing round runs on content/); the relations hold.
  assert.ok(withResume.lastHits >= 3, `last hits while walking: ${withResume.lastHits}`);
  assert.ok(withResume.resumed >= 1, `the hand's walk was given again after the script's shots: ${withResume.resumed}`);
  assert.ok(withResume.arrived >= withResume.orders * 0.85, `walks finished: ${withResume.arrived} of ${withResume.orders}`);
  // Without it the script's attack order replaces the walk and the Operative stands until the next click.
  assert.ok(without.arrived < withResume.arrived, `without: ${without.arrived} of ${without.orders} walks finished`);
  assert.ok(withResume.stuckTicks < without.stuckTicks, `ticks standing short of the goal: ${withResume.stuckTicks} against ${without.stuckTicks}`);
});

test("hand order: what is given again, and when", () => {
  const s = duel();
  const view = (): PlayerView => wire(s);
  const self = view().self;
  const foe = view().entities.find((e) => e.kind === "operative" && e.team === "B");
  assert.ok(foe);
  const hold = new HandOrder(30, true);
  // No order of the hand, level "No movement": the script's attack is ended with a stop once it has waited out.
  hold.script({ type: "attack", target: foe.id }, 0);
  assert.equal(hold.waiting, true);
  assert.equal(hold.onView({ ...view(), tick: 3 }), null, "the shot has not left yet");
  assert.deepEqual(hold.onView({ ...view(), tick: 6, events: [{ type: "attack", tick: 5, attacker: self.id, target: foe.id } as never] }), { type: "stop" });
  assert.equal(hold.waiting, false);
  // The hand walks; the script shoots; the walk is given again when the shot left, or after 0.7 s without one.
  hold.hand({ type: "move", x: 60, y: 20 });
  hold.script({ type: "attack", target: foe.id }, 9);
  assert.equal(hold.onView({ ...view(), tick: 12 }), null);
  assert.deepEqual(hold.onView({ ...view(), tick: 9 + 21 }), { type: "move", x: 60, y: 20 });
  assert.equal(hold.onView({ ...view(), tick: 33 }), null, "given again once");
  assert.deepEqual(hold.standing, { type: "move", x: 60, y: 20 });
  // The target leaves the view: the walk goes on at once.
  hold.script({ type: "attack", target: 424242 }, 36);
  assert.deepEqual(hold.onView({ ...view(), tick: 39 }), { type: "move", x: 60, y: 20 });
  // A new order of the hand ends the waiting; a stop of the hand clears the order.
  hold.script({ type: "attack", target: foe.id }, 42);
  hold.hand({ type: "attack", target: foe.id, keep: true });
  assert.equal(hold.waiting, false);
  assert.deepEqual(hold.standing, { type: "attack", target: foe.id, keep: true }, "a click's attack is given again as it was");
  hold.hand({ type: "stop" });
  assert.equal(hold.standing, null);
  // A script that steers itself (level "Fully scripted") takes the order over; nothing is given again.
  const free = new HandOrder(30, false);
  free.hand({ type: "move", x: 60, y: 20 });
  free.script({ type: "move", x: 10, y: 20 }, 0);
  assert.equal(free.standing, null);
  free.script({ type: "attack", target: foe.id }, 3);
  assert.equal(free.onView({ ...view(), tick: 3 + 21 }), null, "no stop outside the level \"No movement\"");
  // The walk is done when the Operative is there.
  const near = new HandOrder(30, true);
  near.hand({ type: "move", x: self.x + 0.2, y: self.y });
  assert.equal(near.onView(view()), null);
  assert.equal(near.standing, null);
});
