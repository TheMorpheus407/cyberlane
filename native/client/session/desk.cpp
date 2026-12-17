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
#include "client/session/desk.h"

#include <tuple>

#include "base/inexact.h"
#include "client/audio/settingsModel.h"
#include "client/game/render/quality.h"
#include "client/menu/keyPanelModel.h"

namespace cl::client {

static base::Array<std::tuple<std::string, std::string>> INPUT_TOGGLES();
static base::Array<std::tuple<std::string, std::string>> COMBAT_TOGGLES();
static base::Array<std::tuple<std::string, std::string>> VOLUMES();
static base::Array<std::string> SWITCHES();
static std::string qualityOf(base::Json value);
static bool isRecord(base::Json value);
static Json defaultValues();
static std::string codeLabel(std::string code);
static Json entry(std::string id, std::string category, std::string label, std::string kind);
static Json toggle(Json values, std::string id, std::string category, std::string label);
static Json select(std::string id, std::string category, std::string label, base::Array<Json> choices);
static Json option(std::string id, std::string label, std::string tip, bool selected);
static Json keyEntry(std::string id, std::string category, std::string label, base::Ref<KeyBinding> binding);

/** The fields of settings.ts DEFAULT_SETTINGS in its order: the order in which the stored text names them. */
base::Array<std::string> SETTING_KEYS() {
  static thread_local const base::Array<std::string> value = {
      "worldQuality", "edgePan",       "mouseCapture",  "panSpeed",        "cameraLocked",    "lastHitMarker", "damageNumbers",
      "screenShake",  "reducedMotion", "ultimateCutIn", "quickCast",       "attackMoveClick", "world",         "figures",
      "stage3d",      "masterVolume",  "sfxVolume",     "announcerVolume", "voiceVolume",     "musicVolume",   "muted",
      "mixPreset",    "announcer",     "monoAudio",     "subtitles",       "subtitleScale",   "visualCues",    "moreLines",
  };
  return value;
}

/** settings.ts loadSettings and menu/settingsPanel.ts: the range of the camera's pan speed. */
constexpr double PAN_MIN = 12;
constexpr double PAN_MAX = 72;

/** menu/settingsPanel.ts inputSettings: the checkboxes of the Settings tile. */
static base::Array<std::tuple<std::string, std::string>> INPUT_TOGGLES() {
  static thread_local const base::Array<std::tuple<std::string, std::string>> value = {
      {"mouseCapture", "Capture mouse during matches"},
      {"edgePan", "Move camera at screen edge"},
      {"quickCast", "Quick cast (cast on key release)"},
      // No row in the browser's panels (the lock key and the HUD's button toggle it); the drawing side reads it here.
      {"cameraLocked", "Lock camera on your Operative"},
  };
  return value;
}

/** game/hud/settingsMenu.ts `toggles`: the five checkboxes only the menu inside a match has. */
static base::Array<std::tuple<std::string, std::string>> COMBAT_TOGGLES() {
  static thread_local const base::Array<std::tuple<std::string, std::string>> value = {
      {"lastHitMarker", "Last-hit mark on enemy Drones"}, {"damageNumbers", "Damage numbers"},       {"screenShake", "Camera impulse on heavy hits"},
      {"ultimateCutIn", "Ultimate cut-in announcement"},  {"reducedMotion", "Reduce combat motion"},
  };
  return value;
}

/** audio/panel.ts SLIDERS: the five volumes. */
static base::Array<std::tuple<std::string, std::string>> VOLUMES() {
  static thread_local const base::Array<std::tuple<std::string, std::string>> value = {
      {"masterVolume", "Master"}, {"sfxVolume", "Effects"}, {"announcerVolume", "Announcer"}, {"voiceVolume", "Voices"}, {"musicVolume", "Music"},
  };
  return value;
}

/**
 * The settings a SettingSet switches with `on`: every checkbox of the screens, and `cameraLocked`, which no screen
 * lists (the camera lock's key changes it).
 */
static base::Array<std::string> SWITCHES() {
  static thread_local const base::Array<std::string> value = {
      "mouseCapture",    "edgePan", "quickCast", "lastHitMarker", "damageNumbers", "screenShake", "ultimateCutIn", "reducedMotion",
      "attackMoveClick", "muted",   "moreLines", "monoAudio",     "subtitles",     "visualCues",  "cameraLocked",
  };
  return value;
}

/** What a KeyBind's `action` starts with when it names an action of the script package (menu/keyPanel.ts row ids). */
const std::string SCRIPT_PREFIX = "script:";

/** menu/keyPanel.ts: the paragraph under the key list. */
const std::string KEYS_NOTE =
    "Shift + a Program key is the second Program layer. A script's keys reach only your own script while it runs; they do nothing without it. "
    "Captions inside a running match follow at the next match.";

/** game/render/quality.ts qualityPreference. */
static std::string qualityOf(base::Json value) {
  const auto q = WORLD_QUALITIES().find([&](WorldQuality q) { return value == base::str(q); });
  return q.has() ? base::str(*q) : "auto";
}

/** True for what JSON calls an object: the only form either stored text may have. */
static bool isRecord(base::Json value) {
  return value.isObject();
}

/** The settings as settings.ts DEFAULT_SETTINGS has them, as a plain object with its keys in SETTING_KEYS' order. */
static Json defaultValues() {
  const auto defaults = base::toJson(DEFAULT_SETTINGS()).asObject();
  const Json out{};
  for (const auto& k : SETTING_KEYS()) out.set(k, defaults[k]);
  return out;
}

/**
 * settings.ts loadSettings without the page's address: a stored key counts only if its type is the default's type;
 * then the choices are parsed and the numbers clamped. A text that cannot be read gives the defaults.
 */
Json loadSettings(base::Ref<Store> store) {
  const auto out = defaultValues();
  base::Json parsed;
  try {
    const auto raw = store->get(SETTINGS_STORAGE_KEY);
    parsed = raw.has() && !raw->empty() ? base::Json::parse(*raw) : base::Json(Json{});
  } catch (...) {
    return out;
  }
  // The browser reads keys off whatever was parsed: null throws there, and a text, a number or a list has none of them.
  if (!isRecord(parsed)) return out;
  const auto stored = parsed.asObject();
  for (const auto& k : SETTING_KEYS()) {
    if (stored.get(k).orElse(base::Json{}).typeOf() == out[k].typeOf()) out.set(k, stored[k]);
  }
  out.set("worldQuality", qualityOf(out["worldQuality"]));
  out.set("mixPreset", base::str(parseMixPreset(out["mixPreset"])));
  out.set("announcer", base::str(parseAnnouncerVoice(out["announcer"])));
  out.set("subtitleScale", parseSubtitleScale(out["subtitleScale"]));
  const auto defaults = defaultValues();
  for (const auto& [k, label] : VOLUMES()) out.set(k, clampVolume(out[k], defaults[k].asNumber()));
  const double panSpeed = out["panSpeed"].asNumber();
  out.set("panSpeed", base::isFinite(panSpeed) ? base::max(PAN_MIN, base::min(PAN_MAX, panSpeed)) : defaults["panSpeed"]);
  return out;
}

/**
 * keybindings.ts loadOverrides: the stored bindings that differ from the defaults. An entry is kept only if its
 * action exists and its `code` is a text; a text that cannot be read gives none.
 */
base::Record<base::Ref<KeyBinding>, Action> loadOverrides(base::Ref<Store> store) {
  const base::Record<base::Ref<KeyBinding>, Action> out{};
  base::Json parsed;
  try {
    const auto raw = store->get(BINDINGS_STORAGE_KEY);
    if (!raw.has() || raw->empty()) return out;
    parsed = base::Json::parse(*raw);
  } catch (...) {
    return out;
  }
  if (!isRecord(parsed)) return out;
  const auto actions = DEFAULT_BINDINGS().keys();
  for (const auto& [action, b] : parsed.asObject().entries()) {
    if (!actions.includes(action) || !isRecord(b)) continue;
    const auto binding = b.asObject();
    if (binding.get("code").orElse(base::Json{}).isString())
      out.set(action, base::make<KeyBinding>({.code = binding["code"].asString(), .shift = binding.get("shift").orElse(base::Json{}) == true}));
  }
  return out;
}

/** keybindings.ts codeLabel: a key's label from its position code. */
static std::string codeLabel(std::string code) {
  if (base::startsWith(code, "Key")) return base::slice(code, 3);
  if (base::startsWith(code, "Digit")) return base::slice(code, 5);
  if (base::startsWith(code, "Arrow")) return base::slice(code, 5);
  if (code == "Escape") return "Esc";
  return code;
}

/** keybindings.ts KeyMap.labelOf without the keyboard's layout, which only the drawing side knows. */
std::string labelOf(base::Ref<KeyBinding> b) {
  const std::string base_ = codeLabel(b->code);
  return b->shift.orElse(false) ? base::cat("Shift+", base_) : base_;
}

/** One entry of the seam's `Settings::settings` with every field at its default (screens.h Setting). */
static Json entry(std::string id, std::string category, std::string label, std::string kind) {
  return {{"id", id},
          {"category", category},
          {"label", label},
          {"kind", kind},
          {"on", false},
          {"value", 0},
          {"min", 0},
          {"max", 1},
          {"step", 0},
          {"valueText", ""},
          {"choices", base::JsonArray{}},
          {"key", ""},
          {"shift", false},
          {"action", ""}};
}

/** A checkbox. */
static Json toggle(Json values, std::string id, std::string category, std::string label) {
  const auto out = entry(id, category, label, "Toggle");
  out.set("on", values.get(id).orElse(base::Json{}) == true);
  return out;
}

/** A select: its options as the seam's `Choice`. */
static Json select(std::string id, std::string category, std::string label, base::Array<Json> choices) {
  const auto out = entry(id, category, label, "Choice");
  out.set("choices", base::toJson(choices));
  return out;
}

/** One option of a select (screens.h Choice). */
static Json option(std::string id, std::string label, std::string tip, bool selected) {
  return {{"id", id}, {"label", label}, {"tip", tip}, {"selected", selected}, {"enabled", true}};
}

/** A row of the key list. */
static Json keyEntry(std::string id, std::string category, std::string label, base::Ref<KeyBinding> binding) {
  const auto out = entry(id, category, label, "Key");
  out.set("key", binding->code);
  out.set("shift", binding->shift == true);
  out.set("valueText", labelOf(binding));
  return out;
}

namespace {

/** The Store as scripts/scriptKeys.ts reads and writes it. */
class StoreItems : public KeyValueStore {
 private:
  const base::Ref<Store> store;

