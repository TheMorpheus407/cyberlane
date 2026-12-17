# The shop, the Program editor, build orders

Sheet for the files of `CyberlaneUI/Private/Shop/`. Conventions: `../README.md` and `../UI.md`. The files rest on this
sheet, `UI.md`, and the view headers `native/client/view/shop.h`, `editor.h`, `intents.h`, `types.h`. The reference
is the browser client (`C/` = `packages/client/src/`): `C/shop/*`, `C/presets/*`, `C/ui/shop*.css`,
`C/ui/presets.css`, `C/shop/editor.css`. Every number and string needed is here.

Strings in this sheet are of two sorts. Strings in a table column or sentence marked **view** are examples of what
the view carries at run time (a still is judged against them). Strings marked **chrome** are fixed labels of the
window itself; where they come from is an open point (see "Missing in the view", item 1).

## How sizes are given

The browser's sizes are fluid. A size is written as its CSS rule followed by its value at 1920 × 1080 in
brackets: `clamp(27, 2.05 vw, 35) [35]`. `vw` is 1 % of the viewport width (19.2 px at 1920), `vh` 1 % of the
viewport height (10.8 px at 1080). `clamp(a, x, b)` is x held between a and b. A widget uses the rule through
`FCyberlaneUiScale::Clamp(min, share, max)`; the bracket is for the still. A plain number is CSS pixels at every
viewport size. Percentages are of the parent box unless said otherwise.

Two breakpoints change fixed values:
- viewport height ≤ 860 px: a stat row's padding is 1 px 5 px, the stat icon 19 px, the step buttons of a stat row
  19 px high, the + glyph 11.5 px with line height 0.82, the missing-Credits figure 7.5 px, the gap between body
  groups 1 px, a group header at least 14 px high with padding 0 4 px, a stat's hint line 8 px.
- viewport width ≤ 1080 px: the centring padding is 36 px 24 px and the window's left column is 204 px.

### Colours and fonts used in this sheet
Named by the browser's token; `ui/tokens.md` carries them into `FCyberlaneUiStyle`.

| Token | Value | Token | Value |
|---|---|---|---|
| ink | #eef1fb | ink-2 | #aab4d2 |
| ink-3 | #8390b5 | accent | #a8dcff |
| accent-dim | #3b5f86 | accent-wash | rgba(168,220,255,0.10) |
| gold | #ffd34d | ok | #7be0a2 |
| warn | #ffb347 | bad | #ff6b6b |
| bad-wash | rgba(255,107,107,0.10) | void | #05070d |
| bg | #0a0e1a | panel | #10162a |
| raised | #182039 | hover | #212c4d |
| line | #2a3557 | line-strong | #4a5a8c |
| terminal-blue | #73daf1 | hud-raised | #131f30 |
| shop-rim | #4eb8df | shop-rim-hi | #70daf9 |
| shop-rim-soft | rgba(102,216,252,0.32) | shop-panel-rim | #317da8 |
| shop-line | #265c84 | shop-line-soft | rgba(48,108,150,0.42) |
| shop-inset | rgba(5,15,28,0.90) | shop-row-hover | rgba(52,124,174,0.22) |
| shop-drawer-bg | rgba(4,14,28,0.74) | glow-gold | 0 0 12 px rgba(255,211,77,0.6) |

Gradients: `shop-frame` = linear 148°: #7be3ff, #2c7ba8 at 38 %, #1d577c at 62 %, #68d6f7. `shop-win-bg` = linear
168°: rgba(13,37,64,0.96), rgba(7,21,39,0.97) at 52 %, rgba(8,25,46,0.97). `shop-panel-bg` = linear 180°:
rgba(10,31,54,0.86) to rgba(6,19,36,0.92). `shop-backdrop` = radial ellipse at the centre: rgba(4,12,24,0.36) to
rgba(2,7,15,0.68). `gold-fill` = linear 165°: #5d4c1f, #2c2a1f at 58 %, #473916. `minus-fill` = linear 165°:
#153452 to #0b1f35. `terminal-cell` = linear 135°: #142e47, #0b2037 at 38 %, #0b1a2d at 86 %, #132941.
`terminal-edge` = inset 0 1 0 #6b91a7, inset 1 0 0 #314d67, inset −1 −2 0 #030c16. `gold-well` = linear 160°:
#4b493a, #1d2c38 at 45 %, #111e2b at 78 %, #443a25.

Fonts: text is the text family (Inter) at weight as given; "mono" is the monospace family (JetBrains Mono);
"display" is the display family (Inter Black Italic for Arial Black). Numbers marked "tabular" use tabular
figures. The base of the shop is 14 px with line height 1.3. The ease of every transition is
cubic-bezier(0.2, 0.8, 0.2, 1) unless another is named.

