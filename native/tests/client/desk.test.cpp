// Replay the committed settings and key binding steps. See fixtures/README.md for the recording procedure.
#include <string>

#include "base/test.h"
#include "tests/client/deskFixture.h"
#include "tests/client/valueHash.h"

namespace cl::client {

static void same(double step, std::string what, base::Json expected, base::Json actual) {
  test::equal(valueHash(actual), valueHash(expected), base::cat("step ", step, ": ", what, " ", firstDifference(expected, actual)));
}

CL_TEST("desk: the steps of the reference, replayed") {
  const base::Json fixture = base::readJsonFile(base::repoPath("native/tests/client/fixtures/desk.json"));
  const base::JsonArray steps = fixture["steps"].asArray();
  DeskReplay replay;
  double fresh = 0;
  double intents = 0;
  for (double n = 0; n < steps.length(); n++) {
    const base::JsonObject step = steps[n].asObject();
    replay.play(n, step);
    if (step["fresh"].asBool()) fresh++;
    intents += step["intents"].asArray().length();
    same(n, "model", step["model"], replay.model());
    same(n, "settings", step["settings"], base::toJson(replay.desk->settings()));
    same(n, "bindings", step["bindings"], base::toJson(replay.desk->bindings()));
    const auto& store = replay.store;
    const base::JsonObject stored = step["stored"].asObject();
    test::equal(store->values.size(), stored.keys().length(), base::cat("step ", n, ": as many texts are stored"));
    for (const auto& [key, text] : stored.entries()) {
      test::equal(store->get(key).orElse("(nothing)"), text.asString(), base::cat("step ", n, ": the text stored as ", key));
    }
  }
  test::ok(fresh >= 10 && intents >= 50, base::cat("the whole fixture was replayed (", steps.length(), " steps, ", intents, " intents)"));
}

CL_TEST("desk: an intent of another part is not taken, and what the getters give") {
  const auto store = base::create<DeskStore>();
  const auto desk = base::create<SettingsDesk>(store);
  test::equal(desk->intent(base::JsonObject{{"type", "ShopToggle"}}), false, "another intent");
  test::equal(desk->intent(base::JsonObject{}), false, "no type");
  test::equal(store->values.size(), 0, "nothing is stored before a change");
  test::equal(desk->label("attackMove"), "A", "a letter");
  test::equal(desk->label("program13"), "Shift+Q", "the second Program layer");
  test::equal(desk->label("menu"), "Esc", "Escape");
  test::equal(desk->label("nothing"), "", "no such action");
  test::equal(desk->settings()->attackMoveClick, true, "the settings record");
  test::equal(desk->settings()->panSpeed, 36, "its numbers");
  test::ok(desk->intent(base::JsonObject{{"type", "SettingSet"}, {"id", "attackMoveClick"}, {"on", false}, {"value", 0}, {"choice", ""}}),
           "a switch");
  test::equal(desk->settings()->attackMoveClick, false, "switched");
  test::ok(desk->intent(base::JsonObject{{"type", "KeyBind"}, {"action", "attackMove"}, {"key", "KeyP"}, {"shift", false}}), "a key");
  test::equal(desk->bindings()["shop"]->code, "KeyA", "the action that held the key takes the other one");
  test::equal(base::create<SettingsDesk>(store)->label("shop"), "A", "a second desk on the store reads it");
}

CL_TEST("desk: quickCast toggle is exposed in model, defaults on, toggles and persists") {
  const auto store = base::create<DeskStore>();
  const auto desk = base::create<SettingsDesk>(store);
  test::equal(desk->settings()->quickCast, true, "quickCast defaults on");
  const auto findQuickCast = [](base::Json model) -> base::Json {
    for (const auto& entry : model["settings"].asArray()) {
      if (entry.isObject() && entry["id"].isString() && entry["id"].asString() == "quickCast") return entry;
    }
    return base::Json{};
  };
  const auto initial = findQuickCast(base::Json(desk->model()));
  test::ok(initial.isObject(), "quickCast is listed in SettingsDesk::model()");
  test::equal(initial["kind"].asString(), "Toggle");
  test::equal(initial["on"].asBool(), true);
  test::ok(desk->intent(base::JsonObject{{"type", "SettingSet"}, {"id", "quickCast"}, {"on", false}, {"value", 0}, {"choice", ""}}),
           "SettingSet switches quickCast off");
  test::equal(desk->settings()->quickCast, false);
  test::equal(findQuickCast(base::Json(desk->model()))["on"].asBool(), false);
  const auto reloaded = base::create<SettingsDesk>(store);
  test::equal(reloaded->settings()->quickCast, false, "quickCast persists across reload");
}

}  // namespace cl::client
