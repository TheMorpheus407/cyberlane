// The keys of a script package's actions (manifest "keys"): the package's defaults with the player's own choice
// laid over them, kept per package name in the browser. In a match with that package its keys are looked up
// before the game's own bindings (input.ts), so a key that both name belongs to the script in that match; the
// key list says so next to the row. Pure apart from the store handed in.
#include "client/scripts/scriptKeys.h"

namespace cl::client {

static bool same(base::Ref<KeyBinding> a, base::Ref<KeyBinding> b);

namespace {

/** Package name to action id to the player's binding; only what differs from the package's default is kept. */
using Stored = base::Json;

}  // namespace

static bool same(base::Ref<KeyBinding> a, base::Ref<KeyBinding> b) {
  return a->code == b->code && (a->shift == true) == (b->shift == true);
}

ScriptKeys::ScriptKeys(std::string packageName, base::Opt<base::Array<base::Ref<script::KeyAction>>> actions, base::Ref<KeyValueStore> store)
    : packageName(packageName), actions(actions.orElse({})), store(store) {
  const auto stored = this->read()[packageName];
  const base::Json own = stored.isNullish() ? base::Json(base::JsonObject{}) : stored;
  for (const auto& a : this->actions) {
    const base::Json b = own.isObject()                                               ? own[a->id]
                         : own.isArray() && base::str(base::toNumber(a->id)) == a->id ? own[base::toNumber(a->id)]
                                                                                      : base::Json{};
    this->bindings.set(a->id, b.isObject() && b["code"].isString()
                                  ? base::make<KeyBinding>({.code = b["code"].asString(), .shift = b["shift"] == true})
                                  : base::make<KeyBinding>({.code = a->key}));
  }
}

bool ScriptKeys::empty() {
  return this->actions.length() == 0;
}

base::Array<base::Ref<ScriptKeyRow>> ScriptKeys::rows() {
  return this->actions.map([&](base::Ref<script::KeyAction> a) {
    const auto binding = this->bindings.get(a->id);
    return base::make<ScriptKeyRow>(
        {.id = a->id, .title = a->title.orElse(a->id), .binding = binding ? *binding : base::make<KeyBinding>({.code = a->key})});
  });
}

/** The action a pressed key stands for, or null. Escape and keys nothing may carry always stay the game's. */
base::Null<std::string> ScriptKeys::actionOf(std::string code, bool shift) {
  if (code == "Escape" || !bindable(code)) return base::none;
  for (const auto& [id, b] : this->bindings)
    if (same(b, base::make<KeyBinding>({.code = code, .shift = shift}))) return id;
  return base::none;
}

/** The code of an action's key (for releasing it after Shift changed), or null. */
base::Null<std::string> ScriptKeys::codeOf(std::string id) {
  const auto binding = this->bindings.get(id);
  return binding ? base::Null<std::string>(binding->code) : base::none;
}

/** Gives an action a new key. Another action of the package that had that key takes this one's old key. */
void ScriptKeys::rebind(std::string id, base::Ref<KeyBinding> binding) {
  const auto before = this->bindings.get(id);
  if (!before) return;
  const auto next =
      binding->shift.orElse(false) ? base::make<KeyBinding>({.code = binding->code, .shift = true}) : base::make<KeyBinding>({.code = binding->code});
  for (const auto& [other, b] : this->bindings)
    if (other != id && same(b, next)) this->bindings.set(other, *before);
  this->bindings.set(id, next);
  this->save();
}

void ScriptKeys::reset() {
  for (const auto& a : this->actions) this->bindings.set(a->id, base::make<KeyBinding>({.code = a->key}));
  this->save();
}

Stored ScriptKeys::read() {
  try {
    const auto parsed = base::Json::parse(this->store->getItem(SCRIPT_KEYS_STORAGE_KEY).orElse("{}"));
    return parsed.isObject() ? parsed : base::Json(base::JsonObject{});
  } catch (...) {
    return base::JsonObject{};
  }
}

void ScriptKeys::save() {
  const auto all = this->read();
  const base::Record<base::Ref<KeyBinding>> own{};
  for (const auto& a : this->actions) {
    const auto b = this->bindings.get(a->id);
    if (b && !same(*b, base::make<KeyBinding>({.code = a->key}))) own.set(a->id, *b);
  }
  if (own.keys().length() > 0)
    all.asObject().set(this->packageName, base::toJson(own));
  else
    all.asObject().del(this->packageName);
  try {
    this->store->setItem(SCRIPT_KEYS_STORAGE_KEY, base::stringify(all));
  } catch (...) {
    // Private mode or full storage: the choice lasts for this page.
  }
}

/** The game's own action on the same key, which the script's key comes before in a match with the script. */
base::Null<Action> shadowedAction(base::Record<base::Ref<KeyBinding>, Action> game, base::Ref<KeyBinding> binding) {
  for (const auto& action : game.keys())
    if (same(game[action], binding)) return action;
  return base::none;
}

}  // namespace cl::client
