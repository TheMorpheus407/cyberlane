// The advanced Program editor, without a page: the reference of native/client/shop/editor.
//
// What packages/client/src/shop/advancedEditor.ts (the list of the build's Programs, the install and remove
// buttons) and shop/editor.ts (the form over a Program's tree of blocks, generated from the block specifications)
// do, with the drawing taken out. The form's cards are plain data, flattened in display order; every label,
// range, step, reason and message comes out of the editor's pure modules (editorModel.ts and what it gathers).
// What the browser did with timers and with the page is turned inside out:
//   - `performance.now()` (undo merging) is the `now` an intent arrives with;
//   - the one onChange per animation frame is one check per `frame()`;
//   - the 7 s of a notice and the 350 ms after which a card is laid out again are times compared with `now`;
//   - focus, scrolling and flashes, which the browser did on the page, are the fields `focusPath`, `focusField`,
//     `flashPath`, `flashNew`, `flashAt` of the draft; the open add menu and the open scaling box are the
//     drawing side's own.
// Times in the parts are milliseconds of the caller's clock, as in the other parts of the reference frame.
#include "client/frame/editor.h"

#include "client/game/hud/formatModel.h"
#include "client/programs/focus.h"
#include "client/shop/characterModel.h"
#include "client/shop/editorAmounts.h"
#include "client/shop/editorContext.h"
#include "client/shop/editorDefaults.h"
#include "client/shop/editorEdits.h"
#include "client/shop/editorErrors.h"
#include "client/shop/editorHistory.h"
#include "client/shop/editorLabels.h"
#include "client/shop/editorNodes.h"
#include "client/shop/editorNumbers.h"
#include "client/shop/editorPaths.h"
#include "client/shop/editorPrimitives.h"
#include "client/shop/programIds.h"
#include "client/shop/purchase.h"
#include "client/shop/sellLock.h"
#include "sim/pricing/stats.h"

