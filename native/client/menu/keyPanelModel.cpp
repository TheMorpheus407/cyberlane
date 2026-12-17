// The key list of the settings: which actions a player can rebind, what they are called, and which key a
// pressed key event stands for. Pure.
#include "client/menu/keyPanelModel.h"
#include "client/keybindings.h"

namespace cl::client {

static base::Array<base::Ref<KeyRow>> FIXED();

static base::Array<base::Ref<KeyRow>> FIXED() {
  static thread_local const base::Array<base::Ref<KeyRow>> value = {
      base::make<KeyRow>({.action = "attackMove", .title = "Attack-move (then click)"}),
      base::make<KeyRow>({.action = "stop", .title = "Stop"}),
      base::make<KeyRow>({.action = "shop", .title = "Shop"}),
      base::make<KeyRow>({.action = "uplink", .title = "Uplink to base"}),
      base::make<KeyRow>({.action = "scoreboard", .title = "Scoreboard (hold)"}),
      base::make<KeyRow>({.action = "cameraCenter", .title = "Camera on your Operative (hold)"}),
      base::make<KeyRow>({.action = "cameraLock", .title = "Camera lock"}),
      base::make<KeyRow>({.action = "panUp", .title = "Camera up"}),
      base::make<KeyRow>({.action = "panDown", .title = "Camera down"}),
      base::make<KeyRow>({.action = "panLeft", .title = "Camera left"}),
      base::make<KeyRow>({.action = "panRight", .title = "Camera right"}),
      base::make<KeyRow>({.action = "pauseScripts", .title = "Pause or resume your script"}),
      base::make<KeyRow>({.action = "menu", .title = "Cancel / settings"}),
  };
  return value;
}

/** The rows in display order. The second Program layer has no rows of its own: it is the same key with Shift. */
base::Array<base::Ref<KeyRow>> keyRows() {
  const base::Array<base::Ref<KeyRow>> programs{};
  for (double slot = 1; slot <= PROGRAM_SLOTS / 2; slot++) {
    programs.push(base::make<KeyRow>({.action = base::cat("program", slot), .title = base::cat("Program slot ", slot)}));
  }
  return FIXED().slice(0, 2).concat(programs).concat(FIXED().slice(2));
}

/**
 * The binding a pressed key gives `action` (null: an action of a script), or null if it cannot be bound (a
 * modifier alone, a combination the browser keeps). Program slots take the plain key: Shift is their second layer.
 */
base::Null<base::Ref<KeyBinding>> bindingOf(base::Null<Action> action, base::Ref<KeyPress> e) {
  if (e->ctrlKey || e->altKey || e->metaKey || !bindable(e->code)) return base::none;
  return e->shiftKey && !(action.has() ? base::startsWith(*action, "program") : false) ? base::make<KeyBinding>({.code = e->code, .shift = true})
                                                                                       : base::make<KeyBinding>({.code = e->code});
}

/** What the key list calls a game action; a slot of the second Program layer is named by its first-layer twin. */
std::string titleOf(Action action) {
  const double slot = base::startsWith(action, "program") ? base::toNumber(base::slice(action, 7)) : 0;
  if (slot > PROGRAM_SLOTS / 2) return base::cat("Program slot ", slot - PROGRAM_SLOTS / 2, " with Shift");
  const auto row = keyRows().find([&](base::Ref<KeyRow> r) { return r->action == action; });
  return row ? (*row)->title : action;
}

}  // namespace cl::client
