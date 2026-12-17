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
#include "client/frame/orders.h"

#include "client/figureTable.h"
#include "client/game/hud/actionBarModel.h"
#include "client/keybindings.h"
#include "client/presets/library.h"
#include "client/presets/referencePreview.h"
#include "client/shop/purchase.h"
#include "client/shop/sheetModel.h"
#include "client/shop/sheetNav.h"

namespace cl::client {

static void saveLocal(base::Ref<Store> store, base::Ref<protocol::PresetLibrary> library);

/** storage.ts KEY. */
const std::string KEY = "cyberlane.presets.v1";
/** BuildOrders::adoptUnchosen ran for this store (the port's own key: the browser needed no such repair). */
const std::string ADOPTED_KEY = "cyberlane.presets.adopted.v1";
/** More than any build costs: every row of the sheet stays buyable (editorView.ts ENDLESS_CREDITS). */
constexpr double ENDLESS_CREDITS = 1e9;
/** shareView.ts TOO_LARGE. */
const std::string TOO_LARGE = "That file is too large to be a build order.";

/** storage.ts saveLocal. */
static void saveLocal(base::Ref<Store> store, base::Ref<protocol::PresetLibrary> library) {
  store->set(KEY, base::stringify(library));
}

/** storage.ts loadLocalLibrary: the stored library, migrated (and written back) if an older build stored it. */
base::Ref<protocol::PresetLibrary> loadLocalLibrary(base::Ref<Store> store) {
  base::Null<base::Ref<protocol::PresetLibrary>> stored;
  try {
    const auto raw = store->get(KEY);
    stored = raw.has() && !raw->empty() ? protocol::checkPresetLibrary(base::Json::parse(*raw)) : base::none;
  } catch (const base::Error&) {
    stored = base::none;
  }
  if (!stored) return protocol::emptyPresetLibrary();
  const auto m = migrateLibrary(*stored);
  if (m->migrated) saveLocal(store, m->library);
  return m->library;
}

namespace {

class StartAutoBuyHost : public AutoBuyHost {
 public:
  StartAutoBuyHost(base::Fn<double(sim::Command)> send, base::Fn<void(std::string)> notice,
                   base::Fn<bool(base::Ref<sim::BuildRequest>, base::Ref<sim::BuildRequest>)> same)
      : sendCommand(send), showNotice(notice), samePurchase(same) {}
  double send(sim::Command cmd) override { return sendCommand(cmd); }
  void notice(std::string text) override { showNotice(text); }
  bool same(base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual) override { return samePurchase(wanted, actual); }

