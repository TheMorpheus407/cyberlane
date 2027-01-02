// The interface's half of the frame, without a page: the reference of native/client/frame/hud and frame/shop.
// What packages/client/src/game/hud.ts, recap.ts, minimap.ts and shop/shop.ts with sheetView.ts do between the
// match and the screen, with the drawing taken out: which model is asked with which arguments, in which order per
// frame, and what lasts between frames (the banner queue, the toast, the kill feed, the recap's hits, the checkout
// of a purchase, the open rows of the sheet). Every text and number comes out of the translated models; nothing is
// worded here.
//
// A part of the frame is what its models returned, as plain data (`plain` below): a Program's visual is its id, name
// and icon tile, a build inside an offer is left out, sets and maps are lists. native/client/frame/hud.cpp and
// shop.cpp call the same models with the same arguments, write the same data for the tape, and lay it into the
// seam's structs (view/hud.h, view/shop.h).
#pragma once

#include <string>

#include "base/base.h"
#include "client/frame/audio.h"
#include "client/frame/editor.h"
#include "client/game/combatNumbersModel.h"
#include "client/game/hud/actionBarModel.h"
#include "client/game/hud/announcementsModel.h"
#include "client/game/hud/messageModel.h"
#include "client/game/hud/minimapModel.h"
#include "client/game/hud/recapModel.h"
#include "client/game/objectives.h"
#include "client/match/match.h"
#include "client/presets/autoBuy.h"
#include "client/programs/model.h"
#include "client/programs/visual.h"
#include "client/session/session.h"
#include "client/shop/characterModel.h"
#include "client/shop/sheetTypes.h"
#include "protocol/messages.h"
#include "sim/content/rules.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/systems/events.h"
#include "sim/view/types.h"

namespace cl::client {

class BuildOrders;
class Checkout;
struct PurchasePlacement;

using Json = base::Record<base::Json>;

/** Key labels as keybindings.ts words them (codeLabel), for the default bindings a tape plays with. */
/** The session's desk of settings names every action's key from now on. */
void setKeyLabels(base::Fn<std::string(std::string action)> source);
/** The label of an action's key (keybindings.ts keyLabel). */
std::string keyLabel(std::string action);

/** programs/visuals.ts ProgramVisuals without the icon's file and CSS filter (those are the interface's). */
class Visuals : public VisualSource {
 private:
  const base::Ref<ProgramBook> book;
  const base::Ref<sim::Preview> preview;
  const base::Map<std::string, base::Null<base::Ref<ProgramVisual>>> cache{};

 public:
  Visuals(base::Ref<ProgramBook> book, base::Ref<sim::Preview> preview);

  base::Null<base::Ref<ProgramVisual>> of(base::Ref<sim::ProgramDef> def) override;
};

/** A model's output as plain data for the frame (see the head of this file). */
base::Json plain(base::Json value);

/** The image for each Program row the sheet draws, by the row's key: each Program's visual as plain data. */
Json sheetArt(base::Ref<SheetViewModel> vm, base::Ref<Visuals> visuals);

CL_ENUM(SheetChoiceKind, addPassive, paramScaling, addEffects, addScaling, family, editor, buy);

/**
 * What a button or chip inside a row does (view/intents.h ShopRowChoice): the callback of sheetView.ts behind it
 * (RowCallbacks, wired in sheetRows.ts, sheetDrawers.ts and sheetEffectRows.ts). addPassive to addScaling and family
 * change only the sheet's own state (applySheetChoice); editor and buy are the host's (the match shop, the
 * build-order editor).
 */
struct SheetChoice {
  SheetChoiceKind kind = SheetChoiceKind::addPassive;
  /** paramScaling: the toggle's key; addEffects, addScaling: the Program's id; family: the filter's key; buy: the row. */
  std::string key = "";
  SheetUiStateFamilyFilter family = SheetUiStateFamilyFilter::all;
  /** editor: the Program to open. */
  base::Null<base::Ref<sim::ProgramDef>> spell = base::none;
  /** buy: the sale or removal. */
  base::Null<base::Ref<PricedOffer>> offer = base::none;
};
CL_FIELDS(SheetChoice, kind, key, family, spell, offer);

/**
 * The button or chip a ShopRowChoice names, in the sheet as it was drawn; none when no such button is shown. The row
 * is the line the seam made for the buttons (seam/seamFrame.cpp): `actions:<Program row>` (the action line of an open
 * Program), `foot:<effect row>` (an open effect's remove), `family:<filter key>` (the chips), a recharge source's own
 * row (its ×), or a toggle's own key (`+ add passive`, a parameter's `+ scaling`).
 */
base::Null<base::Ref<SheetChoice>> findSheetChoice(base::Ref<SheetViewModel> vm, std::string row, std::string id);

/** The sheet's own callbacks of sheetView.ts draw (and toggleAddPassive): returns false for a choice that is the host's. */
bool applySheetChoice(base::Ref<SheetUiState> ui, base::Ref<SheetChoice> choice);

/** sheetView.ts filterScaling: the text of an open scaling list's search box (the seam names its row `search:<the list's key>`). */
bool querySheetRow(base::Ref<SheetUiState> ui, std::string row, std::string text);

/** sheetView.ts pendingExpandEffect: the next draw opens the effect a purchase added. */
struct InterfacePendingExpandEffect {
  std::string programId = "";
  base::Set<std::string> known{};
};
CL_FIELDS(InterfacePendingExpandEffect, programId, known);

struct InterfaceFeed {
  base::Json line;
  double until;
};
CL_FIELDS(InterfaceFeed, line, until);

struct InterfaceRecap {
  std::string killer;
  base::Array<base::Ref<Hit>> rows;
  base::Json model;
};
CL_FIELDS(InterfaceRecap, killer, rows, model);

/** The banner of an own ultimate that plays (sudoFx/cutIn.ts). */
struct InterfaceCutIn {
  bool full;
  std::string figure;
  std::string tag;
  std::string title;
  double since;
};
CL_FIELDS(InterfaceCutIn, full, figure, tag, title, since);

/** A rising Credit, Last hit or denied text over the field (effects.ts:104-108, game.ts:2191-2209, 2242-2248). */
struct InterfaceCreditFloat {
  double id;
  double target;
  double x;
  double y;
  double h;
  std::string kind;
  std::string text;
  double born;
  double end;
};
CL_FIELDS(InterfaceCreditFloat, id, target, x, y, h, kind, text, born, end);

struct InterfaceFrameResult {
  Json hud;
  Json shop;
  Json editor;
  Json audio;
  base::Array<Json> camps;
};
CL_FIELDS(InterfaceFrameResult, hud, shop, editor, audio, camps);

class Interface {
 public:
  bool shopOpen = false;
  bool scoreboard = false;

