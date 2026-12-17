// The player's settings and key bindings, without a page: the reference of native/client/session/desk.
//
// What packages/client/src/settings.ts (loadSettings, saveSettings), keybindings.ts (KeyMap: loadOverrides, rebind,
// resetToDefaults, label) and the screens that draw them do (menu/settingsPanel.ts, menu/keyPanel.ts, audio/panel.ts,
// game/hud/settingsMenu.ts), with the drawing taken out. The desk owns both records, keeps them in a Store
// (connection.ts) under the browser's keys and with the browser's texts, changes them by the seam's intents
// SettingSet, KeyBind and KeysReset, and lists them as the seam's `Settings` (native/client/view/screens.h).
//   - The page's address (loadSettings' `?world=0&mute=1`) does not exist here: what is stored is what holds.
//   - Which key was pressed is the drawing side's; a KeyBind names the key by its position code and Shift, and the
//     rules of keyPanelModel.ts bindingOf and keybindings.ts rebound decide what becomes of it.
//   - The graphics settings (worldQuality, world, figures, stage3d) are the Settings module's: they are kept and
//     stored with the others as the browser stores them, and neither listed nor changed here.
// Stored text is somebody else's: it is tested before it is read.
import type { KeyAction } from "@cyberlane/script-host";
import { ANNOUNCER_VOICES, clampVolume, MIX_PRESETS, parseAnnouncerVoice, parseMixPreset, parseSubtitleScale, SUBTITLE_SCALES } from "../../../packages/client/src/audio/settingsModel.ts";
import { WORLD_QUALITIES } from "../../../packages/client/src/game/render/quality.ts";
import type { Action, KeyBinding } from "../../../packages/client/src/keybindings.ts";
import { DEFAULT_BINDINGS, PROGRAM_SLOTS, overridesOf, rebound } from "../../../packages/client/src/keybindings.ts";
import { bindingOf, keyRows, titleOf } from "../../../packages/client/src/menu/keyPanelModel.ts";
import type { KeyValueStore } from "../../../packages/client/src/scripts/library.ts";
import { ScriptKeys, shadowedAction } from "../../../packages/client/src/scripts/scriptKeys.ts";
import type { Settings } from "../../../packages/client/src/settings.ts";
import { DEFAULT_SETTINGS } from "../../../packages/client/src/settings.ts";
import type { Store } from "./connection.ts";

type Json = Record<string, unknown>;

/** settings.ts KEY. */
export const SETTINGS_STORAGE_KEY = "cyberlane.settings.v1";
/** keybindings.ts BINDINGS_STORAGE_KEY. */
export const BINDINGS_STORAGE_KEY = "cyberlane.bindings.v1";

/** The fields of settings.ts DEFAULT_SETTINGS in its order: the order in which the stored text names them. */
export const SETTING_KEYS: readonly string[] = [
  "worldQuality",
  "edgePan",
  "mouseCapture",
  "panSpeed",
  "cameraLocked",
  "lastHitMarker",
  "damageNumbers",
  "screenShake",
  "reducedMotion",
  "ultimateCutIn",
  "quickCast",
  "attackMoveClick",
  "world",
  "figures",
  "stage3d",
  "masterVolume",
  "sfxVolume",
  "announcerVolume",
  "voiceVolume",
  "musicVolume",
  "muted",
  "mixPreset",
  "announcer",
  "monoAudio",
  "subtitles",
  "subtitleScale",
  "visualCues",
  "moreLines",
];

/** settings.ts loadSettings and menu/settingsPanel.ts: the range of the camera's pan speed. */
const PAN_MIN = 12;
const PAN_MAX = 72;

/** menu/settingsPanel.ts inputSettings: the two checkboxes of the Settings tile. */
const INPUT_TOGGLES: readonly (readonly [string, string])[] = [
  ["mouseCapture", "Capture mouse during matches"],
  ["edgePan", "Move camera at screen edge"],
  // No row in the browser's panels (the lock key and the HUD's button toggle it); the drawing side reads it here.
  ["cameraLocked", "Lock camera on your Operative"],
];

