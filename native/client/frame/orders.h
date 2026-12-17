// Build orders outside and inside a match, without a page: the reference of native/client/shop/orders.
//
// What packages/client/src/presets/menuPanel.ts (the "Build orders" tile), editorView.ts (the build-order editor),
// shareView.ts (file and clipboard), storage.ts (the library in localStorage) and matchAutoBuy.ts do, with the
// drawing taken out. Three things are turned inside out so that nothing here waits or is called back:
//   - the library is kept by a Store (connection.ts) under storage.ts's key and with its text;
//   - `Date.now()` as the seed of a new order's id is the `now` an intent arrives with;
//   - a file download, the clipboard and the file picker are the drawing side's: OrderExport answers with
//     `orders.outgoing`, an imported text arrives as OrderImport, and what the platform did with either comes back
//     as OrderShareResult, which words the status line the browser worded right after the call.
// Every text is the models' or the views'; nothing is worded here.
#pragma once

#include <string>

#include "base/base.h"
#include "client/frame/interface.h"
#include "client/presets/autoBuy.h"
#include "client/presets/entries.h"
#include "client/presets/menuModel.h"
#include "client/presets/orderModel.h"
#include "client/presets/share.h"
#include "client/presets/syncState.h"
#include "client/session/connection.h"
#include "client/session/session.h"
#include "client/shop/characterModel.h"
#include "client/shop/sheetTypes.h"
#include "protocol/messages.h"
#include "protocol/presets.h"
#include "sim/pricing/preview.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"

namespace cl::client {

/** storage.ts loadLocalLibrary: the stored library, migrated (and written back) if an older build stored it. */
base::Ref<protocol::PresetLibrary> loadLocalLibrary(base::Ref<Store> store);

/** matchAutoBuy.ts startAutoBuy, the library read from the Store: null when no build order is in force for the seat's Operative (or it is empty). */
base::Null<base::Ref<AutoBuy>> startAutoBuy(base::Ref<Store> store, base::Ref<protocol::MatchStart> match, base::Ref<sim::Preview> preview,
                                            base::Fn<double(sim::Command cmd)> send, base::Fn<void(std::string text)> notice);

struct OpenEditorPendingExpandEffect {
  std::string programId;
  base::Set<std::string> known;
};
CL_FIELDS(OpenEditorPendingExpandEffect, programId, known);

/** What lasts while the build-order editor is open (editorView.ts PresetEditor's fields). */
struct OpenEditor {
  std::string id;
  /** The name field's text (the input's value). */
  std::string name;
  /** The figure select's value; "" is "Any Operative". */
  std::string figure;
  base::Ref<Order> order;
  base::Array<base::Null<std::string>> slots;
  /** The footer's status line. */
  std::string status;
  // ---- the sheet inside it (sheetView.ts SheetView's fields)
  base::Ref<SheetUiState> ui;
  base::Null<base::Ref<SheetViewModel>> vm;
  base::Null<base::Ref<OpenEditorPendingExpandEffect>> pendingExpandEffect;
};
CL_FIELDS(OpenEditor, id, name, figure, order, slots, status, ui, vm, pendingExpandEffect);

struct BuildOrdersOutgoing {
  double serial;
  bool toFile;
  std::string fileName;
  std::string text;
};
CL_FIELDS(BuildOrdersOutgoing, serial, toFile, fileName, text);

struct BuildOrdersFrameResult {
  Json orders;
  Json orderEditor;
  base::Null<Json> shop;
};
CL_FIELDS(BuildOrdersFrameResult, orders, orderEditor, shop);

class BuildOrders {
 private:
  const base::Ref<Store> store;
  // ---- storage.ts PresetStore
  base::Ref<protocol::PresetLibrary> library;
  /** Without an account service here the library is this machine's (storage.ts `state` stays "local"). */
  SyncState state = SyncState::local;
  // ---- menuPanel.ts PresetSection
  base::Null<std::string> figure;
  /** What the last import, export or copy came to; shown until the next one. */
  std::string message = "";
  /** The orders checked against the shop, once there is an order to check. */
  base::Null<base::Fn<base::Array<base::Ref<OrderProblem>>(base::Array<std::string> steps)>> check = base::none;
  base::Ref<PresetMenuModel> model;
  // ---- editorView.ts PresetEditor
  base::Null<base::Ref<OpenEditor>> editor = base::none;
  base::Null<base::Ref<sim::Preview>> preview = base::none;
  base::Null<base::Ref<Visuals>> visuals = base::none;
  // ---- shareView.ts: what was last written out for the drawing side
  base::Ref<BuildOrdersOutgoing> outgoing = base::make<BuildOrdersOutgoing>({.serial = 0, .toFile = false, .fileName = "", .text = ""});
  std::string outgoingName = "";
  bool outgoingFromEditor = false;

 public:
  BuildOrders(base::Ref<Store> store, base::Null<std::string> figure);

