// The shop as the interface shows it: the character sheet with its three panels of rows, the checkout's state, and
// build orders. Prices, previews, locks, wording, which rows exist and in which order are the client's logic
// (packages/client/src/shop/sheetModel.ts, sheetProgramView.ts, sheetPairs.ts, sheetEffects.ts, characterModel.ts,
// purchase.ts, sheetNav.ts; presets/orderModel.ts, autoBuy.ts, menuModel.ts are the reference). The interface
// draws rows by their kind and sends intents that name a row by its key; it never builds a purchase itself.
// The advanced Program editor is editor.h.
#pragma once

#include "client/view/types.h"

namespace cl::view {

/** One side of a row's step buttons: what a click on + or - would do. */
struct Step {
  bool exists = false;
  float price = 0.f;  // cost of the step up; for a step down: the refund
  /** Credits missing for it; 0 when affordable. */
  float missing = 0.f;
  /** Why it cannot be taken right now, worded ("Return to base", "Pending", "Need 120 CR", "Locked for 6s after use"); empty when it can. */
  Text lock;
  /** A live sell lock: seconds left, shown in place of the button's text. */
  float lockedSeconds = 0.f;
  /** The button's tooltip, worded ("Weapon · 60 -> 64 · 120 CR"). */
  Text tip;
  /** A step down that sells or removes the whole thing (the button reads as a sell). */
  bool sells = false;
  /** The small text that pops under the button on hover: "Refund 80"; empty for none. */
  Text pop;
};

struct Pips {
  int total = 0;
  int filled = 0;
  int tier = 0;  // above 0: filled pips are gold, the rest blue
};

/** What the last purchase left on a row: a flash and a badge, or an error under it. */
struct RowNotice {
  enum class Kind : std::uint8_t { None, Buy, Sell, Error } kind = Kind::None;
  Text text;       // "+120 CR", "-80 CR", "Done", or the error
  Seconds at = 0;  // display clock; the flash lasts 1.4 s, the badge 1.7 s
};

/** The card shown while a row is hovered or focused (sheetInspector.ts). */
struct Inspector {
  Text title;
  Text badge;
  Text summary;
  Text counterplay;  // empty when there is none
};

enum class RowKind : std::uint8_t {
  GroupHeader,     // a body stat group: label, count, open or closed
  Stat,            // a body stat: icon, name, level, pips, now -> next, price, - and +
  EmptySlot,       // an empty Program slot: key, "+", price of the cheapest starter
  FamilyBar,       // chips of the families in a drawer; `choices` holds them
  FamilyHeading,   // a family's heading inside a drawer: icon, label, count
  Starter,         // a Program or passive on offer: image, name, facts, price, +
  Equipped,        // an equipped Program or passive: key, image, name, level, pips, summary, price, - and +
  Innate,          // the Uplink: not for sale
  SelectorStrip,   // the row of selector pills of a Program; its children are Selector rows
  Selector,        // one pill: icon, label, value; opens a tray
  SelectorOption,  // one choice in an open tray: tile, label, summary, price delta, the take button
  SectionTitle,    // "Recharge (2)" and the like, with an optional toggle text on the right
  RechargeSource,  // a recharge source: tile, name, value, price, - and +, remove
  Effect,          // an effect block's header: tile, name, summary, price, - and +
  StepRow,         // a parameter or scaling row: tile, name, readout, price, - and +
  Removal,         // "remove block" row: tile, name, refund text, - only
  Choice,          // a row of an add list (effect, recharge source, scaling, tuning): name, value, price, +
  Actions,         // the action line of an expanded Program; `choices` holds its buttons
  Search,          // a small search box inside a list ("Find a scaling stat...")
  Note,            // a line of text ("No matching Programs.")
};

/** A button or chip inside a row (family chips, action-line buttons, the remove button). */
struct RowChoice {
  Text id;
  Text label;
  Text tip;
  Text pop;
  bool selected = false;
  bool enabled = true;
  bool positive = false;  // drawn in the "pays back" colour (a sell)
  enum class Look : std::uint8_t { Button, Link, SubtleLink, Chip } look = Look::Button;
};

/**
 * One row of a panel. Panels are flat lists in display order; `depth` indents (0 = a top row, 1 = inside an open
 * Program or drawer, 2 = inside an effect or tray). Fields a kind does not use stay empty.
 */
struct ShopRow {
  /** Names the row in intents and survives redraws ("stat:weapon", "slot:2", "eff:needle:root.do[0]"). */
  Text key;
  RowKind kind = RowKind::Note;
  /** Indent; the browser nests up to five deep (a scaling choice inside a parameter of an effect of a Program). */
  int depth = 0;
  /** The inner list the row belongs to (a starter drawer, a tray, an add list): such a list has its own height
      limit and scroll. Rows of one list follow each other and carry the same name; empty outside a list. */
  Text list;
  /** "atlas:<sheet>:<col>-<row>" (a cell of art/ui/gen/stats.webp or stats-extra.webp), "tile:<set>/<nn>" (a
      Program tile of art/icons/round16/tiles), "shop:<name>" (art/icons/shop/<name>.png), or empty. */
  Text icon;
  /** Program tiles: kinetic, tech, override, or empty for the untinted tile. */
  Text iconTint;
  Text hotkey;  // key cap of a slot
  /** Search rows: the placeholder. */
  Text name;
  Text sub;    // every second line: facts, hint, summary, "Click + to install"
  Text level;  // "Lv 3"
  Pips pips;
  Text now;    // value now, worded; a Selector's current value
  Text next;   // value after the step up; "Max" when there is none; empty when the row shows no arrow
  Text price;  // worded price column ("120", "Max", "0", "+40")
  enum class PriceLook : std::uint8_t { Coin, Plain, Refund } priceLook = PriceLook::Coin;
  bool priceDimmed = false;
  bool compact = false;  // a selector pill of the secondary strip
  bool scaling = false;  // a scaling row: its name in the accent colour
  /** Tooltip of the row's name or readout; empty for none. */
  Text tip;
  Step up;
  Step down;
  bool expandable = false;
  bool expanded = false;
  /** The row can be given the keyboard cursor; one row at a time has it. */
  bool navigable = false;
  bool active = false;
  List<RowChoice> choices;
  RowNotice notice;
  Inspector inspector;
  /** A small label on the right: "Innate"; a group's or family's count; a section's toggle text ("+ add source (3)"). */
  Text tag;
  Text query;  // Search: the text as typed
};

enum class CheckoutPhase : std::uint8_t { Idle, Quote, Commit };

/** The footer's status line (purchase.ts, Checkout). */
struct Checkout {
  CheckoutPhase phase = CheckoutPhase::Idle;
  Text message;
  bool bad = false;
};

/** The figure and the wallet on the left of the shop. */
struct ShopHero {
  Text figure;  // figure id: stage painting art/ui/gen/stages/<figure>.webp
  Text name;
  float artScale = 1.f;  // 1 + 0.015 x chassis level
  Text chassis;          // "Chassis 0.65 m · +120 HP"; empty at level 0
  Text credits;
  /** The pill over the wallet after a purchase: "+120" or "-80", shown 1.5 s. */
  Text delta;
  bool deltaGain = false;
  Seconds deltaAt = 0;
};

enum class ShopView : std::uint8_t { Sheet, EditorList, EditorProgram };

struct OrderEntry {
  Text id;
  Text label;
  Text detail;
  Text cost;                 // "120 CR", "40 CR back", "—"
  Text total;                // running total
  Text problem;              // "Not bought: <reason>."; empty when the entry is valid
  bool furtherCopy = false;  // buys one more copy of a Program the order holds already
  bool waiting = false;      // a repeat that waits for the player's word ("Keep as a second copy")
};

struct PresetRow {
  Text id;
  Text name;
  Text meta;  // "Any Operative · 12 entries · in use"
  Text warning;
  bool inForce = false;
};

/** The "Build orders" tile of the menu (menuModel.ts, menuPanel.ts). */
/** A build order written out for a file or the clipboard, after OrderExport; `serial` counts up with each. */
struct OrderOutgoing {
  std::uint32_t serial = 0;
  bool toFile = false;
  Text fileName;  // "<name>.build-order.json"
  Text text;
};

struct BuildOrders {
  /** The figure the chooser is for (OrderChoose names it). */
  Text figure;
  OrderOutgoing outgoing;
  Text note;
  Text intro;
  Text chooserLabel;        // "Auto-buy for LUX"
  List<RowChoice> chooser;  // "Off: buy by hand" and the presets that fit
  List<PresetRow> rows;
  bool canAdd = false;
  Text status;
  Text storage;
};

/** The build-order editor: the shop's sheet with endless Credits, and the order it records (presets/editorView.ts). */
/** While it is open, Shop::open is set, Shop::access reads "Endless Credits" and Shop::canShop is true. */
struct OrderEditor {
  bool open = false;
  Text name;
  List<RowChoice> figures;  // "Any Operative" and the Operatives
  List<OrderEntry> entries;
  Text emptyText;
  Text footer;  // "12 entries · 3,400 CR"
  Text message;
};

struct Shop {
  bool open = false;
  ShopView view = ShopView::Sheet;
  bool canShop = false;
  /** "Shop open" or "Return to base or buy while offline". */
  Text access;
  Text query;
  ShopHero hero;
  // The sheet's three panels.
  List<ShopRow> body;
  List<ShopRow> programs;
  List<ShopRow> passives;
  Checkout checkout;
  /** The auto-buy button of the top bar: "Auto-buy 3/12 · pause"; empty without a build order in force. */
  Text autoBuy;
  bool autoBuyPaused = false;
  bool autoBuyDone = false;
  Text autoBuyTip;
  /** The HUD's shop button glows: something can be afforded right now. */
  bool affordable = false;
};

}  // namespace cl::view