/** game/hud/settingsMenu.ts `toggles`: the five checkboxes only the menu inside a match has. */
const COMBAT_TOGGLES: readonly (readonly [string, string])[] = [
  ["lastHitMarker", "Last-hit mark on enemy Drones"],
  ["damageNumbers", "Damage numbers"],
  ["screenShake", "Camera impulse on heavy hits"],
  ["ultimateCutIn", "Ultimate cut-in announcement"],
  ["reducedMotion", "Reduce combat motion"],
];

/** audio/panel.ts SLIDERS: the five volumes. */
const VOLUMES: readonly (readonly [string, string])[] = [
  ["masterVolume", "Master"],
  ["sfxVolume", "Effects"],
  ["announcerVolume", "Announcer"],
  ["voiceVolume", "Voices"],
  ["musicVolume", "Music"],
];

/**
 * The settings a SettingSet switches with `on`: every checkbox of the screens, and `cameraLocked`, which no screen
 * lists (the camera lock's key changes it).
 */
const SWITCHES: readonly string[] = [
  "mouseCapture",
  "edgePan",
  "lastHitMarker",
  "damageNumbers",
  "screenShake",
  "ultimateCutIn",
  "reducedMotion",
  "attackMoveClick",
  "muted",
  "moreLines",
  "monoAudio",
  "subtitles",
  "visualCues",
  "cameraLocked",
];

/** What a KeyBind's `action` starts with when it names an action of the script package (menu/keyPanel.ts row ids). */
const SCRIPT_PREFIX = "script:";

/** menu/keyPanel.ts: the paragraph under the key list. */
const KEYS_NOTE =
  "Shift + a Program key is the second Program layer. A script's keys reach only your own script while it runs; they do nothing without it. Captions inside a running match follow at the next match.";

/** game/render/quality.ts qualityPreference. */
function qualityOf(value: unknown): string {
  return WORLD_QUALITIES.find((q) => q === value) ?? "auto";
}

/** True for what JSON calls an object: the only form either stored text may have. */
function isRecord(value: unknown): boolean {
  return typeof value === "object" && value !== null && !Array.isArray(value);
}

/** The settings as settings.ts DEFAULT_SETTINGS has them, as a plain object with its keys in SETTING_KEYS' order. */
function defaultValues(): Json {
  const defaults = DEFAULT_SETTINGS as unknown as Json;
  const out: Json = {};
  for (const k of SETTING_KEYS) out[k] = defaults[k];
  return out;
}

/**
 * settings.ts loadSettings without the page's address: a stored key counts only if its type is the default's type;
 * then the choices are parsed and the numbers clamped. A text that cannot be read gives the defaults.
 */
export function loadSettings(store: Store): Json {
  const out = defaultValues();
  let parsed: unknown;
  try {
    const raw = store.get(SETTINGS_STORAGE_KEY);
    parsed = raw ? JSON.parse(raw) : {};
  } catch {
    return out;
  }
  // The browser reads keys off whatever was parsed: null throws there, and a text, a number or a list has none of them.
  if (!isRecord(parsed)) return out;
  const stored = parsed as Json;
  for (const k of SETTING_KEYS) {
    if (typeof stored[k] === typeof out[k]) out[k] = stored[k];
  }
  out.worldQuality = qualityOf(out.worldQuality);
  out.mixPreset = parseMixPreset(out.mixPreset);
  out.announcer = parseAnnouncerVoice(out.announcer);
  out.subtitleScale = parseSubtitleScale(out.subtitleScale);
  const defaults = defaultValues();
  for (const [k] of VOLUMES) out[k] = clampVolume(out[k], defaults[k] as number);
  const panSpeed = out.panSpeed as number;
  out.panSpeed = Number.isFinite(panSpeed) ? Math.max(PAN_MIN, Math.min(PAN_MAX, panSpeed)) : defaults.panSpeed;
  return out;
}

/**
 * keybindings.ts loadOverrides: the stored bindings that differ from the defaults. An entry is kept only if its
 * action exists and its `code` is a text; a text that cannot be read gives none.
 */
