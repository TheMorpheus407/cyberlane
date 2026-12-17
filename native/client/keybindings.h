// KeyBinding, Action, programDefaults, DEFAULT_BINDINGS, sameKey, bindable, assign, rebound, overridesOf, key, codeLabel (with ProgramSlot, ROW_1, ROW_2, PROGRAM_SLOTS) of packages/client/src/keybindings.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.
#pragma once

#include <string>
#include "base/base.h"

namespace cl::client {

// Key bindings. Keys are named by their position on the keyboard (`KeyboardEvent.code`), so QWERTZ and QWERTY
// players press the same physical keys. Only plain keys and Shift: the browser takes Ctrl and Alt combinations
// for itself (Ctrl+W closes the tab), so events with Ctrl, Alt or Meta are ignored.
//
// The table is the single place to change the defaults; a player's own
// changes (settings, "Keys") are stored under BINDINGS_STORAGE_KEY and laid over the defaults.

struct KeyBinding {
  /** KeyboardEvent.code, e.g. "KeyQ", "Digit1", "Space", "ArrowLeft". */
  std::string code;
  base::Opt<bool> shift = base::none;
};
CL_FIELDS(KeyBinding, code, shift);

//  | "attackMove"
//  | "stop"
//  | "shop"
/** Reserved: Uplink (recall), arrives with the Program system. Does nothing until then. */
//  | "uplink"
/** Reserved: pause and resume all scripts (M4). */
//  | "pauseScripts"
//  | "scoreboard"
/** Held: camera on the own Operative. */
//  | "cameraCenter"
//  | "cameraLock"
//  | "panUp"
//  | "panDown"
//  | "panLeft"
//  | "panRight"
//  | "menu"
/** Reserved: 24 Program slots, cast at the cursor (quick cast). */
//  | ProgramSlot;
using Action = std::string;

using ProgramSlot = std::string;

inline constexpr double PROGRAM_SLOTS = 24;

base::Record<base::Ref<KeyBinding>, Action> DEFAULT_BINDINGS();

/** False for keys that cannot carry an action: modifiers alone, and F11, which the page keeps for fullscreen. */
bool bindable(std::string code);

/**
 * The bindings after `action` got `binding`. An action that held that key takes the key `action` had, so
 * nothing is ever left without a key. A Program slot of the first layer takes its twin of the second layer
 * along: the second layer is always the same key with Shift.
 */
base::Record<base::Ref<KeyBinding>, Action> rebound(base::Record<base::Ref<KeyBinding>, Action> bindings, Action action,
                                                    base::Ref<KeyBinding> binding);

/** What differs from the defaults: the part of the bindings that is stored. */
base::Record<base::Ref<KeyBinding>, Action> overridesOf(base::Record<base::Ref<KeyBinding>, Action> bindings);

}  // namespace cl::client
