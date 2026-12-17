// The seam's typed intents as the records the client's logic takes: the type by the struct's name, every field under
// its own name and in the order of its declaration.
#include "client/seam/seamIntent.h"

#include <string>

#include "base/test.h"

namespace cl::client {

namespace {

std::string text(const view::Intent& intent) {
  return intentJson(intent).stringify();
}

}  // namespace

CL_TEST("seam intent: orders and Programs of the match") {
  test::equal(text(view::MoveTo{.pos = {.x = 12.5f, .y = -3.f}, .held = true}), R"({"type":"MoveTo","pos":{"x":12.5,"y":-3},"held":true})",
              "a point and a flag");
  test::equal(text(view::AttackUnit{.target = 41, .pos = {.x = 7.f, .y = 9.5f}}), R"({"type":"AttackUnit","target":41,"pos":{"x":7,"y":9.5}})",
              "an entity is a number, and the click goes with it");
  test::equal(text(view::AttackMoveTo{.pos = {.x = 1.f, .y = 2.f}}), R"({"type":"AttackMoveTo","pos":{"x":1,"y":2},"target":-1})", "no entity is -1");
  test::equal(text(view::Stop{}), R"({"type":"Stop"})", "no fields");
  test::equal(text(view::ProgramDown{.slot = 3}), R"({"type":"ProgramDown","slot":3})", "a slot");
  test::equal(text(view::Pointer{.ground = {.x = 0.25f, .y = 64.f}, .hovered = 7, .onMap = false}),
              R"({"type":"Pointer","ground":{"x":0.25,"y":64},"hovered":7,"onMap":false})", "the pointer");
  test::equal(text(view::ScriptSwitch{.what = "shop", .on = false}), R"({"type":"ScriptSwitch","what":"shop","on":false})", "a text and a flag");
  test::equal(text(view::CameraFocus{.focus = {.x = 120.5f, .y = 25.f}, .zoom = 1.25f, .width = 1.34375f}),
              R"({"type":"CameraFocus","focus":{"x":120.5,"y":25},"zoom":1.25,"width":1.34375})", "where the player looks");
}

CL_TEST("seam intent: the shop, the editor and build orders") {
  test::equal(text(view::ShopStep{.row = "program:bolt", .up = false, .repeat = true}),
              R"({"type":"ShopStep","row":"program:bolt","up":false,"repeat":true})", "a step");
  test::equal(text(view::ShopNavigate{.delta = -6, .toStart = false, .toEnd = true}),
              R"({"type":"ShopNavigate","delta":-6,"toStart":false,"toEnd":true})", "the cursor");
  test::equal(text(view::EditorProc{.value = 0.5f}), R"({"type":"EditorProc","value":0.5})", "a fraction");
  test::equal(text(view::EditorSetNumber{.path = "effects.0", .param = "damage", .set = true, .value = 42.f}),
              R"({"type":"EditorSetNumber","path":"effects.0","param":"damage","set":true,"value":42})", "a number of a card");
  test::equal(text(view::EditorAdd{.path = "root", .slot = "effects", .block = "damage"}),
              R"({"type":"EditorAdd","path":"root","slot":"effects","block":"damage"})", "three texts");
  test::equal(text(view::OrderExport{.id = "", .toFile = false}), R"({"type":"OrderExport","id":"","toFile":false})", "an empty text stays");
  test::equal(text(view::OrderShareResult{.outcome = view::OrderShareResult::Outcome::ClipboardRefused, .name = "Rush \"A\""}),
              R"({"type":"OrderShareResult","outcome":"ClipboardRefused","name":"Rush \"A\""})", "an enumerator by its name");
  test::equal(text(view::OrderShareResult{}), R"({"type":"OrderShareResult","outcome":"Exported","name":""})", "the first enumerator");
  test::equal(text(view::OrderShareResult{.outcome = view::OrderShareResult::Outcome::Cancelled, .name = "x"}),
              R"({"type":"OrderShareResult","outcome":"Cancelled","name":"x"})", "the last enumerator");
}

CL_TEST("seam intent: outside a match, settings and the audio module") {
  test::equal(text(view::QueueSearch{.search = true, .mode = "duel"}), R"({"type":"QueueSearch","search":true,"mode":"duel"})", "the queue");
  test::equal(text(view::RoomConfigure{.mode = "skirmish", .map = "lane", .bots = "fill", .level = "hard"}),
              R"({"type":"RoomConfigure","mode":"skirmish","map":"lane","bots":"fill","level":"hard"})", "four texts declared in one line");
  test::equal(text(view::RoomSeatTake{}), R"({"type":"RoomSeatTake","id":-1})", "standing up");
  test::equal(
      text(view::LoadingProgress{.modelsDone = 3,
                                 .modelsTotal = 40,
                                 .soundsDone = 5,
                                 .soundsTotal = 9,
                                 .built = 0.75f,
                                 .warm = 0.25f,
                                 .settled = true,
                                 .ready = false,
                                 .share = -1.f,
                                 .detail = ""}),
      R"({"type":"LoadingProgress","modelsDone":3,"modelsTotal":40,"soundsDone":5,"soundsTotal":9,"built":0.75,"warm":0.25,"settled":true,"ready":false})",
      "every part of the progress");
  test::equal(
      text(view::LoadingProgress{.modelsDone = 23,
                                 .modelsTotal = 23,
                                 .soundsDone = 143,
                                 .soundsTotal = 241,
                                 .built = 1.f,
                                 .warm = 0.f,
                                 .settled = false,
                                 .ready = false,
                                 .share = 0.5f,
                                 .detail = "Preparing shaders"}),
      R"({"type":"LoadingProgress","modelsDone":23,"modelsTotal":23,"soundsDone":143,"soundsTotal":241,"built":1,"warm":0,"settled":false,"ready":false,"share":0.5,"detail":"Preparing shaders"})",
      "the drawing side's own measure of the whole and its words follow the parts when it gives them");
  test::equal(text(view::AccountSignIn{}), R"({"type":"AccountSignIn"})", "no fields");
  test::equal(text(view::SettingSet{.id = "volume", .on = false, .value = 0.5f, .choice = ""}),
              R"({"type":"SettingSet","id":"volume","on":false,"value":0.5,"choice":""})", "a setting carries all three values");
  test::equal(text(view::KeyBind{.action = "program1", .key = "KeyQ", .shift = true}),
              R"({"type":"KeyBind","action":"program1","key":"KeyQ","shift":true})", "a binding");
  test::equal(text(view::SpeechStarted{.serial = 4000000000U, .seconds = 2.5f, .leadSilence = 0.25f}),
              R"({"type":"SpeechStarted","serial":4000000000,"seconds":2.5,"leadSilence":0.25})",
              "an unsigned serial beyond the signed range, the line's length and its silent start");
  test::equal(text(view::KeysReset{}), R"({"type":"KeysReset"})", "no fields");
}

}  // namespace cl::client