export function loadOverrides(store: Store): Record<Action, KeyBinding> {
  const out: Record<string, KeyBinding> = {};
  let parsed: unknown;
  try {
    const raw = store.get(BINDINGS_STORAGE_KEY);
    if (!raw) return out;
    parsed = JSON.parse(raw);
  } catch {
    return out;
  }
  if (!isRecord(parsed)) return out;
  const actions = Object.keys(DEFAULT_BINDINGS);
  for (const [action, b] of Object.entries(parsed as Json)) {
    if (!actions.includes(action) || !isRecord(b)) continue;
    const binding = b as Json;
    if (typeof binding.code === "string") out[action] = { code: binding.code, shift: binding.shift === true };
  }
  return out;
}

/** keybindings.ts codeLabel: a key's label from its position code. */
function codeLabel(code: string): string {
  if (code.startsWith("Key")) return code.slice(3);
  if (code.startsWith("Digit")) return code.slice(5);
  if (code.startsWith("Arrow")) return code.slice(5);
  if (code === "Escape") return "Esc";
  return code;
}

/** keybindings.ts KeyMap.labelOf without the keyboard's layout, which only the drawing side knows. */
export function labelOf(b: KeyBinding): string {
  const base = codeLabel(b.code);
  return b.shift ? `Shift+${base}` : base;
}

/** One entry of the seam's `Settings::settings` with every field at its default (screens.h Setting). */
function entry(id: string, category: string, label: string, kind: string): Json {
  return { id, category, label, kind, on: false, value: 0, min: 0, max: 1, step: 0, valueText: "", choices: [], key: "", shift: false, action: "" };
}

/** A checkbox. */
function toggle(values: Json, id: string, category: string, label: string): Json {
  const out = entry(id, category, label, "Toggle");
  out.on = values[id] === true;
  return out;
}

/** A select: its options as the seam's `Choice`. */
function select(id: string, category: string, label: string, choices: Json[]): Json {
  const out = entry(id, category, label, "Choice");
  out.choices = choices;
  return out;
}

/** One option of a select (screens.h Choice). */
function option(id: string, label: string, tip: string, selected: boolean): Json {
  return { id, label, tip, selected, enabled: true };
}

/** A row of the key list. */
function keyEntry(id: string, category: string, label: string, binding: KeyBinding): Json {
  const out = entry(id, category, label, "Key");
  out.key = binding.code;
  out.shift = binding.shift === true;
  out.valueText = labelOf(binding);
  return out;
}

/** The Store as scripts/scriptKeys.ts reads and writes it. */
class StoreItems implements KeyValueStore {
  private readonly store: Store;

  constructor(store: Store) {
    this.store = store;
  }

  getItem(key: string): string | null {
    return this.store.get(key);
  }

  setItem(key: string, value: string): void {
    this.store.set(key, value);
  }
}

export class SettingsDesk {
  private readonly store: Store;
  /** settings.ts Settings as a plain object, its keys in SETTING_KEYS' order. */
  private values: Json;
  /** keybindings.ts KeyMap.bindings: every action's key. */
  private keys: Record<Action, KeyBinding>;
  /** The keys of the chosen (in a match: the locked) script package; null without one. */
  private script: ScriptKeys | null = null;

  constructor(store: Store) {
    this.store = store;
    this.values = loadSettings(store);
    this.keys = { ...DEFAULT_BINDINGS, ...loadOverrides(store) };
  }

  /** The settings as they stand (settings.ts Settings): a copy, so that a later change does not reach who holds it. */
  settings(): Settings {
    return { ...this.values } as unknown as Settings;
  }

  /** Every action's key as it stands (keybindings.ts KeyMap.bindings). */
  bindings(): Record<Action, KeyBinding> {
    return this.keys;
  }

  /** keybindings.ts KeyMap.label: what an action's key is called, for the action bar and the help texts. */
  label(action: Action): string {
    const binding = this.keys[action];
    return binding ? labelOf(binding) : "";
  }