  /** menuPanel.ts setFigure: the Operative picked in the menu or the room. */
  void setFigure(base::Null<std::string> figure);

  /**
   * Once per store, with the Operative at hand known: if no build order is in force for any Operative, the first
   * saved one that fits is put in force for it. The game's menu knew no Operative before 2026-11-25, so menuPanel.ts's
   * rule (a new build order is put to use at once for the Operative at hand) had put none in force; this applies it
   * as it would have applied at the save. Marked in the store, so that a later "Off" stays off.
   */
  void adoptUnchosen();

  /** matchAutoBuy.ts startAutoBuy. */
  base::Null<base::Ref<AutoBuy>> startAutoBuy(base::Ref<protocol::MatchStart> match, base::Ref<sim::Preview> preview,
                                              base::Fn<double(sim::Command cmd)> send, base::Fn<void(std::string text)> notice);

 private:
  /** referencePreview.ts referencePreview, made when it is first needed (menuPanel.ts loads it with a dynamic import). */
  base::Ref<sim::Preview> shopPreview();

  /** editorView.ts `visuals` field. */
  base::Ref<Visuals> shopVisuals();

  /** menuPanel.ts loadCheck: the catalogue is loaded once there is an order to check. */
  void loadCheck();

  /** menuPanel.ts render: the tile's model, asked again whenever the library, the figure or the status changed. */
  base::Ref<PresetMenuModel> render();

  /** menuPanel.ts say. */
  void say(std::string message);

  /** storage.ts PresetStore.save (the account's copy is not this file's: no request goes out). */
  void save(base::Ref<protocol::PresetLibrary> library);

  /** menuPanel.ts adopt. */
  base::Ref<protocol::BuildPreset> adopt(base::Ref<SharedOrder> order, double now);

  /** menuPanel.ts importText: a text from a file or the clipboard, checked against the shop and saved as a new build order. */
  void importText(std::string text, double now);

  /** menuPanel.ts edit and editorView.ts PresetEditor's constructor. */
  void edit(base::Ref<protocol::BuildPreset> preset);

  /** menuPanel.ts edit, the `done` callback: the editor closes; a saved order goes into the library. */
  void done(base::Null<base::Ref<protocol::BuildPreset>> saved);

  /** editorView.ts say. */
  void sayEditor(base::Ref<OpenEditor> e, std::string text);

  /** editorView.ts `current`: the order open in the editor as it would be written out. */
  base::Ref<SharedOrder> current(base::Ref<OpenEditor> e);

  /** editorView.ts load: a dropped file's build order is taken into the editor as a new copy. */
  void load(base::Ref<OpenEditor> e, std::string text, double now);

  /** editorView.ts buy: a click on a row of the sheet becomes an entry, or takes one back. */
  void buy(base::Ref<OpenEditor> e, base::Ref<PricedOffer> offer, std::string rowKey, base::Opt<double> index,
           base::Opt<base::Ref<sim::ProgramDef>> spell);

  /** sheetView.ts onProgramInstalled: the drawer the purchase came from closes. */
  void onProgramInstalled(base::Ref<OpenEditor> e, base::Opt<double> slotIndex, bool isPassive);

  /** sheetView.ts onEffectAdded: the add list closes, and the next draw opens the effect that is new. */
  void onEffectAdded(base::Ref<OpenEditor> e, std::string programId);

  /** sheetView.ts onSelectorApplied: the Program's open trays close. */
  void onSelectorApplied(base::Ref<OpenEditor> e, std::string programId);

  /** sheetView.ts findEquipped. */
  base::Null<base::Ref<EquippedProgramView>> findEquipped(base::Ref<OpenEditor> e, std::string programId);

  /** editorView.ts replace: the order after entries were taken out. */
  void replace(base::Ref<OpenEditor> e, base::Ref<Order> next);

  /** editorView.ts sayProblems: what of the loaded order does not fit, said once when it is opened. */
  void sayProblems(base::Ref<OpenEditor> e);

  /** editorView.ts confirm: a repeat purchase from an older build order, kept by the player as a second copy. */
  void confirm(base::Ref<OpenEditor> e, double index);

  /** editorView.ts syncSlots: active Programs take the key the player bought them on, else the first free one. */
  void syncSlots(base::Ref<OpenEditor> e, base::Opt<double> index, base::Opt<std::string> id);

  /** editorView.ts draw with sheetView.ts draw: the sheet's rows for the order's build, with endless Credits. */
  void draw(base::Ref<OpenEditor> e);

 public:
  /** An intent of the "Build orders" block (view/intents.h), and the sheet's own while the editor is open. Returns whether it was one. */
  bool intent(PlayerIntent i, double now);

  /** The parts `orders` and `orderEditor` (view/shop.h BuildOrders, OrderEditor), and the sheet while the editor is open. */
  base::Ref<BuildOrdersFrameResult> frame(double);
};

}  // namespace cl::client