 private:
  const base::Ref<protocol::MatchStart> start;
  const base::Ref<Match> match;
  const base::Ref<sim::Preview> preview;
  const base::Ref<Visuals> visuals;
  const base::Ref<sim::Rules> rules;
  const base::Ref<ObjectiveRules> objRules;
  const base::Ref<CampMemory> campMemory = base::create<CampMemory>();
  // ---- hud.ts
  const base::Map<double, double> observedRespawns{};
  base::Ref<AnnouncementQueue> queue = emptyAnnouncements();
  /** The banner the frame showed last and when it began (the queue keeps only its end): `hud.banner.since`. */
  base::Null<base::Ref<AnnouncementQueueActive>> bannerShown = base::none;
  double bannerSince = 0;
  base::Null<base::Ref<HudMessage>> message = base::none;
  base::Ref<ObjectiveBannerState> objectiveState = base::make<ObjectiveBannerState>({.openCores = base::none, .firstNodeSeen = base::none});
  const base::Array<base::Ref<InterfaceFeed>> feed{};
  base::Array<base::Ref<MapPing>> pings{};
  base::Json minimap{};
  double minimapAt = -base::Infinity;
  base::Null<base::Ref<WorldState>> worldState = base::none;
  const base::Ref<CombatNumbers> numbers = base::create<CombatNumbers>();
  const base::Array<base::Ref<InterfaceCreditFloat>> creditFloats{};
  double creditFloatSeq = 1'000'000;

 public:
  /** Settings the interface reads (settings.ts): numbers on, motion reduced, the ultimate's banner in full. */
  bool damageNumbers = true;
  bool reducedMotion = false;
  bool ultimateCutIn = true;

 private:
  // ---- sudoFx/cutIn.ts
  base::Null<base::Ref<InterfaceCutIn>> cutIn = base::none;
  double cutInAt = -base::Infinity;
  // ---- recap.ts
  base::Array<base::Ref<Hit>> hits{};
  bool recapOffline = false;
  bool recapWasAlive = true;
  base::Null<base::Ref<InterfaceRecap>> recap = base::none;
  base::Null<std::string> killer = base::none;
  // ---- shop.ts
  const base::Ref<Checkout> checkout;
  const base::Ref<SheetUiState> ui = createSheetUiState();
  base::Null<base::Ref<CharacterPlan>> plan = base::none;
  double version = -1;
  base::Null<base::Ref<SheetViewModel>> vm = base::none;
  /** sheetView.ts `vm`: the sheet as it was last drawn, kept while the shop is closed. */
  base::Null<base::Ref<SheetViewModel>> drawn = base::none;
  base::Null<base::Ref<InterfacePendingExpandEffect>> pendingExpandEffect = base::none;
  base::Null<base::Ref<sim::PlayerView>> lastView = base::none;