  /** The script package whose keys the key list shows after the game's (menu/keyPanel.ts `script`); null for none. */
  setScript(packageName: string | null, actions: readonly KeyAction[]): void {
    this.script = packageName === null ? null : new ScriptKeys(packageName, actions, new StoreItems(this.store));
  }

  /** The script package's keys, for the match's input; null without a package. */
  scriptKeys(): ScriptKeys | null {
    return this.script;
  }

  /** settings.ts saveSettings. */
  private saveSettings(): void {
    this.store.set(SETTINGS_STORAGE_KEY, JSON.stringify(this.values));
  }

  /** keybindings.ts saveOverrides of overridesOf: only what differs from the defaults is stored. */
  private saveBindings(): void {
    this.store.set(BINDINGS_STORAGE_KEY, JSON.stringify(overridesOf(this.keys)));
  }

  /**
   * A control of the settings screens changed (their `change` and `input` handlers). What a page's control cannot
   * send is passed over: a value that is no number, a choice the select does not have, a setting no control has.
   */
  private set(i: Json): void {
    const id = typeof i.id === "string" ? i.id : "";
    if (SWITCHES.includes(id)) {
      if (typeof i.on !== "boolean") return;
      this.values[id] = i.on;
    } else if (id === "panSpeed") {
      // menu/settingsPanel.ts: a range from 12 to 72 in steps of 1.
      if (typeof i.value !== "number" || !Number.isFinite(i.value)) return;
      this.values.panSpeed = Math.max(PAN_MIN, Math.min(PAN_MAX, Math.round(i.value)));
    } else if (VOLUMES.some(([k]) => k === id)) {
      // audio/panel.ts: a range from 0 to 100 in steps of 1, the setting its hundredth; the seam's value is 0..1.
      if (typeof i.value !== "number" || !Number.isFinite(i.value)) return;
      this.values[id] = Math.round(Math.max(0, Math.min(1, i.value)) * 100) / 100;
    } else if (id === "mixPreset") {
      if (!MIX_PRESETS.some((p) => p.value === i.choice)) return;
      this.values.mixPreset = parseMixPreset(i.choice);
    } else if (id === "announcer") {
      if (!ANNOUNCER_VOICES.some((v) => v.value === i.choice)) return;
      this.values.announcer = parseAnnouncerVoice(i.choice);
    } else if (id === "subtitleScale") {
      if (!SUBTITLE_SCALES.some((s) => String(s.value) === i.choice)) return;
      this.values.subtitleScale = parseSubtitleScale(i.choice);
    } else {
      return;
    }
    this.saveSettings();
  }

  /**
   * menu/keyPanel.ts listen: the key taken while a row waited. Escape ends the wait and binds nothing; a key that
   * cannot carry an action is refused (keyPanelModel.ts bindingOf); a Program slot takes the plain key. The action
   * that held the key takes the one this action had (keybindings.ts rebound).
   */
  private bind(i: Json): void {
    const target = typeof i.action === "string" ? i.action : "";
    const code = typeof i.key === "string" ? i.key : "";
    if (code === "Escape") return;
    const press = { code, shiftKey: i.shift === true, ctrlKey: false, altKey: false, metaKey: false };
    if (target.startsWith(SCRIPT_PREFIX)) {
      if (!this.script || this.script.empty) return;
      const binding = bindingOf(null, press);
      if (binding) this.script.rebind(target.slice(SCRIPT_PREFIX.length), binding);
      return;
    }
    // Only the rows of the list can wait for a key: the second Program layer follows the first.
    if (!keyRows().some((r) => r.action === target)) return;
    const binding = bindingOf(target as Action, press);
    if (!binding) return;
    this.keys = rebound(this.keys, target as Action, binding);
    this.saveBindings();
  }

  /** menu/keyPanel.ts "Reset keys": keybindings.ts KeyMap.resetToDefaults, and the script's keys with them. */
  private reset(): void {
    this.keys = { ...DEFAULT_BINDINGS };
    this.saveBindings();
    if (this.script) this.script.reset();
  }