 public:
  explicit StoreItems(base::Ref<Store> store) : store(store) {}

  base::Null<std::string> getItem(std::string key) override { return this->store->get(key); }

  void setItem(std::string key, std::string value) override { this->store->set(key, value); }
};

}  // namespace

SettingsDesk::SettingsDesk(base::Ref<Store> store) : store(store) {
  this->values = loadSettings(store);
  this->keys = DEFAULT_BINDINGS().clone();
  this->keys.assign(loadOverrides(store));
}

/** The settings as they stand (settings.ts Settings): a copy, so that a later change does not reach who holds it. */
base::Ref<Settings> SettingsDesk::settings() {
  return base::castJson<base::Ref<Settings>>(this->values.clone());
}

/** Every action's key as it stands (keybindings.ts KeyMap.bindings). */
base::Record<base::Ref<KeyBinding>, Action> SettingsDesk::bindings() {
  return this->keys;
}

/** keybindings.ts KeyMap.label: what an action's key is called, for the action bar and the help texts. */
std::string SettingsDesk::label(Action action) {
  const auto binding = this->keys.get(action);
  return binding ? labelOf(*binding) : "";
}

/** The script package whose keys the key list shows after the game's (menu/keyPanel.ts `script`); null for none. */
void SettingsDesk::setScript(base::Null<std::string> packageName, base::Array<base::Ref<script::KeyAction>> actions) {
  this->script = packageName == base::none
                     ? base::none
                     : base::Null<base::Ref<ScriptKeys>>(base::create<ScriptKeys>(*packageName, actions, base::create<StoreItems>(this->store)));
}

/** The script package's keys, for the match's input; null without a package. */
base::Null<base::Ref<ScriptKeys>> SettingsDesk::scriptKeys() {
  return this->script;
}

/** settings.ts saveSettings. */
void SettingsDesk::saveSettings() {
  this->store->set(SETTINGS_STORAGE_KEY, base::stringify(this->values));
}

/** keybindings.ts saveOverrides of overridesOf: only what differs from the defaults is stored. */
void SettingsDesk::saveBindings() {
  this->store->set(BINDINGS_STORAGE_KEY, base::stringify(overridesOf(this->keys)));
}

/**
 * A control of the settings screens changed (their `change` and `input` handlers). What a page's control cannot
 * send is passed over: a value that is no number, a choice the select does not have, a setting no control has.
 */
void SettingsDesk::set(Json i) {
  const std::string id = i.get("id").orElse(base::Json{}).isString() ? i["id"].asString() : "";
  if (SWITCHES().includes(id)) {
    if (!i.get("on").orElse(base::Json{}).isBool()) return;
    this->values.set(id, i["on"]);
  } else if (id == "panSpeed") {
    // menu/settingsPanel.ts: a range from 12 to 72 in steps of 1.
    if (!i.get("value").orElse(base::Json{}).isNumber() || !base::isFinite(i["value"].asNumber())) return;
    this->values.set("panSpeed", base::max(PAN_MIN, base::min(PAN_MAX, base::round(i["value"].asNumber()))));
  } else if (VOLUMES().some([&](std::tuple<std::string, std::string> row) { return std::get<0>(row) == id; })) {
    // audio/panel.ts: a range from 0 to 100 in steps of 1, the setting its hundredth; the seam's value is 0..1.
    if (!i.get("value").orElse(base::Json{}).isNumber() || !base::isFinite(i["value"].asNumber())) return;
    this->values.set(id, base::round(base::max(0, base::min(1, i["value"].asNumber())) * 100) / 100);
  } else if (id == "mixPreset") {
    if (!MIX_PRESETS().some([&](base::Ref<MixPresetsEntry> p) { return base::str(p->value) == i.get("choice").orElse(base::Json{}); })) return;
    this->values.set("mixPreset", base::str(parseMixPreset(i["choice"])));
  } else if (id == "announcer") {
    if (!ANNOUNCER_VOICES().some([&](base::Ref<AnnouncerVoicesEntry> v) { return base::str(v->value) == i.get("choice").orElse(base::Json{}); }))
      return;
    this->values.set("announcer", base::str(parseAnnouncerVoice(i["choice"])));
  } else if (id == "subtitleScale") {
    if (!SUBTITLE_SCALES().some([&](base::Ref<SubtitleScalesEntry> s) { return base::str(s->value) == i.get("choice").orElse(base::Json{}); }))
      return;
    this->values.set("subtitleScale", parseSubtitleScale(i["choice"]));
  } else {
    return;
  }
  this->saveSettings();
}

/**
 * menu/keyPanel.ts listen: the key taken while a row waited. Escape ends the wait and binds nothing; a key that
 * cannot carry an action is refused (keyPanelModel.ts bindingOf); a Program slot takes the plain key. The action
 * that held the key takes the one this action had (keybindings.ts rebound).
 */
void SettingsDesk::bind(Json i) {
  const std::string target = i.get("action").orElse(base::Json{}).isString() ? i["action"].asString() : "";
  const std::string code = i.get("key").orElse(base::Json{}).isString() ? i["key"].asString() : "";
  if (code == "Escape") return;
  const auto press = base::make<KeyPress>(
      {.code = code, .shiftKey = i.get("shift").orElse(base::Json{}) == true, .ctrlKey = false, .altKey = false, .metaKey = false});
  if (base::startsWith(target, SCRIPT_PREFIX)) {
    if (!this->script || this->script->empty()) return;
    const auto binding = bindingOf(base::none, press);
    if (binding) this->script->rebind(base::slice(target, base::length(SCRIPT_PREFIX)), *binding);
    return;
  }
  // Only the rows of the list can wait for a key: the second Program layer follows the first.
  if (!keyRows().some([&](base::Ref<KeyRow> r) { return r->action == target; })) return;
  const auto binding = bindingOf(target, press);
  if (!binding) return;
  this->keys = rebound(this->keys, target, *binding);
  this->saveBindings();
}

/** menu/keyPanel.ts "Reset keys": keybindings.ts KeyMap.resetToDefaults, and the script's keys with them. */
void SettingsDesk::reset() {
  this->keys = DEFAULT_BINDINGS().clone();
  this->saveBindings();
  if (this->script) this->script->reset();
}

/** Takes an intent of the settings screens; false if it is not one of them. */
bool SettingsDesk::intent(base::Record<base::Json> i) {
  const std::string type = i.get("type").orElse(base::Json{}).isString() ? i["type"].asString() : "";
  if (type == "SettingSet") {
    this->set(i);
    return true;
  }
  if (type == "KeyBind") {
    this->bind(i);
    return true;
  }
  if (type == "KeysReset") {
    this->reset();
    return true;
  }
  return false;
}

/**
 * The seam's `Settings` (screens.h), in the order of the menu inside a match (game/hud/settingsMenu.ts), which
 * shows every panel: mouse and camera, the combat toggles, the key list with the script's keys, the sound panel
 * and its accessibility section.
 */
Json SettingsDesk::model() {
  const auto v = this->values;
  const base::Array<Json> settings{};
  // ---- menu/settingsPanel.ts inputSettings
  for (const auto& [id, label] : INPUT_TOGGLES()) settings.push(toggle(v, id, "input", label));
  const double panSpeed = v["panSpeed"].asNumber();
  const auto pan = entry("panSpeed", "input", "Camera pan speed", "Slider");
  pan.set("value", base::inexact::fround(panSpeed));
  pan.set("min", base::inexact::fround(PAN_MIN));
  pan.set("max", base::inexact::fround(PAN_MAX));
  pan.set("step", base::inexact::fround(1));
  pan.set("valueText", base::str(panSpeed));
  settings.push(pan);
  // ---- game/hud/settingsMenu.ts toggles
  for (const auto& [id, label] : COMBAT_TOGGLES()) settings.push(toggle(v, id, "combat", label));
  // ---- menu/keyPanel.ts keySettings
  for (const auto& r : keyRows()) settings.push(keyEntry(r->action, "keys", r->title, this->keys[r->action]));
  if (this->script && !this->script->empty()) {
    for (const auto& r : this->script->rows()) {
      const auto shadow = shadowedAction(this->keys, r->binding);
      const std::string title = shadow.has() && !shadow->empty() ? base::cat(r->title, " (in its matches before ", titleOf(*shadow), ")") : r->title;
      settings.push(keyEntry(base::cat(SCRIPT_PREFIX, r->id), "scriptKeys", title, r->binding));
    }
  }
  // The second layer of Program slots (13 to 24) has no row of its own in the browser: each follows its first-layer
  // twin with Shift. The drawing side reads every slot's key from this list, so they are listed after the rows.
  for (double slot = PROGRAM_SLOTS / 2 + 1; slot <= PROGRAM_SLOTS; slot++) {
    const Action action = base::cat("program", slot);
    settings.push(keyEntry(action, "keys", base::cat("Program ", slot), this->keys[action]));
  }
  settings.push(toggle(v, "attackMoveClick", "keys", "Shift + right click attack-moves"));
  // ---- audio/panel.ts soundPanel
  settings.push(toggle(v, "muted", "sound", "Mute all sound"));
  settings.push(select("mixPreset", "sound", "Mix preset", MIX_PRESETS().map([&](base::Ref<MixPresetsEntry> p) {
    return option(base::str(p->value), p->label, p->note, base::str(p->value) == v["mixPreset"]);
  })));
  for (const auto& [id, label] : VOLUMES()) {
    const double percent = base::round(v[id].asNumber() * 100);
    const auto volume = entry(id, "sound", label, "Slider");
    volume.set("value", base::inexact::fround(percent / 100));
    volume.set("min", base::inexact::fround(0));
    volume.set("max", base::inexact::fround(1));
    volume.set("step", base::inexact::fround(0.01));
    volume.set("valueText", base::cat(percent, "%"));
    settings.push(volume);
  }
  const auto announcer = select("announcer", "sound", "Announcer", ANNOUNCER_VOICES().map([&](base::Ref<AnnouncerVoicesEntry> a) {
    return option(base::str(a->value), a->label, "", base::str(a->value) == v["announcer"]);
  }));
  announcer.set("action", "Preview");
  settings.push(announcer);
  settings.push(toggle(v, "moreLines", "sound", "More lines (figures speak on every occasion, not only after a take-down)"));
  settings.push(toggle(v, "monoAudio", "accessibility", "Mono audio downmix"));
  settings.push(toggle(v, "subtitles", "accessibility", "Subtitles (announcer & voices)"));
  settings.push(select("subtitleScale", "accessibility", "Text size", SUBTITLE_SCALES().map([&](base::Ref<SubtitleScalesEntry> s) {
    return option(base::str(s->value), s->label, "", s->value == v["subtitleScale"]);
  })));
  settings.push(toggle(v, "visualCues", "accessibility", "Visual threat & direction cues"));
  return {{"settings", base::toJson(settings)}, {"keysNote", KEYS_NOTE}};
}

}  // namespace cl::client