Shared control looks (from `Common/`, used where a section says "default button", "default field"): a default
button is at least 30 px high, padding 0 12 px, 12 px weight 600, ink on raised with a 1 px line border, square
corners; hover: hover fill, line-strong border; pressed: panel fill, moved down 1 px; disabled: ink-3 text,
transparent fill, line border. Modifiers: `small` 24 px high, padding 0 8 px, 11 px; `ghost` transparent fill and
border, ink-2 text (hover: raised fill, line border, ink); `danger` bad text, border rgba(255,107,107,0.5),
transparent (hover: bad-wash fill, bad border); `primary` accent fill with a 6 px cut at the top right,
text #06101c weight 800, upper case, letter spacing 0.06 em (hover fill #d2ecff; disabled raised fill, ink-3
text). A default field is 30 px high, padding 0 8 px, 12 px, ink on bg with a 1 px line border (hover
line-strong, focus accent). A check box is a 14 px square, bg fill, line-strong border; on: accent fill and
border with a 2 px bg frame inside. A slider is 16 px high with a hairline track (line-strong), the part left of
the handle in accent, an 8 × 16 px accent handle (hover #d2ecff; disabled ink-3 on line). The keyboard focus ring
inside the shop is a 2 px accent outline drawn 2 px inside the element.

---

## ShopWindow.cpp

Screen registrant `Shop`, layer 20, shown while `Shop::open`. Draws the overlay, the shell, the top bar, the hero,
the footer, and switches the middle between the sheet (`ShopView::Sheet`) and the editor (`EditorList`,
`EditorProgram`). Also hosts the build-order editor's variant (see `OrderEditor.cpp`).

### Overlay and centring
- The overlay fills the viewport, takes the pointer, and is filled with `shop-backdrop`. The HUD stays visible
  around the window.
- The window is centred in a box with padding `clamp(46, 7.2 vh, 84) [77.76]` top and bottom and
  `clamp(56, 6.4 vw, 132) [122.88]` left and right.
- Show and hide are instant.

### The shell
- Size: width `min(available, 1590) [1590]`, height `min(available, 908) [908]`.
- The shell is an octagon: all four corners are cut at 45° by `clamp(10, 0.86 vw, 18) [16.51]`. It is filled with
  `shop-frame`; 2 px of it show as the frame. Around it a glow 0 0 20 px rgba(72,206,255,0.28) and a drop shadow
  0 22 px 54 px rgba(0,0,0,0.8).
- Inside the 2 px sits the window, the same octagon [1586 × 904], filled with `shop-win-bg`, with an inner 1 px
  line rgba(96,214,250,0.34) and an inner glow 0 0 36 px rgba(52,186,240,0.16). Content is clipped to the octagon.

### The window grid
- Padding: top `clamp(9, 1 vh, 15) [10.8]`, left and right `clamp(12, 1.15 vw, 19) [19]`, bottom
  `clamp(7, 0.8 vh, 12) [8.64]`.
- Two columns: left `clamp(232, 23.6 % of the content width, 358) [358]`, right the rest [1175]. Column gap
  `clamp(9, 0.9 vw, 15) [15]`.
- Three rows: top bar (its own height), middle (the rest), footer (its own height). Row gap
  `clamp(4, 0.5 vh, 7) [5.4]`.
- Left column, all three rows: the hero. Right column: top bar, sheet grid, footer.
- In the editor views (`EditorList`, `EditorProgram`) there is one column: the hero and the search field are
  hidden, the top bar, the editor and the footer span the full width.

### Top bar
A row at least `clamp(24, 2.6 vh, 30) [28.08]` high, items centred vertically, gap 8. Left to right:

1. **Search** (not in the editor views). Takes the free width, at least 150, at most 320. A field at least
   `clamp(22, 2.5 vh, 28) [27]` high, padding 0 26 px 0 9 px, fill shop-inset, 1 px shop-line border, radius 3,
   ink text `clamp(11, 0.74 vw, 13) [13]`. Focus: border terminal-blue and a 1 px ring rgba(115,218,241,0.35).
   Placeholder (chrome): `Filter stats, programs, effects, descriptions…`. Text: `Shop::query`. Every change sends
   `ShopSearch{text}`. Inside its right edge (4 px in) a clear button, 20 × 20, no border or fill, `×` 14 px ink-2
   (hover ink), tooltip (chrome) `Clear filter`; shown only while the text is not empty; a click sends
   `ShopSearch{""}` and puts the focus into the field.
2. **Access label**, pushed to the right (everything from here on is right-aligned as a group). A 7 px dot, gap 6,
   then `Shop::access` in upper case, `clamp(10, 0.72 vw, 12) [12]`, weight 700, letter spacing 0.08 em, one
   line. `Shop::canShop` true: text accent, dot ok with a glow 0 0 6 px ok; view text `Shop open`. False: text
   and dot warn, glow warn; view text `Return to base or buy while offline`.
3. **Auto-buy button**, only while `Shop::autoBuy` is not empty. The editor-link look (below), at most 34
   characters wide, cut with an ellipsis. Label `Shop::autoBuy`; view texts: `Auto-buy 3/12 · pause`,
   `Auto-buy 3/12 paused · resume`, `Auto-buy complete`. `Shop::autoBuyPaused`: border and text warn.
   `Shop::autoBuyDone`: disabled. Tooltip `Shop::autoBuyTip`; view texts:
   `Build order <name>: paused, nothing is bought for you`,
   `Build order <name>: the next entries are bought whenever you can pay for them here`. Click: `AutoBuyToggle{}`.
4. **Editor button** (editor-link look): at least `clamp(24, 1.9 vw, 30) [30]` high, padding 0 10 px, fill
   shop-inset, 1 px shop-line border, radius 3, ink-2 text `clamp(11, 0.74 vw, 12) [12]` weight 650; hover:
   border terminal-blue, ink text, fill hud-raised. Label (chrome): `Advanced editor` in the sheet view,
   `‹ Back to sheet` in both editor views. Click: `EditorOpen{open = (view == Sheet)}`.
5. **Close**: a square `clamp(26, 2 vw, 32) [32]`, 1 px shop-rim border, radius 3, fill `terminal-cell` with
   `terminal-edge`, `×` in accent at `clamp(16, 1.25 vw, 21) [21]`; hover: border terminal-blue, ink. Tooltip
   (chrome, with the key's name from the bindings): `Close (P)`. Click: `ShopToggle{false}`.

### The hero column
A card over the full height of the window's content: 1 px shop-rim-hi border, radius 4, fill linear 180°
#163b7a, #1c4c92 at 16 %, #071426; inner 1 px line rgba(124,224,255,0.24), outer glow 0 0 14 px
rgba(56,188,244,0.14). Content is clipped. Back to front:

- **Stage image.** `art/ui/gen/stages/<ShopHero::figure>.webp` (1920 × 1080; figures: lux, hush, magpie, halo, afk,
  oma, opal, volty, mvp, sudo). It fills the area from 5.5 % below the card's top to its bottom, scaled to cover,
  with the picture's point (15.8 %, 36 %) held at the same point of the area. The top 10 % of that area fades in
  from transparent. Scale: `ShopHero::artScale` (1 + 0.015 per chassis level, at most 1.225 at level 15) about
  the point (50 %, 18 %) of the area; a change of the scale runs over 220 ms. No painting for the figure: the
  figure's portrait, scaled to cover, anchored at the top centre, no scaling by chassis.
- **Top shade**: the upper 16 % of the card, rgba(13,38,82,0.55) to transparent.
- **Bottom shade**: the lower 20 %, from the bottom rgba(4,12,24,0.9), rgba(5,13,25,0.32) at 60 %, transparent.
- **Caption**, top left, padding `clamp(7, 0.85 vh, 13) [9.18]` top, `clamp(11, 1 vw, 18) [18]` sides; text
  shadow 0 2 px 14 px rgba(2,6,14,0.94); does not take the pointer.
  - Label (chrome) `Operative`: upper case, `clamp(9.5, 0.72 vw, 13) [13]`, weight 750, accent, letter spacing
    0.24 em.
  - Name `ShopHero::name` (view: `LUX`): display family, weight 900, `clamp(36, 3.4 vw, 62) [62]`, line height
    0.94, upper case, letter spacing −0.04 em, ink.
- **Bottom block**, at the card's bottom, margin `clamp(7, 0.8 vh, 12) [8.64]` on all sides, a column with gap 5:
  - **Chassis badge**, left-aligned, only while `ShopHero::chassis` is not empty: padding 2 px 8 px, radius 3, fill
    rgba(6,20,38,0.9), 1 px shop-rim border, accent text `clamp(10, 0.72 vw, 11.5) [11.5]` weight 750 tabular,
    letter spacing 0.04 em, shadow 0 2 px 10 px rgba(0,0,0,0.55). View: `Chassis 0.65 m · +120 HP`.
  - **Credits box**, full width: padding `clamp(6, 0.7 vh, 10) [7.56]` × `clamp(10, 0.9 vw, 15) [15]`, fill
    rgba(6,18,33,0.92), 1 px shop-rim-hi border, radius 4, inner top line rgba(148,191,211,0.34), shadow
    0 4 px 16 px rgba(0,0,0,0.56). A row with gap `clamp(6, 0.6 vw, 10) [10]`: the Credit coin at
    `clamp(22, 1.65 vw, 28) [28]`; the label (chrome) `Credits` in ink-2 `clamp(12, 0.88 vw, 15) [15]` weight
    600; at the right end `ShopHero::credits` (view: `1,240`, grouped with commas) in gold
    `clamp(20, 1.75 vw, 30) [30]` weight 800 tabular, line height 1.
  - **Delta pill**, above the credits box: its right edge 12 px in from the box's right edge, its bottom 5 px
    above the box's top. Padding 2 px 7 px, radius 3, 11 px weight 800 tabular, text `ShopHero::delta` (view:
    `+120`, `-80`). `deltaGain` true (a sale): fill rgba(12,38,28,0.94), 1 px ok border, ok text. False (a
    purchase): fill rgba(42,34,14,0.94), 1 px gold border, gold text. Timing by the display clock: from
    `deltaAt` the pill fades in over 200 ms (opacity 0 to 1, rising 4 px); at `deltaAt` + 1.5 s it fades out over
    200 ms. For the same 1.5 s the credits box is pulsed: border gold with a glow 0 0 14 px rgba(255,211,77,0.45)
    for a purchase, border ok with a glow 0 0 14 px rgba(123,224,162,0.45) for a sale; the box's border and
    shadow change over 180 ms. A new `deltaAt` restarts both. While `delta` is empty, no pill is drawn (the
    browser drew an empty one; see the faults).

### Footer
A row under the right column (full width in the editor views), at least 15 px high, padding 1 px 2 px 0, both
ends justified, gap 12.
- Left, the status line: `Checkout::message`, `clamp(10.5, 0.7 vw, 12) [12]` weight 600, accent; `Checkout::bad`:
  bad. At least 14 px high also when empty. View texts: `Buying Needle…`, `Selling Needle…`,
  `Needle installed on Q · 120 CR`, `Weapon installed · 60 CR`, `Needle sold · +96 CR`,
  `Purchase refused by the server.`, `No purchase confirmation. Check your connection.`,
  `Server price is 130 CR. Select again to buy.`, `Server refund is 80 CR. Select again to sell.`,
  `Return to your base or buy while offline.`, `This Program was used recently and is still locked for sale.`,
  `Not enough Credits for the server price.`, `Price changed. Try again for a fresh quote.`,
  `Your build changed. Try that step again.`, `That change is not valid for your current build.`,
  `Could not apply change.`
- Right, the hints (chrome), one line, ink-3 `clamp(9.5, 0.64 vw, 11) [11]`:
  `↑↓ Navigate · + / − Step · / Filter · Esc Close`

### The sheet grid
The middle of the right column in the sheet view: two columns in the ratio 1.12 : 0.96 with a gap
`clamp(8, 0.85 vw, 14) [14]` ([625] and [536] wide).
- Left: the **Body** panel (`Shop::body`), full height.
- Right: a column with gap `clamp(8, 0.8 vw, 12) [12]`: the **Programs** panel (`Shop::programs`) above the
  **Passives** panel (`Shop::passives`). The gap between them is the grip of the split.
- **The split between Programs and Passives** (`SheetSplit.cpp`: the Passives panel was too small to plan in, so
  its size is the player's to set). The two panels share the column's height without the gap in the ratio
  (1 − s) : s, where s is the Passives panel's share: 0.5 until the player chooses another. The browser's rule (the
  ratio 1.48 : 0.76, and a Passives panel that took only its rows' height, at most 34 % of the column, while a
  Program was open) is gone: an opened Program scrolls inside the Programs panel and never moves the split.
  - The grip fills the gap. Idle it shows a pill 56 × 4, radius 2, shop-panel-rim, in its middle; under the pointer
    the pill is 88 wide in shop-rim-hi with a 1 px shop-rim-soft line over the gap's whole width; while dragged the
    pill is accent. The system pointer over it is the up-down resize arrow. Tooltip (chrome):
    `Drag to give Programs or Passives more room · double-click for the default`.
  - A left press takes the grip; it follows the pointer until the release, keeping the distance at which it was
    taken. Neither panel becomes lower than the least panel, `clamp(150, 16.5 vh, 212) [178.2]`, or 0.3 of the
    shared height where that is less (its head and three rows). A double click puts s back to 0.5.
  - s is kept at the release (and when the grip loses the pointer otherwise) in the game's user settings,
    `GameUserSettings.ini`, section `CyberlaneInterface`, key `ShopPassivesShare`; the default is kept as no entry.
    A stored value outside 0.1 to 0.9 or no number counts as none. The match's shop and the build-order editor
    use the same share. A viewport too low for the stored share shows the nearest allowed one and stores nothing.
  - The passives' add drawer (`drawer:passives`) has no fixed height limit in this panel: its list is as high as
    what the panel shows minus `clamp(64, 6 vh, 78)` (the drawer's toggle and its family chips), at least
    `clamp(90, 8 vh, 104)`, so that the whole drawer stands in the panel at any share.
- The inspector (`Inspector.cpp`) floats over this grid.

Each panel is a `SheetPanel` (next section) with a title (chrome) `Body`, `Programs`, `Passives` and a section
icon (see "Icons").

### Keyboard at window level
- **Open and close.** The shop key (binding `shop`, default P) toggles: `ShopToggle{}`; Escape closes:
  `ShopToggle{false}`. While the shop is open both are taken before anything else of the game sees them. The
  shop key is ignored while a text field has the focus (any text field; the browser exempted only the search
  fields, see the faults). Escape closes the editor's add menu first if one is open (see `EditorAddMenu.cpp`),
  the shop otherwise. In the build-order editor Escape closes that editor (`OrderClose{}`).
- **Focus.** On opening, the focus goes to the close button and the view is the sheet (the client sets
  `Shop::view`). On closing, a held step button is released, the inspector hides at once, and the focus returns
  to where it was.
- **Tab** cycles through the enabled, visible controls of the window (buttons, fields, selects, folds) in
  reading order; from the last it goes to the first and with Shift from the first to the last. The focus never
  leaves the window.
- **Captured.** Space, Enter, Tab and every key the sheet or the editor handles do not reach the game. No game
  key acts while the shop is open (no cast, no move order, no camera pan).
- `/` anywhere in the sheet view outside a text field: focus into the search field with its text selected.
- Arrow Down in the search field: the cursor goes to the first row (`ShopNavigate{toStart = true}`).

---

## SheetPanel.cpp

One panel of rows: `SSheetPanel` with a title, a section icon, and a `List<ShopRow>`.

### Frame and head
- Panel: 1 px shop-panel-rim border, radius 5, fill `shop-panel-bg`; inner top line rgba(132,212,246,0.28), inner
  glow 0 0 24 px rgba(5,16,32,0.65), outer glow 0 0 12 px rgba(42,168,224,0.1).
- Head (fixed height by content): a row with gap `clamp(7, 0.6 vw, 10) [10]`, padding
  `clamp(4, 0.55 vh, 8) [5.94]` × `clamp(9, 0.85 vw, 14) [14]`, bottom line 1 px shop-rim, fill linear 180°
  rgba(24,62,96,0.55) to rgba(10,29,49,0.38). The section icon `clamp(20, 2.4 vh, 28) [25.92]`, then the title
  in ink `clamp(14, 1.15 vw, 20) [20]` weight 750, letter spacing −0.02 em.
- Body: a vertical scroll area, padding `clamp(3, 0.35 vh, 6) [3.78]` × `clamp(6, 0.6 vw, 10) [10]`. Thin scroll
  bar: thumb shop-rim on rgba(4,14,28,0.55). The wheel does not scroll what lies behind when an end is reached.

### Laying rows out by depth
The list is flat and in display order. A row is drawn by the widget of its kind (the `Row*.cpp` files) at the
full width of its container. Containers are made by the panel from `depth` and the kinds; a row's parent is the
nearest earlier row with a smaller depth.

| Children of | Container around the children |
|---|---|
| an `Equipped` row with `expanded` | The row and its container together form a block: 1 px shop-line border, radius 4, fill rgba(11,30,50,0.45), 3 px below it; the row's bottom line turns shop-line. The children sit in a **drawer**: padding 2 px 6 px 4 px `clamp(12, 1 vw, 18) [18]`, fill shop-drawer-bg, top line 1 px rgba(72,168,214,0.28), left line 2 px shop-rim, radius 0 0 3 3, margin 0 3 px 3 px. |
| an `EmptySlot` row with `expanded`, or the passives' add toggle (an `Actions` row at depth 0) | The same drawer with 4 px top padding; no block border. 3 px below. |
| an `Effect` row with `expanded` | Block: fill rgba(8,24,42,0.62), 1 px border rgba(56,130,174,0.52), radius 3, margin 3 px 0; the row's bottom line turns rgba(56,130,174,0.42). Children in padding 2 px 4 px 4 px 12 px, left line 2 px shop-rim-soft, margin 0 2 px 2 px 6 px. A closed effect has margin 2 px 0. |
| a `StepRow` (its scaling rows, its scaling toggle and list) | Padding-left 14, left line 1 px shop-line-soft, margin 1 px 0 2 px 6 px. |
| a `SectionTitle` or an `Actions` row at depth ≥ 1 (an add list: recharge sources, effects, tuning) | Padding-left 6, margin-top 3, left line 1 px shop-line-soft. |

Runs that form a box of their own, whatever their parent:
- **Selector strip.** The `Selector` rows that follow a `SelectorStrip` row are laid out inside it side by side
  (see `RowSelector.cpp`). Strips and the trays after them form a section with 3 px padding and margin below and
  a bottom line 1 px shop-line-soft.
- **Tray.** A `SectionTitle` directly followed by `SelectorOption` rows, and those rows, form a tray: margin-top
  4, padding 4 px 5 px, radius 3, fill rgba(4,13,25,0.92), 1 px shop-rim border, at most
  `clamp(140, 24 vh, 240) [240]` high with its own thin scroll bar.
- **Recharge section.** A `SectionTitle` followed by `RechargeSource` rows: 3 px padding and margin below, bottom
  line 1 px shop-line-soft.
- **Family groups.** Between a `FamilyHeading` and the next one: 4 px above every heading but the first.
- **Inner lists with their own scroll** (the browser's): the list of a starter drawer and of an add-effect list
  (after the `FamilyBar`): at most `clamp(180, 32 vh, 340) [340]` high (the passives' add drawer follows its
  panel's height instead: "The split between Programs and Passives"); a recharge
  add list: at most `clamp(130, 20 vh, 200) [200]`; a scaling list (after its `Search` row): at most
  `clamp(90, 17 vh, 180) [180]`, its `FamilyHeading` rows stay stuck to the list's top with a shop-inset fill.
  The flat list does not mark where such a list ends other than by depth and kind; see "Missing in the view",
  item 4.
- Body groups: 2 px between a group's last row and the next `GroupHeader`.

### Row identity, scroll and focus across updates
- A row's widget is kept by `ShopRow::key`. A new frame updates the widgets in place: a row whose key is still
  there keeps its widget, its hover, its keyboard focus (also the focus on a button or field inside it, and the
  caret and selection of a field) and its running animations. Nothing is rebuilt because Credits changed; only
  the price's dimming, the buttons' states and the missing-Credits figures follow.
- The panel's scroll offset and every inner list's offset are kept across updates. An inner list jumps to its
  top only when the player changed its filter: after the panel sent `ShopRowChoice` for a chip of the
  `FamilyBar` above it, or `ShopRowQuery` for the `Search` row above it.
- A row that is removed while it holds the focus hands the focus to the panel.

### The keyboard cursor
One row of the whole sheet has the cursor: the row with `ShopRow::active`. Only rows with `navigable` can have it.
The row with the cursor is the one that takes the keyboard focus of its panel (Tab enters a panel at that row).
A row with the keyboard focus is drawn with fill rgba(115,218,241,0.12) and a 2 px terminal-blue line inside its
left edge, plus the focus ring. When `active` moves to another row, that row takes the focus and is scrolled
into view by the smallest amount (in its inner list and in the panel).

Keys, handled while the focus is on a row or on a control inside a row, and never while a text field or a
select has the focus:

| Key | What it does |
|---|---|
| Arrow Down, Arrow Up | `ShopNavigate{delta = +1}`, `{delta = −1}` |
| Page Down, Page Up | `ShopNavigate{delta = +6}`, `{delta = −6}` |
| Home | `ShopNavigate{toStart = true}`; the list the row is in scrolls to its top |
| End | `ShopNavigate{toEnd = true}`; the list scrolls to its bottom |
| `+`, `=`, numpad + | If the row's `up.exists` and `up.lock` is empty: `ShopStep{row, up = true}`. Else, if the row is `expandable` and not `expanded`: `ShopRowToggle{row}`. Else nothing. |
| `-`, `_`, numpad − | If `down.exists` and `down.lock` is empty: `ShopStep{row, up = false}`. Else nothing. |
| Arrow Right | If `expandable` and not `expanded`: `ShopRowToggle{row}` |
| Arrow Left | If `expanded`: `ShopRowToggle{row}` |
| Enter, Space (focus on the row itself, not on a button in it) | If `expandable`: `ShopRowToggle{row}`; else as `+` |

In the browser the arrows, Page keys, Home and End moved inside the list the focused row was in (a panel's list,
or an inner list with its own scroll) and clamped at its ends; the client decides this from `ShopNavigate`.
A pointer press on a row gives it the cursor (see "Missing in the view", item 3).

### Search behaviour
The search field is in the top bar (`ShopWindow.cpp`); what it does to the rows is the client's. What a still
shows while a text is searched: body groups are all open and hold only matching stats; groups without a match
are gone; Programs whose own name does not match but which hold a match are expanded with only the matching
rows inside; the first empty slot with matching starters has its drawer open; the passives' add drawer is open
when a passive matches. The empty texts (view, `Note` rows): `No matching Body stats.`, `No matching Programs.`,
`No matching starters.`, `No matching passives.`, `No matching effects.`, `No matching stats.`; without a search
the passives panel can read `Program limit reached.`

---

## The rows

### Which browser row is which `RowKind`

| Browser row (class) | `RowKind` | File |
|---|---|---|
| body group header (`group-toggle`) | `GroupHeader` | `RowGroup.cpp` |
| body stat (`stat-row`) | `Stat` | `RowStat.cpp` |
| empty Program slot (`prog-row empty`) | `EmptySlot` | `RowEmptySlot.cpp` |
| starter or passive on offer (`picker-row`) | `Starter` | `RowStarter.cpp` |
| equipped Program or passive (`prog-row`) | `Equipped` | `RowEquipped.cpp` |
| the Uplink (`innate-slot`) | `Innate` | `RowInnate.cpp` |
| strip of selector pills (`selector-strip primary`, `secondary`) | `SelectorStrip` | `RowSelector.cpp` |
| selector pill (`selector-pill`, `compact`) | `Selector` | `RowSelector.cpp` |
| choice in a selector tray (`selector-option`) | `SelectorOption` | `RowSelectorOption.cpp` |
| head of a selector tray (`selector-tray-head`) | `SectionTitle` | `RowSection.cpp` |
| head of the recharge section (`recharge-head`) | `SectionTitle` | `RowSection.cpp` |
| family heading in a drawer or a scaling list (`family-head`) | `FamilyHeading` | `RowSection.cpp` |
| recharge source (`recharge-row`) | `RechargeSource` | `RowRecharge.cpp` |
| effect header (`effect-head`) | `Effect` | `RowEffect.cpp` |
| parameter row, scaling row (`sub-row`, `scaling-row`) | `StepRow` | `RowStep.cpp` |
| block removal (`remove-row`) | `Removal` | `RowRemoval.cpp` |
| add-effect row, recharge source to add (`add-choice-row`) | `Choice` | `RowChoice.cpp` |
| action line of a Program (`drawer-actions`) | `Actions` | `RowActions.cpp` |
| "Remove" foot of an expanded effect (`effect-actions`) | `Actions` | `RowActions.cpp` |
| `+ scaling (N)` link (`param-scaling-link`) | `Actions` (one choice) | `RowActions.cpp` |
| `+ add passive (N)` (`drawer-toggle passive-add-btn`) | `Actions` (one choice, depth 0) | `RowActions.cpp` |
| family chips (`family-bar`) | `FamilyBar` | `RowFamilyBar.cpp` |
| scaling search (`scaling-search`) | `Search` | `RowNote.cpp` |
| empty text (`drawer-empty`, `picker-empty`) | `Note` | `RowNote.cpp` |

`UI.md` lists no file for `FamilyHeading` and `Search`; this sheet puts them into `RowSection.cpp` and
`RowNote.cpp`.

### What all rows share (the "sheet row")
- A row is a horizontal line of parts, centred vertically, gap `clamp(6, 0.55 vw, 10) [10]`, padding
  `clamp(1.5, 0.28 vh, 3.5) [3.02]` × `clamp(5, 0.48 vw, 8) [8]`, bottom line 1 px shop-line-soft, radius 3.
- **Sub rows** (every row at depth ≥ 1 of the kinds `SelectorOption`, `RechargeSource`, `Effect`, `StepRow`,
  `Removal`, `Choice`): padding 1.5 px 4 px, bottom line rgba(38,88,126,0.22); name
  `clamp(10.5, 0.74 vw, 12.5) [12.5]` weight 600; second line #9ad8f4 `clamp(9.5, 0.68 vw, 11) [11]` weight
  550; step buttons `clamp(19, 2.05 vh, 23) [22.14]` high; the icon is a **sub tile**: a square
  `clamp(16, 1.7 vh, 19) [18.36]`, radius 3, 1 px shop-line border.
- **Hover**: fill shop-row-hover, over 100 ms. **Keyboard focus**: see the cursor above. **Has an error**
  (`notice.kind == Error`): a 2 px bad line inside the left edge.
- **Identity column** ("ident"): takes the free width, can shrink to nothing, a column with gap 1: the name, and
  under it the second line.
  - Name: `ShopRow::name`, `clamp(11.5, 0.86 vw, 14.5) [14.5]` weight 650, line height 1.15, ink, one line, cut
    with an ellipsis. Dim variant: ink-2, weight 550.
  - Level line: a row with gap 5: `ShopRow::level` in ink-2 `clamp(9.5, 0.68 vw, 11) [11]` tabular, then the
    pips (`RowControls.cpp`), then an optional summary.
  - Second-line text: ink-2 `clamp(10, 0.7 vw, 12) [12]`, line height 1.2, one line, ellipsis.
- **Chevron** `▸`: 10 px, accent; turned 90° clockwise while the row is expanded, over 110 ms.
- **Key cap** (`ShopRow::hotkey`): a square `clamp(20, 1.45 vw, 24) [24]`, fill shop-inset, 1 px shop-rim border,
  radius 3, ink, mono weight 800 `clamp(10, 0.72 vw, 12) [12]`.
- **Program icon**: a square `clamp(24, 2.8 vh, 32) [30.24]`, radius 4, 1 px shop-rim-hi border, shop-inset
  behind, glow 0 0 8 px rgba(92,216,255,0.28).
- The right end of a buyable row is, in this order: the price column, then the step controls (`RowControls.cpp`).
- **Inspector.** Pointer over a row, or keyboard focus on the row or anything in it, sends
  `ShopInspect{row = key}` and shows the row's `inspector`; leaving sends `ShopInspect{row = ""}` (see
  `Inspector.cpp`). Rows whose `inspector.title` is empty do neither.
- **Notices.** Every row shows its `notice` through `RowControls.cpp` (flash, badge, error box).
- A press on a row gives it the cursor. A press on a button, chip or field inside a row never counts as a press
  on the row (it does not toggle it).
- Tooltips appear after 650 ms (`STooltip`).

## RowStat.cpp
`RowKind::Stat`. Left to right:
1. Stat icon from `icon`: a circle `clamp(20, 2.65 vh, 29) [28.62]` with a 1 px shop-rim border and a glow
   0 0 8 px rgba(82,214,255,0.24) (see "Icons").
2. Ident: `name` (view: `Weapon`, `Fire rate`, `Chassis`); its tooltip is the stat's detail line (view:
   `Weapon (+4/lv · no level cap)`, `Mobility (+0.2 m/s/lv · no level cap)`; no field yet, see "Missing", item
   6). Level line: `level` (view: `Lv 3`) and `pips`. Third line, only when `sub` is not empty: the trade-off
   hint in #8bcbe8 `clamp(8.5, 0.58 vw, 10) [10]` weight 550, line height 1.15, one line, ellipsis.
3. Values: a block at least `clamp(92, 7.6 vw, 132) [132]` wide with `clamp(4, 0.65 vw, 12) [12]` free space
   to its right, `clamp(11, 0.82 vw, 14) [14]` tabular, one line; three columns (at least 38 px, the arrow's
   width, at least 42 px; the first and third share the rest equally), gap 5, aligned on the baseline:
   - `now` right-aligned in ink weight 750 (view: `60`, `1.5 /s`, `0.65 m`);
   - `→` in ink-3 at 0.86 of the size;
   - `next` left-aligned in terminal-blue weight 650 (view: `64`).
   - When `next` is `Max` (no step up): in place of the arrow and the next value, over both columns, `Max` in
     ink-3 10.5 px, upper case, letter spacing 0.06 em.
4. Price column: `price`, dimmed by `priceDimmed` (view: `120`; `Max`).
5. Step controls: − and +, both repeat while held.

Tooltips (view, `Step::tip`): + `Weapon · 60 → 64 · 120 CR`, with a lock `Weapon · 60 → 64 · 120 CR · Need 20 CR`;
− `Sell Weapon · 64 → 60 · +96 CR`. Inspector: title `Weapon`, badge `Lv 3`.
A press on the row gives it the cursor and does nothing else. − sends `ShopStep{row, up = false}`, + sends
`ShopStep{row, up = true}`.

## RowGroup.cpp
`RowKind::GroupHeader`. A full-width button at least 16 px high, padding 1 px 4 px, no fill, bottom line 1 px
shop-line-soft, gap 5, left-aligned: the chevron (turned while `expanded`), `name` in accent upper case
`clamp(8.5, 0.56 vw, 10) [10]` weight 750, letter spacing 0.14 em (view: `Offence`, `Defence`, `Utility`,
`Resources`), and at the right end the count in ink-3 9.5 px tabular (view: `6`). Hover: fill shop-row-hover, bottom
line shop-line. A click sends `ShopRowToggle{row}`. No inspector, no price, no buttons.

## RowEmptySlot.cpp
`RowKind::EmptySlot`. The pointer over the row is a hand. Left to right:
1. Key cap `hotkey` with a shop-line border and ink-2 text.
2. The empty socket: a square `clamp(26, 1.9 vw, 34) [34]`, radius 4, 1 px dashed shop-line border, `+` in ink-3
   15 px weight 700.
3. Ident: `name` in the dim variant (view: `Empty slot`; when nothing can be installed: `Build full`); second
   line `sub` (view: closed `Click + to install`, open `Choose from 12 starters`; none under `Build full`).
4. Price column, only when `price` is not empty: the cheapest starter's price, dimmed by `priceDimmed`.
5. Step controls: − always disabled. + is enabled whenever `up.exists`, also when `up.lock` is not empty; it is
   gold only when `up.lock` is empty, and it shows the missing-Credits figure when `up.missing` > 0.

A click on the row or on + sends `ShopRowToggle{row}` (when `expandable`). Tooltip of + (view):
`Choose starter for Q`, with a lock `Choose starter for Q · Need 40 CR`. No inspector. No notice.
Expanded: its children follow (a `FamilyBar`, `FamilyHeading`s, `Starter` rows, or the `Note`
`No matching starters.`).

## RowStarter.cpp
`RowKind::Starter`: a Program or passive on offer in a drawer. Left to right:
1. Program icon from `icon` at `clamp(22, 2.5 vh, 28) [27]`.
2. Ident: `name` (view: `Needle`, `Smoke`, `Needle (a second copy)`); second line `sub`: the facts (view:
   `Damage 60 · Range 9 m · Recharge 6 s`) or, without facts, a summary.
3. Price column: `price`, dimmed by `priceDimmed`.
4. One buy button (the single button of `RowControls.cpp`) with the glyph `+`.

Tooltip of the button (view): `Buy Needle · 120 CR`, with a lock `Buy Needle · 120 CR · Need 20 CR`.
Inspector: title `Needle`, badge `Damage · 120 CR` (the family's long name and the price). The button sends
`ShopStep{row, up = true}`. A press on the row only gives it the cursor.

## RowEquipped.cpp
`RowKind::Equipped`: an equipped Program (with a key cap) or a passive (without). The pointer over the row is a
hand. Left to right:
1. Key cap `hotkey`, only when not empty.
2. Program icon from `icon`.
3. Ident: a line with gap 5 holding `name` and the chevron (turned while `expanded`); then the level line:
   `level` (view: `Lv 2`), `pips` (of 4), and `sub` as the summary in ink-3 `clamp(9.5, 0.66 vw, 11) [11]`
   tabular, one line, ellipsis (view: `60`, `80 + 60% Compute`).
4. Price column: `price`, dimmed by `priceDimmed` (the next step's price; without a step up the Program's
   worth, dimmed).
5. Step controls: − and +. Neither repeats while `down.sells` is set; otherwise both repeat.

A click on the row sends `ShopRowToggle{row}`. Tooltips (view): + `Needle · Damage (60 → 70) · 80 CR`;
− `Needle · lower Damage · +64 CR`, or when it sells the Program `Sell Needle · +200 CR`, with a lock
`Sell Needle · +200 CR · Locked for 6s after use`. Refund pop (view): `Refund 64`. Inspector: title `Needle`, badge
`Slot Q` for a Program, `Passive Daemon` for a passive.
Expanded: the block and drawer of `SheetPanel.cpp`; the children come in this order in the browser: selector
strips and trays, the recharge section, the effects, the Program's own step rows, removals, the action line, the
open add-effect list, the open tuning list.

## RowInnate.cpp
`RowKind::Innate`: the Uplink, not for sale. Opacity 0.9, the pointer stays an arrow, no hover action. Left to
right: key cap `hotkey` (view: `B`), Program icon from `icon`, ident with `name` (view: `Uplink`) and second line
`sub` (view: `Innate · Return to base`), and at the right end the tag `tag` (view: `Innate`): padding 2 px 7 px,
radius 2, 1 px shop-line border, fill shop-inset, ink-3, mono weight 700 10 px, line height 1.2, upper case.
Tooltip of the whole row: the Uplink's summary (view; without one `Return to your base`; no field yet, see
"Missing", item 6). No price, no buttons, no inspector, no cursor.

## RowSelector.cpp
`RowKind::SelectorStrip` and `RowKind::Selector`.

**Strip.** A `SelectorStrip` row draws nothing of its own; it lays out the `Selector` rows that follow it.
- Primary strip (pills with an icon): a grid of equal columns, each at least 135 px wide, as many as fit, gap 5.
- Secondary strip (compact pills): a wrapping row, gap 4, 3 px above; each pill grows to share the line.

**Pill.** A button, text left-aligned, radius 3:
- Normal: at least 26 px high, padding 2 px 7 px, gap 6, fill rgba(8,24,42,0.9), 1 px shop-line border. Parts: a
  17 px tile from `icon` (radius 3, 1 px shop-line border); a text column taking the free width, line height
  1.08: the label `name` in accent 8.5 px weight 750, upper case, letter spacing 0.09 em, one line (view:
  `Shape`, `Mode`, `Hit rule`), under it the value in ink `clamp(10, 0.7 vw, 11.5) [11.5]` weight 650, one line,
  ellipsis (view: `Line skillshot`, `Active cast`, `First-hit stop`); the chevron.
- Compact (the block's own mode selectors; no icon): at least 19 px high, padding 1 px 6 px, gap 4, fill
  rgba(6,19,34,0.84), border rgba(44,100,140,0.72); label (8 px, letter spacing 0.05 em) and value side by side
  on one baseline with gap 5; the chevron.
- Hover, and while `expanded`: border shop-rim-hi, fill rgba(16,44,72,0.94), glow 0 0 8 px rgba(96,214,250,0.22).
  The chevron is turned while `expanded`.

A click sends `ShopRowToggle{row}`. Inspector (view): title `Shape: Line skillshot`, badge `3 choices`. The pill can have the
cursor. An open pill's tray (a `SectionTitle` and `SelectorOption` rows) follows after the strips.

## RowSelectorOption.cpp
`RowKind::SelectorOption`: one choice in an open tray; a sub row. Left to right:
1. Sub tile from `icon`.
2. Ident: `name` (view: `Cone sweep`, `Ground circle`, `Piercing shot`); second line `sub`, the choice's one-sentence summary.
3. Price column in its delta form: `price` (view: `+40` with the coin, `0` with the coin, or for a switch that
   pays back `+40 CR` in ok without a coin). Dimmed by `priceDimmed`.
4. One button (the single button): glyph `✓`, gold when it can be taken; for a switch that pays back the glyph
   is `↩` on the minus look, never gold, no missing figure.

Tooltip (view): `Switch Shape to Cone sweep · 40 CR`, `Switch Shape to Ground circle · Refund +40 CR`, with a lock appended
(`· Need 12 CR`). Inspector: title `Shape: Cone sweep`, badge `40 CR` or `Refund +40 CR`. The button sends
`ShopStep{row, up = true}`. The row can have the cursor (`+` on the keyboard takes it).

## RowSection.cpp
`RowKind::SectionTitle` and `RowKind::FamilyHeading`.

**Section title, recharge form** (a `SectionTitle` followed by recharge rows): a row with both ends justified,
padding 0 2 px 2 px. Left `name` in accent 9 px weight 750, upper case, letter spacing 0.12 em (view:
`Recharge (2)`). Right, when the row is `expandable`, the toggle as a text link: at least 20 px high, padding
0 5 px, no fill or border, radius 2, accent `clamp(10, 0.7 vw, 11.5) [11.5]` weight 650; hover: fill
shop-row-hover, ink (view: closed `+ add source (3)`, open `▾ add source (3)`). The link sends
`ShopRowToggle{row}`; the row can have the cursor.

**Section title, tray form** (a `SectionTitle` followed by `SelectorOption` rows): a row with both ends
justified, padding 1 px 4 px 3 px, 2 px below, bottom line 1 px shop-line-soft. Left `name` in accent 10 px
weight 700, letter spacing 0.04 em, not upper case (view: `Switch shape (current: Line skillshot)`,
`Switch hit rule (current: First-hit stop)`). Right the close: an 18 × 18 button without fill or border, `×` 13 px
ink-2 (hover ink), tooltip (chrome) `Close choices`; it sends `ShopRowToggle{row}` with this row's key, and the client closes the tray.

**Family heading**: a row with gap 5, padding 2 px 3 px, bottom line 1 px shop-line-soft: a 13 px tile from
`icon` (radius 2, 1 px shop-line border; none when `icon` is empty, as in a scaling list), `name` in accent 9 px
weight 750, upper case, letter spacing 0.12 em (view: `Damage`, `Control`, `Protection`, `Mobility`,
`Vision & stealth`, `Summons & terrain`, `Signature`, `Triggers & timing`, `Other`), and at the right end the
count in ink-3 9 px tabular (view: `4`). A drawer with one family only has no heading. No click, no cursor.

## RowRecharge.cpp
`RowKind::RechargeSource`; a sub row with padding 1 px 4 px. Left to right:
1. Sub tile from `icon`.
2. Ident, here one line on a common baseline with gap 6: `name`, which may wrap (view: `Time recharge`, `Hit recharge`,
   `Takedown recharge`), then the value in the sub row's second-line look at `clamp(9.5, 0.65 vw, 10.5) [10.5]` tabular,
   never shrinking (view: `6 s → 5.5 s`, `6 s`, `Active`).
3. Price column and step controls, only when the source has a step (`up.exists` or `down.exists`): the price
   (or `Max`), − and +, both repeating.
4. The remove button, when `choices` holds one: a minus-look button `clamp(20, 1.45 vw, 24) [24]` wide, the sub
   row's button height, glyph `×` 12.5 px, 2 px to the left of it free; disabled when its `enabled` is false.
   Tooltip (view): `Remove Hit recharge · +40 CR`, without a refund `Remove Hit recharge`. With a refund
   it has the refund pop (view: `Refund 40`). Click: `ShopRowChoice{row, id}`.

Tooltips of − and + (view): `Time recharge · 6 s → 5.5 s · 60 CR`,
`Lower Time recharge · 5.5 s → 6 s · +48 CR`. Inspector: the title, badge `Recharge source`.
On the keyboard `-` on a source without a step down removes it (the client's rule).

## RowEffect.cpp
`RowKind::Effect`: the header of an effect block; a sub row; the pointer is a hand. Left to right:
1. Sub tile from `icon`.
2. Ident: a line with gap 5 holding `name` (view: `Direct damage`, `Slow`, `Shield`) and the chevron (turned while
   `expanded`); second line `sub`, the summary, which here may wrap over several lines and break anywhere
   (view: `60`, `80 + 60% Compute`, `30% for 2 s`, `Active`).
3. Price column, only when `up.exists`.
4. Step controls: − and +; neither repeats while `down.sells` is set (the minus removes the effect).

A click on the row sends `ShopRowToggle{row}`. Tooltips (view): + `Slow · 30% → 35% · 60 CR`;
− `Lower Slow · 35% → 30% · +48 CR` or `Remove Slow · +80 CR`. Inspector: title `Slow`, badge `Effect` or
`Effect · Refund +80 CR`. Expanded: the block of `SheetPanel.cpp`; inside, in the browser's order: the effect's
selector strips and trays, its step rows, a `+ scaling (N)` line, a right-aligned `Remove +80` (or `Remove`)
action.

## RowStep.cpp
`RowKind::StepRow`: a parameter or a scaling part; a sub row. Left to right:
1. Sub tile from `icon`.
2. Ident: `name` (view: `Damage`, `Range`, `Width`, `Recharge`, `Compute ratio`); a scaling row's name is accent
   (see "Missing", item 5). Second line `sub`, the readout, tabular (view: `60 → 70`, `9 m → 10 m`, `60`,
   `80 + 60% Compute`); its tooltip is the full readout, for a scaling row with a preview `Next: 90 + 60% Compute`.
   Inside an effect the readout may wrap.
3. Price column: the step up's price, or `Max`; dimmed by `priceDimmed`.
4. Step controls: − and +, both repeating.

Tooltips (view): + `Damage · 60 → 70 · 80 CR`; − `Lower Damage · 70 → 60 · +64 CR`. Inspector: the title, badge
`Step` or `Scaling`. A press on the row gives it the cursor. Children (depth + 1): its active scaling rows
(`StepRow`), then a `+ scaling (N)` action line, then when open a `Search` row and the list (`FamilyHeading`s
and `StepRow`s, or the `Note` `No matching stats.`).

## RowRemoval.cpp
`RowKind::Removal`: taking a block out; a sub row. Left to right: sub tile from `icon`; ident with `name` (view:
`Remove Piercing shot`) and second line `sub` (view: `Refund +40 CR`, without a refund `Remove block`); the price column
only when `price` is not empty (a removal that costs); step controls where + is in its "nothing further" state
and − carries the removal. − does not repeat. Tooltip of − (view): `Remove Piercing shot · +40 CR`. Inspector badge:
`Refund +40 CR` or `Remove`. − sends `ShopStep{row, up = false}`.

## RowChoice.cpp
`RowKind::Choice`: a row of an add list; a sub row. Left to right: sub tile from `icon`; ident with `name` (view:
`Slow`, `Damage over time`, `Hit recharge`) and second line `sub`, the value it starts with, tabular (view: `30% for 2 s`,
`1 s per hit`); the price column (`price`, dimmed by `priceDimmed`); one buy button, glyph `+`. Tooltip (view):
`Add Slow (30% for 2 s) · 80 CR`, `Add Hit recharge (1 s per hit) · 60 CR`, with a lock appended. Inspector:
title `Slow`, badge `Control · 80 CR` (an effect) or `60 CR` (a recharge source). The button sends
`ShopStep{row, up = true}`.

## RowActions.cpp
`RowKind::Actions`: a line of buttons from `choices`. Each choice: `label`, `tip`, `enabled`, `positive`; a click
sends `ShopRowChoice{row, id}`. A press on a button never toggles the Program around it.

**The action line of an expanded Program** (depth 1): a wrapping row, gap 6, 3 px above, padding 3 px 2 px 1 px.
In the browser's order:
- `+ add effect (5)` (open: `▾ add effect (5)`): a text link, at least 20 px high, padding 0 5 px, no fill or
  border, radius 2, accent `clamp(10, 0.7 vw, 11.5) [11.5]` weight 650; hover: fill shop-row-hover, ink.
- `+ tuning (3)` (open: `▾ tuning (3)`): the same link in ink-2.
- `Editor ›`: a boxed action, pushed to the right end of the line: at least 20 px high, padding 0 7 px, fill
  shop-inset, 1 px shop-line border, radius 2, ink-2 10.5 px weight 650; hover: border terminal-blue, ink.
- `Sell +200`: a boxed action directly after it, text ok, border rgba(123,224,162,0.45) (`positive`). Tooltip
  (view) `Sell Needle · +200 CR`. Disabled while its `enabled` is false; under a sell lock its label is the
  countdown (view: `6s`) and its tooltip `Locked for 6s after use`. It is absent when the row's minus already
  sells the Program.

Which choice is a link and which a boxed action is not in `RowChoice` (see "Missing", item 5).

**The foot of an expanded effect** (depth 2, one `positive` choice): right-aligned, 3 px above: `Remove +80` or
`Remove`, the boxed action in ok. Tooltip (view): `Remove Slow · +80 CR`.

**`+ scaling (N)`** (one choice, under a step row or in an effect): the text link, at least 18 px high, padding
0 4 px, `clamp(9.5, 0.64 vw, 10.5) [10.5]`, ink-2 (view: `+ scaling (14)`, open `▾ scaling (14)`).

**`+ add passive (N)`** (one choice, depth 0, the last row of the passives panel): a full-width button, at least
22 px high, 4 px above, padding 2 px 6 px, left-aligned, no fill, top line 1 px shop-line-soft, radius 2, accent
`clamp(10.5, 0.72 vw, 12) [12]` weight 650; hover: fill shop-row-hover, ink (view: `+ add passive (18)`, open
`▾ add passive (18)`).

The toggles of this file can have the cursor in the browser, each on its own (Arrow Right opens, Arrow Left
closes). How the cursor reaches a single button of an `Actions` row is open ("Not determinable").

## RowFamilyBar.cpp
`RowKind::FamilyBar`: chips from `choices`, a wrapping row, gap 3, 4 px padding below, 3 px margin below, bottom
line 1 px shop-line-soft. The first chip is `All`, then the families present, by their short names (view: `All`,
`Damage`, `Control`, `Protect`, `Mobility`, `Vision`, `Summons`, `Signature`, `Timing`, `Other`). The bar is
absent when fewer than two families are present. A chip: at least 18 px high, padding 1 px 6 px, radius 2, fill
shop-inset, 1 px shop-line border, ink-2 `clamp(9, 0.62 vw, 10.5) [10.5]` weight 650; hover: border
terminal-blue, ink; `selected`: fill rgba(24,68,104,0.92), border shop-rim-hi, ink, glow 0 0 6 px
rgba(96,214,250,0.25). A click sends `ShopRowChoice{row, id}`; a click on the selected family returns to `All`
(the client's rule). After sending, the list under the bar scrolls to its top.

## RowNote.cpp
`RowKind::Note` and `RowKind::Search`.

**Note**: `name` as a line of text, padding 8 px 6 px, ink-3 12 px. The texts are listed under "Search
behaviour".

**Search**: a field over the full width, padding 4 px 8 px, fill panel, 1 px line-strong border, ink 12 px. Text
`query`; placeholder (view or chrome) `Find a scaling stat…`. Every change sends `ShopRowQuery{row, text}`, and
the list under it scrolls to its top. Arrow Down in the field moves the focus to the first row of the list under
it. The shop key typed here is text.

---

## RowControls.cpp
The parts shared by the row files: `SPips`, `SPriceColumn`, `SStepControls` (the − and + pair), `SBuyButton` (the
single button), the notices. Header `RowControls.h` beside it.

### Pips
From `Pips{total, filled, tier}`: `total` dots in a row with gap 3, each a circle `clamp(5, 0.54 vh, 6) [5.83]`
with a 1 px #487da4 border and no fill.
- `tier` = 0: the first `filled` dots are **blue**: fill and border terminal-blue, glow 0 0 6 px
  rgba(115,218,241,0.8).
- `tier` > 0: the first `filled` dots are **gold**: fill and border gold, glow 0 0 6 px rgba(255,211,77,0.85);
  all the others are blue.
- `total` = 0: nothing is drawn.

The client's rule, for the still: with a top level of 5 or less there is one dot per level; above, 5 dots show
the position inside the current lap of five (level 1 to 5: tier 0 with 1 to 5 blue; level 6: tier 1 with 1 gold
and 4 blue; level 10: 5 gold; level 11: tier 2, again 1 gold). An equipped Program has 4 dots.

### The price column
A box at least `clamp(42, 3.3 vw, 58) [58]` wide, content right-aligned, gap 4, one line: the Credit coin at
`clamp(13, 0.95 vw, 17) [17]`, then `ShopRow::price` in gold `clamp(11, 0.78 vw, 13.5) [13.5]` weight 700
tabular (view: `120`, `1,250`).
- `priceDimmed`: text ink-3, the coin at saturation 0.25 and brightness 0.68.
- `Max`: no coin; ink-3 10 px upper case.
- Delta form of a selector option: `+40` or `0` with the coin; a switch that pays back reads `+40 CR` in ok
  without a coin.

### The − and + buttons
A pair with gap 4, − left of +. Each button: width `clamp(27, 2.05 vw, 35) [35]`, height
`clamp(21, 2.3 vh, 26) [24.84]` (sub rows `clamp(19, 2.05 vh, 23) [22.14]`), radius 3, content centred, weight
800. The widths are fixed so that the columns line up in every state.

**Minus** (glyph `−`, `clamp(13, 0.96 vw, 17) [17]`):

| State | When | Look |
|---|---|---|
| enabled | `down.exists` and `down.lock` empty | fill `minus-fill`, 1 px #4484ad border, accent glyph |
| hover | enabled, pointer over | fill #1a3b5a, border terminal-blue, ink glyph, glow 0 0 8 px rgba(115,218,241,0.42); the refund pop shows |
| disabled | no step down, or a lock | fill rgba(7,17,30,0.65), border rgba(42,74,102,0.48), glyph rgba(120,148,174,0.34) |
| sell lock | `down.lockedSeconds` > 0 | the sell-lock display below |

**Plus** (glyph `+`, `clamp(12.5, 0.94 vw, 16) [16]`, line height 0.88):

| State | When | Look |
|---|---|---|
| affordable ("lit") | `up.exists` and `up.lock` empty | fill `gold-fill`, 1 px gold border, gold glyph, inner top line rgba(255,238,176,0.5), glow 0 0 8 px rgba(255,206,74,0.3) |
| lit, hover | pointer over | border #ffe899, glyph #fff8dc, glow `glow-gold` |
| short of Credits | `up.exists`, `up.lock` not empty, `up.missing` > 0 | disabled look: fill rgba(8,18,32,0.78), 1 px rgba(52,86,114,0.6) border, ink-3 glyph; under the glyph, 1 px lower, the missing amount `−120` (U+2212 and `up.missing` as a whole number) in mono weight 700 `clamp(7.5, 0.52 vw, 9) [9]`, ink-3 |
| locked otherwise | `up.exists`, `up.lock` not empty, `up.missing` = 0 (view locks: `Return to base`, `Pending`) | the disabled look, glyph only |
| maxed | not `up.exists` | the disabled look, glyph only |
| pending | a purchase is on its way: every step carries the lock `Pending` | as "locked otherwise" on every row |
| sell lock | `up.lockedSeconds` > 0 | the sell-lock display |

The empty slot's + differs: see `RowEmptySlot.cpp` (enabled while locked; gold only without a lock; the missing
figure whenever `up.missing` > 0).

**The single button** (`Starter`, `Choice`, `SelectorOption`): one button of the plus size. It can be taken when
`up.exists` and `up.lock` is empty: the lit look. With a lock: the disabled look, with the missing figure when
`up.missing` > 0. Glyph `+`; `✓` for a selector option; `↩` on the minus look (never lit, no figure) for an
option that pays back. It never repeats; it acts on release.

**Tooltips**: `Step::tip` of the side.

**What a press sends.** `ShopStep{row = key, up, repeat = false}` for the first step.

### Hold to repeat
For the − and + of `Stat`, `Equipped`, `Effect`, `StepRow` and `RechargeSource` rows, unless the row's
`down.sells` is set (then neither button of the row repeats and both act on release like the single button).
- The first step is sent when the primary button goes **down** on an enabled button (not on release). A step by
  the keyboard (Enter or Space on the focused button) is sent once and does not repeat.
- 380 ms after the press the first repeat is sent, then one every 140 ms: `ShopStep{row, up, repeat = true}`.
- **It waits while a purchase is pending** (`Checkout::phase` is not `Idle`): the timer keeps running but sends
  nothing. When the pending purchase settles while the repeat phase runs, one step is sent at once, without
  waiting for the next 140 ms.
- **It stops when**: the button is released anywhere on the screen; the pointer is cancelled; the game window
  loses the focus; the shop closes or switches to the editor; the row is gone; the step no longer exists; the
  step carries a lock while nothing is pending (short of Credits, out of the base, a sell lock); the step turned
  into a sale (`down.sells` became set: the last bought level is gone and the next step would sell the whole
  Program); the last purchase failed (`Checkout::bad` while nothing is pending).
- Only one button is held at a time; a new press ends the old hold.

### The refund pop
A small label under an enabled − (or under the recharge remove button) whose step pays back. Text (view):
`Refund 80`. It shows while the pointer is over the button or the button has the keyboard focus, at once, over
90 ms (opacity, and 2 px of rise). Placed 6 px below the button, its right edge on the button's right edge,
above everything in the panel: padding 2.5 px 7 px, radius 3, one line, fill rgba(5,14,26,0.97), 1 px
shop-rim-hi border, ok text, mono weight 700 10 px, line height 1.2, shadow 0 6 px 18 px rgba(0,0,0,0.72) and
a glow 0 0 8 px rgba(96,214,250,0.25). A 6 px diamond caret of the same fill and border sits on its top edge,
30 % of the pop's width in from its right. For the last stat row of the last body group, and for the last
Program or passive of a panel when it is not also the first, the pop is 6 px **above** the button with the
caret on its bottom edge. It never takes the pointer. No pop while the step is locked or pays nothing back.

### Row flash and badge
From `RowNotice` with kind `Buy` or `Sell`, timed from `notice.at` on the display clock:
- **Flash, 1.4 s**: at the start the row's fill is rgba(255,211,77,0.24) with a 2 px gold line inside its left
  edge and an inner glow 0 0 14 px rgba(255,211,77,0.18) (`Sell`: rgba(123,224,162,0.22), ok line, glow
  rgba(123,224,162,0.16)); all of it fades to nothing over the 1.4 s with the ease.
- **Badge, 1.7 s**: `notice.text` (view: `−120 CR` for a purchase, `+80 CR` for a sale, `Done` for a change that
  cost nothing) on a pill at the row's right end, 6 px in from its right edge and 7 px above its top edge, over
  the step controls: padding 1 px 6 px, radius 2, mono weight 700 10 px, line height 1.3. `Buy`: fill
  rgba(34,27,10,0.95), 1 px gold border, gold text. `Sell`: fill rgba(10,34,24,0.95), 1 px ok border, ok text.
  It is fully visible for the first 72 % of the 1.7 s (1.224 s), then fades out while rising 4 px.
- A notice with a new `at` restarts both. The badge does not take the pointer.

### The error box
From `RowNotice` with kind `Error`: directly under the row, in the row's container: margin 2 px 6 px 4 px,
padding 3 px 8 px, radius 2, fill bad-wash, a 2 px bad line on its left, `notice.text` in bad 11 px weight 650.
The row has the 2 px bad line inside its left edge. It stays until the notice is gone (the next purchase, or
closing the shop). View texts: those of the footer's failures.

### The sell-lock countdown
A step with `lockedSeconds` > 0 (a Program used a moment ago cannot be sold or cheapened): the button is
disabled, its glyph is replaced by the seconds left as `6s` (rounded up, counting down each second) in ink-2
10 px, with no missing figure. The button's place still takes the keyboard focus. Pointer over it or focus on
it shows at once a box directly under it, its right edge on the button's right edge: padding 4 px 8 px, fill
panel, 1 px line-strong border, ink 12 px, text `Step::lock` (view: `Locked for 6s after use`). The same display
serves a `RowChoice` under a sell lock (its label is the countdown).

---

## Inspector.cpp
The card that explains the hovered or focused row. One instance over the sheet grid; it never takes the pointer
and never covers the column it describes.

- **Placement.** Its bottom edge is 8 px above the sheet grid's bottom. For a row of the Body panel it lies
  over the right column: left edge at 53.5 % of the grid's width + 10 px, right edge 8 px from the grid's right
  [x 639 to 1167, 528 wide]. For a row of Programs or Passives it lies over the Body column: left edge 8 px,
  right edge at 53.5 % of the grid's width − 10 px [x 8 to 619, 611 wide]. Its height follows its content. It is
  above the panels and their pops.
- **Card.** Padding 9 px 12 px, radius 4, fill rgba(5,16,30,0.96), 1 px shop-rim-hi border, shadow
  0 10 px 28 px rgba(0,0,0,0.78) and a glow 0 0 14 px rgba(82,206,252,0.24).
- **Content**, top to bottom:
  - head, both ends justified on one baseline, gap 8, 4 px below: `Inspector::title` in ink
    `clamp(11.5, 0.8 vw, 13.5) [13.5]` weight 750; `Inspector::badge` in gold `clamp(9.5, 0.65 vw, 11) [11]`
    weight 700 tabular, one line;
  - `Inspector::summary` in ink `clamp(10.5, 0.72 vw, 12) [12]`, line height 1.32, wrapping;
  - 4 px lower, only when `Inspector::counterplay` is not empty: `Counterplay: ` (chrome) in gold weight 700,
    then the text in #b9d7e8 `clamp(10, 0.68 vw, 11.5) [11.5]`, line height 1.28, wrapping.
- **Show and hide.** Showing: at once, fading in over 110 ms while rising 4 px. Hiding: when the pointer leaves
  the row or the focus leaves the row and everything in it, a timer of 80 ms starts; a row inspected within the
  80 ms cancels it and replaces the content without a blink; otherwise the card fades out over 110 ms. Closing
  the shop hides it at once.
- **Badge texts** (view): stat `Lv 3`; equipped Program `Slot Q`; passive `Passive Daemon`; starter or passive on
  offer `Damage · 120 CR`; selector pill `3 choices`; selector option `40 CR` or `Refund +40 CR`; recharge source
  `Recharge source`; recharge source to add `60 CR`; step row `Step`; scaling row `Scaling`; effect `Effect` or
  `Effect · Refund +80 CR`; removal `Refund +40 CR` or `Remove`; effect to add `Control · 80 CR`.
- Rows without an inspector: group headers, empty slots, the Uplink, family bars and headings, section titles,
  action lines, notes, search rows.

---

## The advanced Program editor

Shown in place of the sheet grid while `Shop::view` is `EditorList` or `EditorProgram`; the window has one
column (no hero, no search). The editor area: over the full width, padding 8 px 12 px, fill `shop-panel-bg`,
1 px shop-line border, radius 4, a column that scrolls when it overflows. Everything it shows is
`Frame::editor` (`editor.h`). The footer's status line stays (`Checkout`).

## EditorList.cpp
The list view (`ShopView::EditorList`): the Programs of the build.

- **Toolbar**: a row with both ends justified, gap 12, 12 px below. Left the heading (chrome) `Advanced editor`
  (the shop's heading weight, ink). Right the default button (chrome) `New Program`; disabled while
  `Editor::canAdd` is false; a click sends `EditorNew{}`. When the list appears, the focus goes to this button.
- **Rows**, one per `EditorProgram`, in order: a row with gap 8, padding 8, top line 1 px line, items centred:
  1. the Program's icon from `icon`, 32 × 32 (Program icon);
  2. `name` in bold ink, taking the free width (everything after it is right-aligned);
  3. default button (chrome) `Edit`: `EditorEdit{id}`;
  4. default button (chrome) `Duplicate`: `EditorDuplicate{id}` (the copy opens in the edit view under the name
     `<name> copy`, cut to 24 characters; the client's rule);
  5. default button with the label `EditorProgram::remove`, enabled by `removable`; a click sends
     `EditorRemove{id}`. **Label rules** (view): `Remove` when removing costs nothing; `Remove · 120 CR` when it
     costs; a lock text in place of both when it cannot be done now: `Locked for 6s after use`,
     `Return to base`, `Pending`, `Need 20 CR`;
  6. only while `EditorProgram::error` is not empty: the error box of `RowControls.cpp` (margin 2 px 6 px 4 px,
     padding 3 px 8 px, bad-wash, 2 px bad line on the left, bad 11 px weight 650) with the text.
- An empty build shows the toolbar only.
- After any change of the build (also a purchase made by auto-buy) the browser returned to this list; the
  client decides the view.

## EditorForm.cpp
The edit view (`ShopView::EditorProgram`) around the cards: toolbar, notice, error banner, header. It hosts the
tree of `EditorCard`s and owns the editor's keys.

### Toolbar
A row with both ends justified, gap 12, 12 px below:
- left, the default button (chrome) `‹ Programs`: `EditorBack{}`. On entering the edit view the focus goes to it.
- right, the **install button**: label `EditorDraft::install`, enabled by `installable`; a click sends
  `EditorInstall{}`. Enabled look: gold text on `gold-well` with a 1 px gold border; disabled: the default
  button's disabled look. **States** (view):

  | Label | Enabled | When |
  |---|---|---|
  | `Install · 340 CR` (also `Install · 0 CR`) | yes | the draft is valid, changed, and can be paid |
  | `Installed` | no | the draft equals what is installed |
  | `Check marked blocks` | no | the draft has errors |
  | `Need 120 CR` | no | short of Credits |
  | `Return to base` | no | out of reach of the shop |
  | `Pending` | no | a purchase is on its way |
  | `Locked for 6s after use` | no | the change touches a Program under a sell lock |
- after it, only while an install error is known, the error box with the text (no field yet: "Missing", item 9).

### The form
Under the toolbar, taking the rest of the height: a scroll area (vertical only; the scroll bar's space is
reserved also when nothing scrolls), padding 10 px 12 px 40 px, ink 13 px, line height 1.35. Inside the form
fields, selects and buttons are 12 px and at least 24 px high, buttons have padding 0 8 px weight 600, fields
padding 0 6 px. Disabled fields and selects have opacity 0.6. The focus ring is a 2 px accent outline 1 px
outside the control. A press on a free spot of the form gives the form itself the keyboard focus (so that the
undo keys reach it). The scroll offset is kept across updates. Top to bottom: notice, banner, header, tree.

### Notice
Only while `EditorDraft::notice` is not empty. It sticks to the top of the scroll area above the cards:
8 px below, padding 6 px 10 px, 1 px accent border, fill raised, ink. Tooltip (chrome) `Click to close`. A click
sends `EditorDismissNotice{}` and hides it. **It hides by itself 7 s after `noticeAt`.** A new notice restarts
the 7 s. View texts: `Undone.`, `Redone.`, and the report of a type change, one sentence built of parts joined
by `; `: `Moved 2 blocks from "On hit" to "Effects".`, `Removed 1 block that Cone sweep has no place for.`,
`Moved 1 block from "On hit" to "Effects"; removed 2 blocks that Ground circle has no place for.`

### Error banner
Only while `EditorDraft::problems` is not empty or `looseErrors` is not empty: 8 px below, padding 7 px 10 px,
1 px bad border, fill rgba(255,93,108,0.08).
- Head (chrome), weight 700, #ffb3ba: `This Program cannot be bought yet`
- Line, ink, 2 px above, only when `problems` is not empty: the text (view: `1 problem is marked in red below. `,
  `3 problems are marked in red below. `) followed by a link `Show` (chrome): accent, underlined, no box,
  tooltip (chrome) `Scroll to the first problem`. A click scrolls the first card of `cards` whose `errors` is
  not empty to the middle of the scroll area (the header, when only `headerErrors` has entries) and flashes it
  gold for 650 ms.
- A bulleted list of `looseErrors`, 4 px above, indented 18 px, #ffc9ce. View example:
  `Cone sweep: "Range" must be at least 1`.

### Header
A box: padding 10 px 12 px, 1 px line border, fill bg (transparent while `readOnly`), rows 8 px apart.

**First row** (wraps), gap 10. Each field is a column with gap 3: a small label (ink-3 10 px weight 700, upper
case, letter spacing 0.14 em) over the control.
- **Name** (chrome label `Name`): takes the free width, at least 200. A text field 30 px high, padding 0 8 px,
  15 px weight 700, placeholder (chrome) `Name your Program`, at most 24 characters, no spell check. Text
  `EditorDraft::name`. On every change control characters (U+0000 to U+001F) are removed and the text is cut to
  24; when that changed what was typed, the field flashes gold for 650 ms. Then `EditorName{text}`. Every key
  typed here is text: neither the shop key nor Z or Y act.
- **Kind** (chrome label `Kind`): 150 px wide. A select 30 px high, 13 px, with the options of
  `EditorDraft::kinds` (view: `Active cast`, `Passive Daemon`, `Channelled cast`, `Toggle state`). When none is
  `selected` a first, disabled entry (chrome) `Choose a kind` is shown as the value. Tooltip (chrome):
  `Active: you cast it. Passive: always on or fired by a trigger. Channel: you stand still while it runs. Toggle: on until you switch it off.`
  A choice sends `EditorKind{block = value}`.
- **Undo and redo**, at the row's end, aligned to the bottom, gap 4; absent while `readOnly`. Two default
  buttons 30 px high, padding 0 9 px, 12 px: `↶ Undo` (chrome), tooltip
  `Undo the last change (Z while the editor has the focus)`, enabled by `canUndo`, sends `EditorUndo{}`;
  `Redo ↷` (chrome), tooltip `Redo what was undone (Y while the editor has the focus)`, enabled by `canRedo`,
  sends `EditorRedo{}`.

**Proc row**: two columns, 150 px and the rest, gap 8, centred. Left the label (chrome)
`On-hit strength (proc)` in the small-label look; its tooltip is the hint text below. Right a number control
(`EditorParam.cpp`) for `EditorDraft::proc`: 0 to 1 in steps of 0.05, no unit, no on/off box; it sends
`EditorProc{value}`. While `procInert` the whole row has opacity 0.55 (it stays usable).

**Hint line**, 4 px closer to the proc row than the row gap: `EditorDraft::procHint` in ink-2 11.5 px. View texts:
`How strongly this Program's hits trigger your on-hit Daemons: 1 counts like a basic attack, 0.5 every second hit, 0 never.`
and, while inert,
`Not in effect: this Program deals no direct hits (damage over time is not a hit). How strongly this Program's hits trigger your on-hit Daemons: 1 counts like a basic attack, 0.5 every second hit, 0 never.`

**Header errors**, only when `headerErrors` is not empty: a bulleted list, margin 6 px 0 2 px, padding
5 px 8 px 5 px 22 px, fill rgba(255,93,108,0.1), #ffc0c6, 2 px between entries. The field an error is about (the
name box or the proc row) gets the error mark: a 1 px bad outline and fill rgba(255,93,108,0.06) (which field:
"Missing", item 9).

### The tree
8 px under the header: the cards of `EditorDraft::cards` in order, nested by `depth` and by the slots that name
them (`EditorCard.cpp`). The first card is the root (`path` = `root`).

### Keys of the editor
- **Z** undoes, **Y** redoes (`EditorUndo{}`, `EditorRedo{}`): the key that is labelled Z or Y on the player's
  layout, without Ctrl, Alt or the system key; once per press (no repeat while held). They act while the focus
  is anywhere in the form except in a text field (the name, a key field); a number field does not keep them.
  They do not act while an add menu is open or while `readOnly`.
- After an undo or redo the focus stays in the form (on the form itself when the control that had it is gone).
- With an add menu open: see `EditorAddMenu.cpp`.
- Every other key typed into a field of the form is that field's. No game key acts.

### Read-only while a purchase is pending
While `EditorDraft::readOnly`: every field, select, slider, box and chip is disabled (fields and chips at
opacity 0.85, sliders at 0.55); the undo and redo buttons, the head controls of the cards, every add control and
the `Clear` button are absent; slots that are empty are not drawn at all; the header's fill is transparent; Z
and Y do nothing; an open add menu closes.

### Focus after a change
After a change that rebuilt cards, the control named by `EditorDraft::focusPath` and `focusField` takes the
focus, without scrolling. The browser's rules, for the still: after a type change the card's type select; after
a move the pressed arrow of the moved card (or the other arrow when that one is now disabled); after a change of
the kind the kind select; after adding a block the first enabled field or select of the new card.

## EditorCard.cpp
One block of the tree: `SEditorCard` for one `EditorCard`.

### Box
- 6 px above, padding 7 px 10 px 8 px, 1 px line border, and a **left edge 3 px** wide in the category's colour:

  | `category` | Edge colour |
  |---|---|
  | the root (`Activation`) | accent #a8dcff |
  | `Delivery` | #5aa9ff |
  | `Effect` | #ff9b6b |
  | `Action` | #5fd6b4 |
  | `Condition` | #b890ff |
  | every other (`Charges`, `Recharge source`, `Cost`, `Recast`, `Recast stage`, `Hit rule`, `Trigger`) | ink-3 #8390b5 |
- **Backgrounds by depth**: depth 0 panel #10162a; depth 1 raised #182039; depth 2 and every deeper level panel
  #10162a again.
- **With errors** (`errors` not empty): border and left edge bad, a 1 px ring rgba(255,93,108,0.35), fill
  rgba(40,16,22,0.9).
- **Unknown entry** (`unknown` not empty): left edge bad; the card is only its title (view: `Unknown block`,
  `Not a block`), the head controls, and the text `unknown` in ink-2 12 px. View texts:
  `"xyz.block" is not a block this server knows. Remove it.`,
  `"xyz.block" is not a block this server knows. Choose a kind above.`, `This entry is not a block. Remove it.`,
  `Choose a kind above to start.`

### Head
A row, top-aligned, gap 8, at least 24 px high.
- **Titles**, taking the free width (at least 120), wrapping, on one baseline, gaps 4 px (rows) and 8 px:
  - `title` in weight 800, 14 px (view: `Activation: Active cast` for the root; `Line skillshot`,
    `Direct damage`);
  - only when `partial`: the badge `partial` (chrome): warn text 10.5 px, upper case, letter spacing 0.05 em,
    1 px warn border, padding 0 4 px; tooltip `partialTip` (view fallback:
    `Not finished: parts of it do not work yet.`);
  - not on the root: the category `category` in the edge colour, 10 px weight 700, upper case, letter spacing
    0.14 em (view: `Delivery`, `Effect`, `Action`, `Condition`, `Trigger`, `Hit rule`, `Charges`,
    `Recharge source`, `Cost`, `Recast`, `Recast stage`);
  - only when `cost` is not empty: the **cost chip**: `cost` in gold 12 px weight 700 tabular, one line (view:
    `+120 CR`, `-40 CR`, `+0 CR`). `cheaper`: ok text. `dearest`: the chip is boxed, 20 px high, padding 0 6 px,
    1 px gold border, fill rgba(255,211,77,0.1), and after the amount, gap 6, the tag (chrome)
    `most expensive part` in 10 px weight 600, upper case, letter spacing 0.05 em. Tooltips (chrome):
    `What this part adds to the price`; `cheaper`: `Makes the Program cheaper by this much`; `dearest`:
    `The most expensive part of this Program`.
- **Controls**, at the right, gap 4; not on the root, not while `readOnly`:
  - the type select, only when `changeTo` is not empty: 104 px wide, padding 2 px 4 px, ink-2 11.5 px. It always
    shows (chrome) `Change type` (a disabled first entry); its entries are the labels of `changeTo` (a partial
    block reads `<label> (partial)`), each with its `summary` as tooltip. Tooltip of the select (chrome):
    `Turn this block into another of the same kind; settings and contents with the same name are kept`. A choice
    sends `EditorChangeType{path, block}`; the card then flashes gold for 650 ms.
  - `↑` and `↓`, only for a card in a list ("Missing", item 10): icon buttons at least 24 px wide, padding
    0 6 px, transparent, ink-2; tooltips (chrome) `Move up`, `Move down`; enabled by `canMoveUp`, `canMoveDown`.
    They send `EditorMove{path, delta = −1}` and `{delta = +1}`; the moved card is scrolled into view by the
    smallest amount and flashes gold for 650 ms.
  - `✕`: the same icon button; hover: border and glyph bad. Enabled by `canRemove`. Tooltip `Remove` (chrome),
    or `removeTip` when not empty (view: `Required; change its type instead`,
    `This list needs at least one entry; change its type instead`). It sends `EditorRemoveBlock{path}`.

### Under the head, top to bottom
1. **Summary**: `summary` in ink-2 12 px, 2 px above, wrapping.
2. **Errors**, only when `errors` is not empty: the bulleted list of the header errors' look.
3. **Parameter grid**: the `params` whose `inert` is empty, 7 px above, rows 3 px apart, each an
   `EditorParam`.
4. **The "Not in effect here" fold**, only when some `params` have `inert` set: 6 px above, a dashed 1 px line
   on top, 3 px padding above. Its head (chrome) reads `Not in effect here (2)` with the number of folded
   settings, ink-2 11.5 px (hover ink), tooltip (chrome)
   `Settings that do nothing in this combination; open to see why`; a click opens and closes it; it starts
   closed. Inside, a grid like 3 of the inert settings; each has its label and control at opacity 0.6 and under
   it, over the full width, the reason `inert` in ink-2 11 px italic, padding 0 0 3 px 6 px. View reasons:
   `Only with "Plus % of target Integrity" set.`, `The share is 0: there is nothing to cap.`,
   `Only below a skillshot: it counts the metres the shot flew.`,
   `Only caps the extra time from "Extra per metre".`,
   `Below another delivery it lies where that delivery hit; the range is not used.`,
   `Only between runs; this timer runs once.`,
   `Only between units; with one unit the shot stops at the first.`, `Consuming adds no stacks.`,
   `Consuming removes the stacks; nothing fades.`, `Only for adding stacks.`, `Nothing runs "Every interval".`,
   `Only below "On each stack added", "When the threshold is reached" or "When consumed" of stacks.`,
   `Directly in the always-on part it lasts as long as the Program is on.`
5. **Hint line**: ink-2 11.5 px, 4 px above; empty (and without height) until a setting of this card is hovered
   or focused; then the `hint` of that setting (view: `Range: How far the shot flies.`); it keeps the last one.
6. **Slots**, in the order of `slots` (the client's order: `Charges`, recharge sources, cost, upkeep, recast,
   stages, trigger, hit rule first, then the block's own).

### A slot
8 px above.
- **Head**: one baseline, gap 8: `title` in ink-2 10 px weight 700, upper case, letter spacing 0.14 em (view:
  `Effects`, `On hit`, `Recharge sources`, `Hit rule`, `Trigger`); `doc` in ink-3 11.5 px, one line, ellipsis,
  its tooltip the full text; when `required` and the slot is empty the tag (chrome) `required` in warn 10.5 px,
  upper case, letter spacing 0.05 em. The head is hidden for a single slot whose block has the slot's own name
  ("Missing", item 10).
- **Body**: 2 px in, a 1 px line on its left, 9 px padding left; the child cards named by `children`, in order.
  An empty slot has no left line and no padding. A slot with an error has a bad left line ("Missing", item 10).
- **Add control**, after the children, only when `accepts` is not empty and not `readOnly`: 5 px above, a button:
  padding 0 10 px, transparent, 1 px line-strong border, ink-2 12 px; hover: ink, accent border. One entry in
  `accepts`: it reads `+ Add <label with a small first letter>` (view: `+ Add charge bank`) and a click sends
  `EditorAdd{path, slot, block}` at once. Several: it reads (chrome) `+ Add` and opens the add menu
  (`EditorAddMenu.cpp`). Tooltip: `Add to "<slot title>"`.
- **A bad slot** (`broken` not empty): in the body a card with a bad left edge holding the text (view:
  `This should be a list of blocks.`) and, unless `readOnly`, the add-button look with (chrome) `Clear`, tooltip
  (chrome) `Remove what is there`: `EditorClearSlot{path, slot}`.
- While `readOnly` an empty slot is not drawn.

### Flashes
- A card just added: a ring 2 px wide in its edge colour that shrinks to nothing over **900 ms** (ease-out); the
  card is scrolled into view by the smallest amount.
- A card moved, changed in type, or shown by the banner's `Show`: a 2 px gold ring that shrinks to nothing over
  650 ms (ease-out).
Which card flashes after a change is not in the view yet ("Missing", item 11).

## EditorParam.cpp
One setting: `SEditorParam` for one `EditorParam`. A row of two columns: the label (at least 96 px, 36 % of the
row) and the control (the rest), gap 8, padding 1 px 3 px, centred. Label: `label` in ink-2 12 px, one line,
ellipsis; its tooltip is the setting's explanation (the part of `hint` after the label). Pointer over the row or
focus in it tells the card to show `hint`. `error`: the row gets the error mark (1 px bad outline, fill
rgba(255,93,108,0.06)). Every control is disabled while the draft is `readOnly`.

### Number
A row with gap 6: [on/off box] [slider] [number field] [unit].
- **On/off box**, only when `optional`: a check box, checked by `set`; tooltip `Use "<label>"`. Switching it on
  sends `EditorSetNumber{path, param, set = true, value = the value shown}`; off sends `{set = false}`. While
  off, slider, field and unit are disabled at opacity 0.4 and still show the value.
- **Slider**: takes the free width (at least 50). It runs over whole positions 0 to N; one arrow key moves one
  position.
  - `Scale::Linear`: N = the smallest whole number ≥ (max − min) / step, at least 1. Position i gives
    min + i × step, rounded to the decimals of the step, held inside min and max (so the last position is max).
    A value v sits at round((v − min) / step), at most N.
  - `Scale::Log` (used by the client for ranges that start above 0 with max / min ≥ 50): N = 200. Position i,
    t = i / 200: 0 gives min, 200 gives max, between them min × (max / min)^t, rounded "nicely" and held inside
    the range. A value sits at round(200 × ln(v / min) / ln(max / min)).
  - `Scale::Sqrt` (ranges from 0 or below with max − min ≥ 100): N = 200; min + (max − min) × t², rounded
    nicely. A value sits at round(200 × sqrt((v − min) / (max − min))).
  - "Nicely": to a multiple of 0.05 below 1, of 0.1 below 10, of 1 below 100, of 5 below 1000, of 10 above (by
    the value's size).
  - Dragging sends `EditorSetNumber{path, param, set = true, value}` on every change of position, at most once
    per frame, and updates field and unit as it goes.
- **Number field**: 66 px wide, right-aligned, tabular, padding 2 px 4 px, no spin buttons. It shows the value
  with at most 6 decimals and without trailing zeros (0.30000000000000004 reads `0.3`).
  - **While typing** a value is taken only when the text is a number inside min and max (and whole, for a
    setting of whole numbers): it is sent as above and the slider and unit follow; the field's own text is left
    as typed. Anything else gives the field a bad border and sends nothing.
  - **On Enter or on leaving the field**: a number outside the range is clamped to it (and rounded for whole
    numbers); a text that is no number goes back to the last value shown. In both cases **the field flashes
    gold for 650 ms** (a 2 px gold ring that shrinks to nothing, ease-out). The bad border goes, the result is
    written back into the field and sent.
  - Arrow Up and Down in the field step by `step` on a linear scale and by 1 otherwise.
- **Unit**: ink-2 11 px, at least 22 px and at most 110 px wide, one line, ellipsis. With `percent` it reads the
  value as a percentage with one decimal at most (0.3 gives `30%`, 0.025 gives `2.5%`), followed by what the
  unit adds (view: `2% per second`); otherwise `unit` (view: `m`, `s`, `°`, `m/s`).
- **Step rules of the client**, for the still (the view hands over `step`): whole numbers 1; else by the width
  of the range: up to 0.5 → 0.01; up to 1.5 → 0.05; up to 20 → 0.1; up to 400 → 1; above → 5.

### Enum
A select over the control's full width with `options`. An option that is `selected` but not `enabled` is the
placeholder shown as the value (view: `Choose...`, or `<old value> (not allowed)` for a value the block does not
take). The select is disabled when there are fewer than two real options. A choice sends
`EditorSetOption{path, param, value}`. View labels: `Enemies`, `Allies`, `Any`, `Tech`, `Kinetic`,
`Override (ignores defences)`, `Toward me`, `Toward the aim point`, `Max Integrity`, `Missing Integrity`.

### Bool
A check box and, gap 6, the word (chrome) `On` or `Off` in ink-2 by `on`; the word is part of the click target.
A click sends `EditorSetBool{path, param, on}`.

### Key
A text field over the full width in mono, at most 24 characters, placeholder (chrome) `lower_case_name`, no
spell check, text `text`. **Sanitising on every change**: lower case; every character outside a to z, 0 to 9
and `_` becomes `_`; cut to 24. When that changed what was typed, the caret stays where it was and the field
flashes gold for 650 ms. Then `EditorSetKey{path, param, text}` (an empty text removes the setting; the
client's rule). Every key typed here is text.

### Set
Chips in a wrapping row, gap 4, one per entry of `options`: at least 22 px high, padding 0 8 px, transparent,
1 px line border, ink-2 11.5 px. `selected`: fill accent-wash, accent border, ink. A click sends
`EditorSetOption{path, param, value}` (it toggles that value). **A set keeps at least one value**: a click on
the only selected chip sends nothing and flashes that chip gold for 650 ms. View labels: `Operatives`, `Drones`,
`Neutrals`, `Structures`, `Basic attacks`, `Programs`, `Daemons`, `Damage over time`.

### Amount
The row is one column: the label on top, the control under it over the full width, indented 10 px, 2 px apart.
- **Flat row**: two columns (at least 110 px, 34 %; the rest), gap 6: the sub label (chrome) `Flat` in ink-2
  11.5 px, one line, ellipsis; a number control without box and unit for the param's `value`, `min`, `max`,
  `step`, `scale`. It sends `EditorSetNumber{path, param, set = true, value}`.
- **Scaling line**, 3 px above, gap 8: a button (chrome) `Scaling ▸` (closed) or `Scaling ▾` (open), at least
  20 px high, padding 0 6 px, transparent, ink-2 11 px, tooltip (chrome)
  `Parts that grow with your stats, your stacks or the distance a shot flew`; then `amountSummary` in gold
  11.5 px (view: `70 + 60% Compute`, `40 + 30% Weapon power + 2 per stack`; empty without scaling parts).
- **Scaling parts**, shown while open: a box with margin 4 px 0 2 px, padding 4 px 6 px, a 1 px dashed line
  border, rows 3 px apart. One row per `AmountPart`, the flat row's two columns: `label` (view:
  `+ Weapon power ratio`, `+ Compute ratio`, `+ Max integrity ratio`, `+ Plating ratio`, `+ Firewall ratio`,
  `+ Per stack`, `+ Per metre travelled`) and a number control for `value`, `min`, `max`, `step`, read as a
  percentage when `percent`. It sends `EditorSetPart{path, param, part, value}`.
  - The box **starts open** when a part's value is not 0, closed otherwise; the button toggles it. It is the
    widget's own state and survives updates.
  - A part with `inert` set and value 0 is folded inside the box under a second fold (chrome)
    `Not in effect here` (2 px above; the fold look of the card). A part with `inert` set and a value other than
    0 stays in the box at opacity 0.6. In both places its tooltip is the reason and the reason stands under it
    in ink-2 11 px italic. View reasons: `Only below the hits of a skillshot: it counts the metres the shot flew.`,
    `Only below "When the threshold is reached" or "When consumed" of stacks.`

## EditorAddMenu.cpp
The menu of a slot's `+ Add` button when the slot accepts several blocks. One menu at most is open in the editor.

- **Place and look**: directly under its button, 4 px lower, as wide as the slot's body, at most 300 px high
  with its own vertical scroll, padding 4, 1 px line-strong border, fill bg.
- **Grouping**: the entries of `EditorSlot::accepts` in their order, grouped by `category`; a heading above each
  group: padding 6 px 6 px 2 px, ink-3 10 px weight 700, upper case, letter spacing 0.14 em (view: `Delivery`,
  `Effect`, `Action`, `Condition`).
- **Item**: a button over the full width without border or fill, padding 4 px 6 px, left-aligned, one baseline,
  gap 8: `label` in weight 600 12.5 px; the `partial` badge when `partial`; `summary` in ink-2 11.5 px taking the
  rest, one line, ellipsis. Tooltip: `summary`. Hover and keyboard focus: fill hover, no outline, no press
  movement.
- **Opening**: a click on `+ Add`. The first item takes the focus and the menu is scrolled into view by the
  smallest amount. A click on the same button while its menu is open closes it; a click on another slot's
  `+ Add` closes this one and opens that one.
- **Keys** while a menu is open: Arrow Down and Arrow Up move the focus to the next and previous item and wrap
  around at the ends. **Escape closes the menu** and gives the focus back to its `+ Add` button; that Escape
  does nothing else (the shop stays open). Z and Y do not undo while a menu is open. Enter or Space takes the
  focused item.
- **Closing without a choice**: a pointer press anywhere outside the add control (button and menu); any rebuild
  of the cards; leaving the edit view; closing the shop; the draft turning `readOnly`. The focus is not moved.
- **Choosing an item** sends `EditorAdd{path, slot, block}` and closes the menu. Then the new card is scrolled
  into view by the smallest amount, **flashes for 900 ms** in its edge colour, and its first enabled field or
  select takes the focus (`focusPath`, `focusField`).

### Structural edits and what each sends

| Edit | Where | Intent |
|---|---|---|
| add a block | `+ Add …` button or the menu | `EditorAdd{path of the parent card, slot, block}` |
| remove a block | `✕` of the card | `EditorRemoveBlock{path}` |
| move in a list | `↑`, `↓` | `EditorMove{path, delta −1 or +1}` |
| change a block's type | the card's type select | `EditorChangeType{path, block}` |
| change the Program's kind | the header's kind select | `EditorKind{block}` |
| empty a bad slot | `Clear` | `EditorClearSlot{path, slot}` |
| undo, redo | header buttons, Z and Y | `EditorUndo{}`, `EditorRedo{}` |
| close the notice | a click on it | `EditorDismissNotice{}` |

What an edit does to the tree, what merges into one undo step (changes of one field within 0.8 s), how many
steps are kept (100), what a type change keeps, validation and pricing are the client's.

---

## Build orders

`Frame::orders` (`BuildOrders`) is the menu's tile; `Frame::orderEditor` (`OrderEditor`) is the editor, whose
right side is the shop's sheet from `Frame::shop`. Limits of the client, for the stills: 40 build orders, 300
entries each, names up to 40 characters.

## OrderTile.cpp
The "Build orders" entry of the menu: its small card at home, its body in the drawer (`ui/menus.md` places both).

- **Small card**: title `Build orders`, then `BuildOrders::note` in ink-2. View notes: `3 saved`,
  `LUX: Smoke carry`, `LUX: auto-buy off`, empty while there is no build order.
- **Body**: padding 12, a column with gap 12, top to bottom:
  1. **Intro**, ink-2 12 px: `BuildOrders::intro`. View:
     `A build order is a shopping list in order. In a match the game buys its next entries by itself whenever you stand in your base (or are offline) and can pay for them; you can pause that in the shop and buy by hand at any time.`
  2. **Chooser**, only when `chooser` is not empty (the client always names an Operative: the
     one picked last, else the room seat's, else LUX, what a quick match gives without a pick; docs/build-orders.md):
     at most 420 px wide, a column with
     gap 4: the label `chooserLabel` (view: `Auto-buy for LUX`) in the small-caps label look (ink-3 10 px
     weight 700, upper case, letter spacing 0.14 em) over a select over the full width with the entries of
     `chooser` (view: first `Off: buy by hand`, then the names of the orders that fit the Operative); the
     `selected` one is shown. A choice sends `OrderChoose{figure, id}` with an empty id for the first entry
     (the figure's id: "Missing", item 12).
  3. **Items**, a column with gap 4, one per `PresetRow`: a wrapping row with gap 8, padding 8 px 12 px, fill
     panel, 1 px line border, radius 3; `inForce`: border accent-dim, fill accent-wash.
     - Text, taking the free width: `name` in bold, one line, ellipsis; under it `meta` in ink-2 12 px (view:
       `Any Operative · 12 entries`, `LUX · 1 entry · in use`); under it, when not empty, `warning` in warn
       12 px, line height 1.35, wrapping. View warnings:
       `2 entries no longer fit and are skipped. Open the editor to fix it; nothing else is bought instead.`,
       `1 repeat purchase waits for your word (second copy or remove). Open the editor to fix it; nothing else is bought instead.`,
       `1 repeat purchase waits for your word (second copy or remove); 1 entry no longer fits and is skipped. Open the editor to fix it; nothing else is bought instead.`
     - Buttons (chrome), in this order: `Edit` (small): `OrderEdit{id}`. `Duplicate` (small ghost), disabled
       while `canAdd` is false: `OrderDuplicate{id}`. `Export` (small ghost), tooltip
       `Save as a file to pass on`: `OrderShare.cpp`. `Copy` (small ghost), tooltip
       `Copy as text to the clipboard`: `OrderShare.cpp`. `Delete` (small danger): `OrderDelete{id}` (at once,
       no question).
  4. **Actions** (chrome), a wrapping row with gap 8: `New build order` (primary): `OrderNew{}`; `Import file`
     (ghost): the file dialog of `OrderShare.cpp`; `Paste` (ghost): the clipboard. All three are disabled
     while `canAdd` is false.
  5. **Note** (chrome), ink-2 12 px:
     `Build orders can be passed on: export one as a file or copy it as text; import by file, by dropping a file here, or by pasting.`
  6. **Status**, only while `BuildOrders::status` is not empty: padding 8 px 12 px, 1 px accent-dim border,
     radius 3, fill accent-wash, 12 px, long words break. It stays until the next import, export or copy. View
     texts: see `OrderShare.cpp`.
  7. **Storage line**, ink-2 12 px: `BuildOrders::storage`. View:
     `Stored in this browser. Sign in to keep them with your account.`, `Stored with your account.`,
     `Not saved to your account yet (the server did not answer); kept in this browser.`
- While a file or a text is dragged over the tile it has a 2 px dashed accent outline drawn 2 px inside.

## OrderEditor.cpp
Shown while `OrderEditor::open`: a full-screen dialog above the menu. It is the shop's window
(`ShopWindow.cpp`: the same centring, shell, grid, sizes) on an opaque void (#05070d) background, with these
differences.

- **Top bar**, over the right column: the search field (`Shop::query`, `ShopSearch`); the access label in its
  "open" look with the text `Endless Credits`; the editor-link button `Save build order` with an accent-dim
  border and accent text: `OrderSave{}`; the close button with the tooltip `Close without saving (Esc)`:
  `OrderClose{}`. No auto-buy button, no editor button.
- **Left column** (in the hero's place; the hero is not drawn): a box over the full height, padding 12, fill
  `shop-panel-bg`, 1 px shop-line border, radius 4, a column with gap 8:
  1. **Name**: a default field over the full width, bold, at most 40 characters, text `OrderEditor::name`;
     a change sends `OrderName{text}`.
  2. **Figure**: a select over the full width, 8 px under the name, with `OrderEditor::figures` (view:
     `Any Operative`, then `LUX`, `HUSH`, `MAGPIE`, `HALO`, `AFK`, `OMA`, `OPAL`, `VOLTY`, `MVP`, `SUDO`); a
     choice sends `OrderFigure{figure = id}` (empty for `Any Operative`).
  3. **Title** (chrome) `Purchase order`: accent 12 px weight 750, upper case, letter spacing 0.14 em, 4 px
     padding above.
  4. **The order list**: takes the rest of the height, scrolls vertically, rows 2 px apart. When a new frame
     arrives while the list is scrolled to its end (within 4 px), it is scrolled to its end again.
     - No entries: `OrderEditor::emptyText` in ink-2 12 px, line height 1.45, padding 8 px 0. View:
       `Nothing bought yet. Buy on the right, as in the match shop: the order of your clicks is the order of the purchases.`
     - One row per `OrderEntry`: five columns, gap 8, centred: 2.2 em | the rest | its content | 3.6 em |
       22 px (em of 12 px); padding 3 px 8 px, fill shop-inset, a transparent 1 px border (hover: shop-line),
       radius 3, 12 px.
       1. the entry's number, from 1, right-aligned, ink-3 tabular;
       2. the text, a column: `label` in weight 650, one line, ellipsis (view: `Weapon`, `Needle`,
          `Needle: Damage`, `Needle (a second copy)`, `Needle (copy 3)`, `Needle again (a repeat)`); when not
          empty `detail` in ink-2, one line, ellipsis (view: `64`, `40%`, `9 m`); when not empty `problem` in
          warn, wrapping, line height 1.35 (view: `Not bought: the order bought this Program already.`); when
          `waiting`, under it a left-aligned default button at least 20 px high, padding 0 8 px, 12 px, 2 px
          above: `Keep as a second copy` (chrome), tooltip
          `Keep this purchase: the match buys a second copy of the Program`: `OrderKeepCopy{index}`;
       3. `cost` in gold tabular, one line (view: `120 CR`, `40 CR back`; `—` in ink-3 for an entry with a
          problem);
       4. `total`, right-aligned, ink-3 tabular (view: `1240`);
       5. `×`: a 22 × 22 button without border or fill, ink-3 15 px (hover bad), tooltip (chrome)
          `Remove this entry`: `OrderRemoveEntry{index}`.
     - An entry with a `problem` has a warn border. An entry that buys a further copy has its label in warn
       ("Missing", item 12).
  5. **Footer**: 8 px padding above, a 1 px shop-line line on top, both ends justified: `OrderEditor::footer`
     in gold weight 700 tabular (view: `12 entries · 3400 CR`); the editor-link button (chrome) `Undo last`:
     `OrderUndo{}`.
  6. **Export buttons**, a row with gap 8, two editor-link buttons of equal width (chrome): `Export file`,
     tooltip `Save this build order as a file to pass on`; `Copy as text`, tooltip
     `Copy this build order to the clipboard`. Both: `OrderShare.cpp`, for the order as it stands in the editor
     (name, figure, entries; an empty name counts as `Build order`).
- **The sheet on the right**: the sheet grid with its three panels from `Shop::body`, `programs`, `passives`,
  all rows as in the match (`SheetPanel.cpp`, the row files, the inspector). The wallet is endless: every step
  is affordable, nothing is pending, no step is locked. A + sends `ShopStep` as in the match and the client
  appends the entry; a − takes the last matching entry back. The `Editor ›` action of a Program only produces a
  message.
- **Window footer**: the status line shows `OrderEditor::message` in accent; the hint (chrome) reads
  `Buy in the order the match should buy · − takes the last such step back · reference prices`
- **Keys**: no key leaves the dialog. Escape, wherever the focus is, sends `OrderClose{}` (nothing is saved, no
  question). The sheet's keys work as in the match (`/`, arrows, `+`, `-`). On opening the focus is on the
  close button.
- While a file or a text is dragged over the dialog the window has a 2 px dashed accent outline drawn 4 px
  inside. A drop is handed to `OrderShare.cpp`.
- **Messages** (view, `OrderEditor::message`; each stays until the next one, an empty one clears the line):
  - `A build order holds at most 300 entries.`
  - `The shop does not offer that step for this build.`
  - `Needle (a second copy): this order holds that Program already, so this entry buys one more of it. Remove it with × if you meant an upgrade.`
  - `3 entries removed (the later ones depended on the first).`
  - `Entry 4 now buys a second copy of the Program.`
  - `Build orders are made of shop steps; the advanced editor stays in the match shop.`
  - on opening an order that no longer fits:
    `2 entries no longer fit and are skipped. They are marked in the list; nothing else is bought instead.`,
    `1 repeat purchase waits for your word (second copy or remove). They are marked in the list; nothing else is bought instead.`
  - `Exported. Drop such a file onto this editor or the Build orders tile to import it.`
  - `Copied to the clipboard.`, `The browser refused the clipboard. Use Export file instead.`
  - `Imported "Smoke carry" as a new build order (12 entries). Save to keep it.` followed by the notes of the
    import (below), and every refusal of an import.

## OrderShare.cpp
The platform side of passing build orders on: the file dialogs, the clipboard, a drop. It turns a file or the
clipboard into a text and hands it to the client (`OrderImport{text}`), and writes a text the client made. It
reads nothing of the text.

- **File name**: the order's name in lower case, every run of characters outside a to z and 0 to 9 replaced by
  one `-`, `-` removed from both ends; an empty result is `build-order`; then the ending `.build-order.json`.
  `Smoke carry` gives `smoke-carry.build-order.json`.
- **Format** (written by the client; shown for the still): JSON with two spaces of indentation and a line break
  at the end:
  ```json
  {
    "format": "cyberlane-build-order",
    "version": 2,
    "name": "Smoke carry",
    "figure": null,
    "entries": ["stat:weapon:up", "add:needle:needle"]
  }
  ```
  `figure` is null or an Operative's id. Version 1 files are still read.
- **Size limit**: 96 × 1024 = 98,304. A file larger than that in bytes is not read at all and gives the message
  `That file is too large to be a build order.` A text longer than that in characters is refused by the client.
- **Export** (tile `Export`, editor `Export file`): the platform's save dialog with the file name above; the
  text is written as UTF-8.
- **Copy** (tile `Copy`, editor `Copy as text`): the text goes to the clipboard.
- **Import file** (tile): the platform's open dialog, filter `*.build-order.json` and `*.json`, one file.
  Cancelling does nothing.
- **Paste** (tile button `Paste`; also the paste shortcut while the focus is in the tile's body and not in a
  text field): the clipboard's text is handed to the client.
- **Drop** on the tile or on the build-order editor: the first dropped file is read (size limit above); without
  a file, dropped plain text is taken; without either the message is
  `Nothing that could be read was dropped. Drop a build-order file.` While something is dragged over the target
  it shows its dashed outline; the outline goes when the drag leaves or drops. A drop on the tile imports a new
  build order into the library; a drop on the editor loads the order into the editor as a new copy (saving it
  never replaces the order that was open).
- **Messages** (view; tile: `BuildOrders::status`, editor: `OrderEditor::message`):
  - success, tile: `Exported "Smoke carry" as smoke-carry.build-order.json.`,
    `Copied "Smoke carry" to the clipboard.`,
    `Imported "Smoke carry" (12 entries) as a new build order. Edit it to rename or change it.`
  - notes appended to an import, separated by a space: `It had no usable name and was given one.` (the name is
    then `Imported build order`);
    `It was made for an Operative this game does not know and now fits any Operative.`;
    `It comes from an older game: 1 repeated Program purchase waits for your word in the editor (a second copy, or remove it).`
    (several: `2 repeated Program purchases wait for your word …`);
    `1 entry is not in this game's shop and was left out: prog:needle:root.do[0]:amount.flat:up.` (several:
    `5 entries are not in this game's shop and were left out: a, b, c, d and 1 more.`; four are named at most)
  - refusals: `The library is full. Delete a build order before importing another.`;
    `This is not a build-order file: it is too large (a build order has at most 300 entries).`;
    `This is not a build-order file: the text is not JSON.`; `This is not a build-order file.`;
    `This is not a build-order file: it lacks the mark "cyberlane-build-order".`;
    `This is not a build-order file: it names no version.`;
    `This build order was written by a newer version of the game (format 3; this game reads up to 2). Update the game to import it.`;
    `This is not a build-order file: it has no list of entries.`;
    `This build order has 412 entries; a build order holds at most 300.`;
    `Entry 7 of this build order is not a shop step. Nothing was imported.`;
    `None of the 9 entries of this build order exists in this game's shop (the first: add:oldthing:oldthing). Nothing was imported.`
  - the platform's own failures, in the browser's words: `That file is too large to be a build order.`;
    `Nothing that could be read was dropped. Drop a build-order file.`;
    `The browser refused the clipboard. Use Export instead.` (tile, copy);
    `The browser did not hand out the clipboard. Click into this tile and press Ctrl+V instead.` (tile, paste);
    `The browser refused the clipboard. Use Export file instead.` (editor, copy).
- How the texts to write reach this file and how its outcomes reach the status lines is open: "Missing",
  item 12.

---

## Icons

All paths are below `art/`; content paths follow `CyberlaneAssets::ContentPath`. Which icon a row shows is the
view's (`ShopRow::icon`, `EditorProgram::icon`); the tables say what the browser showed, for the stills.

**Stat atlases.** `ui/gen/stats.webp` ("base") and `ui/gen/stats-extra.webp` ("extra"): 288 × 288 each, a grid
of 3 × 3 cells of 96 × 96; a cell is named column-row from the top left, both from 0. A cell is drawn as a
circle (the cell scaled into it) with a 1 px shop-rim border and a glow 0 0 8 px rgba(82,214,255,0.24).

| Stat id | Atlas, cell | Stat id | Atlas, cell |
|---|---|---|---|
| weapon | base 0-0 | attackRange | extra 0-0 |
| fireRate | base 1-0 | projectileSpeed | extra 1-0 |
| integrity | base 2-0 | integrityRegen | extra 2-0 |
| plating | base 0-1 | vision | extra 0-1 |
| firewall | base 1-1 | bandwidthRegen | extra 1-1 |
| mobility | base 2-1 | energyRegen | extra 2-1 |
| compute | base 0-2 | chassis | extra 0-2 |
| bandwidth | base 1-2 | resilience | extra 1-2 |
| energy | base 2-2 | any other stat | extra 2-2 |

Stats with a tile of their own in place of an atlas cell (drawn in the same circle, scaled to cover): lifesteal
`shop/lifesteal`, critChance `attack/14`, kineticPen `attack/02`, techPen `attack/15`, healPower `control/10`,
rechargeHaste `shop/rch_time`.

**Section icons** of the panel heads (atlas cells, `clamp(20, 2.4 vh, 28) [25.92]`): Body extra 0-2, Programs
base 0-2, Passives extra 2-2.

**Tiles.** Two sets of 256 × 256 PNG tiles:
- Program tiles `icons/round16/tiles/<set>/<nn>.png`, sets `attack`, `control`, `utility`, `nn` from `01` to
  `16`; written `<set>/<nn>` (`attack/07`). The fallback tile is `utility/15`.
- Shop tiles `icons/shop/<name>.png`, written `shop/<name>`: banish, blind, break_passive, brush, camouflage,
  carry_ally, charm, clone, damage_reduction, decoy, disarm, disguise, echo, enclosure, evasion, fear, ground,
  heal_reduction, health_floor, invulnerable, lifeline, lifesteal, overclock, pickup, polymorph, rch_time,
  reset, revive, rewind, sleep, smoke, snapback, spellblade, spellburn, stance, steal, sticky, suppress, swap,
  taunt, terrain_pass, tether, timestop. A shop tile that is missing is drawn as `utility/15`.

Where tiles are drawn and at which size:

| Place | Size | Frame |
|---|---|---|
| Program icon of `Equipped`, `Innate` | `clamp(24, 2.8 vh, 32) [30.24]` | radius 4, 1 px shop-rim-hi, glow |
| Program icon of `Starter` | `clamp(22, 2.5 vh, 28) [27]` | the same |
| sub tile of sub rows | `clamp(16, 1.7 vh, 19) [18.36]` | radius 3, 1 px shop-line |
| selector pill | 17 | radius 3, 1 px shop-line |
| family heading | 13 | radius 2, 1 px shop-line |
| editor list row | 32 | none |

**Family icons**: damage `attack/01`, control `control/02`, protection `control/11`, mobility `utility/04`,
vision `utility/07`, summons `utility/08`, signature `shop/revive`, conditions `shop/rch_time`, other
`utility/15`.

**The Credit coin**: `ui/gen/credit.webp` (160 × 160), drawn contained and centred: `clamp(13, 0.95 vw, 17)
[17]` in a price column, `clamp(22, 1.65 vw, 28) [28]` in the credits box. Dimmed with a dimmed price
(saturation 0.25, brightness 0.68).

**The tint rule.** Program tiles are drawn in the accent colour #62c9e5. A Program's own icon (the image of
`Equipped`, `Starter`, `Innate` rows and of the editor's list) is shifted to its damage type's colour: kinetic
#f0dfb8, tech #4aa8ff, override #a77bff; a Program without damage stays #62c9e5. `SProgramIcon` does it as a
tint in the material; the browser's measure, for the still: hue turned by the difference of the two hues,
saturation scaled by the ratio of the two saturations (held between 0 and 3), brightness by the ratio of the
two lightnesses (held between 0.8 and 1.3). **Not tinted**: shop tiles; the tile a Program row shows in place
of its own icon (a passive's dedicated tile, a Program whose main block has a shop tile); every sub tile,
selector tile and family tile; stat icons; the coin.

---

## Faults of the browser shop that are not copied

Each was checked in the code named.

1. **The shop key typed into a field closed the shop.** `C/game/input.ts:91-99` takes the shop key before
   anything else while the shop is open and exempts only elements of the class `shop-search`. The editor's name
   field, its key fields and its number fields are not of that class, so P in a Program's name closed the shop.
   Port: the shop key is ignored while any text field has the focus.
2. **Escape closed the whole shop while the editor's add menu was open.** The same handler takes Escape at the
   window, before the editor's own key handler (`C/shop/editor.ts`, `onKey`) could close the menu. Port: Escape
   closes the add menu first.
3. **Removing a Program in the editor read as a purchase.** `C/shop/advancedEditor.ts:95` hands the name
   `Remove <name>` and no refund to `Checkout.buy` (`C/shop/shop.ts`, the editor's callback passes refund 0), so
   the footer read `Buying Remove Needle…` and afterwards `Remove Needle sold · +96 CR` or
   `Remove Needle installed · 0 CR`. Port: the client words the removal; the widget shows `Checkout::message`.
4. **An empty delta pill.** `C/shop/sheetView.ts`, `updateCredits`: a change that cost nothing (badge `Done`)
   showed the pill over the wallet with no text. Port: no pill while `ShopHero::delta` is empty.
5. **A bare `Counterplay:`.** `C/shop/sheetInspector.ts` always drew the counterplay line, also with no text
   behind the label. Port: the line is absent while `Inspector::counterplay` is empty.
6. **A draft thrown away.** `C/shop/advancedEditor.ts`, `update`: any change of the build's revision (also a
   purchase by auto-buy or by a script while the player edits) rebuilt the list view and dropped the Program
   being edited without a word. This is the client's to mend; the widgets draw `Shop::view` and
   `Editor::draft`.

Kept as it was, and named so that nobody takes it for a slip: on a row whose minus sells or removes the whole
thing, neither the minus nor the plus repeats while held; Escape in the search field closes the shop; Escape in
the build-order editor closes it without a question; deleting a build order asks nothing.

## Missing in the view

What a widget of this sheet needs and `shop.h`, `editor.h`, `intents.h` do not carry. Until an item is settled,
the file leaves it out; the field belongs in the view.

1. **Chrome strings.** `UI.md` says a widget holds no text but key names; the view has no field for the fixed
   labels marked "chrome" in this sheet: the search placeholder, `Clear filter`, `Advanced editor`,
   `‹ Back to sheet`, `Close (<key>)`, `Operative`, `Credits`, `Body`, `Programs`, `Passives`, the footer hints,
   `Counterplay: `, `Close choices`; in the editor `New Program`, `Edit`, `Duplicate`, `‹ Programs`, `Name`,
   `Name your Program`, `Kind`, `Choose a kind`, the kind tooltip, `↶ Undo`, `Redo ↷` and their tooltips,
   `On-hit strength (proc)`, `This Program cannot be bought yet`, `Show`, `Click to close`, `partial`,
   `most expensive part`, the three cost tooltips, `Change type` and its tooltip, `Move up`, `Move down`,
   `Remove`, `required`, `+ Add`, `Clear`, `Not in effect here (N)`, `Flat`, `Scaling ▸`, `On`, `Off`,
   `lower_case_name`; in build orders the tile's title, button labels, tooltips, the share note, `Purchase order`,
   `Save build order`, `Undo last`, `Export file`, `Copy as text`, `Keep as a second copy`, `Endless Credits`,
   the editor's hint. Either the rule is relaxed for fixed labels, or the view gets them: `Shop::labels`,
   `Editor::labels`, `BuildOrders::labels` as structs of `Text`.
2. **`ShopRow`: which field carries what, where the header does not say.** This sheet assumes: the count of a
   `GroupHeader` and of a `FamilyHeading` in `tag`; the toggle text of a `SectionTitle` in `tag`; a `Selector`'s
   value in `now`; the second line of `Starter`, `Equipped` (summary), `Effect`, `StepRow` (readout),
   `RechargeSource` (value), `Removal`, `Choice`, `EmptySlot`, `Innate` and a stat's hint in `sub`; a `Search`
   row's placeholder in `name`; an `EmptySlot`'s `up` with `exists` = a starter can be chosen, `lock` and
   `missing` of the cheapest starter. The comments of `shop.h` should say so.
3. **The cursor by pointer.** `ShopNavigate` moves the cursor by steps only. A press on a row gives it the
   cursor in the browser (the `+` and `-` keys then act on it). Add `struct ShopFocusRow { std::string row; }`.
   Also Arrow Down in the search field goes to the first row of the whole sheet, which `ShopNavigate{toStart}`
   (start of the current list) does not say; `ShopFocusRow` with the first navigable row's key covers it.
4. **`ShopRow`: the inner list a row belongs to.** The flat list does not say which rows share a list with its
   own height limit and scroll (starter list, passive list, add-effect list, recharge add list, scaling list,
   tray). Add `Text list` to `ShopRow` (the browser's keys: `drawer:starters`, `drawer:passives`,
   `drawer:add:<program>`, `rch:<program>`, `tray:<selector row>`, the scaling toggle's key); rows with the
   same non-empty value sit in one inner list.
5. **`ShopRow` and `RowChoice`: looks that cannot be derived.**
   - `ShopRow::compact` (bool): the compact selector pill and its strip. (This sheet falls back on "a `Selector`
     with an empty `icon` is compact".)
   - `ShopRow::scaling` (bool): a `StepRow` that is a scaling part (its name is accent).
   - `ShopRow::priceLook` (`Coin`, `Plain`, `Refund`): whether the price column has a coin (`120`, `+40`, `0`),
     is the plain `Max`, or is the green `+40 CR` of a switch that pays back; `Refund` also gives the single
     button its `↩` on the minus look.
   - `RowChoice::look` (`Link`, `SubtleLink`, `Button`): the action line mixes text links (`+ add effect`),
     subtle links (`+ tuning`, `+ scaling`) and boxed buttons (`Editor ›`, `Sell +200`).
6. **`ShopRow::tip`** (Text): the tooltip of a stat's name (`Weapon (+4/lv · no level cap)`), of the Uplink's
   row (`Return to your base`), and of a scaling row's readout (`Next: 90 + 60% Compute`).
7. **The refund pop's text.** `Step` has only the number (`price`); the pop reads `Refund 80`. Add `Text pop` to
   `Step` and to `RowChoice` (the recharge remove button).
8. **Icons.** The form of an icon id is not laid down (`ShopRow::icon`, `EditorProgram::icon`): this sheet needs
   three kinds told apart: an atlas cell (`stat/base/0-0`), a tile (`shop/revive`, `attack/07`), nothing. And
   the tint: add `iconTint` (the damage type, or none) to `ShopRow` and `EditorProgram`; only a Program's own
   icon is tinted.
9. **`EditorDraft` and `EditorParam`.**
   - `EditorDraft::installError` (Text): the refusal of an install, shown beside the install button
     (`EditorProgram::error` exists for the list only).
   - `EditorDraft::nameError`, `procError` (bool): which header field a header error marks.
   - `ParamOption::tip` (Text): the tooltip of a kind (each block's summary).
   - `EditorParam::whole` (bool): the setting takes whole numbers only (typing is checked against it; a step of
     1 does not imply it).
   - `EditorParam::doc` (Text): the label's tooltip; today it is the part of `hint` after `<label>: `.
   - `ParamOption` as an enum's placeholder (`Choose...`, `<value> (not allowed)`): this sheet assumes the entry
     that is `selected` and not `enabled`; the header should say so.
   - `EditorParam::unit` with `percent`: say that `unit` then holds what follows the percent sign (` per second`
     or nothing).
10. **`EditorCard` and `EditorSlot`.**
    - `EditorCard::inList` (bool): the card sits in a list slot and shows `↑` and `↓` (a single slot's card shows
      neither; a list of one shows both disabled).
    - `EditorSlot::plain` (bool): hide the slot's head (a filled single slot whose block has the slot's name:
      "Charges" in "Charges").
    - `EditorSlot::error` (bool): an error names this slot (its left line turns bad).
    - `EditorSlot::addLabel` (Text): `+ Add charge bank` for a slot that accepts one block (today the widget
      would have to build it from `accepts[0].label`).
11. **`EditorDraft::flashPath`** (Text) and **`flashNew`** (bool), with the display time of the change: which
    card flashes after the last change (900 ms in its edge colour for a new card, 650 ms gold for a moved or
    retyped one).
12. **Build orders.**
    - `BuildOrders::figure` (Text): the picked Operative's id, for `OrderChoose{figure, id}`.
    - The text and the file name to write. Add `PresetRow::shareText`, `PresetRow::fileName`,
      `OrderEditor::shareText`, `OrderEditor::fileName`; or intents `OrderExport{id}` and `OrderCopy{id}` (an
      empty id for the editor's draft) answered by a field `BuildOrders::outgoing { Text fileName; Text text;
      bool toClipboard; }`.
    - The outcome of a platform operation, so that the client can word the status: an intent
      `OrderShareResult { enum { Exported, Copied, ClipboardRefused, PasteRefused, FileTooLarge, NothingDropped,
      Cancelled } what; std::string id; }`.
    - Where an import goes: `OrderImport{text}` does not say whether it came to the tile or to the open editor;
      the client can take `OrderEditor::open` for it, and the header should say so.
    - `OrderEntry::furtherCopy` (bool): the entry buys a further copy (its label is warn).
    - The top bar of the build-order editor: this sheet assumes `Shop::access` reads `Endless Credits` and
      `Shop::canShop` is true while `OrderEditor::open`.

## Fixed and free

| File | Fixed | Free |
|---|---|---|
| `ShopWindow.cpp` | sizes, the octagon and its 2 px frame, grid, bar order, every state and string, hero layout, delta timing, keys | the frame's metal and glow, the backdrop's softness, the painting's sharpness |
| `SheetPanel.cpp` | head, paddings, containers by depth, inner list heights, cursor keys, scroll and focus keeping | the panel's surface, the scroll bar's look, smooth scrolling into view |
| `RowStat.cpp` | parts, order, sizes, the three value columns, strings | the icon's rim glow |
| `RowGroup.cpp` | height, label look, chevron turn of 110 ms | hover sheen |
| `RowEmptySlot.cpp` | parts, the dashed socket, the + that stays enabled while locked | the socket's line quality |
| `RowStarter.cpp` | parts, sizes, one buy button | the image's frame glow |
| `RowEquipped.cpp` | parts, level line, block and drawer on expanding, tooltips | the block's surface |
| `RowInnate.cpp` | parts, the tag, no actions | nothing beyond the surface |
| `RowSelector.cpp` | the two strips, both pill forms, open look | the pill's bevel |
| `RowSelectorOption.cpp` | parts, the three price forms, `✓` and `↩` | the tray's surface |
| `RowSection.cpp` | the three heading forms, their text looks | nothing beyond the surface |
| `RowRecharge.cpp` | the one-line ident, the remove button and its pop | nothing beyond the surface |
| `RowEffect.cpp` | parts, wrapping summary, block on expanding | the block's surface |
| `RowStep.cpp` | parts, readout, the nesting of scaling | nothing beyond the surface |
| `RowRemoval.cpp` | parts, minus only | nothing beyond the surface |
| `RowChoice.cpp` | parts, one buy button | nothing beyond the surface |
| `RowActions.cpp` | the four forms, order, link and box looks | hover sheen |
| `RowFamilyBar.cpp` | chip sizes, the selected look, the scroll reset | chip bevel |
| `RowNote.cpp` | text look, the search field, its key | nothing beyond the surface |
| `RowControls.cpp` | pip rule, price forms, every button state, 380 ms and 140 ms, the pop, 1.4 s and 1.7 s, the error box, the countdown | the gold button's metal and glow, the flash's softness |
| `Inspector.cpp` | placement, content, 80 ms, 110 ms | the card's shadow and blur behind it |
| `EditorList.cpp` | toolbar, row parts and order, label rules | the buttons' surface |
| `EditorForm.cpp` | toolbar, install states, notice and its 7 s, banner, header, keys, read-only | the form's surfaces |
| `EditorCard.cpp` | edge colours, backgrounds by depth, head, chip, controls, order of the parts, the fold, slots, 900 ms and 650 ms | the card's bevel, the flash's softness |
| `EditorParam.cpp` | the six kinds, slider positions and scales, typing and clamping, sanitising, the set's last value | the slider's handle and track rendering |
| `EditorAddMenu.cpp` | place, 300 px, grouping, keys, closing rules, what follows a choice | the menu's shadow |
| `OrderTile.cpp` | body order, item parts, button order and looks, texts | the tile's surface, the fold's motion (at most 120 ms) |
| `OrderEditor.cpp` | the window's variant, the left column, row columns, the pinned scroll, keys | the surfaces |
| `OrderShare.cpp` | file name rule, filter, size limit, drop order (file, then text), outline | the platform's dialogs |

## Not determinable

- **Row heights.** The browser's rows take the height of their content; this sheet gives paddings, font sizes
  and line heights, and the stills settle the rest (the fonts differ from the browser's, `UI.md` section 2).
- **Native controls.** The browser drew select lists, the fold's arrow of "Not in effect here", the text
  caret and the thin scroll bars itself; their look in Slate is that of `SSelect`, `SFold`, `SField`, `SScroll`.
- **Tooltip timing.** The browser's tooltips appeared after its own delay; `UI.md` sets 650 ms. The refund pop
  and the sell-lock box are not tooltips and show at once.
- **The view's depths.** `shop.h` names depths 0 to 2; the browser nests deeper (a scaling row under a
  parameter under an effect, the scaling list under that). The containers of `SheetPanel.cpp` are written for
  any depth; which depth the client gives each row is not laid down.
- **The cursor inside an `Actions` row.** In the browser every toggle of an action line was a cursor stop of its
  own; in the view the line is one row. Whether the client gives each toggle its own row is open.
- **Which panel `ShopNavigate` moves in** and whether it enters inner lists: the client's; the browser's rule is
  described under "The keyboard cursor".
- **The fallback image of the hero** when a figure has no stage painting: the portrait of `ui/menus.md`
  (`SPortrait`); its crop there.
- **Words that name the browser.** The storage line (`Stored in this browser. …`) and the clipboard refusals
  (`The browser refused the clipboard. …`, `… press Ctrl+V instead.`) do not fit a native game; what the client
  says in their place, and whether a clipboard refusal can occur at all, is a decision of wording and the client's.
- **The "first problem"** of the banner's `Show`: the browser took the first error in the compiler's order, this
  sheet the first marked card in display order; the two can differ when several cards have errors.
- **The exact stat groups, Program names, prices and block labels** in the examples are taken from the browser's
  code paths and the rules' labels where they could be read (`Offence`, `Line skillshot`, `Hit recharge`); the
  figures (`120`, `60 → 64`) are made up for illustration and are not balance values.
