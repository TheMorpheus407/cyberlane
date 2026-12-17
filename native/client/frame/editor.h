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
#pragma once

#include <string>

#include "base/base.h"
#include "client/session/session.h"
#include "client/shop/editorHistory.h"
#include "client/shop/editorNodes.h"
#include "client/shop/editorPrimitives.h"
#include "sim/pricing/preview.h"
#include "sim/programs/registry.h"
#include "sim/programs/types.h"
#include "sim/systems/commands.h"
#include "sim/view/types.h"

namespace cl::client {

struct RowError;

namespace editor_detail {

using Json = base::Record<base::Json>;

struct Param;
struct Slot;

/** One block of the tree as a card (view/editor.h EditorCard). */
struct Card {
  std::string path;
  double depth;
  std::string title;
  std::string category;
  bool partial;
  std::string partialTip;
  std::string summary;
  std::string cost;
  bool cheaper;
  bool dearest;
  base::Array<std::string> errors;
  base::Array<base::Ref<editor_detail::Param>> params;
  base::Array<base::Ref<editor_detail::Slot>> slots;
  base::Array<editor_detail::Json> changeTo;
  bool inList;
  bool canMoveUp;
  bool canMoveDown;
  bool canRemove;
  std::string removeTip;
  std::string unknown;
};
CL_FIELDS(Card, path, depth, title, category, partial, partialTip, summary, cost, cheaper, dearest, errors, params, slots, changeTo, inList,
          canMoveUp, canMoveDown, canRemove, removeTip, unknown);

/** One setting (view/editor.h EditorParam); the fields of its kind are in `rest`'s place, spread into it. */
struct Param : base::Record<base::Json> {
  std::string param;
  bool error;
};
CL_FIELDS(Param, param, error);

/** One slot of a card (view/editor.h EditorSlot). */
struct Slot : base::Record<base::Json> {
  std::string slot;
  std::string error;
};
CL_FIELDS(Slot, slot, error);

/** Where a card sits in its parent (editor.ts Place). */
struct Place {
  base::Ref<sim::SlotSpec> slotSpec;
  base::Null<double> index;
  double count;
};
CL_FIELDS(Place, slotSpec, index, count);

/** A row of the list with what its Remove button would buy (advancedEditor.ts `removals`). */
struct Removal {
  std::string id;
  std::string name;
  base::Null<editor_detail::Json> icon;
  base::Ref<sim::BuildRequest> build;
  double estimate;
};
CL_FIELDS(Removal, id, name, icon, build, estimate);

struct FrameResult {
  editor_detail::Json editor;
};
CL_FIELDS(FrameResult, editor);

}  // namespace editor_detail

struct ProgramEditorInertTimer {
  std::string path;
  std::string key;
  double at;
};
CL_FIELDS(ProgramEditorInertTimer, path, key, at);

CL_ENUM(ProgramEditorShown, Sheet, EditorList, EditorProgram);

struct FirstFieldResult {
  std::string path;
  std::string field;
};
CL_FIELDS(FirstFieldResult, path, field);

struct SettingResult {
  base::Ref<PlainNode> node;
  base::Ref<sim::BlockSpec> spec;
  sim::ParamSpec ps;
};
CL_FIELDS(SettingResult, node, spec, ps);

struct ApplyErrorsResult {
  std::string problems;
  base::Array<std::string> loose;
  base::Array<std::string> header;
  std::string nameError;
  std::string procError;
};
CL_FIELDS(ApplyErrorsResult, problems, loose, header, nameError, procError);

class ProgramEditor {
 private:
  // ---- advancedEditor.ts AdvancedEditor
  const base::Ref<sim::Preview> preview;
  const base::Array<std::string> reserved;
  const base::Fn<void(base::Ref<sim::BuildRequest> build, std::string name, double price, std::string rowKey)> buy;
  /** shop.ts `editing`: the editor is shown in place of the sheet. */
  bool open = false;
  /** Whether a Program is being edited (advancedEditor.ts `editor` is set), else the list is shown. */
  bool editing = false;
  /** The id the opened Program is installed under (advancedEditor.ts edit's `def.id`). */
  std::string openId = "";
  base::Null<base::Ref<sim::ProgramDef>> sketch = base::none;
  double revision = -1;
  base::Null<base::Ref<sim::PlayerView>> view = base::none;
  base::Null<base::Ref<sim::BuildRequest>> target = base::none;
  double estimate = -1;
  bool unchanged = false;
  base::Array<std::string> restricted = {};
  base::Record<double> locks = {};
  base::Array<base::Ref<editor_detail::Removal>> removals = {};
  /** The build's Programs as the list was last made (advancedEditor.ts list's `programs`). */
  base::Array<base::Ref<sim::ProgramDef>> listed = {};
  bool busy = false;
  base::Fn<double(base::Ref<sim::BuildRequest> b, double estimate)> quote = [](base::Ref<sim::BuildRequest>, double estimate) {
    return estimate;
  };
  base::Null<base::Ref<RowError>> rowError = base::none;
  const base::Map<std::string, base::Null<editor_detail::Json>> icons = {};
  // ---- editor.ts ProgramEditor
  const base::Record<base::Ref<sim::BlockSpec>> blocks = sim::BLOCKS();
  base::Ref<sim::ProgramDef> def = base::make<sim::ProgramDef>({.id = "program", .root = nullptr});
  bool readOnly = false;
  base::Array<std::string> errors = {};
  base::Map<std::string, double> costs = {};
  base::Ref<EditHistory> history = base::create<EditHistory>(def);
  /** An edit the host has not been told yet (editor.ts `frame`: one onChange per animation frame). */
  bool pendingChange = false;
  /** Settings shown as without effect, per card path, as they were when the card was last laid out. */
  const base::Map<std::string, base::Map<std::string, std::string>> inertShown = {};
  /** editor.ts `inertTimer`: the card to look at again, the field that was edited, and when. */
  base::Null<base::Ref<ProgramEditorInertTimer>> inertTimer = base::none;
  std::string notice = "";
  double noticeAt = 0;
  // ---- what the browser did on the page after a change
  std::string flashPath = "";
  bool flashNew = false;
  double flashAt = 0;
  std::string focusPath = "";
  std::string focusField = "";
  double focusAt = 0;
  /** The cards of the tree; made again after anything they show changed. */
  base::Null<base::Array<base::Ref<editor_detail::Card>>> cards = base::none;

