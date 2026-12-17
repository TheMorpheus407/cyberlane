// Inputs shared by the desk replay and its fixture writer.
#pragma once

#include <string>

#include "base/base.h"
#include "client/session/desk.h"

namespace cl::client {

class DeskStore : public Store {
 public:
  base::Null<std::string> get(std::string key) override {
    const auto value = values.get(key);
    return value.has() ? base::Null<std::string>(*value) : base::Null<std::string>(base::none);
  }
  void set(std::string key, std::string value) override { values.set(key, value); }

  base::Map<std::string, std::string> values;
};

struct DeskReplay {
  const base::Ref<DeskStore> store = base::create<DeskStore>();
  base::Ref<SettingsDesk> desk = base::create<SettingsDesk>(store);

  void play(double n, base::JsonObject step) {
    if (step.has("store")) {
      store->values.clear();
      for (const auto& [key, text] : step["store"].asObject().entries()) store->values.set(key, text.asString());
    }
    if (step["fresh"].asBool()) desk = base::create<SettingsDesk>(store);
    if (step.has("script")) {
      const base::Json script = step["script"];
      if (script.isObject()) {
        desk->setScript(script["packageName"].asString(), base::castJson<base::Array<base::Ref<script::KeyAction>>>(script["actions"]));
      } else {
        desk->setScript(base::none, base::Array<base::Ref<script::KeyAction>>{});
      }
    }
    for (const auto& intent : step["intents"].asArray()) {
      // The reference had a stored quickCast setting but no control for it. The live toggle has its own test.
      if (intent["type"] == "SettingSet" && intent["id"] == "quickCast") continue;
      if (!desk->intent(intent.asObject())) base::fail(base::cat("step ", n, ": rejected intent ", intent.stringify()));
    }
  }

  base::Json model() const {
    const auto out = desk->model();
    out.set("settings", out["settings"].asArray().filter([](base::Json row) { return row["id"] != "quickCast"; }));
    return out;
  }
};

}  // namespace cl::client
