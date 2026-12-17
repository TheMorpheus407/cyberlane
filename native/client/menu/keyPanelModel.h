// The key list of the settings: which actions a player can rebind, what they are called, and which key a
// pressed key event stands for. Pure.
#pragma once

#include <string>
#include "base/base.h"
#include "client/keybindings.h"

namespace cl::client {

struct KeyRow {
  Action action;
  std::string title;
};
CL_FIELDS(KeyRow, action, title);

/** The rows in display order. The second Program layer has no rows of its own: it is the same key with Shift. */
base::Array<base::Ref<KeyRow>> keyRows();

struct KeyPress {
  std::string code;
  bool shiftKey;
  bool ctrlKey;
  bool altKey;
  bool metaKey;
};
CL_FIELDS(KeyPress, code, shiftKey, ctrlKey, altKey, metaKey);

/**
 * The binding a pressed key gives `action` (null: an action of a script), or null if it cannot be bound (a
 * modifier alone, a combination the browser keeps). Program slots take the plain key: Shift is their second layer.
 */
base::Null<base::Ref<KeyBinding>> bindingOf(base::Null<Action> action, base::Ref<KeyPress> e);

/** What the key list calls a game action; a slot of the second Program layer is named by its first-layer twin. */
std::string titleOf(Action action);

}  // namespace cl::client
