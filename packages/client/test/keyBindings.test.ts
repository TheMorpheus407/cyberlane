import assert from "node:assert/strict";
import { test } from "node:test";
import { controlsModel } from "../src/game/hud/controlsModel.ts";
import { OrderGate, followAttackMove } from "../src/game/orderGate.ts";
import { DEFAULT_BINDINGS, KeyMap, bindable, overridesOf, rebound } from "../src/keybindings.ts";
import { bindingOf, keyRows, titleOf } from "../src/menu/keyPanelModel.ts";
import { HandOrder } from "../src/scripts/handOrder.ts";
import { SCRIPT_KEYS_STORAGE_KEY, ScriptKeys, shadowedAction } from "../src/scripts/scriptKeys.ts";

const press = (code: string, shiftKey = false, ctrlKey = false) => ({ code, shiftKey, ctrlKey, altKey: false, metaKey: false });

test("script keys: a package's actions with their defaults, rebound per package, stored only where they differ", () => {
  const data = new Map<string, string>();
  const store = { getItem: (k: string) => data.get(k) ?? null, setItem: (k: string, v: string) => void data.set(k, v) };
  const actions = [{ id: "engage", key: "Space", title: "Engage" }, { id: "push", key: "KeyV" }];
  const keys = new ScriptKeys("assist-combo", actions, store);
  assert.deepEqual(keys.rows().map((r) => [r.id, r.title, r.binding.code]), [["engage", "Engage", "Space"], ["push", "push", "KeyV"]]);
  assert.equal(keys.actionOf("Space", false), "engage");
  assert.equal(keys.actionOf("Space", true), null, "Shift+Space is another key");
  keys.rebind("push", { code: "Space" });
  assert.equal(keys.actionOf("Space", false), "push");
  assert.equal(keys.actionOf("KeyV", false), "engage", "the action that held the key takes the other's old one");
  assert.deepEqual(JSON.parse(data.get(SCRIPT_KEYS_STORAGE_KEY) ?? "{}"), { "assist-combo": { engage: { code: "KeyV" }, push: { code: "Space" } } });
  assert.equal(new ScriptKeys("assist-combo", actions, store).actionOf("KeyV", false), "engage", "a new page reads the choice");
  assert.equal(new ScriptKeys("other", actions, store).actionOf("Space", false), "engage", "per package");
  keys.reset();
  assert.deepEqual(JSON.parse(data.get(SCRIPT_KEYS_STORAGE_KEY) ?? "{}"), {});
  assert.equal(new ScriptKeys("none", undefined, store).empty, true);
  assert.equal(new ScriptKeys("greedy", [{ id: "menu", key: "Escape" }], store).actionOf("Escape", false), null, "Escape stays the game's");
  // Space is the game's camera key: in a match with this script the script's key comes first, and the list says so.
  assert.equal(shadowedAction(DEFAULT_BINDINGS, { code: "Space" }), "cameraCenter");
  assert.equal(titleOf("cameraCenter"), "Camera on your Operative (hold)");
  assert.equal(titleOf("program14"), "Program slot 2 with Shift");
  assert.equal(shadowedAction(DEFAULT_BINDINGS, { code: "KeyV" }), null);
  assert.deepEqual(bindingOf(null, press("KeyV", true)), { code: "KeyV", shift: true }, "a script's action can take Shift");
});

test("keys: a rebound action takes the key, and the action that held it takes the old one", () => {
  const next = rebound(DEFAULT_BINDINGS, "attackMove", { code: "KeyS" });
  assert.deepEqual(next.attackMove, { code: "KeyS" });
  assert.deepEqual(next.stop, { code: "KeyA" }, "stop swapped onto the old attack-move key");
  assert.deepEqual(overridesOf(next), { attackMove: { code: "KeyS" }, stop: { code: "KeyA" } });
  assert.deepEqual(overridesOf(rebound(next, "attackMove", { code: "KeyA" })), {}, "back at the defaults nothing is stored");
});

test("keys: a Program slot takes its second-layer twin along, and swaps both with the slot it displaces", () => {
  const next = rebound(DEFAULT_BINDINGS, "program1", { code: "KeyW" });
  assert.deepEqual(next.program1, { code: "KeyW" });
  assert.deepEqual(next.program13, { code: "KeyW", shift: true });
  assert.deepEqual(next.program2, { code: "KeyQ" });
  assert.deepEqual(next.program14, { code: "KeyQ", shift: true });
  const codes = Object.values(next).map((b) => `${b.shift ? "S+" : ""}${b.code}`);
  assert.equal(new Set(codes).size, codes.length, "no two actions share a key");
});

