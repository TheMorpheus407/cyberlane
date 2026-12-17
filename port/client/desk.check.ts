// Checks port/client/headless/desk.ts (the settings and key bindings of the reference client) and writes the steps
// the C++ test replays: native/tests/client/fixtures/desk.json.
//
//   node --import ./port/client/lib/register.mjs port/client/desk.check.ts
//
// Prints `ok` or throws. A step of the fixture: `store` (if there: the store is emptied and filled with these texts),
// `fresh` (a new desk is made on the store), `script` (if there: the script package whose keys are listed, or null),
// `intents` (taken in order), then what the desk says after them: `model`, `settings`, `bindings`, and `stored`, the
// whole content of the store.
import assert from "node:assert/strict";
import { mkdirSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { DEFAULT_AUDIO_SETTINGS } from "../../packages/client/src/audio/settingsModel.ts";
import { BINDINGS_STORAGE_KEY as BROWSER_BINDINGS_KEY, DEFAULT_BINDINGS, PROGRAM_SLOTS } from "../../packages/client/src/keybindings.ts";
import { keyRows } from "../../packages/client/src/menu/keyPanelModel.ts";
import { SCRIPT_KEYS_STORAGE_KEY } from "../../packages/client/src/scripts/scriptKeys.ts";
import { DEFAULT_SETTINGS } from "../../packages/client/src/settings.ts";
import type { Store } from "./headless/connection.ts";
import { BINDINGS_STORAGE_KEY, SETTING_KEYS, SETTINGS_STORAGE_KEY, SettingsDesk } from "./headless/desk.ts";

type Json = Record<string, unknown>;

class MemoryStore implements Store {
  readonly items = new Map<string, string>();
  get(key: string): string | null {
    return this.items.get(key) ?? null;
  }
  set(key: string, value: string): void {
    this.items.set(key, value);
  }
}

interface Script {
  packageName: string;
  actions: { id: string; key: string; title?: string }[];
}

const steps: Json[] = [];
const store = new MemoryStore();
let desk = new SettingsDesk(store);

/** One step: played here, and written down for the C++ test. */
function step(opts: { store?: Record<string, string>; fresh?: boolean; script?: Script | null; intents?: Json[] }): { model: Json; rows: Map<string, Json> } {
  const out: Json = {};
  if (opts.store) {
    out.store = opts.store;
    store.items.clear();
    for (const [k, v] of Object.entries(opts.store)) store.items.set(k, v);
  }
  out.fresh = opts.fresh === true || opts.store !== undefined;
  if (out.fresh) desk = new SettingsDesk(store);
  if (opts.script !== undefined) {
    out.script = opts.script;
    desk.setScript(opts.script ? opts.script.packageName : null, opts.script ? opts.script.actions : []);
  }
  out.intents = opts.intents ?? [];
  for (const i of out.intents as Json[]) assert.equal(desk.intent(i), true, `intent ${String(i.type)} is taken`);
  const model = JSON.parse(JSON.stringify(desk.model())) as Json;
  out.model = model;
  out.settings = JSON.parse(JSON.stringify(desk.settings()));
  out.bindings = JSON.parse(JSON.stringify(desk.bindings()));
  out.stored = Object.fromEntries(store.items);
  steps.push(out);
  return { model, rows: new Map((model.settings as Json[]).map((s) => [s.id as string, s])) };
}

const set = (id: string, fields: Json): Json => ({ type: "SettingSet", id, on: false, value: 0, choice: "", ...fields });
const bind = (action: string, key: string, shift = false): Json => ({ type: "KeyBind", action, key, shift });
const reset: Json = { type: "KeysReset" };
const storedSettings = (): Json => JSON.parse(store.items.get(SETTINGS_STORAGE_KEY) ?? "null") as Json;
const storedBindings = (): Json => JSON.parse(store.items.get(BINDINGS_STORAGE_KEY) ?? "null") as Json;
const row = (rows: Map<string, Json>, id: string): Json => {
  const r = rows.get(id);
  assert.ok(r, `the model has ${id}`);
  return r;
};

// ---- the tables the desk repeats are the browser's
assert.deepEqual([...SETTING_KEYS], Object.keys(DEFAULT_SETTINGS), "SETTING_KEYS is DEFAULT_SETTINGS' keys in order");
assert.equal(BINDINGS_STORAGE_KEY, BROWSER_BINDINGS_KEY);
assert.equal(SETTINGS_STORAGE_KEY, "cyberlane.settings.v1");

// ---- defaults: an empty store
{
  const { model, rows } = step({ fresh: true });
  assert.deepEqual(desk.settings(), DEFAULT_SETTINGS);
  assert.deepEqual(desk.bindings(), DEFAULT_BINDINGS);
  assert.equal(store.items.size, 0, "nothing is stored before a change");
  const list = model.settings as Json[];
  assert.deepEqual(
    list.map((s) => s.id),
    [
      "mouseCapture", "edgePan", "cameraLocked", "panSpeed",
      "lastHitMarker", "damageNumbers", "screenShake", "ultimateCutIn", "reducedMotion",
      ...keyRows().map((r) => r.action),
      ...Array.from({ length: 12 }, (_, i) => `program${i + 13}`),
      "attackMoveClick",
      "muted", "mixPreset", "masterVolume", "sfxVolume", "announcerVolume", "voiceVolume", "musicVolume", "announcer", "moreLines",
      "monoAudio", "subtitles", "subtitleScale", "visualCues",
    ],
  );
  const categories = new Set(list.map((s) => s.category));
  assert.deepEqual([...categories], ["input", "combat", "keys", "sound", "accessibility"]);
  for (const s of list) {
    assert.deepEqual(Object.keys(s), ["id", "category", "label", "kind", "on", "value", "min", "max", "step", "valueText", "choices", "key", "shift", "action"]);
    assert.ok(["Toggle", "Choice", "Slider", "Key"].includes(s.kind as string));
    assert.notEqual(s.label, "");
    for (const c of s.choices as Json[]) assert.deepEqual(Object.keys(c), ["id", "label", "tip", "selected", "enabled"]);
    if (s.kind === "Toggle") assert.equal(s.on, (DEFAULT_SETTINGS as unknown as Json)[s.id as string], `${String(s.id)} shows its default`);
    if (s.kind === "Choice") assert.equal((s.choices as Json[]).filter((c) => c.selected).length, 1, `${String(s.id)} has one choice selected`);
  }
  assert.equal(list.filter((s) => s.kind === "Key").length, 13 + PROGRAM_SLOTS);
  const pan = row(rows, "panSpeed");
  assert.deepEqual([pan.value, pan.min, pan.max, pan.step, pan.valueText], [36, 12, 72, 1, "36"]);
  const master = row(rows, "masterVolume");
  assert.deepEqual([master.value, master.min, master.max, master.step, master.valueText], [Math.fround(0.85), 0, 1, Math.fround(0.01), "85%"]);
  assert.equal(row(rows, "musicVolume").valueText, `${Math.round(DEFAULT_AUDIO_SETTINGS.musicVolume * 100)}%`);
  assert.equal(row(rows, "announcer").action, "Preview");
  assert.deepEqual((row(rows, "announcer").choices as Json[]).find((c) => c.selected)?.id, "robot_system");
  assert.equal((row(rows, "mixPreset").choices as Json[])[0]?.tip, "Balanced competitive mix (-24 LUFS target)");
  assert.deepEqual((row(rows, "subtitleScale").choices as Json[]).map((c) => [c.id, c.label, c.selected]), [["1", "100%", true], ["1.5", "150%", false], ["2", "200%", false]]);
  const q = row(rows, "program1");
  assert.deepEqual([q.label, q.key, q.shift, q.valueText], ["Program slot 1", "KeyQ", false, "Q"]);
  assert.deepEqual([row(rows, "menu").valueText, row(rows, "panUp").valueText, row(rows, "scoreboard").valueText], ["Esc", "Up", "Tab"]);
  assert.match(model.keysNote as string, /^Shift \+ a Program key is the second Program layer\./);
  assert.equal(desk.label("attackMove"), "A");
  assert.equal(desk.label("program13"), "Shift+Q");
  assert.equal(desk.intent({ type: "ShopToggle" }), false, "another intent is not the desk's");
  assert.equal(desk.intent({}), false);
}

// ---- SettingSet: a toggle, the two kinds of slider, the three selects
{
  const { rows } = step({ intents: [set("edgePan", { on: false }), set("reducedMotion", { on: true }), set("attackMoveClick", { on: false })] });
  assert.equal(row(rows, "edgePan").on, false);
  assert.equal(row(rows, "reducedMotion").on, true);
  assert.equal(desk.settings().attackMoveClick, false);
  assert.deepEqual(Object.keys(storedSettings()), Object.keys(DEFAULT_SETTINGS), "the stored text names the keys in the browser's order");
  assert.deepEqual(storedSettings(), { ...DEFAULT_SETTINGS, edgePan: false, reducedMotion: true, attackMoveClick: false });
}
{
  const { rows } = step({ intents: [set("panSpeed", { value: 48 }), set("masterVolume", { value: Math.fround(0.4) }), set("musicVolume", { value: 0 })] });
  assert.deepEqual([row(rows, "panSpeed").value, row(rows, "panSpeed").valueText], [48, "48"]);
  assert.equal(desk.settings().masterVolume, 0.4, "a volume is a whole hundredth, also from a float");
  assert.deepEqual([row(rows, "masterVolume").value, row(rows, "masterVolume").valueText], [Math.fround(0.4), "40%"]);
  assert.equal(row(rows, "musicVolume").valueText, "0%");
}
{
  const { rows } = step({ intents: [set("mixPreset", { choice: "night" }), set("announcer", { choice: "anchor" }), set("subtitleScale", { choice: "1.5" })] });
  assert.deepEqual((row(rows, "mixPreset").choices as Json[]).filter((c) => c.selected).map((c) => c.id), ["night"]);
  assert.deepEqual((row(rows, "announcer").choices as Json[]).filter((c) => c.selected).map((c) => c.id), ["anchor"]);
  assert.deepEqual((row(rows, "subtitleScale").choices as Json[]).filter((c) => c.selected).map((c) => c.id), ["1.5"]);
  assert.equal(desk.settings().subtitleScale, 1.5);
}
// cameraLocked has no row and is switched all the same (the camera lock's key).
{
  step({ intents: [set("cameraLocked", { on: true })] });
  assert.equal(desk.settings().cameraLocked, true);
  assert.equal(storedSettings().cameraLocked, true);
}

// ---- clamping, and what no control can send
{
  const { rows } = step({ intents: [set("panSpeed", { value: 500 }), set("sfxVolume", { value: 7 }), set("voiceVolume", { value: -3 }), set("announcerVolume", { value: 0.337 })] });
  assert.equal(desk.settings().panSpeed, 72);
  assert.equal(desk.settings().sfxVolume, 1);
  assert.equal(desk.settings().voiceVolume, 0);
  assert.equal(desk.settings().announcerVolume, 0.34);
  assert.equal(row(rows, "announcerVolume").valueText, "34%");
}
{
  step({ intents: [set("panSpeed", { value: 1 }), set("panSpeed", { value: 40.6 })] });
  assert.equal(desk.settings().panSpeed, 41, "the range has steps of 1");
}
{
  const before = JSON.stringify(desk.settings());
  const text = store.items.get(SETTINGS_STORAGE_KEY);
  step({
    intents: [
      set("mixPreset", { choice: "loudest" }),
      set("announcer", { choice: "" }),
      set("subtitleScale", { choice: "3" }),
      set("worldQuality", { choice: "low" }),
      set("world", { on: false }),
      set("quickCast", { on: false }),
      set("nothing", { on: true }),
      { type: "SettingSet", id: "muted", on: "yes" },
      { type: "SettingSet", id: "panSpeed", value: "fast" },
      { type: "SettingSet", id: "masterVolume" },
      { type: "SettingSet", id: 7, on: true },
      { type: "SettingSet" },
    ],
  });
  assert.equal(JSON.stringify(desk.settings()), before, "what no control sends changes nothing");
  assert.equal(store.items.get(SETTINGS_STORAGE_KEY), text);
}

// ---- persistence: a second desk on the same store
{
  const before = JSON.stringify(desk.model());
  step({ fresh: true });
  assert.equal(JSON.stringify(desk.model()), before, "a new desk reads what the first one stored");
}

// ---- KeyBind: a free key, a conflict (the two swap), Shift, the Program layers
{
  const { rows } = step({ intents: [bind("stop", "KeyH")] });
  assert.deepEqual([row(rows, "stop").key, row(rows, "stop").shift, row(rows, "stop").valueText], ["KeyH", false, "H"]);
  assert.deepEqual(storedBindings(), { stop: { code: "KeyH" } }, "only what differs from the defaults is stored");
}
{
  // attackMove takes the shop's key: the shop gets the key attackMove had.
  const { rows } = step({ intents: [bind("attackMove", "KeyP")] });
  assert.equal(row(rows, "attackMove").key, "KeyP");
  assert.equal(row(rows, "shop").key, "KeyA");
  assert.deepEqual(storedBindings(), { attackMove: { code: "KeyP" }, stop: { code: "KeyH" }, shop: { code: "KeyA" } });
  assert.equal(desk.label("shop"), "A");
}
{
  const { rows } = step({ intents: [bind("uplink", "KeyG", true)] });
  assert.deepEqual([row(rows, "uplink").key, row(rows, "uplink").shift, row(rows, "uplink").valueText], ["KeyG", true, "Shift+G"]);
}
{
  // A Program slot takes the plain key also with Shift held, and its twin of the second layer follows.
  const { rows } = step({ intents: [bind("program1", "KeyZ", true)] });
  assert.deepEqual([row(rows, "program1").key, row(rows, "program1").shift], ["KeyZ", false]);
  assert.deepEqual(desk.bindings().program13, { code: "KeyZ", shift: true });
  assert.equal(desk.label("program13"), "Shift+Z");
}
{
  // Slot 2 takes slot 3's key: both layers swap.
  step({ intents: [bind("program2", "KeyE")] });
  const b = desk.bindings();
  assert.deepEqual([b.program2, b.program3, b.program14, b.program15], [{ code: "KeyE" }, { code: "KeyW" }, { code: "KeyE", shift: true }, { code: "KeyW", shift: true }]);
}
{
  // Refused: Escape (it ends the wait), a modifier alone, F11, CapsLock, no code, an action without a row, no action.
  const before = JSON.stringify(desk.bindings());
  const text = store.items.get(BINDINGS_STORAGE_KEY);
  step({
    intents: [
      bind("stop", "Escape"),
      bind("stop", "ShiftLeft"),
      bind("stop", "ControlRight"),
      bind("stop", "F11"),
      bind("stop", "CapsLock"),
      bind("stop", ""),
      bind("program13", "KeyK"),
      bind("fly", "KeyK"),
      bind("toString", "KeyK"),
      bind("script:jump", "KeyK"),
      { type: "KeyBind", action: "stop" },
      { type: "KeyBind", key: "KeyK" },
      { type: "KeyBind", action: 3, key: 4, shift: "no" },
    ],
  });
  assert.equal(JSON.stringify(desk.bindings()), before, "a refused key changes nothing");
  assert.equal(store.items.get(BINDINGS_STORAGE_KEY), text);
}
{
  const before = JSON.stringify(desk.bindings());
  step({ fresh: true });
  assert.equal(JSON.stringify(Object.entries(desk.bindings()).map(([a, b]) => [a, b.code, b.shift === true])), JSON.stringify(Object.entries(JSON.parse(before) as Record<string, { code: string; shift?: boolean }>).map(([a, b]) => [a, b.code, b.shift === true])), "a new desk reads the stored bindings");
}
// "Cancel / settings" can leave Escape; only the reset brings it back.
{
  const { rows } = step({ intents: [bind("menu", "F10"), bind("menu", "Escape")] });
  assert.equal(row(rows, "menu").key, "F10");
}

// ---- a script package's keys: listed after the game's, bound by `script:<id>`, kept under scriptKeys.ts' key
const script: Script = { packageName: "lane-helper", actions: [{ id: "jump", key: "KeyV", title: "Jump back" }, { id: "hold", key: "KeyH" }, { id: "mark", key: "F2", title: "Mark" }] };
{
  const { model, rows } = step({ script });
  const list = (model.settings as Json[]).filter((s) => s.category === "scriptKeys");
  assert.deepEqual(list.map((s) => s.id), ["script:jump", "script:hold", "script:mark"]);
  const ids = (model.settings as Json[]).map((s) => s.id);
  assert.equal(ids.indexOf("script:jump"), ids.indexOf("menu") + 1, "the script's rows follow the game's");
  assert.equal(ids.indexOf("attackMoveClick"), ids.indexOf("script:mark") + 1 + PROGRAM_SLOTS / 2);
  assert.deepEqual([row(rows, "script:jump").label, row(rows, "script:jump").key, row(rows, "script:jump").kind], ["Jump back", "KeyV", "Key"]);
  // "hold" sits on the key Stop was given above.
  assert.equal(row(rows, "script:hold").label, "hold (in its matches before Stop)");
}
{
  const { rows } = step({ intents: [bind("script:jump", "F2"), bind("script:hold", "KeyJ", true), bind("script:none", "KeyK"), bind("script:mark", "Escape")] });
  assert.deepEqual([row(rows, "script:jump").key, row(rows, "script:mark").key], ["F2", "KeyV"], "two actions of the package swap");
  assert.deepEqual([row(rows, "script:hold").key, row(rows, "script:hold").shift, row(rows, "script:hold").label], ["KeyJ", true, "hold"]);
  assert.deepEqual(JSON.parse(store.items.get(SCRIPT_KEYS_STORAGE_KEY) ?? "null"), { "lane-helper": { jump: { code: "F2" }, hold: { code: "KeyJ", shift: true }, mark: { code: "KeyV" } } });
}
{
  // A new desk with the package reads the package's stored keys.
  const { rows } = step({ fresh: true, script });
  assert.deepEqual([row(rows, "script:jump").key, row(rows, "script:hold").key, row(rows, "script:hold").shift], ["F2", "KeyJ", true]);
}

// ---- KeysReset: every default again, the script's too; the settings stay
{
  const settings = JSON.stringify(desk.settings());
  const { rows } = step({ intents: [reset] });
  assert.deepEqual(desk.bindings(), DEFAULT_BINDINGS);
  assert.equal(store.items.get(BINDINGS_STORAGE_KEY), "{}");
  assert.equal(store.items.get(SCRIPT_KEYS_STORAGE_KEY), "{}");
  assert.deepEqual([row(rows, "script:jump").key, row(rows, "script:hold").key, row(rows, "script:hold").shift, row(rows, "menu").key], ["KeyV", "KeyH", false, "Escape"]);
  assert.equal(JSON.stringify(desk.settings()), settings);
  assert.equal(desk.settings().attackMoveClick, false);
}
{
  const { model } = step({ script: null });
  assert.equal((model.settings as Json[]).some((s) => s.category === "scriptKeys"), false);
}

// ---- a damaged store
for (const text of ["{not json", "null", "[1,2]", "\"text\"", "7", "true", ""]) {
  step({ store: { [SETTINGS_STORAGE_KEY]: text, [BINDINGS_STORAGE_KEY]: text } });
  assert.deepEqual(desk.settings(), DEFAULT_SETTINGS, `settings stored as ${text} are the defaults`);
  assert.deepEqual(desk.bindings(), DEFAULT_BINDINGS, `bindings stored as ${text} are the defaults`);
}
{
  // Keys of the wrong type fall to their defaults, numbers are clamped, unknown choices and keys are passed over.
  const damaged = {
    edgePan: "no", mouseCapture: false, panSpeed: 900, cameraLocked: 1, lastHitMarker: null, damageNumbers: false, screenShake: [],
    worldQuality: "ultra", world: false, stage3d: true, masterVolume: 4, sfxVolume: -1, announcerVolume: "loud", voiceVolume: 0.5,
    mixPreset: "club", announcer: "system", subtitleScale: 9, visualCues: {}, moreLines: true, stranger: 1,
  };
  const { rows } = step({ store: { [SETTINGS_STORAGE_KEY]: JSON.stringify(damaged) } });
  assert.deepEqual(desk.settings(), {
    ...DEFAULT_SETTINGS, mouseCapture: false, panSpeed: 72, damageNumbers: false, world: false, stage3d: true, masterVolume: 1, sfxVolume: 0,
    voiceVolume: 0.5, announcer: "system", moreLines: true,
  });
  assert.equal(row(rows, "panSpeed").valueText, "72");
  assert.equal(store.items.get(SETTINGS_STORAGE_KEY), JSON.stringify(damaged), "reading stores nothing");
}
{
  const { rows } = step({ store: { [SETTINGS_STORAGE_KEY]: JSON.stringify({ panSpeed: 3, worldQuality: "low", subtitleScale: 2, musicVolume: 0.333 }) }, intents: [set("muted", { on: true })] });
  assert.equal(desk.settings().panSpeed, 12);
  assert.equal(desk.settings().worldQuality, "low", "the graphics choice is kept as it was stored");
  assert.equal(desk.settings().musicVolume, 0.333, "a stored volume is clamped only");
  assert.equal(row(rows, "musicVolume").valueText, "33%");
  assert.deepEqual(storedSettings(), { ...DEFAULT_SETTINGS, panSpeed: 12, worldQuality: "low", subtitleScale: 2, musicVolume: 0.333, muted: true });
}
{
  // Bindings: an entry counts only if its action exists and its code is a text.
  const damaged = {
    stop: { code: "KeyJ" }, shop: { code: 5 }, uplink: "KeyU", menu: null, fly: { code: "KeyK" }, toString: { code: "KeyL" },
    scoreboard: { code: "KeyM", shift: "yes" }, cameraLock: { code: "KeyN", shift: true }, panUp: ["KeyO"], program4: { shift: true },
  };
  const { rows } = step({ store: { [BINDINGS_STORAGE_KEY]: JSON.stringify(damaged) } });
  const b = desk.bindings();
  assert.deepEqual(Object.keys(b), Object.keys(DEFAULT_BINDINGS));
  assert.deepEqual([b.stop, b.scoreboard, b.cameraLock], [{ code: "KeyJ", shift: false }, { code: "KeyM", shift: false }, { code: "KeyN", shift: true }]);
  for (const a of ["shop", "uplink", "menu", "panUp", "program4"] as const) assert.deepEqual(b[a], DEFAULT_BINDINGS[a], `${a} keeps its default`);
  assert.equal(row(rows, "cameraLock").valueText, "Shift+N");
}
{
  // A change after such a load stores the bindings as they now stand.
  step({ intents: [bind("shop", "KeyJ")] });
  assert.deepEqual(storedBindings(), { stop: { code: "KeyP" }, shop: { code: "KeyJ" }, scoreboard: { code: "KeyM", shift: false }, cameraLock: { code: "KeyN", shift: true } });
}
{
  step({ intents: [reset] });
  assert.deepEqual(desk.bindings(), DEFAULT_BINDINGS);
}

const out = join(dirname(fileURLToPath(import.meta.url)), "..", "..", "native", "tests", "client", "fixtures", "desk.json");
mkdirSync(dirname(out), { recursive: true });
// One step per line: the file is read by a program, and a line is still a step in a diff.
writeFileSync(out, `{"steps": [\n${steps.map((s) => JSON.stringify(s)).join(",\n")}\n]}\n`);
console.log(`ok (${steps.length} steps, ${out.slice(out.indexOf("native/"))})`);