 public:
  ProgramEditor(base::Ref<sim::Preview> preview, base::Array<std::string> reserved,
                base::Fn<void(base::Ref<sim::BuildRequest> build, std::string name, double price, std::string rowKey)> buy);

  /** What the shop shows (view/shop.h ShopView): the sheet, the editor's list, or a Program in the editor. */
  ProgramEditorShown shown();

  /** advancedEditor.ts update, called by the shop while the editor is shown (shop.ts update). */
  void update(base::Ref<sim::PlayerView> view, bool busy, base::Fn<double(base::Ref<sim::BuildRequest> b, double estimate)> serverPrice,
              base::Record<double> locks, base::Null<base::Ref<RowError>> error);

  /** shop.ts openInEditor with advancedEditor.ts openProgram: straight into editing one equipped Program from the sheet. */
  void openProgram(base::Ref<sim::ProgramDef> def);

 private:
  /** programs/visuals.ts ProgramVisuals.of, the icon's part: set, tile and tint of a Program's icon. */
  base::Null<editor_detail::Json> iconOf(base::Ref<sim::ProgramDef> def);

  /** advancedEditor.ts list's `fresh`. */
  std::string fresh(std::string base_);

  /** advancedEditor.ts list: back to the build's Programs, each with what removing it would cost. */
  void list();

  /** advancedEditor.ts edit with editor.ts load: starts editing a deep copy of `def`; undo starts over. */
  void edit(base::Ref<sim::ProgramDef> def);

  /** advancedEditor.ts check: the build with the sketch in it, its price, its errors and the price of every part. */
  void check();

  /** editor.ts changed, the animation frame: the host hears of the edits once per frame (advancedEditor.ts onChange). */
  void flush();

  /** editor.ts setReadOnly: while a purchase is pending nothing can be edited. */
  void setReadOnly(bool on);

