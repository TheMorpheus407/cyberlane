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
#pragma once

#include <string>

#include "base/base.h"
#include "client/keybindings.h"
#include "client/scripts/scriptKeys.h"
#include "client/session/connection.h"
#include "client/settings.h"
#include "script/package.h"

namespace cl::client {

using Json = base::Record<base::Json>;

/** settings.ts KEY. */
inline const std::string SETTINGS_STORAGE_KEY = "cyberlane.settings.v1";

/** keybindings.ts BINDINGS_STORAGE_KEY. */
inline const std::string BINDINGS_STORAGE_KEY = "cyberlane.bindings.v1";

/** The fields of settings.ts DEFAULT_SETTINGS in its order: the order in which the stored text names them. */
base::Array<std::string> SETTING_KEYS();

/**
 * settings.ts loadSettings without the page's address: a stored key counts only if its type is the default's type;
 * then the choices are parsed and the numbers clamped. A text that cannot be read gives the defaults.
 */
Json loadSettings(base::Ref<Store> store);

/**
 * keybindings.ts loadOverrides: the stored bindings that differ from the defaults. An entry is kept only if its
 * action exists and its `code` is a text; a text that cannot be read gives none.
 */
base::Record<base::Ref<KeyBinding>, Action> loadOverrides(base::Ref<Store> store);

/** keybindings.ts KeyMap.labelOf without the keyboard's layout, which only the drawing side knows. */
std::string labelOf(base::Ref<KeyBinding> b);

class SettingsDesk {
 private:
  const base::Ref<Store> store;

  /** settings.ts Settings as a plain object, its keys in SETTING_KEYS' order. */
  Json values;

  /** keybindings.ts KeyMap.bindings: every action's key. */
  base::Record<base::Ref<KeyBinding>, Action> keys;

  /** The keys of the chosen (in a match: the locked) script package; null without one. */
  base::Null<base::Ref<ScriptKeys>> script = base::none;

 public:
  explicit SettingsDesk(base::Ref<Store> store);

  /** The settings as they stand (settings.ts Settings): a copy, so that a later change does not reach who holds it. */
  base::Ref<Settings> settings();

  /** Every action's key as it stands (keybindings.ts KeyMap.bindings). */
  base::Record<base::Ref<KeyBinding>, Action> bindings();

  /** keybindings.ts KeyMap.label: what an action's key is called, for the action bar and the help texts. */
  std::string label(Action action);

  /** The script package whose keys the key list shows after the game's (menu/keyPanel.ts `script`); null for none. */
  void setScript(base::Null<std::string> packageName, base::Array<base::Ref<script::KeyAction>> actions);

  /** The script package's keys, for the match's input; null without a package. */
  base::Null<base::Ref<ScriptKeys>> scriptKeys();

 private:
  /** settings.ts saveSettings. */
  void saveSettings();

  /** keybindings.ts saveOverrides of overridesOf: only what differs from the defaults is stored. */
  void saveBindings();

  /**
   * A control of the settings screens changed (their `change` and `input` handlers). What a page's control cannot
   * send is passed over: a value that is no number, a choice the select does not have, a setting no control has.
   */
  void set(Json i);

  /**
   * menu/keyPanel.ts listen: the key taken while a row waited. Escape ends the wait and binds nothing; a key that
   * cannot carry an action is refused (keyPanelModel.ts bindingOf); a Program slot takes the plain key. The action
   * that held the key takes the one this action had (keybindings.ts rebound).
   */
  void bind(Json i);

  /** menu/keyPanel.ts "Reset keys": keybindings.ts KeyMap.resetToDefaults, and the script's keys with them. */
  void reset();

 public:
  /** Takes an intent of the settings screens; false if it is not one of them. */
  bool intent(base::Record<base::Json> i);

  /**
   * The seam's `Settings` (screens.h), in the order of the menu inside a match (game/hud/settingsMenu.ts), which
   * shows every panel: mouse and camera, the combat toggles, the key list with the script's keys, the sound panel
   * and its accessibility section.
   */
  Json model();
};

}  // namespace cl::client
