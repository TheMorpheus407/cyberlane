#include "client/seam/seamIntent.h"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <utility>
#include <variant>

#include "base/base.h"
#include "client/view/types.h"

namespace cl::client {

namespace {

using base::Json;

template <typename... Fs>
struct Overloaded : Fs... {
  using Fs::operator()...;
};
template <typename... Fs>
Overloaded(Fs...) -> Overloaded<Fs...>;

// ---- One field's value.

Json val(bool value) {
  return Json(value);
}

Json val(std::int32_t value) {
  return Json(static_cast<double>(value));
}

Json val(std::uint32_t value) {
  return Json(static_cast<double>(value));
}

Json val(float value) {
  return Json(static_cast<double>(value));
}

Json val(const std::string& value) {
  return Json(value);
}

Json val(const view::Vec2& value) {
  const base::JsonObject o{{"x", val(value.x)}, {"y", val(value.y)}};
  return Json(o);
}

Json val(view::OrderShareResult::Outcome value) {
  using Outcome = view::OrderShareResult::Outcome;
  switch (value) {
    case Outcome::Exported:
      return Json("Exported");
    case Outcome::Copied:
      return Json("Copied");
    case Outcome::ClipboardRefused:
      return Json("ClipboardRefused");
    case Outcome::PasteRefused:
      return Json("PasteRefused");
    case Outcome::TooLarge:
      return Json("TooLarge");
    case Outcome::NothingDropped:
      return Json("NothingDropped");
    case Outcome::Cancelled:
      return Json("Cancelled");
  }
  return Json("");
}

/** The record of one intent: its type first, then its fields in the order given. */
Json rec(const char* type, std::initializer_list<std::pair<const char*, Json>> fields = {}) {
  const base::JsonObject o{{"type", Json(type)}};
  for (const auto& [name, value] : fields) o.set(name, value);
  return Json(o);
}

}  // namespace

Json intentJson(const view::Intent& intent) {
  // No catch-all: an alternative added to view::Intent and not written here does not compile.
  return std::visit(
      Overloaded{
          // ---- The match: orders.
          [](const view::MoveTo& v) { return rec("MoveTo", {{"pos", val(v.pos)}, {"held", val(v.held)}}); },
          [](const view::AttackUnit& v) { return rec("AttackUnit", {{"target", val(v.target)}, {"pos", val(v.pos)}}); },
          [](const view::AttackMoveTo& v) { return rec("AttackMoveTo", {{"pos", val(v.pos)}, {"target", val(v.target)}}); },
          [](const view::Stop& /*v*/) { return rec("Stop"); },
          [](const view::AttackMoveMode& v) { return rec("AttackMoveMode", {{"on", val(v.on)}}); },
          // ---- The match: Programs.
          [](const view::ProgramDown& v) { return rec("ProgramDown", {{"slot", val(v.slot)}}); },
          [](const view::ProgramUp& v) { return rec("ProgramUp", {{"slot", val(v.slot)}}); },
          [](const view::CancelAim& /*v*/) { return rec("CancelAim"); },
          [](const view::UplinkKey& /*v*/) { return rec("UplinkKey"); },
          [](const view::Pointer& v) { return rec("Pointer", {{"ground", val(v.ground)}, {"hovered", val(v.hovered)}, {"onMap", val(v.onMap)}}); },
          [](const view::ShiftLayer& v) { return rec("ShiftLayer", {{"held", val(v.held)}}); },
          // ---- The match: interface.
          [](const view::ScoreboardHeld& v) { return rec("ScoreboardHeld", {{"held", val(v.held)}}); },
          [](const view::ScriptsPause& /*v*/) { return rec("ScriptsPause"); },
          [](const view::ScriptSwitch& v) { return rec("ScriptSwitch", {{"what", val(v.what)}, {"on", val(v.on)}}); },
          [](const view::MinimapMove& v) { return rec("MinimapMove", {{"pos", val(v.pos)}}); },
          [](const view::CameraFocus& v) { return rec("CameraFocus", {{"focus", val(v.focus)}, {"zoom", val(v.zoom)}, {"width", val(v.width)}}); },
          [](const view::RecapClose& /*v*/) { return rec("RecapClose"); },
          [](const view::LeaveMatch& /*v*/) { return rec("LeaveMatch"); },
          // ---- The shop's sheet.
          [](const view::ShopToggle& v) { return rec("ShopToggle", {{"open", val(v.open)}}); },
          [](const view::ShopSearch& v) { return rec("ShopSearch", {{"text", val(v.text)}}); },
          [](const view::ShopRowToggle& v) { return rec("ShopRowToggle", {{"row", val(v.row)}}); },
          [](const view::ShopStep& v) { return rec("ShopStep", {{"row", val(v.row)}, {"up", val(v.up)}, {"repeat", val(v.repeat)}}); },
          [](const view::ShopRowChoice& v) { return rec("ShopRowChoice", {{"row", val(v.row)}, {"id", val(v.id)}}); },
          [](const view::ShopRowQuery& v) { return rec("ShopRowQuery", {{"row", val(v.row)}, {"text", val(v.text)}}); },
          [](const view::ShopNavigate& v) {
            return rec("ShopNavigate", {{"delta", val(v.delta)}, {"toStart", val(v.toStart)}, {"toEnd", val(v.toEnd)}});
          },
          [](const view::ShopInspect& v) { return rec("ShopInspect", {{"row", val(v.row)}}); },
          [](const view::ShopFocusRow& v) { return rec("ShopFocusRow", {{"row", val(v.row)}}); },
          [](const view::AutoBuyToggle& /*v*/) { return rec("AutoBuyToggle"); },
          // ---- The advanced Program editor.
          [](const view::EditorOpen& v) { return rec("EditorOpen", {{"open", val(v.open)}}); },
          [](const view::EditorNew& /*v*/) { return rec("EditorNew"); },
          [](const view::EditorEdit& v) { return rec("EditorEdit", {{"id", val(v.id)}}); },
          [](const view::EditorDuplicate& v) { return rec("EditorDuplicate", {{"id", val(v.id)}}); },
          [](const view::EditorRemove& v) { return rec("EditorRemove", {{"id", val(v.id)}}); },
          [](const view::EditorBack& /*v*/) { return rec("EditorBack"); },
          [](const view::EditorInstall& /*v*/) { return rec("EditorInstall"); },
          [](const view::EditorName& v) { return rec("EditorName", {{"text", val(v.text)}}); },
          [](const view::EditorKind& v) { return rec("EditorKind", {{"block", val(v.block)}}); },
          [](const view::EditorProc& v) { return rec("EditorProc", {{"value", val(v.value)}}); },
          [](const view::EditorUndo& /*v*/) { return rec("EditorUndo"); },
          [](const view::EditorRedo& /*v*/) { return rec("EditorRedo"); },
          [](const view::EditorAdd& v) { return rec("EditorAdd", {{"path", val(v.path)}, {"slot", val(v.slot)}, {"block", val(v.block)}}); },
          [](const view::EditorRemoveBlock& v) { return rec("EditorRemoveBlock", {{"path", val(v.path)}}); },
          [](const view::EditorMove& v) { return rec("EditorMove", {{"path", val(v.path)}, {"delta", val(v.delta)}}); },
          [](const view::EditorChangeType& v) { return rec("EditorChangeType", {{"path", val(v.path)}, {"block", val(v.block)}}); },
          [](const view::EditorSetNumber& v) {
            return rec("EditorSetNumber", {{"path", val(v.path)}, {"param", val(v.param)}, {"set", val(v.set)}, {"value", val(v.value)}});
          },
          [](const view::EditorSetOption& v) {
            return rec("EditorSetOption", {{"path", val(v.path)}, {"param", val(v.param)}, {"value", val(v.value)}});
          },
          [](const view::EditorSetBool& v) { return rec("EditorSetBool", {{"path", val(v.path)}, {"param", val(v.param)}, {"on", val(v.on)}}); },
          [](const view::EditorSetKey& v) { return rec("EditorSetKey", {{"path", val(v.path)}, {"param", val(v.param)}, {"text", val(v.text)}}); },
          [](const view::EditorSetPart& v) {
            return rec("EditorSetPart", {{"path", val(v.path)}, {"param", val(v.param)}, {"part", val(v.part)}, {"value", val(v.value)}});
          },
          [](const view::EditorClearSlot& v) { return rec("EditorClearSlot", {{"path", val(v.path)}, {"slot", val(v.slot)}}); },
          [](const view::EditorDismissNotice& /*v*/) { return rec("EditorDismissNotice"); },
          // ---- Build orders.
          [](const view::OrderChoose& v) { return rec("OrderChoose", {{"figure", val(v.figure)}, {"id", val(v.id)}}); },
          [](const view::OrderNew& /*v*/) { return rec("OrderNew"); },
          [](const view::OrderEdit& v) { return rec("OrderEdit", {{"id", val(v.id)}}); },
          [](const view::OrderDuplicate& v) { return rec("OrderDuplicate", {{"id", val(v.id)}}); },
          [](const view::OrderDelete& v) { return rec("OrderDelete", {{"id", val(v.id)}}); },
          [](const view::OrderImport& v) { return rec("OrderImport", {{"text", val(v.text)}}); },
          [](const view::OrderExport& v) { return rec("OrderExport", {{"id", val(v.id)}, {"toFile", val(v.toFile)}}); },
          [](const view::OrderShareResult& v) { return rec("OrderShareResult", {{"outcome", val(v.outcome)}, {"name", val(v.name)}}); },
          [](const view::OrderName& v) { return rec("OrderName", {{"text", val(v.text)}}); },
          [](const view::OrderFigure& v) { return rec("OrderFigure", {{"figure", val(v.figure)}}); },
          [](const view::OrderRemoveEntry& v) { return rec("OrderRemoveEntry", {{"index", val(v.index)}}); },
          [](const view::OrderKeepCopy& v) { return rec("OrderKeepCopy", {{"index", val(v.index)}}); },
          [](const view::OrderUndo& /*v*/) { return rec("OrderUndo"); },
          [](const view::OrderSave& /*v*/) { return rec("OrderSave"); },
          [](const view::OrderClose& /*v*/) { return rec("OrderClose"); },
          // ---- Outside a match.
          [](const view::SetName& v) { return rec("SetName", {{"name", val(v.name)}}); },
          [](const view::SetCode& v) { return rec("SetCode", {{"code", val(v.code)}}); },
          [](const view::ChooseMode& v) { return rec("ChooseMode", {{"id", val(v.id)}}); },
          [](const view::ChooseMap& v) { return rec("ChooseMap", {{"id", val(v.id)}}); },
          [](const view::CreateRoom& /*v*/) { return rec("CreateRoom"); },
          [](const view::JoinRoom& /*v*/) { return rec("JoinRoom"); },
          [](const view::QuickPlay& /*v*/) { return rec("QuickPlay"); },
          [](const view::QueueSearch& v) { return rec("QueueSearch", {{"search", val(v.search)}, {"mode", val(v.mode)}}); },
          [](const view::Reconnect& /*v*/) { return rec("Reconnect"); },
          [](const view::PartyCreate& /*v*/) { return rec("PartyCreate"); },
          [](const view::PartyJoin& v) { return rec("PartyJoin", {{"code", val(v.code)}}); },
          [](const view::PartyLeave& /*v*/) { return rec("PartyLeave"); },
          [](const view::RoomConfigure& v) {
            return rec("RoomConfigure", {{"mode", val(v.mode)}, {"map", val(v.map)}, {"bots", val(v.bots)}, {"level", val(v.level)}});
          },
          [](const view::RoomSeatTake& v) { return rec("RoomSeatTake", {{"id", val(v.id)}}); },
          [](const view::RoomFigure& v) { return rec("RoomFigure", {{"id", val(v.id)}}); },
          [](const view::VoicePreview& v) { return rec("VoicePreview", {{"figure", val(v.figure)}}); },
          [](const view::AnnouncerPreview& /*v*/) { return rec("AnnouncerPreview"); },
          [](const view::RoomStart& /*v*/) { return rec("RoomStart"); },
          [](const view::RoomLeave& /*v*/) { return rec("RoomLeave"); },
          [](const view::LanHost& /*v*/) { return rec("LanHost"); },
          [](const view::LanAddress& v) { return rec("LanAddress", {{"text", val(v.text)}}); },
          [](const view::LanJoin& v) { return rec("LanJoin", {{"address", val(v.address)}}); },
          [](const view::LanLeave& /*v*/) { return rec("LanLeave"); },
          [](const view::LoadingProgress& v) {
            // The drawing side's own measure only when it gives one: a record without it is the parts' alone.
            if (v.share >= 0)
              return rec("LoadingProgress", {{"modelsDone", val(v.modelsDone)},
                                             {"modelsTotal", val(v.modelsTotal)},
                                             {"soundsDone", val(v.soundsDone)},
                                             {"soundsTotal", val(v.soundsTotal)},
                                             {"built", val(v.built)},
                                             {"warm", val(v.warm)},
                                             {"settled", val(v.settled)},
                                             {"ready", val(v.ready)},
                                             {"share", val(v.share)},
                                             {"detail", val(v.detail)}});
            return rec("LoadingProgress", {{"modelsDone", val(v.modelsDone)},
                                           {"modelsTotal", val(v.modelsTotal)},
                                           {"soundsDone", val(v.soundsDone)},
                                           {"soundsTotal", val(v.soundsTotal)},
                                           {"built", val(v.built)},
                                           {"warm", val(v.warm)},
                                           {"settled", val(v.settled)},
                                           {"ready", val(v.ready)}});
          },
          [](const view::AccountSignIn& /*v*/) { return rec("AccountSignIn"); },
          [](const view::AccountSignOut& /*v*/) { return rec("AccountSignOut"); },
          [](const view::AccountRename& v) { return rec("AccountRename", {{"name", val(v.name)}}); },
          [](const view::AccountAddPasskey& /*v*/) { return rec("AccountAddPasskey"); },
          [](const view::AccountRemovePasskey& v) { return rec("AccountRemovePasskey", {{"id", val(v.id)}}); },
          [](const view::AccountDownloadData& /*v*/) { return rec("AccountDownloadData"); },
          [](const view::AccountDelete& /*v*/) { return rec("AccountDelete"); },
          // ---- Settings.
          [](const view::SettingSet& v) {
            return rec("SettingSet", {{"id", val(v.id)}, {"on", val(v.on)}, {"value", val(v.value)}, {"choice", val(v.choice)}});
          },
          [](const view::KeyBind& v) { return rec("KeyBind", {{"action", val(v.action)}, {"key", val(v.key)}, {"shift", val(v.shift)}}); },
          [](const view::KeysReset& /*v*/) { return rec("KeysReset"); },
          // ---- From the audio module.
          [](const view::SpeechStarted& v) {
            return rec("SpeechStarted", {{"serial", val(v.serial)}, {"seconds", val(v.seconds)}, {"leadSilence", val(v.leadSilence)}});
          },
          [](const view::SpeechEnded& v) { return rec("SpeechEnded", {{"serial", val(v.serial)}}); },
          [](const view::VoiceDropped& v) { return rec("VoiceDropped", {{"serial", val(v.serial)}}); },
          // ---- Scripts.
          [](const view::ScriptsOpen& v) { return rec("ScriptsOpen", {{"open", val(v.open)}}); },
          [](const view::ScriptUse& v) { return rec("ScriptUse", {{"id", val(v.id)}}); },
          [](const view::ScriptView& v) { return rec("ScriptView", {{"id", val(v.id)}}); },
          [](const view::ScriptCopy& v) { return rec("ScriptCopy", {{"id", val(v.id)}}); },
          [](const view::ScriptEdit& v) { return rec("ScriptEdit", {{"id", val(v.id)}}); },
          [](const view::ScriptRemove& v) { return rec("ScriptRemove", {{"id", val(v.id)}}); },
          [](const view::ScriptNew& /*v*/) { return rec("ScriptNew"); },
          [](const view::ScriptLoad& v) { return rec("ScriptLoad", {{"path", val(v.path)}}); },
          [](const view::ScriptAbout& v) { return rec("ScriptAbout", {{"open", val(v.open)}}); },
          [](const view::ScriptDraftField& v) { return rec("ScriptDraftField", {{"field", val(v.field)}, {"value", val(v.value)}}); },
          [](const view::ScriptDraftFile& v) { return rec("ScriptDraftFile", {{"file", val(v.file)}}); },
          [](const view::ScriptDraftText& v) { return rec("ScriptDraftText", {{"text", val(v.text)}}); },
          [](const view::ScriptModuleAdd& v) { return rec("ScriptModuleAdd", {{"name", val(v.name)}}); },
          [](const view::ScriptModuleRemove& /*v*/) { return rec("ScriptModuleRemove"); },
          [](const view::ScriptCheck& /*v*/) { return rec("ScriptCheck"); },
          [](const view::ScriptSave& v) { return rec("ScriptSave", {{"use", val(v.use)}}); },
          [](const view::ScriptEditorClose& /*v*/) { return rec("ScriptEditorClose"); },
          [](const view::ScriptKey& v) { return rec("ScriptKey", {{"action", val(v.action)}, {"down", val(v.down)}}); },
      },
      intent);
}

}  // namespace cl::client
