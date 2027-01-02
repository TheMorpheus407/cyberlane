// The advanced Program editor: a form over a Program's tree of building blocks, generated from the blocks'
// specifications, so that every block can be edited without code of its own. What blocks exist, what a slot
// accepts, validation, the price of every part, undo and redo are the client's logic
// (packages/client/src/shop/advancedEditor.ts, editor.ts, editorModel.ts and its modules are the reference).
// The interface draws the cards and their controls and sends intents that name a card by its path in the tree.
#pragma once

#include "client/view/types.h"

namespace cl::view {

/** One Program of the build in the editor's list. */
struct EditorProgram {
  Text id;
  Text name;
  Text icon;
  Text iconTint;  // kinetic, tech, override or empty: tints the icon as on the action bar
  /** The Remove button: "Remove", "Remove · 120 CR" or a lock text; and whether it can be pressed. */
  Text remove;
  bool removable = false;
  Text error;
};

enum class ParamKind : std::uint8_t { Number, Enum, Bool, Key, Set, Amount };

/** An enum's placeholder ("Choose...", "<value> (not allowed)") is the option that is selected and not enabled. */
struct ParamOption {
  Text value;
  Text label;
  Text tip;
  bool selected = false;
  bool enabled = true;
};

/** One scaling part of an amount ("+ Compute ratio"). */
struct AmountPart {
  Text part;
  Text label;
  float value = 0.f;
  float min = 0.f, max = 1.f, step = 0.05f;
  bool percent = false;
  /** Set when the part does nothing in this place, with the reason. */
  Text inert;
};

/** One setting of a block. */
struct EditorParam {
  Text param;
  Text label;
  /** Shown under the grid while the row is hovered or focused: "<label>: <doc>". */
  Text hint;
  /** Tooltip of the label. */
  Text doc;
  ParamKind kind = ParamKind::Number;
  // Number, and the flat part of an Amount.
  bool optional = false;  // has an on/off box ("Use <label>")
  bool set = true;
  float value = 0.f;
  float min = 0.f, max = 1.f, step = 0.1f;
  enum class Scale : std::uint8_t { Linear, Log, Sqrt } scale = Scale::Linear;
  bool whole = false;    // whole numbers only
  Text unit;             // empty when `percent` is set
  bool percent = false;  // shares are shown as percent: value 0.35 reads 35 %
  // Enum, Set.
  List<ParamOption> options;
  // Bool.
  bool on = false;
  // Key.
  Text text;
  // Amount.
  Text amountSummary;  // "70 + 60% Compute"
  List<AmountPart> parts;
  /** The setting does nothing in this combination: it is folded under "Not in effect here", with the reason. */
  Text inert;
  bool error = false;
};

struct BlockChoice {
  Text block;
  Text label;
  Text category;  // heading in the add menu
  Text summary;
  bool partial = false;
};

/** A slot of a block: a place its child blocks hang in. */
struct EditorSlot {
  Text slot;
  Text title;
  Text doc;
  bool required = false;  // required and empty: tagged
  /** The paths of the child cards, in order (the cards themselves are in EditorDraft::cards). */
  List<Text> children;
  /** What can be added here; one entry: the button reads `addLabel`, several: "+ Add" opens a menu grouped by category. */
  List<BlockChoice> accepts;
  Text addLabel;       // "+ Add charge bank"
  bool plain = false;  // the slot's head is not shown
  Text error;
  /** The slot holds something that is not a list of blocks ("This should be a list of blocks."), with a Clear button. */
  Text broken;
};

/** The kinds of blocks that have a colour of their own. */
enum class BlockKind : std::uint8_t { Other, Delivery, Effect, Action, Condition };

/** One block of the tree as a card. */
struct EditorCard {
  Text path;  // "root", "root.do[0]", "root.do[0].onHit[1]"
  int depth = 0;
  Text title;                         // the block's label; the root reads "Activation: <label>"
  Text category;                      // what is shown: "Delivery", "Effect", "Action", "Condition", ...
  BlockKind kind = BlockKind::Other;  // the card's edge colour
  bool partial = false;
  Text partialTip;
  Text summary;
  /** The price of this part: "+120 CR" or "-40 CR"; `dearest` marks the most expensive part. */
  Text cost;
  bool cheaper = false;
  bool dearest = false;
  List<Text> errors;
  List<EditorParam> params;
  List<EditorSlot> slots;
  // The head's controls (not on the root).
  List<BlockChoice> changeTo;  // other blocks of the same category
  bool inList = false;         // stands in a list: the move buttons are shown at all
  bool canMoveUp = false;
  bool canMoveDown = false;
  bool canRemove = false;
  Text removeTip;  // "Required; change its type instead"
  /** An entry the server does not know or that is not a block: the card is only this text and Remove. */
  Text unknown;
};

/** The Program being edited. */
struct EditorDraft {
  Text id;
  Text name;
  List<ParamOption> kinds;  // "Active cast", "Passive Daemon", "Channelled cast", "Toggle state"
  float proc = 0.f;         // on-hit strength, 0..1 in steps of 0.05
  bool procInert = false;
  Text procHint;
  Text nameError;
  Text procError;
  List<Text> headerErrors;
  bool canUndo = false;
  bool canRedo = false;
  /** A notice above the form ("Undone.", the report of a type change); closes on click or after 7 s. */
  Text notice;
  Seconds noticeAt = 0;
  /** "1 problem is marked in red below." and the messages that belong to no card. */
  Text problems;
  List<Text> looseErrors;
  /** The tree, flattened in display order. */
  List<EditorCard> cards;
  /** The install button: "Install · 340 CR", "Installed", "Check marked blocks" or a lock text. */
  Text install;
  bool installable = false;
  Text installError;
  /** The card that flashes after the last change: 0.9 s in its edge colour when new, 0.65 s gold when moved or retyped. */
  Text flashPath;
  bool flashNew = false;
  Seconds flashAt = 0;
  bool readOnly = false;  // while a purchase is pending
  /** The path of the card and the name of the field that should take the focus after the last change; empty for none. */
  Text focusPath;
  Text focusField;
};

struct Editor {
  List<EditorProgram> programs;
  bool canAdd = false;
  EditorDraft draft;  // valid while Shop::view is EditorProgram
};

}  // namespace cl::view
