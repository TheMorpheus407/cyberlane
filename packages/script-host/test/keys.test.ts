// Keys a package declares: what a manifest may name, and how a press reaches the script. The key is the player's
// input: it arrives as a private event, and what the script does about it passes the level, the switches and the
// hand's priority like everything else.
import assert from "node:assert/strict";
import { test } from "node:test";
import { operative, place, run, scene } from "../../sim/test/helpers.ts";
import type { KeyAction, ScriptManifest } from "../src/index.ts";
import { checkPackage, MAX_KEY_ACTIONS } from "../src/index.ts";
import { hostFor, packageOf, windowFor } from "./helpers.ts";

const KEYS: KeyAction[] = [{ id: "engage", key: "Space", title: "Engage" }, { id: "push", key: "KeyV" }];

const PRINT_KEYS = `local cl = require("cyberlane")
function on_event(ev) if ev.type == "key" then print(ev.action, tostring(ev.down), ev.tick) end end`;

function duel(): ReturnType<typeof scene> {
  const s = scene();
  place(s, operative(s, 0), 36, 20);
  place(s, operative(s, 2), 40, 20);
  place(s, operative(s, 1), 12, 20);
  place(s, operative(s, 3), 68, 20);
  run(s, 3);
  return s;
}

test("keys: a manifest names up to eight actions with a default key each, and nothing else", () => {
  const pkg = packageOf("-- nothing");
  const problems = (keys: unknown): string[] => checkPackage({ ...pkg, manifest: { ...pkg.manifest, keys } as ScriptManifest });
  assert.deepEqual(problems(KEYS), []);
  assert.deepEqual(problems(undefined), []);
  assert.equal(problems([{ id: "Engage", key: "Space" }]).length, 1, "upper case id");
  assert.equal(problems([{ id: "engage", key: "space bar" }]).length, 1, "not a key code");
  assert.equal(problems([{ id: "engage", key: "Space" }, { id: "engage", key: "KeyV" }]).length, 1, "listed twice");
  assert.equal(problems([{ id: "engage", key: "Space", title: "x".repeat(61) }]).length, 1, "title too long");
  assert.equal(problems(Array.from({ length: MAX_KEY_ACTIONS + 1 }, (_, i) => ({ id: `a${i}`, key: "KeyQ" }))).length, 1);
  assert.equal(problems("Space").length, 1);
});

test("keys: a press and a release reach the script as private events of the next window, only for declared actions", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, PRINT_KEYS, { log, keys: KEYS });
  windowFor(s, host, 0);
  host.deliver({ type: "key", action: "engage", down: true });
  host.deliver({ type: "key", action: "fly", down: true });
  host.deliver({ type: "key", action: "engage", down: false });
  run(s, 3);
  const tick = s.world.tick;
  windowFor(s, host, 0);
  assert.deepEqual(log, [`engage\ttrue\t${tick - 3}`, `engage\tfalse\t${tick - 3}`]);
  // A package without keys gets none, whatever the client sends.
  const bare: string[] = [];
  const other = await hostFor(s, 2, PRINT_KEYS, { log: bare });
  other.deliver({ type: "key", action: "engage", down: true });
  windowFor(s, other, 2);
  assert.deepEqual(bare, []);
});

test("keys: nothing while paused, at most eight in a window", async () => {
  const s = duel();
  const log: string[] = [];
  const host = await hostFor(s, 0, PRINT_KEYS, { log, keys: KEYS });
  host.setPaused(true);
  host.deliver({ type: "key", action: "push", down: true });
  host.setPaused(false);
  for (let i = 0; i < 12; i++) host.deliver({ type: "key", action: "engage", down: i % 2 === 0 });
  windowFor(s, host, 0);
  assert.equal(log.length, 8);
  assert.ok(log.every((l) => l.startsWith("engage")), "the key pressed during the pause is gone");
});

test("keys: what a key sets off stays inside the level and behind the hand's priority", async () => {
  const s = duel();
  // The script prints what the host answers to each command it tries.
  const ENGAGE = `local cl = require("cyberlane")
    local go = false
    function on_event(ev) if ev.type == "key" and ev.down then go = true end end
    function on_window(view)
      if not go then return end
      go = false
      print("move", select(2, cl.move(view.self.x + 5, view.self.y)))
      print("attack", select(2, cl.attack(cl.enemies("operative")[1])))
    end`;
  const log: string[] = [];
  const shopper = await hostFor(s, 0, ENGAGE, { log, keys: KEYS, level: "base" });
  shopper.deliver({ type: "key", action: "engage", down: true });
  assert.equal(windowFor(s, shopper, 0).commands.length, 0);
  assert.deepEqual(log, ["move\tlevel", "attack\tlevel"]);

  const held: string[] = [];
  const full = await hostFor(s, 2, ENGAGE, { log: held, keys: KEYS });
  windowFor(s, full, 2);
  full.noteManual({ type: "move" });
  full.deliver({ type: "key", action: "engage", down: true });
  const r = windowFor(s, full, 2);
  assert.deepEqual(r.commands.map((c) => c.type), ["attack"], "the attack in range goes out");
  assert.deepEqual(held, ["move\thand", "attack"], "the hand's walk keeps its second");
});
