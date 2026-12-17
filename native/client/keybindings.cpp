// KeyBinding, Action, programDefaults, DEFAULT_BINDINGS, sameKey, bindable, assign, rebound, overridesOf, key, codeLabel (with ProgramSlot, ROW_1, ROW_2, PROGRAM_SLOTS) of packages/client/src/keybindings.ts: the part of that file that is plain logic,
// lifted out for the port by port/client/lift.ts (port/client/decisions.tsv). Generated; the browser client does not import it.

#include "client/keybindings.h"

namespace cl::client {

static base::Array<std::string> ROW_1();
static base::Array<std::string> ROW_2();
static base::Record<base::Ref<KeyBinding>, ProgramSlot> programDefaults();
static bool sameKey(base::Ref<KeyBinding> a, base::Ref<KeyBinding> b);
static void assign(base::Record<base::Ref<KeyBinding>, Action> out, Action action, base::Ref<KeyBinding> binding);
[[maybe_unused]] static std::string key(std::string code, bool shift);
[[maybe_unused]] static std::string codeLabel(std::string code);

static base::Array<std::string> ROW_1() {
  static thread_local const base::Array<std::string> value = {"KeyQ", "KeyW", "KeyE", "KeyR", "KeyD", "KeyF"};
  return value;
}

static base::Array<std::string> ROW_2() {
  static thread_local const base::Array<std::string> value = {"Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6"};
  return value;
}

static base::Record<base::Ref<KeyBinding>, ProgramSlot> programDefaults() {
  const base::Record<base::Ref<KeyBinding>> out;
  // Slots 1-6: Q W E R D F; 7-12: 1-6; 13-24: the same keys with Shift (second layer).
  ROW_1().forEach([&](std::string code, double i) { out.set(base::cat("program", i + 1), base::make<KeyBinding>({.code = code})); });
  ROW_2().forEach([&](std::string code, double i) { out.set(base::cat("program", i + 7), base::make<KeyBinding>({.code = code})); });
  ROW_1().forEach([&](std::string code, double i) { out.set(base::cat("program", i + 13), base::make<KeyBinding>({.code = code, .shift = true})); });
  ROW_2().forEach([&](std::string code, double i) { out.set(base::cat("program", i + 19), base::make<KeyBinding>({.code = code, .shift = true})); });
  return out;
}

base::Record<base::Ref<KeyBinding>, Action> DEFAULT_BINDINGS() {
  static thread_local const base::Record<base::Ref<KeyBinding>, Action> value = [] {
    const base::Record<base::Ref<KeyBinding>, Action> out = {
        {"attackMove", base::make<KeyBinding>({.code = "KeyA"})},    {"stop", base::make<KeyBinding>({.code = "KeyS"})},
        {"shop", base::make<KeyBinding>({.code = "KeyP"})},          {"uplink", base::make<KeyBinding>({.code = "KeyB"})},
        {"pauseScripts", base::make<KeyBinding>({.code = "KeyX"})},  {"scoreboard", base::make<KeyBinding>({.code = "Tab"})},
        {"cameraCenter", base::make<KeyBinding>({.code = "Space"})}, {"cameraLock", base::make<KeyBinding>({.code = "KeyY"})},
        {"panUp", base::make<KeyBinding>({.code = "ArrowUp"})},      {"panDown", base::make<KeyBinding>({.code = "ArrowDown"})},
        {"panLeft", base::make<KeyBinding>({.code = "ArrowLeft"})},  {"panRight", base::make<KeyBinding>({.code = "ArrowRight"})},
        {"menu", base::make<KeyBinding>({.code = "Escape"})},
    };
    out.assign(programDefaults());
    return out;
  }();
  return value;
}

static bool sameKey(base::Ref<KeyBinding> a, base::Ref<KeyBinding> b) {
  return a->code == b->code && a->shift.orElse(false) == b->shift.orElse(false);
}

/** False for keys that cannot carry an action: modifiers alone, and F11, which the page keeps for fullscreen. */
bool bindable(std::string code) {
  return code != "" && code != "F11" && code != "CapsLock" && !base::RegExp("^(Shift|Control|Alt|Meta|OS)(Left|Right)$").test(code);
}

static void assign(base::Record<base::Ref<KeyBinding>, Action> out, Action action, base::Ref<KeyBinding> binding) {
  const auto before = out[action];
  for (const auto& other : out.keys()) {
    if (other != action && sameKey(out[other], binding)) out.set(other, before);
  }
  out.set(action, binding);
}

/**
 * The bindings after `action` got `binding`. An action that held that key takes the key `action` had, so
 * nothing is ever left without a key. A Program slot of the first layer takes its twin of the second layer
 * along: the second layer is always the same key with Shift.
 */
base::Record<base::Ref<KeyBinding>, Action> rebound(base::Record<base::Ref<KeyBinding>, Action> bindings, Action action,
                                                    base::Ref<KeyBinding> binding) {
  const auto out = bindings.clone();
  assign(out, action,
         binding->shift.orElse(false) ? base::make<KeyBinding>({.code = binding->code, .shift = true})
                                      : base::make<KeyBinding>({.code = binding->code}));
  const double slot = base::startsWith(action, "program") ? base::toNumber(base::slice(action, 7)) : 0;
  if (slot >= 1 && slot <= PROGRAM_SLOTS / 2 && !binding->shift.orElse(false))
    assign(out, base::cat("program", slot + PROGRAM_SLOTS / 2), base::make<KeyBinding>({.code = binding->code, .shift = true}));
  return out;
}

/** What differs from the defaults: the part of the bindings that is stored. */
base::Record<base::Ref<KeyBinding>, Action> overridesOf(base::Record<base::Ref<KeyBinding>, Action> bindings) {
  const base::Record<base::Ref<KeyBinding>, Action> out;
  for (const auto& action : DEFAULT_BINDINGS().keys()) {
    if (!sameKey(bindings[action], DEFAULT_BINDINGS()[action])) out.set(action, bindings[action]);
  }
  return out;
}

static std::string key(std::string code, bool shift) {
  return shift ? base::cat("S+", code) : code;
}

static std::string codeLabel(std::string code) {
  if (base::startsWith(code, "Key")) return base::slice(code, 3);
  if (base::startsWith(code, "Digit")) return base::slice(code, 5);
  if (base::startsWith(code, "Arrow")) return base::slice(code, 5);
  if (code == "Escape") return "Esc";
  return code;
}

}  // namespace cl::client
