// The script host behind a message port. The two halves are joined here by a pair of ports in one thread that
// clone every message the way a real Worker boundary does; the run in a real browser worker is
// scripts/browser-check.ts.
import assert from "node:assert/strict";
import { test } from "node:test";
import { buildPlayerView, createDrone, step, submitCommand } from "@cyberlane/sim";
import type { Scene } from "../../sim/test/helpers.ts";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import type { Port } from "../src/index.ts";
import { ScriptWorker, createScriptHost, serveScriptHost } from "../src/index.ts";
import { loadScript } from "../src/node.ts";
import { initFor, packageOf } from "./helpers.ts";

const clone = (globalThis as unknown as { structuredClone<T>(value: T): T }).structuredClone;

/** The promise must reject with an error whose message matches. */
async function rejects(promise: Promise<unknown>, pattern: RegExp): Promise<void> {
  let message: string | null = null;
  try {
    await promise;
  } catch (err) {
    message = err instanceof Error ? err.message : String(err);
  }
  assert.ok(message !== null, "expected a rejection");
  assert.match(message as string, pattern);
}

/** Two ends of a line. A message is cloned when it is posted and delivered in a later turn of the event loop. */
function line(): [Port, Port] {
  const make = (): Port & { peer: Port | null; listeners: ((event: { data: unknown }) => void)[] } => ({
    peer: null,
    listeners: [],
    postMessage(message) {
      const data = clone(message);
      const peer = this.peer as unknown as { listeners: ((event: { data: unknown }) => void)[] };
      void Promise.resolve().then(() => {
        for (const listener of peer.listeners) listener({ data });
      });
    },
    addEventListener(_type, listener) {
      this.listeners.push(listener);
    },
  });
  const a = make();
  const b = make();
  a.peer = b;
  b.peer = a;
  return [a, b];
}

function lane(): Scene {
  const s = scene();
  place(s, operative(s, 0), 36, 20);
  place(s, operative(s, 2), 41, 20);
  createDrone(s.ctx, s.world, 1, 0, "melee", 40, 17);
  run(s, 3);
  return s;
}

test("worker: a script behind a port sends the same commands as the same script in the same thread", async () => {
  const pkg = loadScript("bot-baseline");
  const params = { lane: "mid", role: "lane" };
  const direct = lane();
  const host = await createScriptHost({ package: pkg, params, init: initFor(direct, 0), seed: 5 });
  const remote = lane();
  const [client, server] = line();
  serveScriptHost(server);
  const worker = new ScriptWorker(client);
  const started = await worker.start({ package: pkg, params, init: initFor(remote, 0), seed: 5 });
  assert.equal(started.halt, null);
  assert.equal(started.hash, host.hash);
  assert.equal(started.level, "full");
  let commands = 0;
  for (let w = 0; w < 120; w++) {
    const here = host.onWindow(buildPlayerView(direct.ctx, direct.world, 0));
    const there = await worker.window(buildPlayerView(remote.ctx, remote.world, 0));
    assert.deepEqual(there.commands, here.commands, `window ${w}`);
    assert.equal(there.tick, remote.world.tick);
    commands += here.commands.length;
    for (const cmd of here.commands) submitCommand(direct.ctx, direct.world, 0, cmd);
    for (const cmd of there.commands) submitCommand(remote.ctx, remote.world, 0, cmd);
    for (let i = 0; i < 3; i++) {
      step(direct.ctx, direct.world);
      step(remote.ctx, remote.world);
    }
  }
  assert.ok(commands > 10, `the bot played: ${commands} commands`);
  assert.equal(worker.haltReason, null);
  assert.equal(worker.stats?.windows, 120);
  assert.equal(worker.stats?.instructionsTotal, host.stats.instructionsTotal, "the same instructions, to the count");
});

test("worker: pause, switches, the hand and team messages reach the host in order", async () => {
  const s = lane();
  const [client, server] = line();
  serveScriptHost(server);
  const worker = new ScriptWorker(client);
  const main = `
    local cl = require("cyberlane")
    function on_event(e) if e.type == "say" then print("heard " .. e.text) end end
    function on_window(view)
      cl.move(30, 20)
      local foe = cl.enemies("operative")[1]
      if foe then cl.attack(foe) end
    end`;
  const started = await worker.start({ package: packageOf(main), init: initFor(s, 0) });
  assert.equal(started.halt, null);
  const view = (): ReturnType<typeof buildPlayerView> => buildPlayerView(s.ctx, s.world, 0);
  assert.deepEqual((await worker.window(view())).commands.map((c) => c.type), ["move", "attack"]);
  worker.setSwitch("movement", false);
  assert.deepEqual((await worker.window(view())).commands.map((c) => c.type), ["attack"]);
  assert.equal(worker.control?.switches.movement, false);
  worker.setSwitch("movement", true);
  worker.noteManual({ type: "attack" });
  const held = await worker.window(view());
  assert.deepEqual(held.commands.map((c) => c.type), ["move"], "the hand has attack for a second");
  worker.setPaused(true);
  assert.deepEqual((await worker.window(view())).commands, []);
  worker.setPaused(false);
  worker.deliver({ type: "say", seat: 1, text: "back" });
  run(s, 60);
  const after = await worker.window(view());
  assert.deepEqual(after.commands.map((c) => c.type), ["move", "attack"]);
  assert.ok(after.log.includes("heard back"), after.log.join(" | "));
});

test("worker: a refused package rejects the start, a failing script reports its halt, a second start is refused", async () => {
  const s = lane();
  const [client, server] = line();
  serveScriptHost(server);
  const worker = new ScriptWorker(client);
  await rejects(worker.start({ package: packageOf("x = 1", { level: "full" }), init: initFor(s, 0), modeAutomation: "human" }), /mode/);
  const started = await worker.start({ package: packageOf('print("loading") error("broken on purpose")'), init: initFor(s, 0) });
  assert.equal(started.halt?.kind, "error");
  assert.match(started.halt?.detail ?? "", /broken on purpose/);
  assert.deepEqual(started.log, ["loading"]);
  const answer = await worker.window(buildPlayerView(s.ctx, s.world, 0));
  assert.deepEqual(answer.commands, []);
  assert.equal(answer.halt?.kind, "error");
  await rejects(worker.start({ package: packageOf("x = 1"), init: initFor(s, 0) }), /already runs a script/);
});

test("worker: a worker that does not answer in time is terminated and the script counts as halted", async () => {
  const s = lane();
  // A port into the void, and timers that the test fires by hand.
  const silent: Port = { postMessage() {}, addEventListener() {} };
  const timers: (() => void)[] = [];
  let terminated = 0;
  const worker = new ScriptWorker(silent, { timeoutMs: 250, terminate: () => terminated++, timers: { set: (fn) => timers.push(fn), clear: () => undefined } });
  const view = buildPlayerView(s.ctx, s.world, 0);
  const first = worker.window(view);
  const second = worker.window(view);
  assert.equal(timers.length, 2);
  timers[0]();
  const answer = await first;
  assert.deepEqual(answer.commands, []);
  assert.equal(answer.halt?.kind, "budget");
  assert.match(answer.halt?.message ?? "", /250 ms/);
  assert.equal((await second).halt?.kind, "budget", "every open question is answered");
  assert.equal(terminated, 1);
  timers[1]();
  assert.equal(terminated, 1, "terminated once");
  assert.equal((await worker.window(view)).halt?.kind, "budget", "and it stays halted");
  await rejects(worker.start({ package: packageOf("x = 1"), init: initFor(s, 0) }), /stopped/);
});
