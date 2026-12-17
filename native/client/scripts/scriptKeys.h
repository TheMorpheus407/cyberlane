// The keys of a script package's actions (manifest "keys"): the package's defaults with the player's own choice
// laid over them, kept per package name in the browser. In a match with that package its keys are looked up
// before the game's own bindings (input.ts), so a key that both name belongs to the script in that match; the
// key list says so next to the row. Pure apart from the store handed in.
#pragma once

#include <string>

#include "base/base.h"
#include "client/keybindings.h"
#include "client/scripts/library.h"
#include "script/package.h"

namespace cl::client {

inline const std::string SCRIPT_KEYS_STORAGE_KEY = "cyberlane.scriptKeys.v1";

struct ScriptKeyRow {
  std::string id;
  std::string title;
  base::Ref<KeyBinding> binding;
};
CL_FIELDS(ScriptKeyRow, id, title, binding);

class ScriptKeys : public base::Self {
 public:
  const std::string packageName;

 private:
  const base::Array<base::Ref<script::KeyAction>> actions;
  const base::Ref<KeyValueStore> store;
  const base::Map<std::string, base::Ref<KeyBinding>> bindings{};

 public:
  ScriptKeys(std::string packageName, base::Opt<base::Array<base::Ref<script::KeyAction>>> actions, base::Ref<KeyValueStore> store);

  bool empty();
  base::Array<base::Ref<ScriptKeyRow>> rows();

  /** The action a pressed key stands for, or null. Escape and keys nothing may carry always stay the game's. */
  base::Null<std::string> actionOf(std::string code, bool shift);

  /** The code of an action's key (for releasing it after Shift changed), or null. */
  base::Null<std::string> codeOf(std::string id);

  /** Gives an action a new key. Another action of the package that had that key takes this one's old key. */
  void rebind(std::string id, base::Ref<KeyBinding> binding);

  void reset();

 private:
  base::Json read();
  void save();
};

/** The game's own action on the same key, which the script's key comes before in a match with the script. */
base::Null<Action> shadowedAction(base::Record<base::Ref<KeyBinding>, Action> game, base::Ref<KeyBinding> binding);

}  // namespace cl::client