test("keys: the key map answers events with the new binding, labels it, and the list offers attack-move first", () => {
  const keys = new KeyMap({});
  keys.rebind("attackMove", { code: "KeyT" });
  assert.equal(keys.actionOf({ code: "KeyT", shiftKey: false, ctrlKey: false, altKey: false, metaKey: false } as KeyboardEvent), "attackMove");
  assert.equal(keys.actionOf({ code: "KeyA", shiftKey: false, ctrlKey: false, altKey: false, metaKey: false } as KeyboardEvent), null);
  assert.equal(keys.label("attackMove"), "T");
  assert.equal(controlsModel((action) => keys.label(action))[1][0], "T, then left click");
  keys.resetToDefaults();
  assert.equal(keys.label("attackMove"), "A");
  const rows = keyRows();
  assert.equal(rows[0].action, "attackMove");
  assert.equal(rows.filter((r) => r.action.startsWith("program")).length, 12);
  assert.equal(new Set(rows.map((r) => r.action)).size, rows.length);
});

test("keys: what a key press binds", () => {
  assert.deepEqual(bindingOf("attackMove", press("KeyT")), { code: "KeyT" });
  assert.deepEqual(bindingOf("attackMove", press("KeyT", true)), { code: "KeyT", shift: true });
  assert.deepEqual(bindingOf("program3", press("KeyT", true)), { code: "KeyT" }, "Shift is the second Program layer");
  assert.equal(bindingOf("attackMove", press("ShiftLeft", true)), null);
  assert.equal(bindingOf("attackMove", press("KeyT", false, true)), null);
  assert.equal(bindable("F11"), false);
});

test("order gate: views from before the latest own order took effect do not steer the prediction", () => {
  const gate = new OrderGate();
  const self = { alive: true, order: "attack" as const, targetId: 9, attackMove: { x: 5, y: 5 } };
  const idle = { mode: "idle", target: null };
  assert.deepEqual(followAttackMove(self, 30, 31, gate, idle), { kind: "attack", target: 9 });
  gate.ordered(4, 31);
  assert.equal(followAttackMove(self, 33, 34, gate, idle), null, "not acknowledged yet");
  gate.ack(4, 40);
  assert.equal(followAttackMove(self, 40, 41, gate, idle), null, "the view of the boundary tick is from before the order took effect");
  assert.deepEqual(followAttackMove(self, 41, 42, gate, idle), { kind: "attack", target: 9 });
  gate.ordered(5, 50);
  assert.equal(gate.current(52, 60), false);
  assert.equal(gate.current(52, 50 + 46), true, "a lost acknowledgement does not hold the views back for ever");
  gate.ordered(6, 100);
  gate.forget(6);
  assert.equal(gate.current(90, 101), true, "a refused command holds nothing back");
  assert.deepEqual(followAttackMove({ ...self, order: "move", targetId: null }, 120, 121, gate, idle), { kind: "move", x: 5, y: 5 });
  // Without an attack-move: a target the server's figure took on guard is followed too, a walk is not, and a
  // predicted attack ends when the server shows no order (the target was let go).
  assert.deepEqual(followAttackMove({ ...self, attackMove: null }, 120, 121, gate, idle), { kind: "attack", target: 9 });
  assert.equal(followAttackMove({ ...self, order: "move", targetId: null, attackMove: null }, 120, 121, gate, idle), null);
  assert.deepEqual(followAttackMove({ ...self, order: "none", targetId: null, attackMove: null }, 120, 121, gate, { mode: "attack", target: 9 }), { kind: "stand" });
  assert.equal(followAttackMove({ ...self, order: "none", targetId: null, attackMove: null }, 120, 121, gate, idle), null);
});

test("hand order: a gap closer ends every earlier order of the hand, the walk too", () => {
  const hand = new HandOrder(30, false);
  hand.hand({ type: "attack", target: 7 });
  hand.escaped();
  assert.equal(hand.standing, null);
  hand.hand({ type: "attackMove", x: 3, y: 4 });
  hand.escaped();
  assert.equal(hand.standing, null);
  hand.hand({ type: "move", x: 3, y: 4 });
  hand.escaped();
  assert.equal(hand.standing, null);
});