  /** editor.ts render: the cards are made again; errors and costs stay only if the structure is unchanged. */
  void render(bool keepMarks, base::Null<std::string> focusKey, double now);

  /** editor.ts changed: after every edit; `key` names the field, `record` is false for undo and redo themselves. */
  void changed(base::Null<std::string> key, bool record, double now);

  /** editor.ts structural. */
  void structural(base::Null<std::string> focusKey, base::Null<std::string> notice, double now);

  /** editor.ts showNotice. */
  void showNotice(std::string text, double now);

  /** editor.ts restore: the definition an undo or redo gave back. */
  void restore(base::Null<base::Ref<sim::ProgramDef>> def, std::string what, double now);

  /** The flash the browser gave a card after a change (editor.ts flash, and the class `ed-new` of a new card). */
  void flash(std::string path, bool fresh, double now);

  /** editor.ts add: a new block with values that fit where it goes. */
  void add(std::string path, std::string slot, std::string id, double now);

  /** editor.ts add's querySelector: the first setting below a card whose control is a field or a select that can be used. */
  base::Null<base::Ref<FirstFieldResult>> firstField(base::Json value, std::string path);

  /** editor.ts remove. */
  void remove(std::string path, double now);

  /** editor.ts move: the focus stays on the pressed arrow, or goes to the other one when that one is now disabled. */
  void move(std::string path, double delta, double now);

  /** editor.ts changeTypeOf. */
  void changeTypeOf(std::string path, std::string oldId, std::string newId, double now);

  /** editor.ts changeKind. */
  void changeKind(std::string id, double now);

  /** editor.ts describeChange: what a change of type moved and dropped, in one sentence. */
  base::Null<std::string> describeChange(base::Ref<TypeChange> r, std::string oldId, std::string newId);

  /** editor.ts numberControl, the field's `input` and `change` handlers: a legal value is taken as it is, any other number is clamped. */
  base::Null<double> taken(base::Ref<NumberDomain> o, double value);

  /** editor.ts paramRow, the enum's `disabled`: a select that offers no choice. */
  bool enumDisabled(base::Ref<sim::ParamSpecEnum> ps, base::Json cur);

  /** The node and the specification of a setting an intent names, or null when there is no such setting. */
  base::Null<base::Ref<SettingResult>> setting(std::string path, std::string param);

  /** editor.ts amountControl's domain of one scaling part. */
  base::Ref<NumberDomain> partDomain(std::string key, bool ratio);

 public:
  /** An intent of "The advanced Program editor" block (view/intents.h). Returns whether it was one. */
  bool intent(PlayerIntent i, double now);

 private:
  /** editor.ts setControl's `current`: the values of a set that are switched on. */
  base::Array<std::string> setValues(base::Ref<sim::ParamSpecSet> ps, base::Json v);

  /** editor.ts numberControl: what a slider with its number field shows for a domain. */
  editor_detail::Json numberFields(base::Ref<NumberDomain> o, std::string unit, double value);

  /** editor.ts paramRow: one setting with the control of its kind. */
  base::Ref<editor_detail::Param> paramOf(base::Ref<PlainNode> node, base::Ref<sim::BlockSpec> spec, std::string name,
                                          base::Map<std::string, std::string> inert);

  /** editor.ts acceptedBlocks as the add control and the type select show them. */
  editor_detail::Json choiceOf(base::Ref<sim::BlockSpec> b);

  /** editor.ts nodeCard with controls and slotSection: one card, then the cards below it, in display order. */
  void nodeCard(base::Array<base::Ref<editor_detail::Card>> out, base::Json value, std::string path, double depth,
                base::Null<base::Ref<editor_detail::Place>> place);

  /** editor.ts applyCosts: what each card adds to the price, and which is the dearest. */
  void applyCosts(base::Array<base::Ref<editor_detail::Card>> cards);

  /** editor.ts applyErrors: every message at the card and the field it names, the rest in the header or loose. */
  base::Ref<ApplyErrorsResult> applyErrors(base::Array<base::Ref<editor_detail::Card>> cards);

 public:
  /** The part `editor` (view/editor.h Editor): the list, and the Program being edited as cards in display order. */
  base::Ref<editor_detail::FrameResult> frame(double now);
};

}  // namespace cl::client