namespace cl::client {

static base::Ref<NumberDomain> PROC_DOMAIN();
static base::Record<std::string> SCALE();
static std::string credits(double v);
static std::string plural(double n, std::string one);

/** editor.ts NAME_MAX (the bare name is a macro of limits.h). */
constexpr double EDITOR_NAME_MAX = 24;
/** editor.ts PROC_HINT. */
const std::string PROC_HINT =
    "How strongly this Program's hits trigger your on-hit Daemons: 1 counts like a basic attack, 0.5 every second hit, 0 never.";
/** editor.ts showNotice: a notice hides by itself after this long. */
constexpr double NOTICE_MS = 7000;
/** editor.ts changed: a card whose settings went in or out of effect is laid out again this long after the edit. */
constexpr double INERT_MS = 350;
/** The proc coefficient's number control (editor.ts buildHeader). */
static base::Ref<NumberDomain> PROC_DOMAIN() {
  static thread_local const auto value = base::make<NumberDomain>({.min = 0, .max = 1, .step = 0.05});
  return value;
}
/** The seam's names for editorNumbers.ts Scale. */
static base::Record<std::string> SCALE() {
  static thread_local const base::Record<std::string> value = {{"lin", "Linear"}, {"log", "Log"}, {"sqrt", "Sqrt"}};
  return value;
}

/** editor.ts credits. */
static std::string credits(double v) {
  const double r = base::round(v);
  const base::Record<base::Ref<NumberFormat>> formats = {{"en-US", numberFormat()}};
  return base::cat(r < 0 ? "-" : "+", formats["en-US"]->format(base::abs(r)), " CR");
}

/** editor.ts plural. */
static std::string plural(double n, std::string one) {
  return n == 1 ? base::cat("1 ", one) : base::cat(n, " ", one, "s");
}

ProgramEditor::ProgramEditor(base::Ref<sim::Preview> preview, base::Array<std::string> reserved,
                             base::Fn<void(base::Ref<sim::BuildRequest> build, std::string name, double price, std::string rowKey)> buy)
    : preview(preview), reserved(reserved), buy(buy) {}

/** What the shop shows (view/shop.h ShopView): the sheet, the editor's list, or a Program in the editor. */
ProgramEditorShown ProgramEditor::shown() {
  if (!open) return ProgramEditorShown::Sheet;
  return editing ? ProgramEditorShown::EditorProgram : ProgramEditorShown::EditorList;
}

/** advancedEditor.ts update, called by the shop while the editor is shown (shop.ts update). */
void ProgramEditor::update(base::Ref<sim::PlayerView> view, bool busy, base::Fn<double(base::Ref<sim::BuildRequest> b, double estimate)> serverPrice,
                           base::Record<double> locks, base::Null<base::Ref<RowError>> error) {
  if (!open) return;
  this->locks = locks;
  this->view = view;
  if (revision != view->self->revision) {
    revision = view->self->revision;
    list();
  }
  if (editing) setReadOnly(busy);
  // The buttons' texts are worded from these when the frame is made.
  this->busy = busy;
  quote = serverPrice;
  rowError = error;
}

/** shop.ts openInEditor with advancedEditor.ts openProgram: straight into editing one equipped Program from the sheet. */
void ProgramEditor::openProgram(base::Ref<sim::ProgramDef> def) {
  open = true;
  edit(def);
}

/** programs/visuals.ts ProgramVisuals.of, the icon's part: set, tile and tint of a Program's icon. */
base::Null<editor_detail::Json> ProgramEditor::iconOf(base::Ref<sim::ProgramDef> def) {
  const auto key = base::stringify(def);
  const auto hit = icons.get(key);
  if (hit.has()) return *hit;
  const auto prog = preview->validate(base::toJson(def))->program;
  base::Null<editor_detail::Json> out = base::none;
  if (prog) {
    const auto r = preview->explain(editor_detail::Json{{"augments", editor_detail::Json{}}, {"programs", base::JsonArray{base::toJson(def)}}});
    const auto alone = r.is<sim::PriceBreakdown>() ? r.as<sim::PriceBreakdown>()->programs.get(0) : base::none;
    const auto icon = programIcon(*prog, alone);
    out = editor_detail::Json{
        {"set", base::str(icon->set)}, {"tile", icon->tile}, {"tint", icon->damageType.has() ? base::str(*icon->damageType) : ""}};
  }
  if (icons.size() > 300) icons.clear();
  icons.set(key, out);
  return out;
}

/** advancedEditor.ts list's `fresh`. */
std::string ProgramEditor::fresh(std::string base_) {
  return freeId(base_, listed.map([&](base::Ref<sim::ProgramDef> p) { return p->id; }), reserved);
}

/** advancedEditor.ts list: back to the build's Programs, each with what removing it would cost. */
void ProgramEditor::list() {
  editing = false;
  sketch = base::none;
  target = base::none;
  removals = {};
  cards = base::none;
  pendingChange = false;
  inertTimer = base::none;
  listed = view ? view->self->build->programs : base::Array<base::Ref<sim::ProgramDef>>{};
  const auto owned = view ? view->self->build : nullptr;
  for (const auto& def : listed) {
    if (!owned) continue;
    const auto build = base::make<sim::BuildRequest>(
        {.augments = owned->augments, .programs = owned->programs.filter([&](base::Ref<sim::ProgramDef> p) { return p->id != def->id; })});
    const double estimate = base::max(0, preview->price(base::toJson(build)) - preview->price(base::toJson(owned)));
    removals.push(base::make<editor_detail::Removal>(
        {.id = def->id, .name = def->name.orElse(def->id), .icon = iconOf(def), .build = build, .estimate = estimate}));
  }
}

/** advancedEditor.ts edit with editor.ts load: starts editing a deep copy of `def`; undo starts over. */
void ProgramEditor::edit(base::Ref<sim::ProgramDef> def) {
  removals = {};
  sketch = clone(def);
  openId = def->id;
  editing = true;
  readOnly = false;
  pendingChange = false;
  inertTimer = base::none;
  notice = "";
  flashPath = "";
  this->def = isObject(base::toJson(def)) ? clone(def) : base::make<sim::ProgramDef>({.id = "program", .root = nullptr});
  history = base::create<EditHistory>(this->def);
  render(false, base::none, 0);
  check();
}

/** advancedEditor.ts check: the build with the sketch in it, its price, its errors and the price of every part. */
void ProgramEditor::check() {
  if (!view || !sketch || !editing) return;
  const auto build = view->self->build;
  const auto def = *sketch;
  const bool found = build->programs.some([&](base::Ref<sim::ProgramDef> p) { return p->id == def->id; });
  target =
      base::make<sim::BuildRequest>({.augments = build->augments,
                                     .programs = found ? build->programs.map([&](base::Ref<sim::ProgramDef> p) { return p->id == def->id ? def : p; })
                                                       : build->programs.concat({def})});
  unchanged = base::stringify(build->programs) == base::stringify(target->programs);
  const auto check = preview->explain(base::toJson(*target));
  estimate = check.is<sim::BuildProblem>() ? -1 : base::max(0, check.as<sim::PriceBreakdown>()->total - preview->price(base::toJson(build)));
  restricted = estimate >= 0
                   ? restrictedEdits(base::make<sim::BuildRequest>({.augments = build->augments, .programs = build->programs}), *target, preview)
                   : base::Array<std::string>{};
  // editor.ts showErrors and showCosts.
  errors = check.is<sim::BuildProblem>() ? check.as<sim::BuildProblem>()->errors.filter([&](std::string e) { return base::Json(e).isString(); })
                                         : base::Array<std::string>{};
  const base::Map<std::string, double> costs;
  if (const auto breakdown = check.tryAs<sim::PriceBreakdown>()) {
    const auto p = breakdown->programs.find([&](base::Ref<sim::ProgramPrice> p) { return p->id == def->id; });
    for (const auto& l : p ? p->lines : base::Array<base::Ref<sim::PriceLine>>{}) costs.set(l->path, costs.get(l->path).orElse(0) + l->credits);
  }
  this->costs = costs;
  cards = base::none;
}

// ---- editor.ts: change notification, undo, notices

/** editor.ts changed, the animation frame: the host hears of the edits once per frame (advancedEditor.ts onChange). */
void ProgramEditor::flush() {
  if (!pendingChange) return;
  pendingChange = false;
  sketch = base::make<sim::ProgramDef>(*clone(def));
  sketch->id = openId;
  check();
}

/** editor.ts setReadOnly: while a purchase is pending nothing can be edited. */
void ProgramEditor::setReadOnly(bool on) {
  if (readOnly == on) return;
  readOnly = on;
  render(true, base::none, 0);
}

/** editor.ts render: the cards are made again; errors and costs stay only if the structure is unchanged. */
void ProgramEditor::render(bool keepMarks, base::Null<std::string> focusKey, double now) {
  inertShown.clear();
  cards = base::none;
  if (!keepMarks) {
    errors = {};
    costs = {};
  }
  // The browser gives the focus to the control under `focusKey`; here it is named for the drawing side.
  const double bar = focusKey == base::none ? -1 : base::lastIndexOf(*focusKey, "|");
  focusPath = focusKey == base::none || bar < 0 ? "" : base::slice(*focusKey, 0, bar);
  focusField = focusKey == base::none || bar < 0 ? "" : base::slice(*focusKey, bar + 1);
  focusAt = now;
}

/** editor.ts changed: after every edit; `key` names the field, `record` is false for undo and redo themselves. */
void ProgramEditor::changed(base::Null<std::string> key, bool record, double now) {
  if (record) history->record(def, key, now);
  cards = base::none;
  if (key.has() && base::includes(*key, "|p:"))
    inertTimer = base::make<ProgramEditorInertTimer>({.path = base::slice(*key, 0, base::indexOf(*key, "|p:")), .key = *key, .at = now + INERT_MS});
  pendingChange = true;
}

/** editor.ts structural. */
void ProgramEditor::structural(base::Null<std::string> focusKey, base::Null<std::string> notice, double now) {
  render(false, focusKey, now);
  if (notice.has() && !notice->empty()) showNotice(*notice, now);
  changed(base::none, true, now);
}

/** editor.ts showNotice. */
void ProgramEditor::showNotice(std::string text, double now) {
  notice = text;
  noticeAt = now;
}

/** editor.ts restore: the definition an undo or redo gave back. */
void ProgramEditor::restore(base::Null<base::Ref<sim::ProgramDef>> def, std::string what, double now) {
  if (!def || readOnly) return;
  this->def = *def;
  render(false, base::none, now);
  showNotice(base::cat(what, "."), now);
  changed(base::none, false, now);
}

/** The flash the browser gave a card after a change (editor.ts flash, and the class `ed-new` of a new card). */
void ProgramEditor::flash(std::string path, bool fresh, double now) {
  flashPath = path;
  flashNew = fresh;
  flashAt = now;
}

// ---- editor.ts: structural edits

/** editor.ts add: a new block with values that fit where it goes. */
void ProgramEditor::add(std::string path, std::string slot, std::string id, double now) {
  const auto node = createNode(id, blocks, 0, placeContext(def, path, slot, blocks));
  const auto p = addChild(def, path, slot, node, blocks);
  structural(base::none, base::none, now);
  if (!p.has() || p->empty()) return;
  flash(*p, true, now);
  // The browser asks the page for the first enabled field or select of the new card; here the tree is asked.
  const auto first = firstField(nodeAt(def, *p), *p);
  if (first) {
    focusPath = first->path;
    focusField = first->field;
    focusAt = now;
  }
}

/** editor.ts add's querySelector: the first setting below a card whose control is a field or a select that can be used. */
base::Null<base::Ref<FirstFieldResult>> ProgramEditor::firstField(base::Json value, std::string path) {
  const auto spec = isNode(value) ? blocks.get(value["block"].asString()) : base::none;
  if (!isNode(value) || !spec) return base::none;
  const auto inert = inertParams(def, path, blocks);
  const auto names = spec->params.keys();
  const auto ordered = names.filter([&](std::string p) { return !inert.has(p); }).concat(names.filter([&](std::string p) { return inert.has(p); }));
  for (const auto& name : ordered) {
    const auto ps = spec->params[name];
    // A set is chips (buttons), and a select that offers no choice is disabled.
    if (ps.is<sim::ParamSpecSet>()) continue;
    if (ps.is<sim::ParamSpecEnum>() && enumDisabled(ps.as<sim::ParamSpecEnum>(), value[name])) continue;
    return base::make<FirstFieldResult>({.path = path, .field = base::cat("p:", name)});
  }
  for (const auto& slot : orderedSlots(*spec)) {
    const auto ss = spec->slots[slot];
    const auto kid = own(value.asObject(), slot) ? value[slot] : base::Json{};
    if (ss->many && kid.isArray()) {
      for (double i = 0; i < kid.asArray().length(); i++) {
        const auto hit = firstField(kid[i], childPath(path, slot, i));
        if (hit) return hit;
      }
    } else if (!ss->many && !kid.isUndefined()) {
      const auto hit = firstField(kid, childPath(path, slot, base::none));
      if (hit) return hit;
    }
  }
  return base::none;
}

/** editor.ts remove. */
void ProgramEditor::remove(std::string path, double now) {
  if (removeAt(def, path)) structural(base::none, base::none, now);
}

/** editor.ts move: the focus stays on the pressed arrow, or goes to the other one when that one is now disabled. */
void ProgramEditor::move(std::string path, double delta, double now) {
  const auto p = moveAt(def, path, delta);
  if (!p.has() || p->empty()) return;
  structural(base::cat(*p, "|", delta < 0 ? "up" : "down"), base::none, now);
  // The browser looks whether the focus was lost; the card's new place says the same: the first card of a list
  // has no way up, the last no way down.
  const auto m = base::RegExp("\\[(\\d+)\\]$").exec(*p);
  const double index = m ? base::toNumber(*(*m)[1]) : 0;
  const auto list = nodeAt(def, base::slice(*p, 0, base::lastIndexOf(*p, ".")));
  const auto slotName = base::RegExp("\\[\\d+\\]$").replace(base::slice(*p, base::lastIndexOf(*p, ".") + 1), "");
  const double siblings = list.truthy() && list[slotName].isArray() ? list[slotName].asArray().length() : 0;
  const bool pressedDisabled = delta < 0 ? index == 0 : index >= siblings - 1;
  if (pressedDisabled) focusField = delta < 0 ? "down" : "up";
  flash(*p, false, now);
}

/** editor.ts changeTypeOf. */
void ProgramEditor::changeTypeOf(std::string path, std::string oldId, std::string newId, double now) {
  const auto r = changeTypeAt(def, path, newId, blocks);
  if (!r) return;
  structural(base::cat(path, "|type"), describeChange(*r, oldId, newId), now);
  flash(path, false, now);
}

/** editor.ts changeKind. */
void ProgramEditor::changeKind(std::string id, double now) {
  if (!blocks.has(id)) return;
  const auto oldId = isNode(def->root) ? def->root["block"].asString() : "";
  const auto r = changeType(def->root, id, blocks);
  def->root = base::toJson(r->node);
  structural("header|kind", describeChange(r, oldId, id), now);
}

/** editor.ts describeChange: what a change of type moved and dropped, in one sentence. */
base::Null<std::string> ProgramEditor::describeChange(base::Ref<TypeChange> r, std::string oldId, std::string newId) {
  const base::Array<std::string> parts;
  for (const auto& m : r->moved)
    parts.push(base::cat("moved ", plural(m->count, "block"), " from \"", slotTitle(oldId, m->from), "\" to \"", slotTitle(newId, m->to), "\""));
  if (r->dropped > 0) parts.push(base::cat("removed ", plural(r->dropped, "block"), " that ", blockName(newId, blocks), " has no place for"));
  if (parts.length() == 0) return base::none;
  const auto text = parts.join("; ");
  return base::toUpperCase(base::charAt(text, 0)) + base::slice(text, 1) + ".";
}

// ---- editor.ts: the settings

/** editor.ts numberControl, the field's `input` and `change` handlers: a legal value is taken as it is, any other number is clamped. */
base::Null<double> ProgramEditor::taken(base::Ref<NumberDomain> o, double value) {
  if (!base::isFinite(value)) return base::none;
  const bool ok = value >= o->min && value <= o->max && (!o->integer.orElse(false) || base::isInteger(value));
  return ok ? value : clampNumber(o, value);
}

/** editor.ts paramRow, the enum's `disabled`: a select that offers no choice. */
bool ProgramEditor::enumDisabled(base::Ref<sim::ParamSpecEnum> ps, base::Json cur) {
  const bool valid = cur.isString() && ps->values.indexOf(cur.asString()) >= 0;
  return ps->values.length() < 2 && (valid || cur.isUndefined());
}

/** The node and the specification of a setting an intent names, or null when there is no such setting. */
base::Null<base::Ref<SettingResult>> ProgramEditor::setting(std::string path, std::string param) {
  const auto node = nodeAt(def, path);
  if (!isNode(node)) return base::none;
  const auto spec = blocks.get(node["block"].asString());
  if (!spec || !own(base::toJson(spec->params).asObject(), param)) return base::none;
  return base::make<SettingResult>(
      {.node = base::make<PlainNode>({node.asObject(), node["block"].asString()}), .spec = *spec, .ps = spec->params[param]});
}

/** editor.ts amountControl's domain of one scaling part. */
base::Ref<NumberDomain> ProgramEditor::partDomain(std::string key, bool ratio) {
  const base::Opt<double> step = key == "maxIntegrity" ? base::Opt<double>(0.01) : ratio ? base::Opt<double>(0.05) : base::none;
  return base::make<NumberDomain>({.min = 0, .max = amountCap(key), .step = step});
}

/** An intent of "The advanced Program editor" block (view/intents.h). Returns whether it was one. */
bool ProgramEditor::intent(PlayerIntent i, double now) {
  // ---- shop.ts setEditor: the link of the sheet's top bar and back.
  if (intentType(i) == "EditorOpen") {
    open = i.get("open").orElse(base::Json{}) != false;
    return true;
  }
  // ---- advancedEditor.ts list: the list's buttons.
  if (intentType(i) == "EditorNew") {
    if (open && !editing) edit(starterProgram(fresh("custom")));
    return true;
  }
  if (intentType(i) == "EditorEdit") {
    const auto def = listed.find([&](base::Ref<sim::ProgramDef> p) { return p->id == base::str(i.get("id").orElse(base::Json{})); });
    if (open && !editing && def) edit(*def);
    return true;
  }
  if (intentType(i) == "EditorDuplicate") {
    const auto def = listed.find([&](base::Ref<sim::ProgramDef> p) { return p->id == base::str(i.get("id").orElse(base::Json{})); });
    if (open && !editing && def) {
      const auto copy = base::make<sim::ProgramDef>(**def);
      copy->id = fresh(def->id);
      copy->name = base::slice(def->name.orElse(def->id) + " copy", 0, 24);
      edit(copy);
    }
    return true;
  }
  if (intentType(i) == "EditorRemove") {
    const auto row = removals.find([&](base::Ref<editor_detail::Removal> r) { return r->id == base::str(i.get("id").orElse(base::Json{})); });
    if (!open || editing || !row || !view) return true;
    // The button is disabled while a lock stands on it (advancedEditor.ts update).
    const double price = quote(row->build, row->estimate);
    if (base::truthy(locks.get(row->id).orElse(0)) ||
        !purchaseLock(base::make<characterModel_detail::Wallet>({.canShop = view->self->canShop, .credits = view->self->credits}), price, busy)
             .orElse("")
             .empty())
      return true;
    buy(row->build, "Remove " + row->name, row->estimate, base::cat("editor-remove:", row->id));
    return true;
  }
  // ---- advancedEditor.ts edit: the toolbar above a Program.
  if (intentType(i) == "EditorBack") {
    if (open && editing) list();
    return true;
  }
  if (intentType(i) == "EditorInstall") {
    // On the page a click never comes before the frame that follows an edit: the button is as that frame left it.
    if (open && editing) flush();
    if (!open || !editing || !target || !sketch || !view) return true;
    // The button's own state (advancedEditor.ts update), then its click handler.
    const double price = quote(*target, estimate);
    const double seconds = base::max(0, base::max(restricted.map([&](std::string id) { return locks.get(id).orElse(0); })));
    if (base::truthy(seconds) ||
        !purchaseLock(base::make<characterModel_detail::Wallet>({.canShop = view->self->canShop, .credits = view->self->credits}), price, busy)
             .orElse("")
             .empty() ||
        estimate < 0 || unchanged)
      return true;
    buy(*target, sketch->name.orElse(openId), estimate, base::cat("editor-install:", openId));
    return true;
  }
  if (intentType(i) == "EditorDismissNotice") {
    notice = "";
    return true;
  }
  if (!base::startsWith(intentType(i), "Editor")) return false;
  // Everything below edits the Program: the controls are absent or disabled outside a Program and while read-only.
  if (!open || !editing || readOnly) return true;
  const auto path = (i.get("path").orElse(base::Json{}).isNullish() ? "" : base::str(i["path"]));
  const auto param = (i.get("param").orElse(base::Json{}).isNullish() ? "" : base::str(i["param"]));
  // ---- editor.ts buildHeader.
  if (intentType(i) == "EditorName") {
    const auto v =
        base::slice(base::RegExp("[\\u0000-\\u001f]", "g").replace((i.get("text").orElse(base::Json{}).isNullish() ? "" : base::str(i["text"])), ""),
                    0, EDITOR_NAME_MAX);
    if (base::length(v) > 0)
      def->name = v;
    else
      def->name = base::none;
    changed("header|name", true, now);
    return true;
  }
  if (intentType(i) == "EditorKind") {
    changeKind(base::str(i.get("block").orElse(base::Json{})), now);
    return true;
  }
  if (intentType(i) == "EditorProc") {
    const auto v =
        taken(PROC_DOMAIN(), (i.get("value").orElse(base::Json{}).isNumber() ? i["value"].asNumber()
                              : i.get("value").orElse(base::Json{}).isBool() ? (i["value"].asBool() ? 1.0 : 0.0)
                              : i.get("value").orElse(base::Json{}).isNull() ? 0.0
                                                                             : base::toNumber(base::str(i.get("value").orElse(base::Json{})))));
    if (!v.has()) return true;
    def->proc = *v;
    changed("header|proc", true, now);
    return true;
  }
  if (intentType(i) == "EditorUndo") {
    restore(history->undo(), "Undone", now);
    return true;
  }
  if (intentType(i) == "EditorRedo") {
    restore(history->redo(), "Redone", now);
    return true;
  }
  // ---- editor.ts addControl, controls, slotSection.
  if (intentType(i) == "EditorAdd") {
    const auto parent = nodeAt(def, path);
    const auto slot = base::str(i.get("slot").orElse(base::Json{}));
    const auto block = base::str(i.get("block").orElse(base::Json{}));
    const auto ss = isNode(parent) && blocks.has(parent["block"].asString()) ? blocks[parent["block"].asString()]->slots.get(slot) : base::none;
    // Only what the slot's add control offers can be chosen.
    if (!ss || !acceptedBlocks(*ss, blocks).some([&](base::Ref<sim::BlockSpec> b) { return b->id == block; })) return true;
    add(path, slot, block, now);
    return true;
  }
  if (intentType(i) == "EditorRemoveBlock") {
    remove(path, now);
    return true;
  }
  if (intentType(i) == "EditorMove") {
    move(path,
         (i.get("delta").orElse(base::Json{}).isNumber() ? i["delta"].asNumber()
          : i.get("delta").orElse(base::Json{}).isBool() ? (i["delta"].asBool() ? 1.0 : 0.0)
          : i.get("delta").orElse(base::Json{}).isNull() ? 0.0
                                                         : base::toNumber(base::str(i.get("delta").orElse(base::Json{})))),
         now);
    return true;
  }
  if (intentType(i) == "EditorChangeType") {
    const auto node = nodeAt(def, path);
    const auto block = base::str(i.get("block").orElse(base::Json{}));
    if (isNode(node) && !block.empty()) changeTypeOf(path, node["block"].asString(), block, now);
    return true;
  }
  if (intentType(i) == "EditorClearSlot") {
    const auto node = nodeAt(def, path);
    if (!isNode(node)) return true;
    node.asObject().del(base::str(i.get("slot").orElse(base::Json{})));
    structural(base::none, base::none, now);
    return true;
  }
  // ---- editor.ts paramRow and its controls.
  if (intentType(i) == "EditorSetNumber") {
    const auto s = setting(path, param);
    if (!s) return true;
    const auto fk = base::cat(path, "|p:", param);
    if (const auto ps = s->ps.tryAs<sim::ParamSpecNumber>()) {
      // The on/off box of an optional number: off leaves the value out of the definition.
      if (i.get("set").orElse(base::Json{}) == false) {
        if (ps->optional != true) return true;
        s->node->del(param);
        changed(fk, true, now);
        return true;
      }
      const auto v = taken(base::make<NumberDomain>({.min = ps->min, .max = ps->max, .integer = ps->integer}),
                           (i.get("value").orElse(base::Json{}).isNumber() ? i["value"].asNumber()
                            : i.get("value").orElse(base::Json{}).isBool() ? (i["value"].asBool() ? 1.0 : 0.0)
                            : i.get("value").orElse(base::Json{}).isNull() ? 0.0
                                                                           : base::toNumber(base::str(i.get("value").orElse(base::Json{})))));
      if (!v.has()) return true;
      s->node->set(param, *v);
      changed(fk, true, now);
    } else if (const auto ps = s->ps.tryAs<sim::ParamSpecAmount>()) {
      // amountControl: the flat part.
      const auto v = taken(base::make<NumberDomain>({.min = 0, .max = ps->max}),
                           (i.get("value").orElse(base::Json{}).isNumber() ? i["value"].asNumber()
                            : i.get("value").orElse(base::Json{}).isBool() ? (i["value"].asBool() ? 1.0 : 0.0)
                            : i.get("value").orElse(base::Json{}).isNull() ? 0.0
                                                                           : base::toNumber(base::str(i.get("value").orElse(base::Json{})))));
      if (!v.has()) return true;
      const auto parts = amountParts(own(*s->node, param) ? (*s->node)[param] : base::Json(ps->def.orElse(0)));
      parts.set("flat", *v);
      s->node->set(param, base::toJson(amountValue(parts)));
      changed(fk, true, now);
    }
    return true;
  }
  if (intentType(i) == "EditorSetPart") {
    const auto s = setting(path, param);
    const auto part =
        AMOUNT_PARTS().find([&](base::Ref<AmountPart> p) { return p->key == base::str(i.get("part").orElse(base::Json{})) && p->key != "flat"; });
    if (!s || !s->ps.is<sim::ParamSpecAmount>() || !part) return true;
    const auto v = taken(partDomain(part->key, part->ratio),
                         (i.get("value").orElse(base::Json{}).isNumber() ? i["value"].asNumber()
                          : i.get("value").orElse(base::Json{}).isBool() ? (i["value"].asBool() ? 1.0 : 0.0)
                          : i.get("value").orElse(base::Json{}).isNull() ? 0.0
                                                                         : base::toNumber(base::str(i.get("value").orElse(base::Json{})))));
    if (!v.has()) return true;
    const auto ps = s->ps.as<sim::ParamSpecAmount>();
    const auto parts = amountParts(own(*s->node, param) ? (*s->node)[param] : base::Json(ps->def.orElse(0)));
    parts.set(part->key, *v);
    s->node->set(param, base::toJson(amountValue(parts)));
    changed(base::cat(path, "|p:", param, ".", part->key), true, now);
    return true;
  }
  if (intentType(i) == "EditorSetOption") {
    const auto s = setting(path, param);
    if (!s) return true;
    const auto fk = base::cat(path, "|p:", param);
    const auto value = base::str(i.get("value").orElse(base::Json{}));
    if (const auto ps = s->ps.tryAs<sim::ParamSpecEnum>()) {
      if (ps->values.indexOf(value) < 0) return true;
      s->node->set(param, value);
      changed(fk, true, now);
    } else if (const auto ps = s->ps.tryAs<sim::ParamSpecSet>()) {
      // setControl: one value toggled; a set needs at least one entry (the chip then only flashes, on the page).
      if (ps->values.indexOf(value) < 0) return true;
      const auto cur = setValues(*ps, s->node->get(param).orElse(base::Json{}));
      const bool on = cur.indexOf(value) >= 0;
      if (on && cur.length() <= 1) return true;
      s->node->set(param, base::toJson(ps->values.filter([&](std::string x) { return x == value ? !on : cur.indexOf(x) >= 0; })));
      changed(fk, true, now);
    }
    return true;
  }
  if (intentType(i) == "EditorSetBool") {
    const auto s = setting(path, param);
    if (!s || !s->ps.is<sim::ParamSpecBool>()) return true;
    s->node->set(param, i.get("on").orElse(base::Json{}) == true);
    changed(base::cat(path, "|p:", param), true, now);
    return true;
  }
  if (intentType(i) == "EditorSetKey") {
    const auto s = setting(path, param);
    if (!s || !s->ps.is<sim::ParamSpecKey>()) return true;
    const auto clean = base::slice(
        base::RegExp("[^a-z0-9_]", "g").replace(base::toLowerCase((i.get("text").orElse(base::Json{}).isNullish() ? "" : base::str(i["text"]))), "_"),
        0, 24);
    if (base::length(clean) > 0)
      s->node->set(param, clean);
    else
      s->node->del(param);
    changed(base::cat(path, "|p:", param), true, now);
    return true;
  }
  return false;
}

/** editor.ts setControl's `current`: the values of a set that are switched on. */
base::Array<std::string> ProgramEditor::setValues(base::Ref<sim::ParamSpecSet> ps, base::Json v) {
  if (v.isArray())
    return v.asArray().filter([&](base::Json x) { return x.isString() && ps->values.indexOf(x.asString()) >= 0; }).map([&](base::Json x) {
      return x.asString();
    });
  return ps->def ? ps->def->slice() : base::Array<std::string>{};
}

// ---- editor.ts: the cards

/** editor.ts numberControl: what a slider with its number field shows for a domain. */
editor_detail::Json ProgramEditor::numberFields(base::Ref<NumberDomain> o, std::string unit, double value) {
  const bool percent = base::startsWith(unit, "share");
  return {{"value", value},
          {"min", o->min},
          {"max", o->max},
          {"step", stepFor(o)},
          {"scale", SCALE()[base::str(sliderScale(o))]},
          {"whole", o->integer == true},
          // A share reads as a percentage; `unit` is then what follows the number ("" or " per second").
          {"unit", percent ? base::slice(unit, 5) : unitLabel(unit)},
          {"percent", percent},
          {"readout", readout(value, unit)}};
}

/** editor.ts paramRow: one setting with the control of its kind. */
base::Ref<editor_detail::Param> ProgramEditor::paramOf(base::Ref<PlainNode> node, base::Ref<sim::BlockSpec> spec, std::string name,
                                                       base::Map<std::string, std::string> inert) {
  const auto ps = spec->params[name];
  const auto label = paramLabel(spec->id, name);
  const auto doc = plainText(CL_GET(ps, doc), spec->id, blocks);
  const editor_detail::Json base_ = {
      {"param", name}, {"label", label}, {"hint", base::cat(label, ": ", doc)}, {"doc", doc}, {"inert", inert.get(name).orElse("")},
      {"error", false}};
  switch (CL_GET(ps, kind)) {
    case sim::ParamSpecTag::number: {
      const auto psNumber = ps.as<sim::ParamSpecNumber>();
      const auto o = base::make<NumberDomain>({.min = psNumber->min, .max = psNumber->max, .integer = psNumber->integer});
      const double fallback = shownDefault(spec->id, name, ps).asNumber();
      const bool optional = psNumber->optional == true;
      const base::Opt<double> cur = node->get(name).orElse(base::Json{}).isNumber() ? base::Opt<double>((*node)[name].asNumber()) : base::none;
      // While the box is off the browser keeps showing the value it last held; here that is the fallback.
      const double shown = cur.has() ? *cur : clampNumber(o, fallback);
      const auto out = base_.clone();
      out.assign({{"kind", "Number"}, {"optional", optional}, {"set", !optional || cur.has()}});
      out.assign(numberFields(o, psNumber->unit, shown));
      return base::castJson<base::Ref<editor_detail::Param>>(out);
    }
    case sim::ParamSpecTag::enum_: {
      const auto psEnum = ps.as<sim::ParamSpecEnum>();
      const auto cur = node->get(name).orElse(base::Json{});
      const bool valid = cur.isString() && psEnum->values.indexOf(cur.asString()) >= 0;
      const auto selected = valid ? cur.asString() : cur.isUndefined() && psEnum->def.has() ? *psEnum->def : "";
      const base::Array<editor_detail::Json> options;
      if (!valid && (!cur.isUndefined() || !psEnum->def.has()))
        options.push({{"value", ""},
                      {"label", cur.isUndefined() ? "Choose..." : base::cat(base::slice(base::str(cur), 0, 30), " (not allowed)")},
                      {"tip", ""},
                      {"selected", selected.empty()},
                      {"enabled", false}});
      for (const auto& v : psEnum->values)
        options.push({{"value", v}, {"label", valueLabel(v, name)}, {"tip", ""}, {"selected", v == selected}, {"enabled", true}});
      const auto out = base_.clone();
      out.assign({{"kind", "Enum"}, {"options", base::toJson(options)}, {"disabled", readOnly || enumDisabled(psEnum, cur)}});
      return base::castJson<base::Ref<editor_detail::Param>>(out);
    }
    case sim::ParamSpecTag::bool_: {
      const auto out = base_.clone();
      out.assign(
          {{"kind", "Bool"}, {"on", node->get(name).orElse(base::Json{}).isBool() ? (*node)[name].asBool() : ps.as<sim::ParamSpecBool>()->def}});
      return base::castJson<base::Ref<editor_detail::Param>>(out);
    }
    case sim::ParamSpecTag::key: {
      const auto out = base_.clone();
      out.assign({{"kind", "Key"},
                  {"text", node->get(name).orElse(base::Json{}).isString() ? (*node)[name].asString() : ps.as<sim::ParamSpecKey>()->def.orElse("")}});
      return base::castJson<base::Ref<editor_detail::Param>>(out);
    }
    case sim::ParamSpecTag::set: {
      const auto psSet = ps.as<sim::ParamSpecSet>();
      const auto cur = setValues(psSet, node->get(name).orElse(base::Json{}));
      const auto out = base_.clone();
      out.assign(
          {{"kind", "Set"}, {"options", base::toJson(psSet->values.map([&](std::string v) {
                               return editor_detail::Json{
                                   {"value", v}, {"label", valueLabel(v, name)}, {"tip", ""}, {"selected", cur.indexOf(v) >= 0}, {"enabled", true}};
                             }))}});
      return base::castJson<base::Ref<editor_detail::Param>>(out);
    }
    case sim::ParamSpecTag::amount: {
      // editor.ts amountControl: the flat part, the summary, and the parts that scale.
      const auto psAmount = ps.as<sim::ParamSpecAmount>();
      const auto values = amountParts(own(*node, name) ? (*node)[name] : base::Json(psAmount->def.orElse(0)));
      const base::Array<editor_detail::Json> parts;
      for (const auto& p : AMOUNT_PARTS()) {
        if (p->key == "flat") continue;
        const auto o = partDomain(p->key, p->ratio);
        const auto why = inert.get(base::cat("amount.", p->key)).orElse("");
        parts.push({{"part", p->key},
                    {"label", p->ratio ? base::cat("+ ", p->label, " ratio") : base::cat("+ ", p->label)},
                    {"value", values[p->key]},
                    {"min", o->min},
                    {"max", o->max},
                    {"step", stepFor(o)},
                    {"scale", SCALE()[base::str(sliderScale(o))]},
                    {"percent", p->ratio},
                    {"inert", why}});
      }
      const auto out = base_.clone();
      out.assign({{"kind", "Amount"}, {"optional", false}, {"set", true}});
      out.assign(numberFields(base::make<NumberDomain>({.min = 0, .max = psAmount->max}), "", values["flat"]));
      out.assign({{"amountSummary", amountSummary(values)}, {"parts", base::toJson(parts)}});
      return base::castJson<base::Ref<editor_detail::Param>>(out);
    }
  }
}

/** editor.ts acceptedBlocks as the add control and the type select show them. */
editor_detail::Json ProgramEditor::choiceOf(base::Ref<sim::BlockSpec> b) {
  return {{"block", b->id},
          {"label", blockName(b->id, blocks)},
          {"category", categoryName(base::str(b->category))},
          {"summary", plainText(b->summary, b->id, blocks)},
          {"partial", b->status == sim::BlockStatus::partial}};
}

/** editor.ts nodeCard with controls and slotSection: one card, then the cards below it, in display order. */
void ProgramEditor::nodeCard(base::Array<base::Ref<editor_detail::Card>> out, base::Json value, std::string path, double depth,
                             base::Null<base::Ref<editor_detail::Place>> place) {
  const auto card = base::make<editor_detail::Card>({.path = path,
                                                     .depth = depth,
                                                     .title = "",
                                                     .category = "",
                                                     .partial = false,
                                                     .partialTip = "",
                                                     .summary = "",
                                                     .cost = "",
                                                     .cheaper = false,
                                                     .dearest = false,
                                                     .errors = {},
                                                     .params = {},
                                                     .slots = {},
                                                     .changeTo = {},
                                                     .inList = false,
                                                     .canMoveUp = false,
                                                     .canMoveDown = false,
                                                     .canRemove = false,
                                                     .removeTip = "",
                                                     .unknown = ""});
  out.push(card);
  const auto spec = isNode(value) ? blocks.get(value["block"].asString()) : base::none;
  // controls: change type, move up and down, remove. Not for the root, and absent while read-only.
  if (!readOnly && place) {
    if (spec) {
      const auto same = blocksOfCategory(spec->category, blocks);
      if (same.length() > 1)
        card->changeTo =
            same.filter([&](base::Ref<sim::BlockSpec> b) { return b->id != spec->id; }).map([&](base::Ref<sim::BlockSpec> b) { return choiceOf(b); });
    }
    if (place->index.has()) {
      card->inList = true;
      card->canMoveUp = *place->index != 0;
      card->canMoveDown = *place->index < place->count - 1;
    }
    const bool required = spec.has() && place->slotSpec->required == true && (!place->slotSpec->many || place->count <= 1);
    card->canRemove = !required;
    if (required)
      card->removeTip = place->slotSpec->many ? "This list needs at least one entry; change its type instead" : "Required; change its type instead";
  }
  if (!isNode(value) || !spec) {
    card->title = isNode(value) ? "Unknown block" : "Not a block";
    std::string text = "This entry is not a block. Remove it.";
    if (isNode(value)) {
      const auto id =
          base::length(value["block"].asString()) > 40 ? base::slice(value["block"].asString(), 0, 39) + "..." : value["block"].asString();
      text = place ? base::cat("\"", id, "\" is not a block this server knows. Remove it.")
                   : base::cat("\"", id, "\" is not a block this server knows. Choose a kind above.");
    } else if (!place) {
      text = "Choose a kind above to start.";
    }
    card->unknown = text;
    return;
  }
  const auto name = blockName(spec->id, blocks);
  card->title = place ? name : base::cat("Activation: ", name);
  card->category = categoryName(base::str(spec->category));
  if (spec->status == sim::BlockStatus::partial) {
    card->partial = true;
    card->partialTip = !spec->note.orElse("").empty() ? plainText(*spec->note, spec->id, blocks) : "Not finished: parts of it do not work yet.";
  }
  card->summary = plainText(spec->summary, spec->id, blocks);
  // Settings that do nothing in this combination are folded away, each with the reason; the fold is as the card
  // was last laid out (editor.ts `inertShown`).
  auto inert = inertShown.get(path);
  if (!inert) {
    inert = inertParams(def, path, blocks);
    inertShown.set(path, *inert);
  }
  const auto shownInert = *inert;
  const auto params = spec->params.keys();
  for (const auto& p : params.filter([&](std::string x) { return !shownInert.has(x); }))
    card->params.push(paramOf(base::make<PlainNode>({value.asObject(), value["block"].asString()}), *spec, p, shownInert));
  for (const auto& p : params.filter([&](std::string x) { return shownInert.has(x); }))
    card->params.push(paramOf(base::make<PlainNode>({value.asObject(), value["block"].asString()}), *spec, p, shownInert));
  for (const auto& slot : orderedSlots(*spec)) {
    const auto ss = spec->slots[slot];
    const auto kid = own(value.asObject(), slot) ? value[slot] : base::Json{};
    const bool empty = kid.isUndefined() || (kid.isArray() && kid.asArray().length() == 0);
    // While read-only an empty slot is not shown.
    if (readOnly && empty) continue;
    const auto title = slotTitle(spec->id, slot);
    const auto sec = base::make<editor_detail::Slot>(
        {editor_detail::Json{{"slot", slot},
                             {"title", title},
                             {"doc", slotDoc(ss->doc, blocks)},
                             {"required", ss->required == true && empty},
                             {"children", base::JsonArray{}},
                             {"accepts", base::JsonArray{}},
                             {"addLabel", ""},
                             {"addTip", base::cat("Add to \"", title, "\"")},
                             // A filled single slot whose block has the slot's name needs no heading of its own.
                             {"plain", !ss->many && isNode(kid) && blockName(kid["block"].asString(), blocks) == title},
                             {"error", ""},
                             {"broken", ""}},
         slot, ""});
    card->slots.push(sec);
    const auto children = (*sec)["children"].asArray();
    bool addable = false;
    if (ss->many) {
      if (!kid.isUndefined() && !kid.isArray()) {
        sec->set("broken", "This should be a list of blocks.");
        continue;
      }
      const auto list = kid.isNullish() ? base::JsonArray{} : kid.asArray();
      for (double n = 0; n < list.length(); n++) {
        const auto at = childPath(path, slot, n);
        children.push(at);
        nodeCard(out, list[n], at, depth + 1, base::make<editor_detail::Place>({.slotSpec = ss, .index = n, .count = list.length()}));
      }
      addable = !readOnly;
    } else if (!kid.isUndefined()) {
      const auto at = childPath(path, slot, base::none);
      children.push(at);
      nodeCard(out, kid, at, depth + 1, base::make<editor_detail::Place>({.slotSpec = ss, .index = base::none, .count = 1}));
    } else {
      addable = !readOnly;
    }
    if (addable) {
      // addControl: one block that fits is added by the button itself, several open the menu.
      const auto options = acceptedBlocks(ss, blocks);
      sec->set("accepts", base::toJson(options.map([&](base::Ref<sim::BlockSpec> b) { return choiceOf(b); })));
      if (options.length() > 0)
        sec->set("addLabel", options.length() == 1 ? base::cat("+ Add ", lowerFirst(blockName(options[0]->id, blocks))) : "+ Add");
    }
  }
}

/** editor.ts applyCosts: what each card adds to the price, and which is the dearest. */
void ProgramEditor::applyCosts(base::Array<base::Ref<editor_detail::Card>> cards) {
  base::Null<base::Ref<editor_detail::Card>> best = base::none;
  double bestValue = 0;
  double positive = 0;
  for (const auto& card : cards) {
    const auto v = costs.get(card->path);
    if (!v.has() || !base::isFinite(*v)) continue;
    card->cost = credits(*v);
    card->cheaper = *v < 0;
    if (*v > 0) positive++;
    if (*v > bestValue) {
      bestValue = *v;
      best = card;
    }
  }
  if (best && positive > 1) best->dearest = true;
}

/** editor.ts applyErrors: every message at the card and the field it names, the rest in the header or loose. */
base::Ref<ApplyErrorsResult> ProgramEditor::applyErrors(base::Array<base::Ref<editor_detail::Card>> cards) {
  const auto out = base::make<ApplyErrorsResult>({.problems = "", .loose = {}, .header = {}, .nameError = "", .procError = ""});
  if (errors.length() == 0) return out;
  const auto placed = placeErrors(def, errors, blocks);
  out->loose = placed->top.slice();
  double shown = 0;
  for (const auto& p : placed->nodes) {
    const auto card = cards.find([&](base::Ref<editor_detail::Card> c) { return c->path == p->path; });
    if (!card) {
      out->loose.push(p->text);
      continue;
    }
    card->errors.push(p->text);
    if (!p->field.orElse("").empty()) {
      const auto param = card->params.find([&](base::Ref<editor_detail::Param> x) { return x->param == p->field; });
      if (param) param->error = true;
      const auto slot = card->slots.find([&](base::Ref<editor_detail::Slot> x) { return x->slot == p->field; });
      if (slot) slot->error = !slot->error.empty() ? base::cat(slot->error, " ", p->text) : p->text;
    }
    shown++;
  }
  for (const auto& h : placed->header) {
    out->header.push(h->text);
    if (h->field == PlacementHeaderField::name) out->nameError = !out->nameError.empty() ? base::cat(out->nameError, " ", h->text) : h->text;
    if (h->field == PlacementHeaderField::proc) out->procError = !out->procError.empty() ? base::cat(out->procError, " ", h->text) : h->text;
    shown++;
  }
  if (shown > 0) out->problems = shown == 1 ? "1 problem is marked in red below. " : base::cat(shown, " problems are marked in red below. ");
  return out;
}

/** The part `editor` (view/editor.h Editor): the list, and the Program being edited as cards in display order. */
base::Ref<editor_detail::FrameResult> ProgramEditor::frame(double now) {
  if (!open)
    return base::make<editor_detail::FrameResult>(
        {.editor = {{"view", "Sheet"}, {"programs", base::JsonArray{}}, {"canAdd", false}, {"draft", nullptr}}});
  const auto view = this->view;
  const auto error = rowError;
  if (!editing) {
    // advancedEditor.ts update: the Remove button of every row.
    const auto programs = removals.map([&](base::Ref<editor_detail::Removal> row) {
      const double price = quote(row->build, row->estimate);
      const base::Null<std::string> lock =
          base::truthy(locks.get(row->id).orElse(0)) ? base::Null<std::string>(base::cat("Locked for ", locks[row->id], "s after use"))
          : view
              ? purchaseLock(base::make<characterModel_detail::Wallet>({.canShop = view->self->canShop, .credits = view->self->credits}), price, busy)
              : base::none;
      return editor_detail::Json{{"id", row->id},
                                 {"name", row->name},
                                 {"icon", base::toJson(row->icon)},
                                 {"remove", lock.has()            ? *lock
                                            : base::truthy(price) ? base::cat("Remove · ", price, " CR")
                                                                  : "Remove"},
                                 {"removable", lock.orElse("").empty()},
                                 {"error", error && error->rowKey == base::cat("editor-remove:", row->id) ? error->text : ""}};
    });
    // The browser's "New Program" button is never disabled.
    return base::make<editor_detail::FrameResult>(
        {.editor = {{"view", "EditorList"}, {"programs", base::toJson(programs)}, {"canAdd", true}, {"draft", nullptr}}});
  }
  flush();
  // editor.ts changed, the timer: a card whose settings went in or out of effect is laid out again.
  const auto timer = inertTimer;
  if (timer && now >= timer->at) {
    inertTimer = base::none;
    const auto shownNow = inertShown.get(timer->path);
    const auto keys = inertParams(def, timer->path, blocks).keys().toArray().join(",");
    if (shownNow && shownNow->keys().toArray().join(",") != keys) render(true, timer->key, now);
  }
  if (notice != "" && now - noticeAt >= NOTICE_MS) notice = "";
  auto cards = this->cards;
  if (!cards) {
    cards = base::Array<base::Ref<editor_detail::Card>>{};
    nodeCard(*cards, def->root, "root", 0, base::none);
    applyCosts(*cards);
    this->cards = cards;
  }
  // Errors are laid onto fresh copies of what they mark, so that the kept cards stay as they were made.
  const auto marked = cards->map([&](base::Ref<editor_detail::Card> c) {
    const auto copy = base::make<editor_detail::Card>(*c);
    copy->errors = {};
    copy->params =
        c->params.map([&](base::Ref<editor_detail::Param> p) { return base::make<editor_detail::Param>({p->clone(), p->param, p->error}); });
    copy->slots = c->slots.map([&](base::Ref<editor_detail::Slot> s) { return base::make<editor_detail::Slot>({s->clone(), s->slot, s->error}); });
    return copy;
  });
  const auto placed = applyErrors(marked);
  // editor.ts buildHeader.
  const auto current = isNode(def->root) ? def->root["block"].asString() : "";
  const auto kinds = blocksOfCategory(sim::Category::root, blocks).map([&](base::Ref<sim::BlockSpec> k) {
    return editor_detail::Json{{"value", k->id},
                               {"label", blockName(k->id, blocks)},
                               {"tip", plainText(k->summary, k->id, blocks)},
                               {"selected", k->id == current},
                               {"enabled", true}};
  });
  const bool procInert = !hasDirectHits(def);
  const double proc = def->proc.has() ? *def->proc : clampNumber(PROC_DOMAIN(), 0);
  // advancedEditor.ts update: the install button.
  std::string install = "Install";
  bool installable = false;
  if (target && view) {
    const double price = quote(*target, estimate);
    const double seconds = base::max(0, base::max(restricted.map([&](std::string id) { return locks.get(id).orElse(0); })));
    const auto lock =
        base::truthy(seconds)
            ? base::Null<std::string>(base::cat("Locked for ", seconds, "s after use"))
            : purchaseLock(base::make<characterModel_detail::Wallet>({.canShop = view->self->canShop, .credits = view->self->credits}), price, busy);
    installable = !(!lock.orElse("").empty() || estimate < 0 || unchanged);
    install = unchanged ? "Installed" : estimate < 0 ? "Check marked blocks" : lock.has() ? *lock : base::cat("Install · ", price, " CR");
  }
  const editor_detail::Json draft = {
      {"id", openId},
      {"name", def->name.orElse("")},
      {"kinds", base::toJson(kinds)},
      {"proc", proc},
      {"procStep", stepFor(PROC_DOMAIN())},
      {"procInert", procInert},
      {"procHint",
       procInert ? base::cat("Not in effect: this Program deals no direct hits (damage over time is not a hit). ", PROC_HINT) : PROC_HINT},
      {"nameError", placed->nameError},
      {"procError", placed->procError},
      {"headerErrors", base::toJson(placed->header)},
      {"canUndo", !readOnly && history->canUndo()},
      {"canRedo", !readOnly && history->canRedo()},
      {"notice", notice},
      {"noticeAt", noticeAt},
      {"problems", placed->problems},
      {"looseErrors", base::toJson(placed->loose)},
      {"cards", base::toJson(marked)},
      {"install", install},
      {"installable", installable},
      {"installError", error && error->rowKey == base::cat("editor-install:", openId) ? error->text : ""},
      {"flashPath", flashPath},
      {"flashNew", flashNew},
      {"flashAt", flashAt},
      {"readOnly", readOnly},
      {"focusPath", focusPath},
      {"focusField", focusField},
      {"focusAt", focusAt}};
  return base::make<editor_detail::FrameResult>(
      {.editor = {{"view", "EditorProgram"}, {"programs", base::JsonArray{}}, {"canAdd", true}, {"draft", draft}}});
}

}  // namespace cl::client
