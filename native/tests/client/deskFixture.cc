// Record the settings desk from scratch. Each line contains a step's inputs and the state immediately after it.
#include <exception>
#include <string>
#include <string_view>

#include "base/inexact.h"
#include "tests/client/deskFixture.h"

namespace cl::client {
namespace {

base::Json setting(std::string id, bool on = false, double value = 0, std::string choice = "") {
  return Json{{"type", "SettingSet"}, {"id", id}, {"on", on}, {"value", value}, {"choice", choice}};
}

base::Json bindKey(std::string action, std::string key, bool shift = false) {
  return Json{{"type", "KeyBind"}, {"action", action}, {"key", key}, {"shift", shift}};
}

std::string recordDesk() {
  DeskReplay replay;
  std::string text = "{\"steps\": [\n";
  double n = 0;
  const auto step = [&](base::JsonArray intents, bool fresh = false, base::Json script = {}, base::Json store = {}) {
    const Json out;
    if (!store.isUndefined()) out.set("store", store);
    out.set("fresh", fresh || !store.isUndefined());
    if (!script.isUndefined()) out.set("script", script);
    out.set("intents", intents);
    replay.play(n, out);
    out.set("model", replay.model());

    // Settings inherits the audio fields. The fixture puts them last, like the text in the store.
    const auto values = base::toJson(replay.desk->settings()).asObject();
    const Json settings;
    for (const auto& key : SETTING_KEYS()) settings.set(key, values[key]);
    out.set("settings", settings);
    out.set("bindings", base::toJson(replay.desk->bindings()));
    const Json stored;
    for (const auto& [key, value] : replay.store->values) stored.set(key, value);
    out.set("stored", stored);
    if (n++ > 0) text += ",\n";
    text += base::Json(out).stringify();
  };

  // Defaults, controls, clamping, malformed intents and a reload.
  step({}, true);
  step({setting("edgePan"), setting("reducedMotion", true), setting("attackMoveClick")});
  step({setting("panSpeed", false, 48), setting("masterVolume", false, base::inexact::fround(0.4)), setting("musicVolume")});
  step({setting("mixPreset", false, 0, "night"), setting("announcer", false, 0, "anchor"), setting("subtitleScale", false, 0, "1.5")});
  step({setting("cameraLocked", true)});
  step(
      {setting("panSpeed", false, 500), setting("sfxVolume", false, 7), setting("voiceVolume", false, -3), setting("announcerVolume", false, 0.337)});
  step({setting("panSpeed", false, 1), setting("panSpeed", false, 40.6)});
  step({setting("mixPreset", false, 0, "loudest"), setting("announcer"), setting("subtitleScale", false, 0, "3"),
        setting("worldQuality", false, 0, "low"), setting("world"), setting("quickCast"), setting("nothing", true),
        Json{{"type", "SettingSet"}, {"id", "muted"}, {"on", "yes"}}, Json{{"type", "SettingSet"}, {"id", "panSpeed"}, {"value", "fast"}},
        Json{{"type", "SettingSet"}, {"id", "masterVolume"}}, Json{{"type", "SettingSet"}, {"id", 7}, {"on", true}}, Json{{"type", "SettingSet"}}});
  step({}, true);

  // Free keys, swaps, both Program layers, refused keys and the menu key.
  step({bindKey("stop", "KeyH")});
  step({bindKey("attackMove", "KeyP")});
  step({bindKey("uplink", "KeyG", true)});
  step({bindKey("program1", "KeyZ", true)});
  step({bindKey("program2", "KeyE")});
  step({bindKey("stop", "Escape"), bindKey("stop", "ShiftLeft"), bindKey("stop", "ControlRight"), bindKey("stop", "F11"), bindKey("stop", "CapsLock"),
        bindKey("stop", ""), bindKey("program13", "KeyK"), bindKey("fly", "KeyK"), bindKey("toString", "KeyK"), bindKey("script:jump", "KeyK"),
        Json{{"type", "KeyBind"}, {"action", "stop"}}, Json{{"type", "KeyBind"}, {"key", "KeyK"}},
        Json{{"type", "KeyBind"}, {"action", 3}, {"key", 4}, {"shift", "no"}}});
  step({}, true);
  step({bindKey("menu", "F10"), bindKey("menu", "Escape")});

  // Package keys shadow game keys, persist across reloads and reset with the game keys.
  const base::Json script = base::Json::parse(R"({"packageName":"lane-helper","actions":[
    {"id":"jump","key":"KeyV","title":"Jump back"},{"id":"hold","key":"KeyH"},{"id":"mark","key":"F2","title":"Mark"}]})");
  const Json reset{{"type", "KeysReset"}};
  step({}, false, script);
  step({bindKey("script:jump", "F2"), bindKey("script:hold", "KeyJ", true), bindKey("script:none", "KeyK"), bindKey("script:mark", "Escape")});
  step({}, true, script);
  step({reset});
  step({}, false, nullptr);

  // Stored texts are inputs too, including unreadable and partially usable records.
  for (const char* bad : {"{not json", "null", "[1,2]", "\"text\"", "7", "true", ""}) {
    step({}, true, {}, Json{{SETTINGS_STORAGE_KEY, bad}, {BINDINGS_STORAGE_KEY, bad}});
  }
  const char* damagedSettings =
      R"({"edgePan":"no","mouseCapture":false,"panSpeed":900,"cameraLocked":1,"lastHitMarker":null,"damageNumbers":false,"screenShake":[],)"
      R"("worldQuality":"ultra","world":false,"stage3d":true,"masterVolume":4,"sfxVolume":-1,"announcerVolume":"loud","voiceVolume":0.5,)"
      R"("mixPreset":"club","announcer":"system","subtitleScale":9,"visualCues":{},"moreLines":true,"stranger":1})";
  step({}, true, {}, Json{{SETTINGS_STORAGE_KEY, damagedSettings}});
  step({setting("muted", true)}, true, {},
       Json{{SETTINGS_STORAGE_KEY, R"({"panSpeed":3,"worldQuality":"low","subtitleScale":2,"musicVolume":0.333})"}});
  const char* damagedBindings =
      R"({"stop":{"code":"KeyJ"},"shop":{"code":5},"uplink":"KeyU","menu":null,"fly":{"code":"KeyK"},"toString":{"code":"KeyL"},)"
      R"("scoreboard":{"code":"KeyM","shift":"yes"},"cameraLock":{"code":"KeyN","shift":true},"panUp":["KeyO"],"program4":{"shift":true}})";
  step({}, true, {}, Json{{BINDINGS_STORAGE_KEY, damagedBindings}});
  step({bindKey("shop", "KeyJ")});
  step({reset});
  return text + "\n]}\n";
}

}  // namespace
}  // namespace cl::client

int main(int argc, char** argv) {
  if (argc != 3 || std::string_view(argv[1]) != "--write") {
    cl::base::consoleError("usage: cl-desk-fixture --write FILE");
    return 2;
  }
  try {
    cl::base::writeTextFile(argv[2], cl::client::recordDesk());
    return 0;
  } catch (const std::exception& error) {
    cl::base::consoleError(error.what());
    return 1;
  }
}