 private:
  base::Fn<double(sim::Command)> sendCommand;
  base::Fn<void(std::string)> showNotice;
  base::Fn<bool(base::Ref<sim::BuildRequest>, base::Ref<sim::BuildRequest>)> samePurchase;
};

}  // namespace

/** matchAutoBuy.ts startAutoBuy, the library read from the Store: null when no build order is in force for the seat's Operative (or it is empty). */
base::Null<base::Ref<AutoBuy>> startAutoBuy(base::Ref<Store> store, base::Ref<protocol::MatchStart> match, base::Ref<sim::Preview> preview,
                                            base::Fn<double(sim::Command cmd)> send, base::Fn<void(std::string text)> notice) {
  const auto seat = match->roster.get(match->seat);
  const auto preset = chosenFor(loadLocalLibrary(store), seat ? base::Null<std::string>(base::str(seat->figure)) : base::none);
  if (!preset || preset->steps.length() == 0) return base::none;
  notice(base::cat("Build order ", preset->name, ": auto-buy is on (pause it in the shop)"));
  // What of the order does not fit is said before anything is bought; it is passed over, never replaced.
  const auto note = problemNote(checkOrder(stepFinderOf(preview), preset->steps), "Fix it in the build-order editor after the match");
  if (!note.empty()) notice(base::cat("Build order ", preset->name, ": ", note));
  return base::create<AutoBuy>(
      stepFinderOf(preview), base::make<AutoBuyPreset>({.name = preset->name, .steps = preset->steps}),
      base::create<StartAutoBuyHost>(send, notice, [=](base::Ref<sim::BuildRequest> wanted, base::Ref<sim::BuildRequest> actual) {
        return matchesPurchase(wanted, actual, preview);
      }));
}

BuildOrders::BuildOrders(base::Ref<Store> store, base::Null<std::string> figure) : store(store) {
  this->library = loadLocalLibrary(store);
  this->figure = figure;
  this->model = render();
}

/** menuPanel.ts setFigure: the Operative picked in the menu or the room. */
void BuildOrders::setFigure(base::Null<std::string> figure) {
  if (figure == this->figure) return;
  this->figure = figure;
  model = render();
}

void BuildOrders::adoptUnchosen() {
  if (store->get(ADOPTED_KEY) == "1" || !figure.has()) return;
  store->set(ADOPTED_KEY, "1");
  if (library->chosen.size() > 0) return;
  const auto first = presetsFor(library, figure);
  if (first.length() == 0) return;
  save(choosePreset(library, *figure, first[0]->id));
}

/** matchAutoBuy.ts startAutoBuy. */
base::Null<base::Ref<AutoBuy>> BuildOrders::startAutoBuy(base::Ref<protocol::MatchStart> match, base::Ref<sim::Preview> preview,
                                                         base::Fn<double(sim::Command cmd)> send, base::Fn<void(std::string text)> notice) {
  return client::startAutoBuy(store, match, preview, send, notice);
}

/** referencePreview.ts referencePreview, made when it is first needed (menuPanel.ts loads it with a dynamic import). */
base::Ref<sim::Preview> BuildOrders::shopPreview() {
  if (!preview) preview = referencePreview();
  return *preview;
}

/** editorView.ts `visuals` field. */
base::Ref<Visuals> BuildOrders::shopVisuals() {
  if (!visuals) visuals = base::create<Visuals>(base::create<ProgramBook>(REFERENCE_BALANCE()), shopPreview());
  return *visuals;
}

/** menuPanel.ts loadCheck: the catalogue is loaded once there is an order to check. */
void BuildOrders::loadCheck() {
  if (check.has() || library->presets.length() == 0) return;
  const auto preview = shopPreview();
  check = [=](base::Array<std::string> steps) {
    return checkOrder(stepFinderOf(preview), steps);
  };
}

/** menuPanel.ts render: the tile's model, asked again whenever the library, the figure or the status changed. */
base::Ref<PresetMenuModel> BuildOrders::render() {
  loadCheck();
  return presetMenuModel(library, figure, figureLabel, state, check);
}

/** menuPanel.ts say. */
void BuildOrders::say(std::string message) {
  this->message = message;
  model = render();
}

/** storage.ts PresetStore.save (the account's copy is not this file's: no request goes out). */
void BuildOrders::save(base::Ref<protocol::PresetLibrary> library) {
  this->library = library;
  saveLocal(store, library);
  model = render();
}

/** menuPanel.ts adopt. */
base::Ref<protocol::BuildPreset> BuildOrders::adopt(base::Ref<SharedOrder> order, double now) {
  return adoptPreset(library, base::make<AdoptPresetOrder>({.name = order->name, .figure = order->figure, .steps = order->steps}), base::floor(now));
}

/** menuPanel.ts importText: a text from a file or the clipboard, checked against the shop and saved as a new build order. */
void BuildOrders::importText(std::string text, double now) {
  if (!canAdd(library)) {
    say("The library is full. Delete a build order before importing another.");
    return;
  }
  const auto read = importShared(stepFinderOf(shopPreview()), text);
  if (const auto failed = read.tryAs<ReadResultFalse>()) {
    say(failed->message);
    return;
  }
  const auto success = read.as<ReadResultTrue>();
  const auto preset = adopt(success->order, now);
  save(savePreset(library, preset));
  say(base::Array<std::string>{
      base::cat("Imported \"", preset->name, "\" (", preset->steps.length(), " entries) as a new build order. Edit it to rename or change it.")}
          .concat(success->notes)
          .join(" "));
}

/** menuPanel.ts edit and editorView.ts PresetEditor's constructor. */
void BuildOrders::edit(base::Ref<protocol::BuildPreset> preset) {
  if (editor) return;
  const auto order = replayOrder(stepFinderOf(shopPreview()), preset->steps);
  const auto e = base::make<OpenEditor>({.id = preset->id,
                                         .name = preset->name,
                                         .figure = preset->figure.orElse(""),
                                         .order = order,
                                         .slots = base::Array<base::Null<std::string>>::filled(PROGRAM_SLOTS, base::none),
                                         .status = "",
                                         .ui = createSheetUiState(),
                                         .vm = base::none,
                                         .pendingExpandEffect = base::none});
  editor = e;
  sayProblems(e);
  syncSlots(e, base::none, base::none);
  draw(e);
}

/** menuPanel.ts edit, the `done` callback: the editor closes; a saved order goes into the library. */
void BuildOrders::done(base::Null<base::Ref<protocol::BuildPreset>> saved) {
  editor = base::none;
  if (!saved) return;
  const bool fresh = !library->presets.some([&](base::Ref<protocol::BuildPreset> p) { return p->id == saved->id; });
  auto library = savePreset(this->library, *saved);
  // A new build order is put to use at once for the Operative at hand, unless another one is in use there.
  if (fresh && !figure.orElse("").empty() && library->chosen.get(*figure).orElse("").empty() && (!saved->figure.has() || saved->figure == figure)) {
    library = choosePreset(library, *figure, saved->id);
  }
  save(library);
}

/** editorView.ts say. */
void BuildOrders::sayEditor(base::Ref<OpenEditor> e, std::string text) {
  e->status = text;
}

/** editorView.ts `current`: the order open in the editor as it would be written out. */
base::Ref<SharedOrder> BuildOrders::current(base::Ref<OpenEditor> e) {
  const auto name = base::trim(e->name);
  return base::make<SharedOrder>({.name = name.empty() ? "Build order" : name,
                                  .figure = e->figure.empty() ? base::none : base::Null<std::string>(e->figure),
                                  .steps = e->order->steps});
}

/** editorView.ts load: a dropped file's build order is taken into the editor as a new copy. */
void BuildOrders::load(base::Ref<OpenEditor> e, std::string text, double now) {
  const auto read = importShared(stepFinderOf(shopPreview()), text);
  if (const auto failed = read.tryAs<ReadResultFalse>()) {
    sayEditor(e, failed->message);
    return;
  }
  const auto success = read.as<ReadResultTrue>();
  const auto copy = adopt(success->order, now);
  e->id = copy->id;
  e->name = copy->name;
  e->figure = copy->figure.orElse("");
  e->order = replayOrder(stepFinderOf(shopPreview()), copy->steps);
  e->slots.fill(base::none);
  syncSlots(e, base::none, base::none);
  draw(e);
  sayEditor(e, base::Array<std::string>{base::cat("Imported \"", copy->name, "\" as a new build order (", copy->steps.length(),
                                                  " entries). Save to keep it.")}
                   .concat(success->notes)
                   .join(" "));
}

/** editorView.ts buy: a click on a row of the sheet becomes an entry, or takes one back. */
void BuildOrders::buy(base::Ref<OpenEditor> e, base::Ref<PricedOffer> offer, std::string rowKey, base::Opt<double> index,
                      base::Opt<base::Ref<sim::ProgramDef>> spell) {
  const auto preview = shopPreview();
  const auto undone = takeBack(stepFinderOf(preview), e->order, offer->id, offer->build,
                               [&](base::Ref<sim::BuildRequest> a, base::Ref<sim::BuildRequest> b) { return matchesPurchase(a, b, preview); });
  if (undone) {
    replace(e, *undone);
    return;
  }
  if (e->order->steps.length() >= protocol::PRESET_LIMITS()->steps) {
    sayEditor(e, base::cat("A build order holds at most ", protocol::PRESET_LIMITS()->steps, " entries."));
    return;
  }
  const auto next = appendEntry(stepFinderOf(preview), e->order, stepIdOf(base::make<StepIdOfOffer>({.id = offer->id, .kind = offer->kind})));
  if (!next) {
    sayEditor(e, "The shop does not offer that step for this build.");
    return;
  }
  const auto added = next->entries.at(-1);
  sayEditor(e,
            added && added->furtherCopy
                ? base::cat(added->label,
                            ": this order holds that Program already, so this entry buys one more of it. Remove it with × if you meant an upgrade.")
                : "");
  e->order = *next;
  syncSlots(e, index, spell ? base::Opt<std::string>(spell->id) : base::none);
  if (index.has() && spell)
    onProgramInstalled(e, index, false);
  else if (base::startsWith(rowKey, "padd:"))
    onProgramInstalled(e, base::none, true);
  else if (base::startsWith(rowKey, "badd:"))
    onEffectAdded(e, base::split(rowKey, ":")[1]);
  else if (base::startsWith(rowKey, "radd:"))
    e->ui->openRechargeAdd.del(base::split(rowKey, ":")[1]);  // sheetView.ts onRechargeAdded
  else if (base::startsWith(rowKey, "selopt:"))
    onSelectorApplied(e, base::split(rowKey, ":")[1]);
  draw(e);
}

/** sheetView.ts onProgramInstalled: the drawer the purchase came from closes. */
void BuildOrders::onProgramInstalled(base::Ref<OpenEditor> e, base::Opt<double> slotIndex, bool isPassive) {
  if (slotIndex.has() && e->ui->openStarterSlot == *slotIndex) {
    e->ui->openStarterSlot = base::none;
    e->ui->familyFilter.del("starters");
  }
  if (isPassive) {
    e->ui->addPassiveOpen = false;
    e->ui->familyFilter.del("passives");
  }
}

/** sheetView.ts onEffectAdded: the add list closes, and the next draw opens the effect that is new. */
void BuildOrders::onEffectAdded(base::Ref<OpenEditor> e, std::string programId) {
  const auto prev = findEquipped(e, programId);
  e->pendingExpandEffect = base::make<OpenEditorPendingExpandEffect>(
      {.programId = programId,
       .known = base::Set<std::string>::from(prev ? prev->effects.map([&](base::Ref<EffectRowView> x) { return x->effectKey; })
                                                  : base::Array<std::string>{})});
  e->ui->openAddEffects.del(programId);
  e->ui->familyFilter.del(base::cat("add:", programId));
}

/** sheetView.ts onSelectorApplied: the Program's open trays close. */
void BuildOrders::onSelectorApplied(base::Ref<OpenEditor> e, std::string programId) {
  for (const auto& k : e->ui->openSelectors.values().toArray()) {
    if (base::startsWith(k, base::cat("sel:", programId, ":"))) e->ui->openSelectors.del(k);
  }
}

/** sheetView.ts findEquipped. */
base::Null<base::Ref<EquippedProgramView>> BuildOrders::findEquipped(base::Ref<OpenEditor> e, std::string programId) {
  if (!e->vm) return base::none;
  for (const auto& s : e->vm->programSlots) {
    if (const auto equipped = s.tryAs<EquippedProgramView>(); equipped && equipped->programId == programId) return equipped;
  }
  for (const auto& p : e->vm->passives)
    if (p->programId == programId) return p;
  return base::none;
}

/** editorView.ts replace: the order after entries were taken out. */
void BuildOrders::replace(base::Ref<OpenEditor> e, base::Ref<Order> next) {
  const double gone = e->order->steps.length() - next->steps.length();
  e->order = next;
  sayEditor(e, gone > 1 ? base::cat(gone, " entries removed (the later ones depended on the first).") : "");
  syncSlots(e, base::none, base::none);
  draw(e);
}

/** editorView.ts sayProblems: what of the loaded order does not fit, said once when it is opened. */
void BuildOrders::sayProblems(base::Ref<OpenEditor> e) {
  const auto problems = e->order->entries.flatMap([&](base::Ref<OrderEntry> x, double index) {
    return !x->problem.orElse("").empty() ? base::Array<base::Ref<OrderProblem>>{base::make<OrderProblem>(
                                                {.index = index, .id = x->id, .reason = *x->problem, .repeat = x->waiting})}
                                          : base::Array<base::Ref<OrderProblem>>{};
  });
  if (problems.length() > 0) sayEditor(e, problemNote(problems, "They are marked in the list"));
}

/** editorView.ts confirm: a repeat purchase from an older build order, kept by the player as a second copy. */
void BuildOrders::confirm(base::Ref<OpenEditor> e, double index) {
  replace(e, replayOrder(stepFinderOf(shopPreview()), confirmRepeat(e->order->steps, index)));
  sayEditor(e, base::cat("Entry ", index + 1, " now buys a second copy of the Program."));
}

/** editorView.ts syncSlots: active Programs take the key the player bought them on, else the first free one. */
void BuildOrders::syncSlots(base::Ref<OpenEditor> e, base::Opt<double> index, base::Opt<std::string> id) {
  const auto visuals = shopVisuals();
  const auto active = e->order->build->programs.orElse({})
                          .filter([&](base::Ref<sim::ProgramDef> def) {
                            const auto visual = visuals->of(def);
                            return !visual || visual->info->kind != sim::ProgramKind::passive;
                          })
                          .map([&](base::Ref<sim::ProgramDef> def) { return def->id; });
  const auto next = assignSlots(e->slots, active);
  if (index.has() && id.has() && next.get(*index).has() && !next[*index].has()) {
    const double at = next.indexOf(*id);
    if (at >= 0) next.set(at, base::none);
    next.set(*index, *id);
  }
  e->slots.splice(0, e->slots.length(), next);
}

/** editorView.ts draw with sheetView.ts draw: the sheet's rows for the order's build, with endless Credits. */
void BuildOrders::draw(base::Ref<OpenEditor> e) {
  const auto plan = characterPlan(REFERENCE_BALANCE(), e->order->build, shopPreview(), e->slots);
  const auto model = characterModel(plan, base::make<characterModel_detail::Wallet>({.canShop = true, .credits = ENDLESS_CREDITS}), false);
  const auto key = [&](double i) {
    return keyLabel(base::cat("program", i + 1));
  };
  auto vm = buildSheetViewModel(model, key, keyLabel("uplink"), e->ui, base::none, base::none);
  if (e->pendingExpandEffect) {
    const auto programId = e->pendingExpandEffect->programId;
    const auto known = e->pendingExpandEffect->known;
    e->pendingExpandEffect = base::none;
    const auto eq =
        vm->programSlots.concat(vm->passives.map([&](base::Ref<EquippedProgramView> p) { return ProgramSlotView(p); })).find([&](ProgramSlotView s) {
          const auto equipped = s.tryAs<EquippedProgramView>();
          return equipped && equipped->programId == programId;
        });
    if (eq.has() && (*eq).is<EquippedProgramView>()) {
      bool added = false;
      for (const auto& x : (*eq).as<EquippedProgramView>()->effects) {
        if (!known.has(x->effectKey)) {
          e->ui->expandedEffects.add(x->effectKey);
          added = true;
        }
      }
      if (added) vm = buildSheetViewModel(model, key, keyLabel("uplink"), e->ui, base::none, base::none);
    }
  }
  e->vm = vm;
}

/** An intent of the "Build orders" block (view/intents.h), and the sheet's own while the editor is open. Returns whether it was one. */
bool BuildOrders::intent(PlayerIntent i, double now) {
  const auto e = editor;
  const auto type = intentType(i);
  // ---- menuPanel.ts render: the tile's controls.
  if (type == "OrderChoose") {
    // The select's change handler; the intent names the figure the chooser was drawn for.
    const auto figure = i.get("figure").orElse({}).isString() && i["figure"] != "" ? base::Null<std::string>(i["figure"].asString()) : this->figure;
    if (!figure.has()) return true;
    const auto id = (i.get("id").orElse({}).isNullish() ? std::string{} : base::str(i["id"]));
    save(choosePreset(library, *figure, id.empty() ? base::none : base::Null<std::string>(id)));
    return true;
  }
  if (type == "OrderNew") {
    // The button is disabled while the library is full.
    if (!model->canAdd) return true;
    edit(draftPreset(library, base::none, base::floor(now)));
    return true;
  }
  if (type == "OrderEdit") {
    const auto preset = library->presets.find([&](base::Ref<protocol::BuildPreset> p) { return p->id == base::str(i.get("id").orElse({})); });
    if (preset) edit(*preset);
    return true;
  }
  if (type == "OrderDuplicate") {
    if (!model->canAdd) return true;
    save(duplicatePreset(library, base::str(i.get("id").orElse({})), base::floor(now)));
    return true;
  }
  if (type == "OrderDelete") {
    save(deletePreset(library, base::str(i.get("id").orElse({}))));
    return true;
  }
  if (type == "OrderImport") {
    // menuPanel.ts importText on the tile; editorView.ts load while the editor is open (its drop stops there).
    const auto text = (i.get("text").orElse({}).isNullish() ? std::string{} : base::str(i["text"]));
    if (e)
      load(*e, text, now);
    else
      importText(text, now);
    return true;
  }
  if (type == "OrderExport") {
    // menuPanel.ts exportFile and copy; editorView.ts "Export file" and "Copy as text". The status line is
    // worded when the drawing side reports what became of it (OrderShareResult).
    const auto id = (i.get("id").orElse({}).isNullish() ? std::string{} : base::str(i["id"]));
    const auto toFile = i.get("toFile").orElse({}) != false;
    base::Null<base::Ref<SharedOrder>> order = base::none;
    if (id == "")
      order = e ? base::Null<base::Ref<SharedOrder>>(current(*e)) : base::none;
    else {
      const auto preset = library->presets.find([&](base::Ref<protocol::BuildPreset> p) { return p->id == id; });
      if (preset) order = base::make<SharedOrder>({.name = preset->name, .figure = preset->figure, .steps = preset->steps});
    }
    if (!order) return true;
    outgoing = base::make<BuildOrdersOutgoing>(
        {.serial = outgoing->serial + 1,
         .toFile = toFile,
         .fileName = sharedFileName(order->name),
         .text = writeShared(base::make<WriteSharedPreset>({.name = order->name, .figure = order->figure, .steps = order->steps}))});
    outgoingName = order->name;
    outgoingFromEditor = id == "";
    return true;
  }
  if (type == "OrderShareResult") {
    // The texts menuPanel.ts, editorView.ts and shareView.ts say after the browser's call came back.
    const auto outcome = (i.get("outcome").orElse({}).isNullish() ? std::string{} : base::str(i["outcome"]));
    const auto name = i.get("name").orElse({}).isString() && i["name"] != "" ? i["name"].asString() : outgoingName;
    const auto inEditor = e != base::none && outgoingFromEditor;
    if (outcome == "Exported") {
      if (inEditor)
        sayEditor(*e, "Exported. Drop such a file onto this editor or the Build orders tile to import it.");
      else
        say(base::cat("Exported \"", name, "\" as ", sharedFileName(name), "."));
    } else if (outcome == "Copied") {
      if (inEditor)
        sayEditor(*e, "Copied to the clipboard.");
      else
        say(base::cat("Copied \"", name, "\" to the clipboard."));
    } else if (outcome == "ClipboardRefused") {
      if (inEditor)
        sayEditor(*e, "The browser refused the clipboard. Use Export file instead.");
      else
        say("The browser refused the clipboard. Use Export instead.");
    } else if (outcome == "PasteRefused") {
      say("The browser did not hand out the clipboard. Click into this tile and press Ctrl+V instead.");
    } else if (outcome == "TooLarge") {
      if (e)
        sayEditor(*e, TOO_LARGE);
      else
        say(TOO_LARGE);
    } else if (outcome == "NothingDropped") {
      const auto text = "Nothing that could be read was dropped. Drop a build-order file.";
      if (e)
        sayEditor(*e, text);
      else
        say(text);
    }
    return true;
  }
  // ---- editorView.ts: the editor's own controls.
  if (type == "OrderName") {
    // The input's maxLength.
    if (e)
      e->name = base::slice((i.get("text").orElse({}).isNullish() ? std::string{} : base::str(i["text"])), 0, protocol::PRESET_LIMITS()->nameLength);
    return true;
  }
  if (type == "OrderFigure") {
    const auto figure = (i.get("figure").orElse({}).isNullish() ? std::string{} : base::str(i["figure"]));
    if (e && (figure == "" || protocol::FIGURES().some([&](protocol::FigureId id) { return base::str(id) == figure; }))) e->figure = figure;
    return true;
  }
  if (type == "OrderRemoveEntry") {
    if (e)
      replace(*e, removeEntry(stepFinderOf(shopPreview()), e->order,
                              (i.get("index").orElse({}).isNull()   ? 0
                               : i.get("index").orElse({}).isBool() ? (i["index"].asBool() ? 1 : 0)
                                                                    : base::toNumber(base::str(i.get("index").orElse({}))))));
    return true;
  }
  if (type == "OrderKeepCopy") {
    if (e)
      confirm(*e, (i.get("index").orElse({}).isNull()   ? 0
                   : i.get("index").orElse({}).isBool() ? (i["index"].asBool() ? 1 : 0)
                                                        : base::toNumber(base::str(i.get("index").orElse({})))));
    return true;
  }
  if (type == "OrderUndo") {
    if (e) replace(*e, removeEntry(stepFinderOf(shopPreview()), e->order, e->order->steps.length() - 1));
    return true;
  }
  if (type == "OrderSave") {
    if (e)
      done(base::make<protocol::BuildPreset>(
          {.id = e->id, .name = e->name, .figure = e->figure.empty() ? base::none : base::Null<std::string>(e->figure), .steps = e->order->steps}));
    return true;
  }
  if (type == "OrderClose") {
    if (e) done(base::none);
    return true;
  }
  // ---- sheetView.ts inside the editor: the sheet's rows are the match shop's.
  if (type == "ShopSearch") {
    if (!e) return false;
    e->ui->query = (i.get("text").orElse({}).isNullish() ? std::string{} : base::str(i["text"]));
    draw(*e);
    return true;
  }
  if (type == "ShopRowToggle") {
    if (!e) return false;
    if (e->vm && toggleSheetRow(e->ui, *e->vm, base::str(i.get("row").orElse({})), base::none)) draw(*e);
    return true;
  }
  if (type == "ShopStep") {
    // sheetView.ts act / startHold fire: the step under the key, unless it is locked.
    if (!e) return false;
    const auto rowKey = base::str(i.get("row").orElse({}));
    const auto h =
        e->vm ? findSheetStep(*e->vm, rowKey, i.get("up").orElse({}) == false ? FindSheetStepDir::down : FindSheetStepDir::up) : base::none;
    if (h && h->offer->lock.orElse("").empty()) buy(*e, h->offer, rowKey, h->slotIndex, h->spell);
    return true;
  }
  if (type == "ShopRowChoice") {
    // A button or chip inside a row: the callback of sheetView.ts behind it, the sheet's `buy` being editorView.ts's
    // (a sale or removal takes the order's entry back); `Editor ›` only says where the advanced editor is.
    if (!e) return false;
    const auto id = i.get("id").orElse({});
    const auto choice =
        e->vm ? findSheetChoice(*e->vm, base::str(i.get("row").orElse({})), base::str(id.isNullish() ? base::Json("") : id)) : base::none;
    if (!choice) return true;
    if (applySheetChoice(e->ui, *choice))
      draw(*e);
    else if (choice->kind == SheetChoiceKind::editor)
      sayEditor(*e, "Build orders are made of shop steps; the advanced editor stays in the match shop.");
    else if (choice->kind == SheetChoiceKind::buy && choice->offer && (*choice->offer)->lock.orElse("").empty())
      buy(*e, *choice->offer, choice->key, base::none, base::none);
    return true;
  }
  if (type == "ShopRowQuery") {
    if (!e) return false;
    const auto text = i.get("text").orElse({});
    if (querySheetRow(e->ui, base::str(i.get("row").orElse({})), base::str(text.isNullish() ? base::Json("") : text))) draw(*e);
    return true;
  }
  return false;
}

/** The parts `orders` and `orderEditor` (view/shop.h BuildOrders, OrderEditor), and the sheet while the editor is open. */
base::Ref<BuildOrdersFrameResult> BuildOrders::frame(double /*now*/) {
  const auto model = this->model;
  // menuPanel.ts render.
  const Json orders{
      {"figure", figure.orElse("")},
      {"outgoing", base::toJson(base::make<BuildOrdersOutgoing>(*outgoing))},
      {"note", model->note},
      {"intro",
       "A build order is a shopping list in order. In a match the game buys its next entries by itself whenever you stand in your base (or are "
       "offline) and can pay for them; you can pause that in the shop and buy by hand at any time."},
      {"chooserLabel", model->choice ? model->choice->label : ""},
      {"chooser", model->choice ? model->choice->options.map([&](base::Ref<PresetMenuModelChoiceOptions> o) -> base::Json {
         return Json{{"id", o->value}, {"label", o->label}, {"selected", o->value == model->choice->selected}};
       })
                                : base::JsonArray{}},
      {"rows", model->rows.map([&](base::Ref<PresetRow> row) -> base::Json {
         return Json{{"id", row->id},
                     {"name", row->name},
                     {"meta", base::cat(row->scope, " · ", row->entries, row->active ? " · in use" : "")},
                     {"warning", row->warning},
                     {"inForce", row->active}};
       })},
      {"canAdd", model->canAdd},
      {"shareNote",
       "Build orders can be passed on: export one as a file or copy it as text; import by file, by dropping a file here, or by pasting."},
      {"status", message},
      {"storage", model->storage}};
  const auto e = editor;
  if (!e) return base::make<BuildOrdersFrameResult>({.orders = orders, .orderEditor = Json{{"open", false}}, .shop = base::none});
  // editorView.ts constructor and draw; orderList.ts drawOrderList. Whether the list follows its end when an
  // entry is added (the browser reads the list's scroll position) is the drawing side's.
  const auto last = e->order->entries.at(-1);
  const double sum = last ? last->total : 0;
  const Json orderEditor{
      {"open", true},
      {"name", e->name},
      {"figures", base::JsonArray{Json{{"id", ""}, {"label", "Any Operative"}, {"selected", e->figure == ""}}}.concat(
                      protocol::FIGURES().map([&](protocol::FigureId id) -> base::Json {
                        return Json{{"id", base::str(id)}, {"label", figureLabel(base::str(id))}, {"selected", e->figure == base::str(id)}};
                      }))},
      {"entries", e->order->entries.map([&](base::Ref<OrderEntry> entry) -> base::Json {
         return Json{{"id", entry->id},
                     {"label", entry->label},
                     {"detail", entry->detail},
                     {"cost", !entry->problem.orElse("").empty() ? "—"
                              : entry->cost >= 0                 ? base::cat(entry->cost, " CR")
                                                                 : base::cat(-entry->cost, " CR back")},
                     {"total", base::str(entry->total)},
                     {"problem", !entry->problem.orElse("").empty() ? base::cat("Not bought: ", *entry->problem, ".") : ""},
                     {"furtherCopy", entry->furtherCopy},
                     {"waiting", entry->waiting}};
       })},
      {"emptyText", "Nothing bought yet. Buy on the right, as in the match shop: the order of your clicks is the order of the purchases."},
      {"footer", base::cat(e->order->entries.length(), " entries · ", sum, " CR")},
      {"message", e->status},
      {"hints", "Buy in the order the match should buy · − takes the last such step back · reference prices"}};
  const Json shop{{"open", true},
                  {"canShop", true},
                  {"access", "Endless Credits"},
                  {"credits", ENDLESS_CREDITS},
                  {"query", e->ui->query},
                  {"sheet", e->vm ? plain(base::toJson(*e->vm)) : base::Json(nullptr)},
                  {"art", e->vm ? base::Json(sheetArt(*e->vm, shopVisuals())) : base::Json(Json{})}};
  return base::make<BuildOrdersFrameResult>({.orders = orders, .orderEditor = orderEditor, .shop = shop});
}

}  // namespace cl::client