 public:
  // ---- sound, auto-buy, the advanced editor
  const base::Ref<AudioDirector> audio;
  /**
   * What the build order says at the start waits for the match's screen, and each message has its time there. False
   * as the reference, which showed them in the first frame; the session sets it with `startWaitsForScreen`.
   */
  bool startNoticesInTurn = false;
  /** The match (or its result) is on the screen, not the loading screen; the session says so before every frame. */
  bool onScreen = true;

 private:
  // Before `autoBuy`: what the build order says while it starts is written here by the constructor's callback.
  const base::Array<std::string> startNotices{};
  /** What auto-buy says later in the match (a purchase): shown at once, the last one of a frame stays. */
  const base::Array<std::string> notices{};
  /** False while the constructor runs. */
  bool constructed = false;
  /** Client clock: until then the start's message on the screen has its time. */
  double startNoticeUntil = -base::Infinity;
  /** That message: a script's halt that takes its place puts it back in the row. */
  std::string startNotice;
  const base::Null<base::Ref<AutoBuy>> autoBuy;
  const base::Ref<ProgramEditor> editor;
  double clock = 0;
  /**
   * Where the player looks (view/intents.h CameraFocus): the match is heard there, as game.ts handed the camera rig's
   * focus and zoom to the sound. Until the drawing side names it, the own Operative at the default zoom.
   */
  bool cameraKnown = false;
  double cameraX = 0;
  double cameraY = 0;
  double cameraZoom = 1;
  double cameraWidth = 1;

 public:
  /**
   * `sound`: the player's sound settings, which the session keeps current (as in the reference and the browser's
   * engine, so a match follows its volumes, mix and mute as the menu does).
   */
  Interface(base::Ref<protocol::MatchStart> start, base::Ref<Match> match, base::Ref<BuildOrders> orders, base::Ref<AudioSettings> sound);

  // ---- What the session hands on (game.ts onMessage).
  void onAck(double n, double seq);

  void onRefused(double n, double now);

  /** The script side's words (scripts/session.ts hooks): a toast, and a halt that stays five seconds (hud.ts scriptHalted). */
  void scriptToast(std::string text, double now);
  void scriptHalted(std::string text, double now);

 private:
  /** hud.ts toast. */
  void toast(std::string text, double now);

  /** What the build order said since the last frame. */
  void showNotices(double now);

  void enqueue(base::Ref<Banner> banner, double now);

  /** game.ts triggerSudoCast and sudoFx/cutIn.ts trigger: an own cast that is an ultimate is announced. */
  void announce(double slot, base::Ref<ProgramInfo> info, double stage, double now);

  /** effects.ts credits and denied text: records a Credit, Last hit or denied float in `hud.numbers`. */
  void addCreditFloat(double target, double x, double y, double h, std::string kind, std::string text, double now, double lifeMs);

  /** hud.ts observe: a view whose events have reached the picture. */
  void observe(base::Ref<sim::PlayerView> view, double now);

  /** shop.ts onEvent. */
  void shopEvent(sim::ViewEvent e, base::Ref<sim::PlayerView> view, double now);

  base::Ref<CharacterPlan> planFor(base::Ref<sim::SelfView> self);

  /** shop.ts buy. */
  void buy(base::Ref<sim::BuildRequest> build, std::string name, double estimate, base::Opt<base::Ref<PurchasePlacement>> placement, double refund,
           base::Opt<std::string> rowKey, double now);

  /** shop.ts the sheet's `buy` action: nothing while a sell lock runs, away from the shop, a purchase on its way or Credits short. */
  void take(base::Ref<PricedOffer> offer, std::string rowKey, base::Opt<double> slotIndex, base::Opt<base::Ref<sim::ProgramDef>> spell, double now);

  /** shop.ts openInEditor: the advanced editor in place of the sheet, straight into the Program of the row. */
  void openInEditor(base::Ref<sim::ProgramDef> spell, double now);

  /** sheetView.ts onProgramInstalled: the drawer the purchase came from closes. */
  void onProgramInstalled(base::Opt<double> slotIndex, bool isPassive);

  /** sheetView.ts onEffectAdded: the add list closes, and the next draw opens the effect that is new. */
  void onEffectAdded(std::string programId);

  /** sheetView.ts onSelectorApplied: the Program's open trays close. */
  void onSelectorApplied(std::string programId);

  /** sheetView.ts findEquipped. */
  base::Null<base::Ref<EquippedProgramView>> findEquipped(std::string programId);

 public:
  /** An intent of the interface (view/intents.h): the shop's sheet, the scoreboard, the recap. Returns whether it was one. */
  bool intent(PlayerIntent i, double now);

  /** One frame, after the match was stepped: the parts `hud` and `shop`. */
  base::Ref<InterfaceFrameResult> frame(base::Ref<MatchFrame> fr, double now);

 private:
  /** recap.ts record and update. */
  void recapStep(base::Ref<sim::PlayerView> view, base::Ref<sim::PlayerView> shown, double selfId);
  base::Null<base::Ref<sim::PlayerView>> recapSeen = base::none;
};

}  // namespace cl::client