  /** Takes an intent of the settings screens; false if it is not one of them. */
  intent(i: Record<string, unknown>): boolean {
    const type = typeof i.type === "string" ? i.type : "";
    if (type === "SettingSet") {
      this.set(i);
      return true;
    }
    if (type === "KeyBind") {
      this.bind(i);
      return true;
    }
    if (type === "KeysReset") {
      this.reset();
      return true;
    }
    return false;
  }

  /**
   * The seam's `Settings` (screens.h), in the order of the menu inside a match (game/hud/settingsMenu.ts), which
   * shows every panel: mouse and camera, the combat toggles, the key list with the script's keys, the sound panel
   * and its accessibility section.
   */
  model(): Json {
    const v = this.values;
    const settings: Json[] = [];
    // ---- menu/settingsPanel.ts inputSettings
    for (const [id, label] of INPUT_TOGGLES) settings.push(toggle(v, id, "input", label));
    const panSpeed = v.panSpeed as number;
    const pan = entry("panSpeed", "input", "Camera pan speed", "Slider");
    pan.value = Math.fround(panSpeed);
    pan.min = Math.fround(PAN_MIN);
    pan.max = Math.fround(PAN_MAX);
    pan.step = Math.fround(1);
    pan.valueText = String(panSpeed);
    settings.push(pan);
    // ---- game/hud/settingsMenu.ts toggles
    for (const [id, label] of COMBAT_TOGGLES) settings.push(toggle(v, id, "combat", label));
    // ---- menu/keyPanel.ts keySettings
    for (const r of keyRows()) settings.push(keyEntry(r.action, "keys", r.title, this.keys[r.action]));
    if (this.script && !this.script.empty) {
      for (const r of this.script.rows()) {
        const shadow = shadowedAction(this.keys, r.binding);
        const title = shadow ? `${r.title} (in its matches before ${titleOf(shadow)})` : r.title;
        settings.push(keyEntry(`${SCRIPT_PREFIX}${r.id}`, "scriptKeys", title, r.binding));
      }
    }
    // The second layer of Program slots (13 to 24) has no row of its own in the browser: each follows its first-layer
    // twin with Shift. The drawing side reads every slot's key from this list, so they are listed after the rows.
    for (let slot = PROGRAM_SLOTS / 2 + 1; slot <= PROGRAM_SLOTS; slot++) {
      const action = `program${slot}` as Action;
      settings.push(keyEntry(action, "keys", `Program ${slot}`, this.keys[action]));
    }
    settings.push(toggle(v, "attackMoveClick", "keys", "Shift + right click attack-moves"));
    // ---- audio/panel.ts soundPanel
    settings.push(toggle(v, "muted", "sound", "Mute all sound"));
    settings.push(select("mixPreset", "sound", "Mix preset", MIX_PRESETS.map((p) => option(p.value, p.label, p.note, p.value === v.mixPreset))));
    for (const [id, label] of VOLUMES) {
      const percent = Math.round((v[id] as number) * 100);
      const volume = entry(id, "sound", label, "Slider");
      volume.value = Math.fround(percent / 100);
      volume.min = Math.fround(0);
      volume.max = Math.fround(1);
      volume.step = Math.fround(0.01);
      volume.valueText = `${percent}%`;
      settings.push(volume);
    }
    const announcer = select("announcer", "sound", "Announcer", ANNOUNCER_VOICES.map((a) => option(a.value, a.label, "", a.value === v.announcer)));
    announcer.action = "Preview";
    settings.push(announcer);
    settings.push(toggle(v, "moreLines", "sound", "More lines (figures speak on every occasion, not only after a take-down)"));
    settings.push(toggle(v, "monoAudio", "accessibility", "Mono audio downmix"));
    settings.push(toggle(v, "subtitles", "accessibility", "Subtitles (announcer & voices)"));
    settings.push(select("subtitleScale", "accessibility", "Text size", SUBTITLE_SCALES.map((s) => option(String(s.value), s.label, "", s.value === v.subtitleScale))));
    settings.push(toggle(v, "visualCues", "accessibility", "Visual threat & direction cues"));
    return { settings, keysNote: KEYS_NOTE };
  }
}
