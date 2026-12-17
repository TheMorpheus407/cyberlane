// Commands in: everything the player can do, as the drawing side reports it. An intent says what the hand did in
// game terms (a point on the ground, a unit under the pointer, a slot, a row of the shop named by its key); the
// client decides what it becomes (which command, queued or not, predicted, refused with a toast). Keys and the
// pointer are the drawing side's; key bindings map them to these.
// Reference: packages/client/src/game/game.ts pointerDown and action, input.ts, castAim.ts, castQueue.ts;
// shop/sheetView.ts, shop/shop.ts, shop/advancedEditor.ts, shop/editor.ts; presets/menuPanel.ts, editorView.ts;
// menu/home.ts, room.ts; account/panel.ts; game/hud/settingsMenu.ts.
#pragma once

#include <string>
#include <variant>

#include "client/view/types.h"

namespace cl::view {

// ---- The match: orders.
/** Right click on the ground. `held` while the button stays down (the client re-issues at most every 110 ms). */
struct MoveTo {
  Vec2 pos;
  bool held = false;
};
/**
 * Right click on a unit or structure under the pointer (the drawing side picks by Ring and footprint and sends what
 * is there; whether it counts is the client's). The client decides attack, deny or, for a structure that cannot
 * be attacked, a walk to `pos` with "Target is invulnerable".
 */
struct AttackUnit {
  EntityId target = kNoEntity;
  Vec2 pos;
};
/** Attack-move confirmed on the ground or on a unit. */
struct AttackMoveTo {
  Vec2 pos;
  EntityId target = kNoEntity;
};
struct Stop {};
/** The attack-move key: the next left click is an attack-move. */
struct AttackMoveMode {
  bool on = true;
};

// ---- The match: Programs.
/** A Program key went down: aiming starts (or, with quick cast, the cast goes on release). */
struct ProgramDown {
  int slot = 0;
};
/**
 * The key came up or the left button confirmed: cast as aimed. The drawing side sends the slot it sent ProgramDown
 * for (it keeps that slot while the key is held). Slot 24 is the Uplink's; UplinkKey is the same as ProgramDown{24}
 * followed by ProgramUp{24}.
 */
struct ProgramUp {
  int slot = 0;
};
/** Right click or Escape while aiming, or Escape with a queued cast. */
struct CancelAim {};
struct UplinkKey {};
/** Where the pointer is on the ground and what is under it: drives the aim indicator, hover rings and the cursor. */
struct Pointer {
  Vec2 ground;
  EntityId hovered = kNoEntity;
  bool onMap = true;
};
/** Shift held: the second layer of the action bar. */
struct ShiftLayer {
  bool held = false;
};

// ---- The match: interface.
struct ScoreboardHeld {
  bool held = false;
};
struct ScriptsPause {};
/** A switch of the script chip's panel: movement, attack, programs, shop. */
struct ScriptSwitch {
  std::string what;
  bool on = true;
};
/** A right click on the minimap orders a move there (looking there is the camera's and needs no intent). */
struct MinimapMove {
  Vec2 pos;
};
/**
 * Where the player looks, sent by the drawing side whenever its match camera moves: the camera's focus on the
 * ground, its distance divided by the default 24 m, and how much wider than 16:9 the view is (aspect / (16/9), at
 * least 1). The match is heard there, as in the browser (game.ts handed the rig's focus to the sound): which sounds
 * and lines are started at all is decided at this listener (docs/unreal/modules/audio/sheet.md, section 4). Until
 * the first one arrives, a match listens at the own Operative.
 */
struct CameraFocus {
  Vec2 focus;
  float zoom = 1.f;
  float width = 1.f;
};
struct RecapClose {};
struct LeaveMatch {};

// ---- The shop's sheet. Rows are named by ShopRow::key.
struct ShopToggle {
  bool open = true;
};
struct ShopSearch {
  std::string text;
};
/** Open or close a row (a group, a Program, an effect, a slot's starter drawer, a selector's tray, an add list). */
struct ShopRowToggle {
  std::string row;
};
/** The + or - of a row. `repeat` while the button is held (first after 380 ms, then every 140 ms). */
struct ShopStep {
  std::string row;
  bool up = true;
  bool repeat = false;
};
/** A chip or button inside a row: a family chip, a button of the action line, the remove button. */
struct ShopRowChoice {
  std::string row;
  std::string id;
};
/** The text of a row's own search box. */
struct ShopRowQuery {
  std::string row;
  std::string text;
};
/** Keyboard cursor: -1 and +1 (arrows), -6 and +6 (page keys), or to an end of the list. */
struct ShopNavigate {
  int delta = 0;
  bool toStart = false;
  bool toEnd = false;
};
/** Hover or focus on a row: the inspector shows it. Empty row: nothing is inspected. */
struct ShopInspect {
  std::string row;
};
/** A pointer press on a row, or Arrow Down from the search field (empty row: the first of the sheet): the keyboard cursor goes there. */
struct ShopFocusRow {
  std::string row;
};
struct AutoBuyToggle {};

// ---- The advanced Program editor. Cards are named by EditorCard::path.
struct EditorOpen {
  bool open = true;
};  // from the sheet's top bar and back
struct EditorNew {};
struct EditorEdit {
  std::string id;
};
struct EditorDuplicate {
  std::string id;
};
struct EditorRemove {
  std::string id;
};
struct EditorBack {};  // from a Program to the list
struct EditorInstall {};
struct EditorName {
  std::string text;
};
struct EditorKind {
  std::string block;
};
struct EditorProc {
  float value = 0.f;
};
struct EditorUndo {};
struct EditorRedo {};
struct EditorAdd {
  std::string path;
  std::string slot;
  std::string block;
};
struct EditorRemoveBlock {
  std::string path;
};
struct EditorMove {
  std::string path;
  int delta = 0;
};
struct EditorChangeType {
  std::string path;
  std::string block;
};
/** A number, or its on/off box (`set` false removes an optional number). */
struct EditorSetNumber {
  std::string path;
  std::string param;
  bool set = true;
  float value = 0.f;
};
/** An enum's choice, or one value of a set toggled. */
struct EditorSetOption {
  std::string path;
  std::string param;
  std::string value;
};
struct EditorSetBool {
  std::string path;
  std::string param;
  bool on = false;
};
struct EditorSetKey {
  std::string path;
  std::string param;
  std::string text;
};
struct EditorSetPart {
  std::string path;
  std::string param;
  std::string part;
  float value = 0.f;
};
struct EditorClearSlot {
  std::string path;
  std::string slot;
};
struct EditorDismissNotice {};

// ---- Build orders.
/** The order in force for a figure; empty id: buy by hand. */
struct OrderChoose {
  std::string figure;
  std::string id;
};
struct OrderNew {};
struct OrderEdit {
  std::string id;
};
struct OrderDuplicate {
  std::string id;
};
struct OrderDelete {
  std::string id;
};
/** A build order pasted, dropped or read from a file by the drawing side; it becomes a new order of the library (also while the editor is open). */
struct OrderImport {
  std::string text;
};
/** Write an order out: the client answers with BuildOrders::outgoing. Empty id: the order open in the editor. */
struct OrderExport {
  std::string id;
  bool toFile = true;
};
/** What the platform did with an export or an import, for the status line. */
struct OrderShareResult {
  enum class Outcome : std::uint8_t {
    Exported,
    Copied,
    ClipboardRefused,
    PasteRefused,
    TooLarge,
    NothingDropped,
    Cancelled
  } outcome = Outcome::Exported;
  std::string name;
};
// Inside the build-order editor (purchases there are ShopStep on the sheet's rows).
struct OrderName {
  std::string text;
};
struct OrderFigure {
  std::string figure;
};
struct OrderRemoveEntry {
  int index = 0;
};
struct OrderKeepCopy {
  int index = 0;
};
struct OrderUndo {};
struct OrderSave {};
struct OrderClose {};

// ---- Outside a match.
struct SetName {
  std::string name;
};
struct SetCode {
  std::string code;
};
struct ChooseMode {
  std::string id;
};
struct ChooseMap {
  std::string id;
};
struct CreateRoom {};
struct JoinRoom {};
struct QuickPlay {};
struct QueueSearch {
  bool search = true;
  std::string mode;
};
struct Reconnect {};
struct PartyCreate {};
struct PartyJoin {
  std::string code;
};
struct PartyLeave {};
struct RoomConfigure {
  std::string mode, map, bots, level;
};
struct RoomSeatTake {
  int id = -1;
};  // -1 = stand up
struct RoomFigure {
  std::string id;
};
/** Play a figure's voice sample (the picker's small button), or the chosen announcer's. */
struct VoicePreview {
  std::string figure;
};
struct AnnouncerPreview {};
struct RoomStart {};
struct RoomLeave {};
// ---- A game in the local network (Frame::lan; native/client/session/lan.h).
/** Host a game: the client starts the match server for the network and opens its room. */
struct LanHost {};
/** The address field as typed. */
struct LanAddress {
  std::string text;
};
/** Join the host at `address` (`192.168.1.20:8777`, as Lan::games names them); empty: the address field's text. */
struct LanJoin {
  std::string address;
};
/** Give up a try to host or to join, or leave a game in the network; back to the own server. A host ends the game for all. */
struct LanLeave {};
/** The drawing side's own loading progress per part, 0..1 each, and ready once the world stands and frames are steady. */
struct LoadingProgress {
  int modelsDone = 0, modelsTotal = 0;  // models and their materials brought into memory
  int soundsDone = 0, soundsTotal = 0;
  float built = 0.f;     // the world stands
  float warm = 0.f;      // frames drawn since then, of the twelve asked for
  bool settled = false;  // frame times have been steady for 0.3 s
  bool ready = false;
  /**
   * The drawing side's own measure of the whole, 0..1, and its own words for the step it is in, when it has more
   * steps than the parts above name (the engine: pipelines compiled, textures resident, everything drawn once).
   * With `share` below 0 the bar and the words are made from the parts, as the browser's loader made them.
   */
  float share = -1.f;
  std::string detail;
};
/** Account: sign in through the system browser, sign out, and the account's own edits. */
struct AccountSignIn {};
struct AccountSignOut {};
struct AccountRename {
  std::string name;
};
/** These open the account service's page in the system browser, as sign-in does. */
struct AccountAddPasskey {};
struct AccountRemovePasskey {
  std::string id;
};
struct AccountDownloadData {};
struct AccountDelete {};

// ---- Scripts: the Scripts tile of the menu and of a room (scripts/lobbyPanel.ts). Packages are named by ScriptRow::id.
/** The tile was opened (the library is built at the first opening, as the browser loaded its script host then). */
struct ScriptsOpen {
  bool open = true;
};
/** Choose the package to play with; empty id: no script. */
struct ScriptUse {
  std::string id;
};
struct ScriptView {
  std::string id;
};  // an example, read-only in the editor
struct ScriptCopy {
  std::string id;
};  // "Copy to edit"
struct ScriptEdit {
  std::string id;
};
struct ScriptRemove {
  std::string id;
};
struct ScriptNew {};
/** Load a package from this computer: a package folder, its manifest.json, or a single .lua file ("~/" is the home folder). */
struct ScriptLoad {
  std::string path;
};
/** The fold "Levels and what they are worth". */
struct ScriptAbout {
  bool open = true;
};
// Inside the editor.
/** A field of the draft: "name", "description", "params" or "level" (value: base, noMovement, full). */
struct ScriptDraftField {
  std::string field;
  std::string value;
};
/** Show another file of the package. */
struct ScriptDraftFile {
  std::string file;
};
/** The open file's whole text as it stands after the player typed. */
struct ScriptDraftText {
  std::string text;
};
struct ScriptModuleAdd {
  std::string name;
};
struct ScriptModuleRemove {};
struct ScriptCheck {};
struct ScriptSave {
  bool use = false;
};
struct ScriptEditorClose {};
// In a match.
/** A key of the locked package's actions (a setting of category scriptKeys, id "script:<action>") went down or up. */
struct ScriptKey {
  std::string action;
  bool down = true;
};

// ---- Settings.
struct SettingSet {
  std::string id;
  bool on = false;
  float value = 0.f;
  std::string choice;
};
struct KeyBind {
  std::string action;
  std::string key;
  bool shift = false;
};

// ---- From the audio module: what really happened to a spoken line and to a voice.
struct SpeechStarted {
  std::uint32_t serial = 0;
  float seconds = 0.f;
  float leadSilence = 0.f;
};  // the line's length and its silent start, for the subtitle
struct SpeechEnded {
  std::uint32_t serial = 0;
};
struct VoiceDropped {
  std::uint32_t serial = 0;
};
struct KeysReset {};

using Intent =
    std::variant<MoveTo, AttackUnit, AttackMoveTo, Stop, AttackMoveMode, ProgramDown, ProgramUp, CancelAim, UplinkKey, Pointer, ShiftLayer,
                 ScoreboardHeld, ScriptsPause, ScriptSwitch, MinimapMove, RecapClose, LeaveMatch, ShopToggle, ShopSearch, ShopRowToggle, ShopStep,
                 ShopRowChoice, ShopRowQuery, ShopNavigate, ShopInspect, ShopFocusRow, AutoBuyToggle, EditorOpen, EditorNew, EditorEdit,
                 EditorDuplicate, EditorRemove, EditorBack, EditorInstall, EditorName, EditorKind, EditorProc, EditorUndo, EditorRedo, EditorAdd,
                 EditorRemoveBlock, EditorMove, EditorChangeType, EditorSetNumber, EditorSetOption, EditorSetBool, EditorSetKey, EditorSetPart,
                 EditorClearSlot, EditorDismissNotice, OrderChoose, OrderNew, OrderEdit, OrderDuplicate, OrderDelete, OrderImport, OrderExport,
                 OrderShareResult, OrderName, OrderFigure, OrderRemoveEntry, OrderKeepCopy, OrderUndo, OrderSave, OrderClose, SetName, SetCode,
                 ChooseMode, ChooseMap, CreateRoom, JoinRoom, QuickPlay, QueueSearch, Reconnect, PartyCreate, PartyJoin, PartyLeave, RoomConfigure,
                 RoomSeatTake, RoomFigure, VoicePreview, AnnouncerPreview, RoomStart, RoomLeave, LoadingProgress, AccountSignIn, AccountSignOut,
                 AccountRename, AccountAddPasskey, AccountRemovePasskey, AccountDownloadData, AccountDelete, SettingSet, KeyBind, KeysReset,
                 SpeechStarted, SpeechEnded, VoiceDropped, ScriptsOpen, ScriptUse, ScriptView, ScriptCopy, ScriptEdit, ScriptRemove, ScriptNew,
                 ScriptLoad, ScriptAbout, ScriptDraftField, ScriptDraftFile, ScriptDraftText, ScriptModuleAdd, ScriptModuleRemove, ScriptCheck,
                 ScriptSave, ScriptEditorClose, ScriptKey, CameraFocus, LanHost, LanAddress, LanJoin, LanLeave>;

}  // namespace cl::view
