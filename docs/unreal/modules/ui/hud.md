# CyberlaneUI sheet: the match interface (`Private/Hud/`)

Conventions: `../README.md`, `../UI.md` and `tokens.md`. One section per file of `Private/Hud/`. Reference paths:
`C/` = `packages/client/src/`. View fields are named as in `native/client/view/` (`Hud::`, `Self::`,
`Entity::`, `Frame::`).

Conventions:
- Token names are those of `tokens.md` (`--c-ink`, `--hud-border`, …). "the team colour" of an element is
  `--c-team-a` or `--c-team-b` by the absolute team; a view field that carries a `Relation` gives the team as:
  `Self` and `Ally` = `Self::team`, `Enemy` = the other team, `Neutral` = no team.
- `u` = `Unit` (`--hud-unit`, 1.4 px at 1920 × 1080). `Edge` = 20, `Pad` = 11.2, `Text` = 15.4, `Micro` = 12.6
  at 1920 × 1080. Values "at 1920" are for 1920 × 1080; a widget uses the rule.
- `ws` = `WorldScale` (1.2 at 1080 px height and default zoom).
- "HUD frame" = the frame of `tokens.md`, section 2 (seam border with alloy top edge, terminal metal, terminal
  edge, HUD shadow). "Bezel 10 u" = the bezel brush at that width over the border.
- "HUD label" = the text style `HudLabel` (mono, 650, `Micro`, line height 1.2, tracking 0.14 em, upper case,
  `--hud-ink-soft`).
- "Dialog head" (`C/ui/hud-dialogs.css:3-12`): a row, items centred, ends apart, gap 12 px, padding 9 u × 13 u
  (12.6 × 18.2), fill `--terminal-cell`, bottom border 1 px `--alloy-edge`. Its title: `--c-ink`, 17 u (23.8),
  weight 800, tracking −0.025 em. Its close button: a tool button (section ToolsPanel) of at least 26 u × 26 u
  (36.4), no padding, holding the `close` icon.
- HUD text default: `--font`, `Text`, `--c-ink`, tabular numbers (`C/ui/hud.css:9-11`). The HUD takes no pointer
  events except on buttons, the minimap, stat cells, strip portraits and structure pips (`hud.css:13-14`) and
  the dialogs.
- Layers are those of `UI.md` section 2 (vignette −10, world marks 0, HUD 10, capture hint 11, transient stacks
  11–12, recap 13, script chip 14, scoreboard 15, help and in-match menu 16, result 30, cut-in 38, cursor 100).
- Show and hide are instant unless a section names a transition.
- Strings are given as they appear; `<x>` is a placeholder. A text marked `(own)` is a literal of the widget;
  every other text comes from the view at run time (`UI.md`, section 1). The marks of this sheet were set where
  the browser's drawing code holds the literal (not a model); a fixed label without a mark and without a view
  field is a field to add to the view.

## TeamStrip.cpp
**Purpose.** The strip at the top centre: both teams' names, portraits and structure pips, the match clock and
the takedown score.

**View fields.** `Hud::clock`; `Hud::own`, `Hud::other` (`TeamStrip`: `name`, `relation`, `score`, `players`
(`StripPlayer`: `name`, `figure`, `state`, `seconds`, `own`), `lanes` (`StripLane::structures`:
`StripStructure`: `name`, `glyph`, `state`, `seconds`, `health`)); `Self::team` (which of the two is team A).

**Anchor and size.** The header (`.hud-header`, `C/ui/hud-transients.css:1-7`) spans the viewport width at
top = `Edge` and centres its children in a column: the strip, then the upper transient stack. The strip is as
wide as its content: three columns `1fr auto 1fr`, so both team halves are equally wide and the clock block is
centred on the viewport. Least height `--hud-top-h` = 68 u (95.2). Each half at least 192 u wide (268.8), the
clock block at least 80 u (112). At 1920: at least 649.6 wide, top at 20.

**Structure.** HUD frame with bezel 10 u (14); border colour `--hud-border`.
1. Left half: team A. Right half: team B. (Absolute sides; the names say "Allies" / "Rivals".)
2. A half (`hud.css:121-126`) is a column with gap 4 u (5.6), padding 5 u (7) vertical and `Pad` horizontal:
   - Header row, items centred, gap `Pad`, ends apart. Team A: roster at the left, name at the right (next to
     the clock). Team B: name at the left (next to the clock), roster at the right.
   - Structure row.
3. Team name: the team colour, `Text` (15.4), weight 800, tracking 0.12 em, upper case.
4. Roster: a row, gap 3 u (4.2), one portrait per player in the view's order.
5. Portrait cell (`hud.css:127-139`): 26 u square (36.4), clipped; fill `--hud-raised`; border 1 px
   `--hud-border-soft`, top side `--alloy-edge`, bottom side the team colour; shadow (0, 1) blur 2 `--c-void`.
   Holds the face crop (SPortrait).
6. Structure row (`hud.css:140-160`): groups in the view's order (`lanes`: the Core's group first, then one
   group per lane; inside a group Core, Gate, Middle Node, Outer Node), gap 5 u (7) between groups and 3 u
   (4.2) inside a group. Team A's row and groups run right to left (the Core next to the clock); team B's run
   left to right.
7. Structure pip: 19 u square (26.6); fill `--hud-inset`; border 1 px `--hud-border-soft`; an icon of 68 % of
   the pip in the team colour: `core`, `gate` or `node` by `StripStructure::glyph`.
8. Clock block (`hud.css:161-169`): a centred column, gap 4 u (5.6), horizontal padding `Pad`, left and right
   border 1 px `--terminal-seam`, fill a vertical gradient `--hud-inset` (top) to `--hud-surface` (bottom).
   - Clock: `--hud-ink-soft`, mono 650, 12 u (16.8), line height 1, tracking 0.04 em.
   - Score row, gap 7 u (9.8): team A's score, a divider "·" in `--hud-ink-soft`, team B's score. A score: the
     team colour, mono 750, 20 u (28), line height 1.

**States.**
- Player `own`: all four border sides `--c-accent`.
- Player `Dead` ("offline"): the portrait grey, brightness 0.36; over it, centred, the respawn seconds, or "×"
  when `seconds` is empty: `--c-ink`, mono 800, `Text`, shadow (0, 1) blur 3 `--c-void`.
- Player `Unknown`: the portrait at saturation 0.45, brightness 0.7; "?" at the bottom right (1 px from the right
  edge): `--hud-ink-soft`, mono 800, `Micro`.
- Structure up and vulnerable (a Node or Gate): as in 7, with the health line.
- Structure "shielded" (up, not vulnerable): icon colour `mix(team 45 %, --hud-ink-soft)`; a `lock` icon of 45 %
  of the pip at its bottom right, `--c-ink` on `--hud-inset`.
- Structure "open" (a vulnerable Core): border the team colour, fill the team's dim shade, with the health line.
- Structure `Down` (a Gate): icon at opacity 0.25; over it, centred, the seconds until it returns: `--c-ink`,
  mono 750, `Micro`, shadow (0, 1) blur 2 `--c-void`.
- Structure `Destroyed`: colour `--c-ink-3`, the whole pip at opacity 0.52, a 1 px line of 85 % of the pip's
  width through the centre, turned −45° (rising to the right).
- Health line: at the bottom left of the pip, 1 px high, width `health` × 100 %, the team colour; drawn for "up"
  and "open" when `health` ≥ 0.

**Transitions.** Instant.

**Strings.** Clock "MM:SS" with a leading zero ("02:07", "12:07"; start "00:00"). Team names "Allies",
"Rivals". Tooltips: team name "Team A" / "Team B"; portrait "<player> · alive", "<player> · unknown",
"<player> · offline", "<player> · back online in <n>s"; pip "<structure> · <state>" and
"<structure> · down (<n>s)" with structure "Core", "Gate", "Middle Node", "Outer Node" and state "up",
"shielded", "open", "down", "destroyed".

**Pointer and keyboard.** Portraits and pips take the pointer for their tooltips only. No keys.

**Layer.** HUD 10.

**Reference.** `C/game/hud/teamStrip.ts:12-84`, `C/game/hud/teamsModel.ts:6-64`, `C/ui/hud.css:117-169`,
`C/game/hud.ts:104-112`.

**Missing in the view.**
- `StripStructure::state` has `Up`, `Down`, `Destroyed`; the strip needs "shielded" (up, not vulnerable) and
  "open" (a vulnerable Core) as well.
- The tooltip texts of portraits and pips (worded by the browser's widget).

## OperativePanel.cpp
**Purpose.** The own Operative's panel at the bottom left: portrait, figure name, Credits, three meters, six
stats, the status chip and the camp buff chips above it.

**View fields.** `Hud::panel` (`meters` (`label`, `value`, `fill`), `credits`, `stats` (`label`, `value`),
`hidden`, `status`, `respawn`, `buffs` (`name`, `time`, `fill`, `low`)); `Self::team`.

**Anchor and size.** left = `Edge`, bottom = `Edge` (`hud.css:38-43`). Width 288 u (403.2). Height by content
(about 160 at 1920). Padding `Pad`.

**Structure.** HUD frame with bezel 10 u. A grid of two columns, 72 u (100.8) and the rest, gap 7 u (9.8).
1. Portrait cell (`hud.css:44-55`), column 1, as high as the details: clipped; fill a 145° gradient
   `--hud-raised` to `--hud-inset`; border 1 px `--hud-border`, top side `--alloy-edge`, bottom side the team
   colour; a 1 px ring `--hud-inset` outside the border; the face crop (SPortrait); over its lowest 18 % a
   vertical fade from transparent to `--hud-inset`.
2. Details, column 2: four rows (head, three meters), gap 3 u (4.2), the meter rows equally high.
   - Head (`hud.css:57-70`): ends apart, gap 4 px, horizontal padding 2 u (2.8), least height 17 u (23.8).
     Figure name: bold, 14 u (19.6), tracking 0.08 em, upper case, one line, cut with an ellipsis.
     Credits: a row, gap 4 u (5.6), `--c-gold`, mono 650, 11 u (15.4), line height 1: the credit mark 15 u
     square (21), the amount, then "CR" at `Micro`.
   - Meter (`hud.css:71-90`), three: Integrity, Bandwidth, Energy. Least height 16 u (22.4), horizontal padding
     5 u (7), border 1 px `--hud-border-soft`, track `--hud-track`, clipped. Label at the left, value at the
     right (weight 750, one line): `--c-ink`, mono 550, 10 u (14), line height 1.1, with the HUD text shadow.
     Fill from the left, width `fill` × 100 %: a horizontal gradient `mix(meter 55 %, --hud-inset)` to
     `mix(meter 35 %, --hud-inset)`; over it a gloss from the bottom up: `#00000055` at 0 %, transparent at
     52 %, `#ffffff11` at 53 %, transparent at 100 %; a 1 px top line `mix(meter 78 %, white)`, a 1 px bottom
     line `#00000055`; a 2 px right edge in the meter colour. Meter colours: Integrity `#51dfca`, Bandwidth
     `--c-bw`, Energy `--c-en`.
3. Stats row (`hud.css:91-100`), across both columns: top border 1 px `--hud-border-soft`, top padding 5 u (7),
   six equal cells. A cell: centred, gap 3 u (4.2), an icon of 12 u (16.8) and the value; `--hud-ink-soft`,
   mono 600, 10 u (14), line height 1.2; the value `--c-ink`; a 1 px left border `--hud-border-soft` on cells
   two to six. Icons in order: `damage`, `speed`, `range`, `move`, `plating`, `firewall`.
4. Status chip (`hud.css:101-105`): above the panel, right-aligned, its bottom 5 px above the panel's top;
   padding 3 px 7 px; fill `--hud-surface`; border 1 px `--hud-border`; text `--hud-ink-soft` at `Text`.
5. Buff chips (`hud.css:106-114`): a wrapping row above the panel over its full width, gap 4 px, its bottom 5 px
   above the panel's top, or 31 px above it while the status chip shows. A chip: HUD frame with fill
   `--hud-surface`; a row, gap 4 px, padding 4 px 5 px 5 px; the buff glyph 13 px in `--c-accent`, the name, the
   time; `--hud-ink-soft`, mono 650, `Micro`, line height 1; along its bottom a 1 px line in `--c-accent` from
   the left, width `fill` × 100 %.

**States.**
- Meter at `fill` 0 ("depleted"): no right edge.
- Offline (`respawn` not empty): the portrait cell grey, brightness 0.65; the status chip shows `respawn` in
  `--c-warn`.
- Concealed (`hidden`, alive): the status chip shows `status` ("Hidden") in `--c-conceal` with a dashed border
  `--c-conceal-line`.
- `status` "Revealed": the chip in its normal look. Empty `status` and empty `respawn`: no chip.
- Buff `low`: chip text `--c-warn`.

**Transitions.** Meter fill width: 80 ms linear. All else instant.

**Strings.** Meter labels "Integrity", "Bandwidth", "Energy"; values "<now> / <max>" ("812 / 1040"). Credits
with thousands separators ("1,250") and "CR". Stats: damage "64", attacks per second "1.25", range "5.5", move
speed "4.20", plating "30", firewall "25". Status "Hidden", "Revealed", "Back online in <n>s". Buff chip
"<NAME> <m:ss>" ("OVERCLOCK 0:42"). Tooltips: Credits "Credits"; stats "Basic attack damage", "Basic attacks
per second", "Attack range in metres", "Move speed in metres per second", "Plating", "Firewall"
(`PanelStat::label`); status chip while concealed "No enemy sees you. An attack or cast shows you for a
moment.", while "Revealed" "In cover, but an enemy can see you", else none.

**Pointer and keyboard.** Stat cells take the pointer for tooltips. Nothing else reacts.

**Layer.** HUD 10.

**Reference.** `C/game/hud/operativePanel.ts:21-91`, `C/game/hud/operativeModel.ts:6-44`, `C/ui/hud.css:37-114`,
`C/ui/concealment.css:3-7`, `C/game/concealModel.ts:27-31`.

**Missing in the view.**
- The own figure's id (for the portrait) and its display name (the head's name line; "Operative" without one).
- The two tooltip texts of the status chip.

## ActionBar.cpp
**Purpose.** The bar at the bottom centre: its head line, twelve Program slots of the shown layer in two groups
of six, and the Uplink slot.

**View fields.** `Self::programs` (the slots; a layer is twelve slots, `slot` 0–11 the first layer, 12–23 the
second), `Hud::shifted`, `Hud::overclock`, `Self::aim` (which slot is being aimed).

**Anchor and size.** bottom = `Edge`, centred horizontally (`C/ui/hud-programs.css:1-9`). With `Slot` =
clamp(37 px, 3 vw, 54 px) (54), slot gap = 4 u (5.6), group gap = 7 u (9.8):
width = 12 × Slot + 11 × slot gap + group gap + 2 × `Pad` + 2 px (743.8); with the Uplink slot
+ Slot + slot gap + group gap (813.2). Height by content: about 103 at 1920 (padding 6 u top, `Pad` sides and
bottom; head 14 u; margin 6 u; a slot).

**Structure.** HUD frame with bezel 10 u; padding 6 u (8.4) top, `Pad` left, right and bottom.
1. Head (`hud-programs.css:11-20`): a row, items centred, gap 8 u (11.2), least height 14 u (19.6), bottom
   margin 6 u (8.4), `--hud-ink-soft`. In order:
   - "Programs" (HUD label), which takes the free space to its right;
   - the overclock line (`Hud::overclock`): `Micro`, weight 650, one line, `--c-accent`; absent when empty;
   - the layer line: `Micro`, weight 650, one line; absent when empty;
   - the passives: a row of icons, gap 3 px, at most 48 % of the head's width, scrolling sideways beyond that;
     an icon 16 u square (22.4) with a 1 px border `--hud-border` (SProgramIcon).
2. Slot row: gap = slot gap. Slots 1 to 6, then group gap (in addition to the slot gap: 15.4 between slot 6 and
   slot 7), slots 7 to 12; then, if the Operative has the Uplink, the same extra gap and the Uplink slot.
   Each slot is a ProgramSlot.
3. Above the bar, in the lower transient stack: toast, guides, subtitles, the Program tip (TransientLayout).

**States.**
- Shift held (`Hud::shifted`): the slots show the second layer; the layer line reads "Shift layer" in
  `--c-accent`. Otherwise it reads "Hold Shift for more" in `--hud-ink-soft` when the second layer holds a
  Program, and is absent when it holds none.
- With the Uplink: the wider bar.

**Transitions.** Instant.

**Strings.** "Programs" (own); "Shift layer"; "Hold Shift for more"; overclock
"OVERCLOCK · Regen ×<f> · Recharge +<p>% · <n>s" ("OVERCLOCK · Regen ×2 · Recharge +30% · 12s"). Passive
tooltip "<name> (passive): <summary>".

**Pointer and keyboard.** The passives take the pointer (tooltip, sideways scroll). Program keys by the
bindings: Q W E R D F for slots 1–6, 1 2 3 4 5 6 for slots 7–12, the same with Shift for the second layer, B
for the Uplink (defaults; `C/keybindings.ts:38-55`).

**Layer.** HUD 10.

**Reference.** `C/game/hud/programBar.ts:137-235`, `C/game/hud/actionBarModel.ts:70-105`, `C/game/actionbar.ts`,
`C/ui/hud-programs.css:1-22`.

**Missing in the view.**
- The passive Programs of the build for the head (name, icon, summary).
- The layer line's wording ("Hold Shift for more" depends on whether the second layer holds a Program).
- How the Uplink's slot is marked among `Self::programs` (the browser kept it apart from the 24 slots, as slot
  index 24).

## ProgramSlot.cpp
**Purpose.** One slot of the action bar with its icon, overlays and states. Part of ActionBar (no registrant).

**View fields.** `ProgramSlot`: `id` (empty = an empty slot), `icon`, `name`, `charges`, `maxCharges`, `fill`,
`chargeReadyAt`, `stage`, `stageEndsAt`, `on`, `bandwidthCost`, `energyCost`, `ready`, `blocked`, `queued`,
`borrowed`; `Self::aim.slot`; the key's label from the bindings.

**Anchor and size.** A square of `Slot` (54 at 1920), clipped (`hud-programs.css:23-27`).

**Structure,** back to front:
1. Body: border 1 px `--hud-border`, bottom side `--c-accent-dim`; fill `--terminal-cell`; a 1 px inner top
   line `--alloy-edge`.
2. Icon (SProgramIcon): inset 2 % on every side (96 % of the slot), covering.
3. Recharge sweep, over the whole slot: a clock wipe that starts at 12 o'clock and runs clockwise; the sector
   from 0° to `fill` × 360° is clear, the rest is covered with `rgba(4, 6, 12, 0.72)`. Drawn only while
   `charges` < `maxCharges`.
4. Lock text: a band across the full width at the vertical centre, vertical padding 2 px, text centred,
   `--c-warn` on `--hud-inset`.
5. Key: top 3 px, left 3 px. `--c-ink`.
6. Charges: top 3 px, right 3 px. `--c-accent`.
7. Charge countdown: centred on the slot; least width 3 ch + 4 px, padding 1 px 2 px, fill `--hud-scrim`, text
   centred, size clamp(12 px, 10 u, 14 px) (14), weight 700.
8. Cost: a strip along the bottom over the full width, padding 2 px 1 px, text centred, one line with an
   ellipsis, `--hud-ink-soft`, 8 u (11.2), fill `--hud-inset` at 86 % opacity.
9. Recast stage: a band over the full width, its bottom 13 u (18.2) above the slot's bottom, vertical padding
   2 px, text centred, `--c-ink`, 8 u (11.2), on `--hud-inset`; along its bottom a 1 px line `--c-accent` from
   the left, width = share of the stage's time left.
Overlays 4 to 9 share: mono 650, `Micro`, line height 1, tabular, the HUD text shadow
(`hud-programs.css:44-47`). An overlay with empty text is absent.

**States.**

| State | When | Change |
|---|---|---|
| empty | `id` empty | fill a 145° gradient `--hud-inset` (to 40 %) to `--hud-surface`; border `--terminal-seam` on all sides; inner shadow (1, 2) blur 3 `--c-void`; no icon; key in `--hud-ink-soft`; no pointer reaction; not a tab stop |
| filled, castable | `id` set, no lock | bottom border `--c-accent` |
| locked | `ready` false with a reason | bottom border `--c-accent-dim`; icon at opacity 0.63; the lock text if the reason has a short form |
| no charge | the reason is "no charge" | as locked; charges figure in `--c-warn`; no lock text; the charge countdown shows when the view words one |
| hover | pointer over a filled slot | border `--c-accent` on all sides |
| aiming | `Self::aim.shown` and `aim.slot` is this slot | border `--c-accent` on all sides and a 1 px inner ring `--c-accent` |
| flash | for 260 ms after the slot's cast was sent | as aiming |
| recast | `stage` > 0 | border `--c-accent` on all sides; the stage band shows; the lock text is hidden |
| on | `on` (a toggle that is switched on) | bottom border `--c-ok` |
| Uplink slot | | fill `mix(--c-accent 10 %, --hud-inset)`; cost strip reads "Uplink" when it has no cost |
| keyboard focus | | the focus outline of SButton (2 px `--c-accent` at 1 px distance) |

The charges figure shows when `maxCharges` > 1 or `charges` = 0, and not while the charge countdown shows.

**Transitions.** Border colour: `--fast` with `--ease` (the button rule). Sweep, flash and overlays instant.

**Strings.** Key: the binding's label without "Shift+" ("Q", "1"). Charges "<n>". Charge countdown "<n>s"
("4s"; at least "1s"). Cost: "<n> BW", "<n> EN", "<n> HP", "<n> CR"; with more than one cost the first and
" +" ("40 BW +"). Lock text: "BW" (not enough Bandwidth), "EN" (Energy), "HP" (Integrity), "CR" (Credits),
"LOCK" (casting disabled), "RANGE" (out of range); none for "no charge" and "already casting". Stage
"<next>/<of> <t>s" ("2/3 1.4s"). The slot has no tooltip of its own; hovering opens the Program tip.
Accessible name: "<key>: <hint>, <cost>" with hint "<name>", "<name> · <reason>" (reasons "No charge", "Not
enough Bandwidth", "Not enough Energy", "Not enough Integrity", "Not enough Credits", "Casting disabled", "Out
of range", "Already casting") or "<name> ready in <n>s"; an empty slot "<key>: Empty Program slot".

**Pointer and keyboard.** Left button down on a slot acts as the slot's key press (on press, not on release).
A filled slot is a tab stop; Enter or Space on it acts the same. Pointer over or keyboard focus on a filled slot
shows its Program tip; leaving hides it.

**Layer.** HUD 10.

**Reference.** `C/game/hud/programBar.ts:6-135`, `C/game/hud/actionBarModel.ts:13-68`,
`C/ui/hud-programs.css:23-70`, `C/game/actionbar.ts:80-82`, `C/game/guide/chargeWaitModel.ts:35-36`.

**Missing in the view.**
- The lock's kind (no charge, no Bandwidth, no Energy, no Integrity, no Credits, disabled, out of range, busy)
  for the short lock text and the colour of the charges figure; `blocked` is a sentence.
- The worded charge countdown ("4s") and, for a recast, the number of stages and the stage's whole duration
  (label "<next>/<of> <t>s" and the line's share).
- The cost strip's wording, and the Integrity and Credits costs (`bandwidthCost` and `energyCost` only).
- The flash (the 260 ms after a cast of this slot was sent).
- The damage type for the icon's tint (`tokens.md`, SProgramIcon).

## ProgramTip.cpp
**Purpose.** The card of the Program under the pointer or the focus: name, summary, key figures, generated lines.
Part of the action bar; shown in the lower transient stack (slot `programTip`).

**View fields.** `ProgramSlot::name` of the hovered slot. Everything else of the card is missing (below).

**Anchor and size.** Width min(360 px, 42 vw) (360). It sits in the "details" band of the lower transient
stack: centred over the action bar, above the other bands, the stack's bottom 6 px above the bar's top
(TransientLayout). Height by content.

**Structure** (`C/style.css:33-41`, `C/game/hud/programTip.ts:7-21`). HUD frame; padding 12 px; text
`--t-small` (12).
1. Name: weight 800, `--t-body` (14).
2. Summary: `--c-ink`, margin 3 px above, 8 px below.
3. Facts: a grid of two columns (label, value), row gap 1 px, column gap 12 px, 8 px below. Label `--c-ink-3`,
   11 px. Value tabular.
4. Lines: one row per generated line, `--c-ink-2`, indented by 12 px per depth level.
5. Note (only for the Uplink slot): `--c-ink-3`, 11 px, 8 px above, top border 1 px `--c-line` with 4 px
   padding under it.

**States.** Shown for a filled slot under the pointer or with the focus. Hidden while subtitles or the first-cast
guide show, and on a modal or result surface (TransientLayout).

**Transitions.** Instant.

**Strings.** Uplink note: "Every Operative has it from the start: not part of the build, not for sale, no
price."

**Pointer and keyboard.** None; it follows the slot's hover and focus.

**Layer.** Transient stack, lower (12).

**Reference.** `C/game/hud/programTip.ts`, `C/game/hud/programBar.ts:197-211`, `C/style.css:32-41`,
`C/ui/hud-programs.css:71-74`.

**Missing in the view.** A Program's description for the card: summary, facts (label, value), lines (text,
depth), and whether the slot is the Uplink's.

## ToolsPanel.cpp
**Purpose.** The three buttons at the top right: shop, controls help, settings menu.

**View fields.** `Self::canShop`, `Shop::affordable` (`shop.h`), the shop's open state, key labels for `shop`
and `menu`.

**Anchor and size.** top = `Edge`, right = `Edge` (`hud.css:179-182`). A row, items centred, gap 3 u (4.2),
padding 4 u (5.6). At 1920 about 54 high.

**Structure.** HUD frame with bezel 10 u. Three tool buttons.
- **Tool button** (`hud.css:183-189`; an SButton with these values): content centred with gap 6 u (8.4); at
  least 29 u × 29 u (40.6); horizontal padding 8 u (11.2); text `--c-ink` at `Text`, weight 600; fill
  `--hud-raised`; border 1 px `--hud-border-soft`; icons 14 u (19.6) in `--c-accent`. Hover: fill `--c-hover`,
  border `--c-line-strong`. Pressed: fill `--c-panel`, 1 px down. Focus outline as SButton.
1. Shop: icon `shop`, "Shop", a key cap with the shop key ("P").
2. Help: "?" in `--c-accent`, mono.
3. Menu: icon `menu`.

**States.**
- Shop locked (`canShop` false): text `--hud-ink-soft`.
- Shop glow (`Shop::affordable`): border `--c-gold`, text and icon `--c-gold`, fill
  `mix(--c-gold 11 %, --hud-raised)`, shadow `--glow-gold`.

**Transitions.** The button rule (`--fast`, `--ease`).

**Strings.** "Shop" (own); "?" (own). Tooltips: shop "Open shop" or, while locked, "Browse shop · purchases in base or while
offline"; help "Controls"; menu "Settings (<menu key>)" ("Settings (Esc)").

**Pointer and keyboard.** Click shop: open or close the shop. Click "?": toggle the help panel; when it opens,
the focus goes to its close button. Click menu: open or close the in-match menu.

**Layer.** HUD 10.

**Reference.** `C/game/hud/toolsPanel.ts:11-66`, `C/ui/hud.css:179-193`.

**Missing in the view.** Nothing.

## HelpPanel.cpp
**Purpose.** The list of controls, opened by the "?" button.

**View fields.** `Hud::controls` (`ControlHint`: `keys`, `text`).

**Anchor and size.** right = `Edge`, top = `Edge` + 43 u (80.2); width min(370 px, 31 vw) (370)
(`hud-dialogs.css:121-124`). Height by content.

**Structure.** HUD frame.
1. Dialog head: "Controls" as a HUD label (bold); the close button.
2. List (`hud-dialogs.css:125-127`): a grid of two columns (keys, text), row gap 6 px, column gap 10 px, padding
   11 px. Keys: `--c-accent`, mono, `Text`. Text: `--hud-ink-soft`, `Text`, wrapping.

**States.** Open or closed. While open the transient surface is "modal" (TransientLayout).

**Transitions.** Instant.

**Strings.** The sixteen rows with the default keys:

| Keys | Text |
|---|---|
| Right click | Move or attack a target |
| A, then left click | Attack-move: walk there and attack what comes into range; on an enemy, attack it; on an allied Drone, deny |
| Shift + right click | Attack-move click without the key (switch in Settings, Keys) |
| S | Stop |
| Q W E R D F 1 2 3 4 5 6 | Aim a Program, then release or click to cast |
| Shift + Program key | Use the second Program layer |
| B | Uplink to base |
| P | Open the shop |
| Hold Tab | Show the scoreboard |
| Hold Space | Center camera on your Operative |
| Y | Toggle camera lock |
| Up / Left / Down / Right | Pan the camera |
| Mouse wheel | Zoom |
| Minimap | Left click to pan, right click to move |
| X | Pause or resume your script |
| Esc | Cancel aim or open settings |

Close button's accessible name "Close controls" (own).

**Pointer and keyboard.** The close button closes and returns the focus to the "?" button. Escape closes it in
its turn (after shop, aim, queued cast, attack-move mode; `C/game/game.ts:1930-1936`).

**Layer.** 16.

**Reference.** `C/game/hud/toolsPanel.ts:30-80`, `C/game/hud/controlsModel.ts`, `C/ui/hud-dialogs.css:121-127`.

**Missing in the view.** Nothing.

## Minimap.cpp
**Purpose.** The minimap at the bottom right with its head, its layers, drag to look and right click to move.

**View fields.** `Hud::minimap` (`blips` (`kind`, `relation`, `pos`, `figure`, `timer`, `down`), `rings`
(`pos`, `relation`, `since`)); `Frame::fog`; `Frame::world` (map size, walkable grid, lanes, cover, bases, the
map's name); `Frame::structures` and `Frame::objectives` for shapes and states of structure and objective marks;
`Self::team`.

**Anchor and size.** The dock (`hud.css:216-219`): right = `Edge`, bottom = `Edge`, width 220 u (308); a column
that grows upward, gap 5 u (7): the map frame at the bottom, the script chip above it. The map frame: HUD frame
with bezel 10 u, padding 7 u (9.8).

**Structure.**
1. Head (`hud.css:221-225`): ends apart, padding 1 px 3 px 6 u (8.4): the map's name as a HUD label; the `map`
   icon, 11 u (15.4), `--c-accent`.
2. The map picture: as wide as the frame's inside (286.4 at 1920), height = width × map height / map width; an
   outline 1 px `--terminal-seam` and a 1 px line `--alloy-edge` under it. The browser drew it on a canvas 280
   px wide; **all sizes below are in pixels of that 280 px picture** and scale with the drawn width
   (× 286.4 / 280 at 1920). `s` = 280 / map width in metres.

Layers, back to front (`C/game/hud/minimapCanvas.ts`, `minimapObjectives.ts`):
1. Ground: one cell per cell of the walkable grid, open `rgb(54, 70, 91)`, closed `rgb(12, 20, 32)`, scaled to
   the picture with smoothing.
2. Lanes: a line through each lane's waypoints, `rgba(168, 220, 255, 0.23)`, width 1.1.
3. Cover: each cover rectangle filled `rgba(40, 110, 100, 0.5)`.
4. Bases: a disc of the base's radius in the team colour at opacity 0.12. The home
   area inside it (`BaseArea::home`, `homeRadius`: where the team heals and shops) is a second disc at opacity
   0.20 with a line of 1.1 px at opacity 0.75 on its edge; the Core's diamond stands in front of it.
5. Fog: per fog cell `rgb(5, 9, 15)` at opacity (1 − visibility) × 138 / 255, scaled to the picture with
   smoothing.
6. Structures: fill the team colour, outline `#080f19` 1 px; opacity 1 while up, else 0.35. A Gate is a square
   of half side 4; a Core a diamond (points up, right, down, left of the centre) of radius 5.5; a Node a diamond
   of radius 3.
7. Relay and Wrecker marks, each with its timer (below).
8. Drones and other non-Operative units: a 2 × 2 square in the team colour (neutral `#e9edf4`).
9. Pickup and mech marks.
10. Operatives other than the own: a disc of radius 3.8 in the team colour, outline `#080f19` 1.2.
11. The camera's view on the ground: the closed quadrilateral of its four ground points, line
    `rgba(220, 239, 255, 0.72)` 1 px.
12. The own Operative (while alive): a disc of radius 4.7 in the team colour, outline `#dcefff` 1.7.
13. Rings (`Minimap::rings`): per ring two circles, the second 35 % of the ring's life behind the first. With
    life 2400 ms and p = age / 2400 − offset (offset 0 and 0.35), a circle with p ≥ 0 has radius 4 + 18 p,
    opacity (1 − p) × 0.9, line 1.5 in the team colour or `#dcefff` without a team.
14. Inner border: 1 px `#34465c` along the picture's edge.

Objective marks (line width 1.25; back = `rgba(5, 7, 11, 0.88)`; ink = `#dcefff`):
- Relay: a disc of radius 6.5 filled back, outline in the owner's team colour or ink, dashed 2/2 while locked;
  inside it a triangle with points (0, −4.3), (3.1, 3.5), (−3.1, 3.5) filled in the outline's colour; while a
  capture is seen an arc of radius 8.6, line 2, in the capturing team's colour, from 12 o'clock clockwise over
  max(0.02, progress) of the circle.
- Wrecker: a square of side 10 turned 45°, filled back, outlined `#ff6b6b` while it fights, ink while up,
  `rgba(220, 239, 255, 0.55)` while away; while up a filled square of side 4.8 inside in the outline's colour.
- Pickup: turned 45°: a square of side 7.2 filled back; inside it a filled ink square of side 4.8, or for a
  dropped buff an ink outline of side 4.6.
- Mech: a square of side 7 in the team colour and an ink outline of side 11.
- Timer (`Blip::timer`, Relay "opens in" and Wrecker "returns in"): "m:ss", bold 10 px, centred under the mark:
  a back rectangle from y + 8 to y + 20 as wide as the text + 4, the text in ink with its top at y + 9.

**States.** As listed per layer.

**Transitions.** Rings as above. The browser redrew the map at most every 100 ms; Slate may draw every frame.

**Strings.** The map's name; timers "m:ss". Accessible name "Minimap" (own).

**Pointer and keyboard.** The pointer over the map is the control colour of the cursor. Left button down: look
at that map point (the camera goes there); dragging with the button held keeps looking at the point under the
pointer, also when the pointer leaves the map, until release. Right button down: a move order to that map
point. Map point = ((px − left) × map width / drawn width, (py − top) × map height / drawn height). No context
menu. A press on the map never reaches the field.

**Layer.** HUD 10.

**Reference.** `C/game/minimap.ts:25-79`, `C/game/hud/minimapCanvas.ts:22-160`,
`C/game/hud/minimapObjectives.ts:4-80`, `C/game/hud/minimapModel.ts:8-37`, `C/ui/hud.css:216-226`.

**Missing in the view.**
- Nothing of the marks: `Blip::fighting` (the Wrecker's red outline), `Blip::dropped` (a dropped pickup's
  outline) and `Blip::structure` (core, gate, outer, middle) carry what the browser derived.
- The camera's four ground points are the drawing side's own: `FCyberlaneUiContext::CameraFootprint()`; looking
  at a map point is `FCyberlaneUiContext::LookAt(x, y)` (`UI.md`, section 3).
- `Blip::figure` ("the portrait") has no use in the browser's minimap, which draws Operatives as discs.

## ScriptChip.cpp
**Purpose.** The chip of the player's running script above the minimap, and its panel.

**View fields.** `Hud::script` (`running`, `paused`, `chip`); `Hud::scriptPanel` (`name`, `state`, `mood`,
`info`, `error`, `movement`, `attack`, `programs`, `shop`, `pauseLabel`, `lastWindow`, `instructions`,
`timing`, `priority`, `log`).

**Anchor and size.** In the minimap dock above the map frame, right-aligned, at most as wide as the dock
(`C/ui/hud-scripts.css:1-13`). The panel opens above the chip: its bottom 5 px above the chip's top, its right
edge on the chip's right edge, width min(300 px, 27 vw) (300), at most 48 vh high (518.4), scrolling beyond.

**Structure.**
- Chip: a tool button with a HUD frame; least height 23 u (32.2); fill `--hud-surface`; border `--hud-border`;
  in order the `script` icon (12 px, state colour), the script's name (one line, ellipsis), the state word
  (state colour, mono 600, `Micro`, line height 1).
- Panel (`hud-scripts.css:14-37`): HUD frame, top border in the state colour.
  1. Dialog head: the script's name (wraps anywhere); the close button.
  2. Body: a column, gap 5 u (7), padding `Pad`:
     - info line (`info`): `--hud-ink-soft`, `Micro`, wraps anywhere; absent when empty;
     - error (`error`): `--c-bad`, wraps anywhere; absent when empty;
     - switches: a grid of two equal columns, gap 4 px; four SCheck with labels in the order Movement, Attack,
       Programs, Shop; each a row with gap 4 px;
     - pause button: a tool button, least height 24 u (33.6), left-aligned, 4 px below it;
     - "Last window" (HUD label);
     - meter: 4 px high, fill `--c-accent` from the left over `lastWindow` × 100 % on `--hud-inset`;
     - instructions line and timing line: as the info line;
     - priority line (`priority`): `--c-accent`, `Micro`; absent when empty;
     - "Log" (HUD label);
     - log: fill `--hud-inset`; at most 78 px high, scrolling; padding 4 px 5 px; `--hud-ink-soft`, mono,
       `Micro`, line height 1.4; lines keep their spaces and wrap anywhere.

**States.** State colour by `mood`: `Running` `--c-ok`, `Paused` `--c-warn`, `Halted` `--c-bad`. A switch that
cannot be changed (the script is halted or lacks the domain) is disabled and its label is `--c-ink-3`. The pause
button is absent while halted. No script: no chip and the panel closes.

**Transitions.** Instant.

**Strings.** State words "running", "paused", "halted". Info "<level> · <first 12 characters of the hash>";
its tooltip "Package SHA-256: <hash>". Switch labels "Movement", "Attack", "Programs", "Shop". Pause button
"Pause (<key>)" / "Resume (<key>)" ("Pause (X)"). "Last window" (own). Instructions "<used> / <limit> instructions"
("1,204 / 5,000 instructions"). Timing "<n> sent · <on time>/<answered> in window · <ms> ms" ("—" for no
answer yet). Priority "Your input has priority · <domains> · <t>s" ("Your input has priority · Movement,
Attack · 1.2s"). "Log" (own); an empty log shows "No output" (own) in the info line's style. Error
"<reason> · <file>, line <n>: <text>" ("Unknown error" without a reason). The chip's name has the name as its
tooltip. Accessible names: panel "Script controls", close "Close script controls".

**Pointer and keyboard.** Click the chip: open or close the panel. Close button: close and return the focus to
the chip. A switch sends its change and gives up the focus at once. Pause button: pause or resume (also the
`pauseScripts` key, X). Escape closes the panel in its turn (after the help panel, before the damage recap).

**Layer.** 14.

**Reference.** `C/game/hud/scriptChip.ts:32-124`, `C/game/hud/scriptChipModel.ts:8-36`,
`C/ui/hud-scripts.css:1-37`.

**Missing in the view.**
- Per switch whether it can be changed (the four booleans carry on/off only).
- The full package hash for the info line's tooltip.

## KillFeed.cpp
**Purpose.** The takedown lines under the tools at the top right.

**View fields.** `Hud::killFeed` (`KillLine`: `attacker`, `victim` (`FeedName`: `name`, `figure`, `relation`),
`assists`, `until`); `Self::team`.

**Anchor and size.** top = `Edge` + 45 u (83), right = `Edge`; at most `--transient-feed-width` wide (310)
(`C/ui/hud-transients.css:61-66`). A column of rows aligned to the right, gap 4 px (`hud.css:194`).

**Structure.** One row per line, the newest at the top (`hud.css:195-204`). A row: HUD frame; items centred,
gap 6 px; padding 4 px 7 px; a 2 px right border in the victim's team colour (the own team's colour when the
victim has none); weight 650 at `Text`; at most 310 wide. In order:
1. the attacker: a row with gap 4 px: the figure's bust portrait 17 u square (23.8) on `--hud-raised` (absent
   without a figure), then the name in the attacker's team colour (`--hud-ink-soft` without a team), one line
   with an ellipsis;
2. the `close` icon, 11 px, `--hud-ink-soft`;
3. the victim, built like the attacker;
4. with assists: "+<n>" in `--hud-ink-soft`.

**States.** A line lives 7500 ms (`until`). At most four rows show; a fifth removes the oldest.

**Transitions.** Instant.

**Strings.** Names as given; a structure's kill has the attacker "Defenses" without a portrait or team. Assists
"+2". Names carry their full text as a tooltip. Accessible name of the feed "Takedowns" (own).

**Pointer and keyboard.** None.

**Layer.** Transient stack (11).

**Reference.** `C/game/hud/feedback.ts:69-91`, `C/game/hud/killFeedModel.ts`, `C/ui/hud.css:194-204`.

**Missing in the view.** Nothing.

## Banner.cpp
**Purpose.** The announcement under the top strip: structures down or back, Cores open, objectives.

**View fields.** `Hud::banner` (`shown`, `text`, `relation`, `since`, `until`); `Self::team`.

**Anchor and size.** In the upper transient stack, band "objective", centred under the strip
(TransientLayout). Width by content, at most the stack's width; height about 31 at 1920.

**Structure** (`hud.css:205-213`). HUD frame; a row, items centred, gap 7 px; padding 6 px 12 px; one line;
weight 750; `--c-ink` at `Text`; the bottom border in the banner's team colour (`--hud-border` without a team).
In order: the `flag` icon, 13 px, in the team colour (`--c-accent` without a team); the text, cut with an
ellipsis when it does not fit.

**States.** Shown or not. One banner at a time, held 2850 ms; up to five wait, ordered by priority (the view
decides).

**Transitions.** Instant.

**Strings** (from the view): "First Node down · Your Outer Node", "First Node down · Enemy Middle Node",
"Your Gate down", "Enemy Gate back online", "Your Outer Node down", "Your Core open", "Enemy Core open", and the
objective announcements of the match.

**Pointer and keyboard.** None.

**Layer.** Transient stack (11).

**Reference.** `C/game/hud/feedback.ts:17-21, 49-67`, `C/game/hud/announcementsModel.ts:16-51`,
`C/ui/hud.css:205-213`.

**Missing in the view.** Nothing.

## Toast.cpp
**Purpose.** The short message over the action bar: a refusal, a hint.

**View fields.** `Hud::toast` (`shown`, `text`, `bad`, `until`).

**Anchor and size.** In the lower transient stack, band "feedback", centred over the action bar; at most the
bar's width; height about 29 at 1920.

**Structure** (`hud-programs.css:75-78`). HUD frame; padding 5 px 11 px; one line, cut with an ellipsis; the
left border `--c-accent`; `--c-ink` at `Text`, weight 650.

**States.** Shown or not. A message lasts 1500 ms; "Script halted: …" lasts 5000 ms and is not replaced by a
plain message while it shows.

**Transitions.** Instant.

**Strings** (from the view; the browser's set): "Camera locked", "Camera free", "Offline", "Too many
commands", "Target is invulnerable", "Cannot cast now", "<key> empty · Buy in shop (<shop key>)",
"<key> empty · Return to base to buy", "<Program> is passive: always on", "<Program> ready in <n>s",
"<Program>: target gone", "<BUFF> for <n> s", "<BUFF> picked up (no effect yet)", "Script halted: <reason>".

**Pointer and keyboard.** None.

**Layer.** Transient stack (12).

**Reference.** `C/game/hud/feedback.ts:22-47`, `C/game/hud/messageModel.ts`, `C/game/hud.ts:170-187`,
`C/ui/hud-programs.css:75-78`, `C/game/guide/emptySlotModel.ts`.

**Missing in the view.** Nothing.

## RelayChip.cpp
**Purpose.** The line that says who holds the Relay and what it pays.

**View fields.** `Hud::relayChip`, `Hud::relayChipRelation`; `Self::team`.

**Anchor and size.** In the upper transient stack, band "objective", after the banner: it shows only while no
banner shows. Width by content; height about 27 at 1920.

**Structure** (`hud.css:205-208`). HUD frame; a row, gap 7 px; padding 4 px 9 px; one line; `--hud-ink-soft` at
`Text`; the bottom border in the holder's team colour.

**States.** Shown while `relayChip` is not empty.

**Transitions.** Instant.

**Strings.** "Your Relay · +<n> CR/s", "Enemy Relay · +<n> CR/s".

**Pointer and keyboard.** None.

**Layer.** Transient stack (11).

**Reference.** `C/game/hud.ts:82-83, 135-150`, `C/game/hud/operativeModel.ts:46-49`, `C/ui/hud.css:205-208`.

**Missing in the view.** Nothing.

## Threats.cpp
**Purpose.** What the sound says, for eyes: the persistent threat pills under the strip and the short edge cues
at the top, bottom, left and right.

**View fields.** `Hud::threats` (`ThreatBadge`: `kind`, `text`, `from`).

**Anchor and size.** Threat pills: upper transient stack, band "safety" (the first band under the strip). Edge
cues: upper stack band "warning" (`upperCues`), lower stack band "feedback" beside the toast (`lowerCues`), and
the two side stacks (`leftCues`, `rightCues`): left = 16 px or right = 16 px, centred vertically, at most
min(24 vw, 256 px) wide (256).

**Structure** (`C/audio/sound.css:59-119`). Text face: the system's sans in the browser; Slate uses `--font`.
- Pills: a wrapping row, centred, gap 8 px. A pill: padding 4 px 10 px; radius 4 px; 11 px, weight 700, tracking
  0.1 em, upper case; border 1 px in the text colour; fill `rgba(14, 10, 18, 0.88)`; shadow (0, 2) blur 10
  `rgba(0, 0, 0, 0.45)`.
- Edge cues: a wrapping row, centred, gap 4 px. A cue: padding 4 px 10 px; radius 4 px; 11 px, weight 700,
  tracking 0.08 em, upper case; fill `rgba(12, 16, 28, 0.85)`; border 1 px `rgba(255, 255, 255, 0.25)`; text
  `#eaf2ff`.

**States.**
- Pill danger: text and border `#ff6b7a`. Pill warn: `#ffc861`. `StructureLock`, `HardControl` and
  `CoreUnderFire` are danger; `CoreExposed` is warn.
- Order of pills: structure lock, hard control, then Core under fire or (only without it) Core exposed.
- Edge cue danger: border `rgba(255, 95, 118, 0.8)`, text `#ff8090`. Warn: border `rgba(255, 200, 97, 0.8)`, text
  `#ffd07a`. Objective: border `rgba(105, 212, 255, 0.8)`, text `#8ee0ff`.
- An edge cue lives 1.6 s (longer if the same cue comes again); at most six. Its side: by the larger axis of the
  source's offset from the listener (left, right, top, bottom); closer than 2.5 m, or unseen: "center". Top and
  center go to `upperCues`, bottom to `lowerCues`. The client makes no edge cue for a
  structure's lock (the pill says it).
- Both show only with the setting "Visual threat & direction cues" on.

**Transitions.** Instant.

**Strings.** Pills "STRUCTURE LOCK", "STUNNED", "ROOTED", "CORE UNDER FIRE", "CORE EXPOSED".

**Pointer and keyboard.** None.

**Layer.** Transient stacks (11 upper, 12 lower and sides).

**Reference.** `C/audio/cuesView.ts:11-62`, `C/audio/cuesModel.ts:5-47, 85-176`, `C/audio/sound.css:58-119`,
`C/game/hud/transientLayoutView.ts:63-76`.

**Missing in the view.** The edge cues as a list of their own: label, severity (danger, warn, objective), side
(upper, lower, left, right) and expiry. `ThreatBadge::from` carries a direction for the four persistent badges
only.

## Subtitles.cpp
**Purpose.** Captions of the announcer and of figures' voices.

**View fields.** `Hud::subtitles` (`Subtitle`: `speaker`, `text`, `until`); the setting for the caption scale.

**Anchor and size.** In a match: lower transient stack, band "speech", centred over the action bar, at most
min(the stack's width, 100 vw − 2 × (`Edge` + 288 u + 6 px)) wide (743.8 at 1920, bounded by the bar).
On the result screen: the stack "result" at left = `Edge`, bottom = `Edge`, width 30 vw − 2 × `Edge` (536),
above the result (`hud-transients.css:51-59, 78-83`).

**Structure** (`sound.css:8-56`). A column, items centred, gap 5 px, scale k = 1, 1.5 or 2. At most two captions.
A caption: a row aligned on the text baseline, gap 8 px; padding 5 k px × 12 k px; radius 6 px; fill
`rgba(10, 14, 24, 0.86)`; border 1 px `rgba(130, 180, 255, 0.28)`; text `#f3f7ff`, 13.5 k px, line height 1.28,
tracking 0.01 em; shadow (0, 4) blur 16 `rgba(0, 0, 0, 0.45)`. In order:
1. speaker: 0.78 em, weight 700, tracking 0.08 em, upper case, `#79d8ff`, never shrinking;
2. text: at most 31 characters wide (31 ch), wrapping anywhere.

**States.**
- Announcer caption: border `rgba(106, 212, 255, 0.55)`. Voice caption: speaker in `#ffd180`.
- On the result screen a caption is a column (speaker above text), gap 4 px.
- Text holds at most two lines of 40 characters (the view cuts it, with "…"). A caption lasts its line's
  duration + 0.65 s, at least 1.8 s and at most 6 s; a new announcer caption replaces all, a new voice caption
  replaces the voice caption.
- Shown only with the setting "Subtitles (announcer & voices)" on.

**Transitions.** Instant.

**Strings.** From the view.

**Pointer and keyboard.** None.

**Layer.** Transient stack (12); on the result screen above the result (31).

**Reference.** `C/audio/cuesView.ts:47-54`, `C/audio/cuesModel.ts:49-115`, `C/audio/sound.css:7-56`,
`C/ui/hud-transients.css:51-59, 78-83`.

**Missing in the view.**
- A caption's kind (announcer or voice) for the border and the speaker's colour.
- The caption scale (100 %, 150 %, 200 %) is not among the setting ids named in `screens.h`.

## TransientLayout.cpp
**Purpose.** The stacks and bands the transient elements sit in, which of them show together, and the screen
boxes other layouts must keep clear. Not a registrant; the transient widgets mount into it.

**View fields.** None of its own. It reads which mounted elements have something to show, and the surface.

**Stacks, bands and items** (`C/game/hud/transientLayoutModel.ts:1-16`), in this order:

| Stack | Band | Items in order of precedence |
|---|---|---|
| upper | safety | `threats` |
| upper | objective | `banner`, `relay` |
| upper | warning | `upperCues` |
| lower | instruction | `firstCast`, `move`, `firstProgram`, `followLane` |
| lower | feedback | `toast`, `lowerCues` |
| lower | speech | `captions` |
| lower | details | `programTip` |
| feed | takedowns | `killFeed` |
| left | warning | `leftCues` |
| right | warning | `rightCues` |

**Anchors and sizes** (`C/ui/hud-transients.css`). Gap between bands of a stack and between items of the
feedback band: `--transient-gap` (6 px).
- **upper**: in the header column under the strip, 6 px below it, centred; at most
  100 % − 2 × (`Edge` + feed width + 6 px) wide (1248 at 1920); bands top to bottom in table order.
- **lower**: belongs to the action bar: as wide as the bar, its bottom 6 px above the bar's top, growing upward.
  Bands bottom to top in table order (instruction nearest to the bar, details on top).
- **feed**: top = `Edge` + 45 u (83), right = `Edge`, at most 310 wide.
- **left**, **right**: left = 16 px or right = 16 px, centred vertically, at most min(24 vw, 256 px) wide.
- **result** (captions on the result screen only): left = `Edge`, bottom = `Edge`, width 30 vw − 2 × `Edge`.
- A band is a row that centres its item; an item is at most as wide as its stack. The feedback band is a
  wrapping row, centred, gap 6 px, in which the toast and the lower cues stand side by side. A band or stack
  without a visible item takes no room.

**Algorithm** (`layoutTransients`), run when the set of items that have something to show or the surface
changes:
1. Surface: "result" once the result screen shows; else "modal" while the shop is open, the scoreboard shows,
   the in-match menu is open or the help panel is open; else "match".
2. Surface "modal": nothing shows.
3. Surface "result": only `captions` shows, if it has something; it moves to the result stack.
4. Surface "match": walk the stacks and bands in the table's order.
   - Band "feedback": every item that has something shows.
   - Any other band: the first item in its order that has something is the candidate; the others stay hidden
     (they keep running their own time).
   - If the candidate is `programTip` and `captions` or `firstCast` was already made visible: it stays hidden.
   - Otherwise the candidate shows.
5. Every item not chosen is hidden.

**Screen boxes it hands out.**
- `FixedBounds`: the boxes of the top strip, the tools, the own panel, the minimap dock, the action bar and the
  upper stack, each only while it has a width and a height; refreshed when one of them or the viewport changes
  size.
- `HeaderBounds`: left = the smaller left of strip and upper stack (the strip's when the stack is empty),
  right = the larger right, top = the strip's top, bottom = the larger bottom.
- `ClearHeader(x, y, halfWidth, height)` for a label whose bottom centre is (x, y): returns y unchanged when
  there are no header bounds, y < 0, x + halfWidth < left or x − halfWidth > right; else
  max(y, bottom + height + 6).
- `OccupiedBounds()`: the boxes of every element in a visible item, except `followLane`.
- `ClearOf(box, boxes)`: true when every one of `boxes` lies fully to the left, right, above or below `box`
  (edges that touch count as clear): for each b: b.right ≤ box.left or b.left ≥ box.right or
  b.bottom ≤ box.top or b.top ≥ box.bottom.

**Transitions.** Instant.

**Layer.** Upper stack 11; lower stack 12; feed, left and right 11; result stack 31.

**Tests** (`Cyberlane.UI.TransientLayout`): the cases of the browser's `transientLayoutModel` tests.

**Reference.** `C/game/hud/transientLayoutModel.ts`, `C/game/hud/transientLayoutView.ts`,
`C/game/hud/noticeClearance.ts`, `C/ui/hud-transients.css`, `C/game/hud.ts:194-201`.

**Missing in the view.** Nothing.

## Scoreboard.cpp
**Purpose.** The table of both teams while the scoreboard key is held. Its tables are also the fold of the
result screen.

**View fields.** `Hud::scoreboard` (`shown`, `rows` (`ScoreRow`: `name`, `figure`, `relation`, `own`, `kills`,
`deaths`, `assists`, `lastHits`, `credits`, `price`, `augments`, `programs`), `ended`); `Hud::own.name`,
`Hud::other.name`; `Self::team`; the label of the scoreboard key.

**Anchor and size.** Centred horizontally; top = `Edge` + `--hud-top-h` + 8 px (123.2); width
min(84 vw, 1100 px) (1100) (`hud-dialogs.css:13-16`). Height by content; the content scrolls beyond 57 vh
(615.6).

**Structure.** HUD frame with bezel 16 px and padding 5 px.
1. Dialog head: "Scoreboard" (title); a key cap with the scoreboard key ("Tab").
2. Content (`hud-dialogs.css:17-20`): a column, gap 8 u (11.2), padding 9 u (12.6), scrolling.
3. One table per team, team A first (`hud-dialogs.css:21-40`): border 1 px `--terminal-seam`, a 3 px left border
   in the team colour, fill `--hud-inset`, full width. Cells: padding 4 u × 6 u (5.6 × 8.4), left-aligned.
   - Head row: `--hud-ink-soft` on `--terminal-cell`, mono 650, `Micro`, line height 1.3, upper case, one line,
     tracking 0.06 em. Columns: the team's name (in the team colour), "K", "D", "A", "Last hits", "Credits",
     "Build cost", "Public build".
   - A player row: top border 1 px `--hud-border-soft`; even rows on `--hud-surface`.
     - Player: 19 % of the table's width, at most min(16 vw, 150 px) (150), and wider where the longest name
       needs it, up to 30 % of the table (a name like "assassin bot" was cut beside an empty half of
       the table): a row with gap 6 px: the face crop 28 u square (39.2) with an outline 1 px `--terminal-seam`,
       then two lines centred on the face: the name (weight 700, `Text`, line height 1.2, one line with an
       ellipsis) and under it the figure's name, its id in capitals as on the loading card ("MAGPIE"; mono 650,
       `Micro`, tracking 0.06 em, line height 1.3, `--hud-ink-soft`).
     - K, D, A, last hits, Credits, build cost: right-aligned, as narrow as their content, mono 650, `Text`,
       line height 1. Credits in `--c-gold`. The head of each of these columns ends where its numbers end. A
       value the viewer does not know is the dash in `--hud-ink-soft` (a gold dash read as a value).
     - Public build: the Augments line (`--hud-ink-soft`, `Micro`), then the Programs in a wrapping line; a
       Program: its icon 14 u square (19.6) on `--hud-raised` and its name, gap 4 px, weight 650, 8 px to the
       next. A build lower than its row stands in the row's middle; the dash of an empty build is the number
       columns' dash on their line.
   - Tooltips (the shared tooltip, `tokens.md`, STooltip): a Program its name and under it `ScoreProgram::tip`
     (the tooltip stands over the Program's line), a name that was cut
     its full text. The element is one widget: when the thing under the pointer changes it has no tooltip text
     for one frame, so that the tooltip hides and waits its 650 ms anew.
   - The scroll thumb shows only when the content is higher than the view by more than half a unit (a view made
     as high as its content showed a thumb over its whole height).

**States.**
- The own row: fill a horizontal gradient `mix(team 13 %, --hud-surface)` at the left to `--hud-raised` at
  45 %, `--hud-raised` from there on.
- Shown while the key is held and the match has not ended. While shown the transient surface is "modal".

**Transitions.** Instant.

**Strings.** "Scoreboard" (own); column heads as above; team names "Allies", "Rivals"; a score the viewer does not
know "—"; an enemy's Credits "—"; Augments "<Name> <n> · <Name> <n>" ("Chassis 2 · Plating 1"); a build with
neither Augments nor Programs "—". Tooltips: a name its full text; a Program its summary and generated lines,
one per line, indented two spaces per depth.

**Pointer and keyboard.** Held key shows, release hides. The content scrolls with the wheel. No clicks.

**Layer.** 15.

**Reference.** `C/game/hud/scoreboard.ts:7-70`, `C/game/hud/scoreboardModel.ts:6-31`,
`C/ui/hud-dialogs.css:13-40`, `C/game/game.ts:1901`.

**Missing in the view.**
Nothing (a Program's name and tooltip text and the value for an unknown score were added to the seam).

## ResultScreen.cpp
**Purpose.** The end of the match over the whole view: first the moment (the title strikes), then the results,
centred, in the menu's family. The first port (a panel at the right over a plain shade, as the browser stood it
beside the figure's painting) was off-centre and looked cheap; this form replaces it.

**View fields.** `Frame::result` (`shown`, `title`, `winner`, `winnerTeam`, `winnerLine`, `takedowns`, `matchTime`,
`figure`, `tierLine`); `Hud::scoreboard.rows`; `Self::team`.

**Anchor and size.** The element fills the viewport and takes all pointer input. Everything is placed from the
view's own width and height around its middle, so it is centred at every size and interface scale (figures for
1920 x 1280, a 3840 x 2560 screen with the desktop scaled by 2).

**The clock.** The result shows as soon as the deciding view has arrived; the sounds of the end start when the
shown match reaches that view, about half a second later (`audio/sheet.md` 5.8: the Core's fall, the stinger
1.35 s after the music is told to end, the announcer's call after 2.15 s, the own figure's line after 4.1 s). The
element's clock therefore starts in the frame `Audio::music.stinger` is first named (after 0.8 s without one, as
in a recorded match), and the title strikes 1.35 s later, with the stinger. Until the clock starts, the match is
seen as it was. A result not shown for three frames starts anew.

**The moment (0 to 3.9 s).**
1. 0 s: the world dims under `#050e1d` (to 50 % over 1.2 s, 66 % once the title has struck); two bars of
   `--c-void` 94 % close in from the top and the bottom (8 vh, 0.8 s), each with a hairline in the winner's colour.
2. 1.35 s, the strike, at 47 vh: a band opens from a line (0.22 s); it reaches from the emblem's middle (0.78 x the
   title's size above the title's middle) to 0.16 x under the winner line, `#050e1d` with 7 % of the winner's colour,
   96 % in the middle and 80 % at the view's edges, its two edges in the winner's colour; a streak of light runs out
   from the middle (0.18 s) and fades (0.6 s); a glow of the winner's colour flares behind it.
   - Title: display face, clamp(64 px, min(11.5 vw, 19 vh), 280 px) (220), tracking −0.05 em, a glow of eight copies in
     the winner's colour, a drop shadow.
   - Won: the title slams in from 1.5 x its size (0.32 s) with its letters closing up, an echo of it grows and
     fades (0.55 s), the view flashes (40 %, 0.45 s), forty sparks fly out along the band (1.25 s), one sheen
     crosses the band (from 0.35 s, 0.7 s).
   - Lost: no flash, no sparks; the title in `#b9c4d8` comes down by 5 vh (0.6 s), its letters close up over
     1.6 s, and for 0.75 s slices of it jump aside in the winner's colour.
   - A draw goes as a lost match in the accent colour.
3. 1.47 s: the emblem above the title (a square of 35 u x 1.45 on its corner in the winner's colour, fill
   `--hud-inset`, the `core` icon at 70 %) pops in (0.35 s, overshooting). 1.85 s: the winner line under the title
   over a rule in the winner's colour that grows from the middle (1.7 x the body size during the moment).
4. A click brings the results at once, from 0.8 s after the strike on (the fight's last clicks are still on their
   way when the match ends).

**The results (from 3.9 s).** Over 0.7 s the head (emblem, title, winner line) moves from the middle to the top
of the block and shrinks to clamp(40 px, min(4.8 vw, 8 vh), 96 px) (92); bars and band go; the menu's deck picture
comes over the world under `#071321` (88 % in the middle, 96 % at the edges; without the picture the shade goes to
94 %), with a glow of the winner's colour behind the head. The sections come in one after the other (0.09 s apart,
0.38 s each, rising 18 px). The block is centred both ways and at most 94 vh high:
1. Head.
2. Only for a queue match: the rating's line (`tierLine`) on a plate with the accent bar. The queue's banner
   (`QueueResult.cpp`, layer 50) is not shown while the result shows: it lay across the head.
3. Left, clamp(210 px, 17 vw, 330 px) wide, as high as the right column (at least clamp(280 px, 38 vh, 500 px)):
   the own figure's card: its stage painting (`Result::figure`; covering, from the painting's left, where the
   figure stands; the portrait without one), over its foot on a shade the player's name as a label in the accent,
   the figure's name in the display face (30 u), the own K / D / A and last hits in mono 700 (22 u) over their
   labels; a line in the own team's colour around it, 3 px along the top.
4. Right, min(90 vw − the card, 1100 px) wide: the facts (two equal cells in a HUD frame on `--terminal-cell`:
   a HUD label, the value in mono 700, 17 u) and under them both teams' tables (the Scoreboard's, in a HUD frame
   under a head of 24 u with the label "Match scoreboard", always open, scrolling when the block would pass 94 vh, standing in the frame's middle when they are lower).
5. Foot: the primary button, at least 36 u high, and beside it the key cap "Enter" (Enter and Escape leave, as
   the game's keys do on this screen).

**States.** Draw: no winner line; the accent in place of a team colour. While it shows the transient surface is
"result": only captions remain, at the bottom left.

**Strings.** Title "Victory", "Defeat", "Draw" (shown in capitals). Winner line "Allies secured the match",
"Rivals secured the match". Fact labels "Takedowns · Allies / Rivals" (own) and "Match time" (own); values "14 – 9"
and "23:41". On the card "Your operative" where the own row has no name, "K / D / A", "Last hits" (own). Button
"Back to lobby" (own).

**Pointer and keyboard.** The element takes all pointer input. A click during the moment, 0.8 s after the strike or later: the results at once.
Button: leave to the lobby. The wheel scrolls the tables. The pointer resting on a Program of a build, or on a
name that was cut, shows the tables' tooltip (section Scoreboard.cpp). The shop, the scoreboard and the help panel are closed
when the match ends.

**Layer.** 30.

**Reference.** Strings and facts: `C/game/hud/scoreboard.ts:72-95`, `C/game/hud/scoreboardModel.ts:39-48`. The
browser's layout (`C/ui/hud-dialogs.css:41-85`, the panel at the right of the figure's painting) is replaced by
this section.

**Missing in the view.** A sound of the interface for the strike itself: the stinger carries it (the client's
logic owns every sound). The figures' display names: the card shows the figure's id in capitals, which is its name
for all ten.

## DeathRecap.cpp
**Purpose.** The damage of the last 15 seconds before the own death, and the button that brings it back.

**View fields.** `Hud::recap` (`shown`, `total`, `groups` (`RecapGroup`: `who`, `with`, `type`, `value`,
`share`, `hits`), `timeline` (`RecapMoment`: `secondsBefore`, `text`)).

**Anchor and size.** left = `Edge`, top = `Edge` + 83 u (136.2); width min(33 vw, 520 px) (520); at most 58 vh
high (626.4), its body scrolling (`hud-dialogs.css:87-91`). The reopen button: left = `Edge`, top = `Edge`.

**Structure.** HUD frame with bezel 16 px and padding 5 px; the top border `--c-bad`. A column:
1. Dialog head: "Damage recap"; the close button.
2. Killer line: padding 6 px 12 px 0; `--hud-ink-soft` at `Text`; wraps anywhere.
3. Body: padding 6 px 12 px 10 px; scrolls.
   - Summary: ends apart on the baseline, gap 10 px, padding 4 px 0 6 px: "Damage taken" (HUD label); the total
     in `--c-bad`, mono 700, 19 u (26.6), line height 1.
   - One row per group (`hud-dialogs.css:100-108`): a grid `1fr 1.25fr auto`, gap 6 px, padding 4 px 5 px 6 px,
     fill `--terminal-cell`, bottom border 1 px `--hud-surface`; along its bottom from the left a bar 2 px high,
     width `share` × 100 %, a horizontal gradient `mix(damage ink 38 %, --hud-inset)` to the damage ink.
     Cells: who (weight 650, the attacker's team colour, `--c-ink` without a team; one line, ellipsis); with
     ("<with> ×<hits>", `--hud-ink-soft`; one line, ellipsis); amount (mono, one line, the damage ink).
   - "Timeline" (HUD label), 10 px above and 4 px below.
   - One row per moment, at most twelve (`hud-dialogs.css:100-103, 111`): a grid
     `minmax(40 px, auto) 1fr 1.25fr auto`, gap 6 px, padding 4 px 5 px, fill `--hud-raised`, bottom border 1 px
     `--hud-surface`, text max(10 px, `Micro`) (12.6). Cells: time (`--hud-ink-soft`, mono, one line); who
     (`--c-ink`, weight 650); with (`--hud-ink-soft`); amount (mono, the damage ink).
   Damage ink: kinetic `--c-kinetic`, tech `--c-tech`, override `--c-override`.

**States.**
- No hits: the body holds one line "No recent damage recorded." in `--hud-ink-soft`.
- Shown at the own death; hidden at the respawn. Dismissed (close button or Escape): the panel hides and the
  reopen button shows until the respawn; the button shows the panel again and hides itself.

**Transitions.** Instant.

**Strings.** "Damage recap" (own); killer line "Taken offline by <name>" or "Taken offline"; "Damage taken" (own);
"Timeline" (own); group "with" texts: a Program's name, with " (over time)" or " (on hit)" for its damage over time
or its on-hit part, or "Basic attack", "Program", "On-hit Daemon", "Damage over time", "Summon", "Reflected
damage", "Environment", "Structure attack", "Drone attack", "Camp attack"; who: a player's name, "<type> Drone",
"Camp · <type>", a structure's name, "Unseen attacker"; time "−3.2s" (the last hit "0.0s"); amounts "1,204" and
"120 (+30 shield)"; reopen button "Damage recap" (own). Tooltips: who and with carry their full text. Accessible name
of the close button "Close damage recap".

**Pointer and keyboard.** Close button and Escape (last before the in-match menu) dismiss. The reopen button
(a tool button) reopens. The body scrolls with the wheel.

**Layer.** 13.

**Reference.** `C/game/hud/deathRecap.ts:11-68`, `C/game/hud/recapModel.ts:5-64`, `C/game/recap.ts:26-49`,
`C/ui/hud-dialogs.css:87-119`.

**Missing in the view.**
- The killer line ("Taken offline by <name>").
- Per group the attacker's team (relation) for the colour of "who".
- Per timeline moment the four cells apart (who, with, damage type, amount); `RecapMoment` has one `text`.
- The damage type as a kind (kinetic, tech, override) for the ink; `RecapGroup::type` is a worded text.

## Guides.cpp
**Purpose.** The first-match guides: move, first Program, first cast, the way to the lane.

**View fields.** `Hud::guides` (`GuideMark`: `id`, `text`, `slot`, `onGround`, `pos`); `Self` position for the
lane guide's placement; key labels.

The ids `emptySlot` and `chargeWait` have no element of their own in the browser: the first is a toast
("<key> empty · Buy in shop (<shop key>)" or "<key> empty · Return to base to buy"), the second the slot's
charge countdown and the toast "<Program> ready in <n>s".

### move
- **Anchor.** Lower transient stack, band "instruction". (Its ground anchor, the own position + (0, radius +
  0.5 m) in map y, decides only whether it shows: hidden when that point projects outside the viewport.)
- **Look** (`C/game/guide/moveGuide.css`): padding 4 px 12 px; border 1 px `--hud-border`; radius 2 px; fill
  `--hud-surface`; `--c-ink`; `--font` 500, clamp(12 px, 1.95 vh, 17 px) (17), line height 1.4; one line.
  First a mouse glyph: a box 0.87 em × 1.24 em with a 1.5 px border `--c-accent` and radius 0.46 em, the right
  half of its top 48 % filled `--c-accent` (the right button), 8 px before the text, its bottom 0.28 em below
  the baseline.
- **String.** "Right-click" in `--c-accent`, weight 700, then " the ground to move".
- **Ends** when the player's own move order was carried out or the figure walked (the view stops listing it).

### firstProgram
- **Anchor.** Lower stack, band "instruction".
- **Look** (`firstProgramGuide.css`): HUD frame with the left border `--c-gold`; a row, gap 8 px, as wide as its
  content; padding 4 px 12 px; `--c-ink`; `--font` 650, clamp(14 px, 1.5 vh, 17 px) (16.2), line height 1.4; one
  line. In order: the `shop` icon 1 em in `--c-gold`; the text; a key cap with the shop key, 1.5 em high and at
  least as wide, border `--c-accent-dim`, text `--c-accent` at 0.85 em.
- **String.** "Buy your first Program in base", key "P".
- **Shown** while the own Operative stands in the base without a Program and the surface is "match".

### firstCast
- **Anchor.** Lower stack, band "instruction", with its centre over the centre of the slot being aimed: from the
  bar's left edge by 1 px + `Pad` + Slot / 2 + column × (Slot + slot gap), plus the group gap for columns 6 to
  11 (column = `slot` mod 12).
- **Look** (`firstCastGuide.css`): HUD frame with fill `--hud-inset` and border `--c-accent-dim`; a row, gap
  4 px; padding 4 px 8 px; `--c-ink`; `--font` 650, 14 px, line height 1.35; one line. Under its bottom edge,
  centred, a triangle 8 px wide and 4 px high pointing down, `--c-accent`. The key cap: 1.4 em high and at
  least as wide, border `--c-accent-dim`, text `--c-accent` at 0.85 em.
- **String.** "Release ", the key cap (the slot's key without "Shift+"), " to cast".
- **Shown** while a Program is being aimed with its key held and the first cast was never made.

### lane
Two forms: a marker on the ground, or the line "Hold <key> to follow the lane" in the lower stack (band
"instruction", item `followLane`).
- **Marker look** (`laneGuide.css`), centred on a screen point, font `--font` 700, clamp(12 px, 1.85 vh, 17 px)
  (17), line height 1.45 (the em below):
  - an ellipse 4.5 em × 2.65 em: border 0.16 em `--c-accent` at top and bottom, `--c-accent-dim` at left and
    right; a 1 px ring `--c-accent-ink` outside; fill `--hud-inset` at 56 % opacity;
  - an arrow box 2.35 em × 1.2 em, centred, turned by the lane's screen angle, holding two chevrons of the
    shape (in percent of the box) (5, 0), (27, 0), (61, 50), (27, 100), (5, 100), (39, 50): the first in
    `--c-accent`, the second shifted right by 38 % of the box in `--c-ink`;
  - the caption, centred, its top 1.65 em below the point: 0.9 em, tracking `--track-label`, upper case, padding
    0 8 px, radius 2 px, fill `--hud-surface`, `--c-ink`, one line.
- **Follow line look**: the same font; padding 0 8 px; radius 2 px; fill `--hud-surface`; `--c-ink`; one line.
- **Placement** (`laneGuidePlacement.ts`), each frame, with viewport w × h and the list of marks along the
  route (the nearest first, 7 m apart, each with a direction):
  1. feet = screen of the own position at height 0; bar = screen of it at height 2.6 m.
  2. For each mark in order: p = its screen point at height 0. Skip it unless p is visible and
     0.05 w ≤ p.x ≤ 0.95 w and 0.18 h ≤ p.y ≤ 0.73 h. Skip it unless it is clear of the figure:
     |p.x − feet.x| > 0.13 h or p.y < bar.y − 0.09 h or p.y > feet.y + 0.09 h.
     The first mark that passes is the place; angle = atan2(a.y − p.y, a.x − p.x) with a = the screen point of
     the mark moved 1 m along its direction.
  3. If a place was found and the caption's box is `ClearOf` TransientLayout's `OccupiedBounds()`: draw the
     marker there (x and y rounded to whole pixels). Otherwise hide the marker and show the follow line.
  4. Without marks (dead, a modal surface, finished): neither shows.
- **Strings.** Caption "To lane"; follow line "Hold <camera centre key> to follow the lane" ("Hold Space to
  follow the lane").

**Transitions.** Instant.

**Pointer and keyboard.** None; all four ignore the pointer.

**Layer.** Stack items 12; the lane marker with the world marks (0).

**Reference.** `C/game/guide/*.ts`, `C/game/guide/*.css`, `C/game/game.ts:758-769, 2809-2813, 2985, 3010-3016`.

**Missing in the view.**
- For the lane guide: the marks' directions (the arrow's angle needs the next point of the route), and all
  marks of the route in order (placement tries them one after another).
- For first cast and first Program: the key label apart from the sentence (it is drawn as a key cap inside it).

## InMatchMenu.cpp
**Purpose.** The settings menu inside a match.

**View fields.** `Frame::settings` (`Settings::settings`: `id`, `category`, `label`, `kind`, `on`, `value`,
`min`, `max`, `step`, `valueText`, `choices`, `key`, `shift`, `action`). Open or closed is the interface's own
state: `Open.bMenu` of the context (`tokens.md`, section ScreenHost).

**Anchor and size.** right = `Edge`, top = `Edge` + 43 u (80.2); width min(370 px, 31 vw) (370); at most
100 % − 2 × `Edge` − 43 u high (979.8), its body scrolling (`hud-dialogs.css:121-135`).

**Structure.** HUD frame; a column; text `--font` at `Text`, line height 1.4.
1. Dialog head: "Settings" (own) as its title; the close button.
2. Body: a column, gap 8 px, padding 12 px, scrolling. In order:
   - SCheck "Capture mouse during matches"; SCheck "Move camera at screen edge";
   - "Camera pan speed": label, an SSlider min(220 px, 40 vw) wide from 12 to 72 in steps of 1, the value as a
     tabular number; a row with gap 8 px;
   - "Graphics quality (next match)": label above an SSelect of full width with "Automatic",
     "High · live reflections, shadows and bloom", "Medium · baked light and reflections",
     "Low · reduced resolution and simpler streets"; then the graphics status lines (CyberlaneSettings);
   - five SCheck: "Last-hit mark on enemy Drones", "Damage numbers", "Camera impulse on heavy hits", "Ultimate
     cut-in announcement", "Reduce combat motion";
   - a fold whose summary is the section title "Keys" (own): the key list (`ui/menus.md`, KeyPanel), SCheck "Shift +
     right click attack-moves", button "Reset keys" and the key note;
   - the section title "Sound" (own); the sound panel without padding (`ui/menus.md`, SoundPanel): "Mute all sound",
     "Mix preset", sliders "Master", "Effects", "Announcer", "Voices", "Music", the announcer's voice with
     "Preview", "More lines (figures speak on every occasion, not only after a take-down)", "Accessibility",
     "Mono audio downmix", "Subtitles (announcer & voices)", "Text size", "Visual threat & direction cues";
   - button "Fullscreen (F11)" (reads "Exit fullscreen" in fullscreen), left-aligned, 4 px above it;
   - danger button "Leave match" (own), left-aligned, 4 px above it.
   A section title (`hud-dialogs.css:137`): mono 650, `--t-small`, line height 1.2, `--c-accent`, bottom border
   1 px `--hud-border` with 4 px padding above it. A check row: gap 8 px, items centred.

**States.** Open or closed. While open the transient surface is "modal" and game keys other than menu and shop
are ignored.

**Transitions.** Instant.

**Strings.** As listed; accessible names "Settings" (own), "Close settings" (own).

**Pointer and keyboard.** The menu key (Esc) opens it when nothing else is left to close, and closes it. The
close button closes. A changed setting is saved at once. "Leave match" leaves the match.

**Layer.** 16.

**Reference.** `C/game/hud/settingsMenu.ts`, `C/menu/settingsPanel.ts`, `C/menu/keyPanel.ts`,
`C/audio/panel.ts`, `C/ui/hud-dialogs.css:121-142`, `C/ui/keys.css`.

**Missing in the view.** Nothing found (the rows come from `Settings`; whether the list holds every row named
here is for `ui/menus.md`).

## CutIn.cpp
**Purpose.** The announcement of an own ultimate: a banner with the figure's image that slides in from the left
while the edges of the arena dim, or a small still badge. Only the caster sees it.

**View fields.** `Hud::cutIn` (`shown`, `full`, `figure`, `tag`, `title`, `relation`, `since`); `Self::team`.

**Anchor and size** (`C/game/sudoFx/cutIn.ts:26-176`; sizes are plain pixels, not scaled by `Unit`). A layer over
the whole viewport that clips its content and takes no pointer events.
- Dim: the whole viewport.
- Band: left = 0, top = 11 % of the viewport height (118.8); width 520 px, at most 38 vw, at least 320 px (520
  at 1920); height 168 px; clipped to its box; a drop shadow (0, 6) blur 18 `rgba(6, 4, 14, 0.7)`.
- Badge: left = 24 px, top = 104 px; size by content.

**Structure of the band,** back to front. Plate shape P = the polygon (0, 0), (93 %, 0), (100 %, 18 %),
(96 %, 100 %), (0, 100 %) of the band's box.
1. Frame: P filled with a vertical gradient: the top 3 px in the team colour, then from `rgba(14, 10, 24, 0.97)`
   at 3 px to `rgba(30, 12, 32, 0.97)` at 3 px above the bottom, the bottom 3 px in the accent.
2. The figure's image, inset 3 px at top and bottom (height 162), full width, covering, positioned by the
   figure's focus (x %, y % as CSS `object-position`: that share of the overflow is cut before the left or top
   edge), clipped to P.
3. Sheen: the same area and clip; a 112° gradient, transparent at 30 %, `rgba(255, 244, 224, 0.5)` at 48 %,
   transparent at 62 %; added to what is under it (screen blend); at rest shifted left by 120 % of its width.
4. Meta: left = 0, right = 8 % of the band's width, bottom = 3 px; a row, items centred, gap 12 px; padding
   10 px 18 px 9 px 16 px; fill a horizontal gradient `rgba(10, 6, 20, 0.94)` at 0 %, `rgba(10, 6, 20, 0.82)` at
   62 %, `rgba(10, 6, 20, 0)` at 100 %. In order:
   - the glyph, 34 × 34 px;
   - a column: the tag (weight 800, 13 px, line height 1, tracking 0.2 em, upper case, in the accent); 3 px
     under it the title (weight 900, 34 px, line height 1, tracking 0.06 em, upper case, `#ffffff`, shadows
     (0, 2) blur 0 `rgba(8, 6, 14, 0.9)` and (0, 0) blur 14 in the team colour).
   Face of tag and title: "Chakra Petch", "Space Grotesk", system-ui (see Not determinable).

**Structure of the badge.** A row, items centred, gap 8 px; padding 6 px 14 px; fill `rgba(16, 13, 24, 0.88)`; a
3 px left border in the team colour and a 2 px right border in the accent. In order: the short tag (the tag's
part before "//", then " //": "SUDO //") in the tag's style; the title in the title's style at 14 px without the
3 px gap.

**Dim.** An elliptical gradient centred at (50 %, 52 %) of the viewport with radii 62 % of the width and 58 %
of the height: `rgba(6, 4, 14, 0)` from the centre to 55 % of the radius, rising to `rgba(6, 4, 14, 0.62)` at
100 % and beyond.

**Colours.** Team colour = the own team's colour (default `#ff4f9a`). Accent = the figure's (default `#ffb482`).

**Keyframes.** Whole length 1150 ms, t = share of it. Each easing applies between two neighbouring keys.

| Part | Easing | Keys |
|---|---|---|
| Band | cubic-bezier(0.22, 0.9, 0.25, 1) | t 0: opacity 0, x = −110 % of the band's width · t 0.08: opacity 1 · t 0.20: opacity 1, x = 0 · t 0.74: opacity 1, x = 14 px · t 1: opacity 0, x = 120 px. (x has keys at 0, 0.20, 0.74 and 1 only; opacity at all five.) |
| Dim | ease-in-out | t 0: opacity 0 · t 0.18: 1 · t 0.66: 1 · t 1: 0 |
| Image drift | linear | t 0: scale 1.12, shifted left by 2 % of its width (the shift is scaled too) · t 1: scale 1.04, shifted right by 1.5 % |
| Sheen | ease-out, 520 ms, starting 180 ms after the start | from x = −110 % to x = +130 % of its width; it stays at +130 % |
| Spinning glyph | linear | one turn clockwise per 650 ms, endless |
| Badge | ease-out, 900 ms | t 0: opacity 0 · t 0.20: 1 · t 0.80: 1 · t 1: 0 (t = share of 900 ms) |

After the end everything stays invisible (band and dim at opacity 0).

**States.**
- Full (`full`: the setting "Ultimate cut-in announcement" on and combat motion not reduced): band and dim play.
- Badge (`full` false): only the badge plays; nothing dims, nothing moves.
- A new announcement less than 690 ms (0.6 × 1150) after the last one is ignored (the client's; `shown` and
  `since`).
- A figure without an entry in the table: nothing shows.

**Per figure.** Image paths are below `art/`. Focus default 50 % 40 %. Accent default `#ffb482`. Glyph default the
spinner, spinning. Fallback title (a Program without a name) default "OVERRIDE".

| Figure | Image file | Tag | Accent | Focus | Glyph | Fallback title |
|---|---|---|---|---|---|---|
| sudo | `vfx/gen/sudo/cutin_sudo.webp` | SUDO // OVERRIDE | `#ffb482` | 50 % 40 % | spinner, spins | OVERRIDE |
| halo | `vfx/gen/halo/cutin_halo.webp` | HALO // ENCORE | `#6f8dff` | 42 % 50 % | spinner, spins | OVERRIDE |
| magpie | `ui/gen/portraits/magpie.webp` | MAGPIE // SAY HELLO, DOLORES | `#ffb482` | 50 % 14 % | spinner, spins | OVERRIDE |
| mvp | `vfx/gen/mvp/cutin_mvp.webp` | MVP // LIVE DEMO | `#ebc76a` | 42 % 30 % | spinner, spins | OVERRIDE |
| afk | `vfx/gen/afk/cutin_afk.webp` | AFK // AUTORUN | `#ffb482` | 50 % 40 % | spinner, spins | OVERRIDE |
| oma | `vfx/gen/oma/cutin_oma.webp` | OMA // FINAL INSPECTION | `#ffb482` | 50 % 40 % | spinner, spins | OVERRIDE |
| hush | `ui/gen/portraits/hush.webp` | HUSH // EVERREST MUTUAL | `#ede6d8` | 50 % 17 % | five flames, still | OVERRIDE |
| lux | `ui/gen/portraits/lux.webp` | LUX // LIVE | `#f2d39b` | 50 % 11 % | Lux eye, still | CLIP THAT |
| opal | `characters/splash/opal.png` | OPAL // PERFECTION DOESN'T AGE | `#d9ccff` | 50 % 8 % | oval, still | OVERRIDE |
| volty | `vfx/gen/volty/cutin_volty.webp` | VOLTY // POWERED BY HIGGSFIELD | `#D1FE17` | 50 % 40 % | Lime tile, still | GENERATE |

Glyphs (view box 0 0 32 32 unless said):
- **Spinner** (`cutIn.ts:180-208`): eight spokes, spoke i at angle i / 8 of a turn clockwise from 12 o'clock,
  each a line from radius 13 to radius 7.5 around (16, 16), width 3.2, round caps. Colour and opacity of spokes
  0 to 7: `#ffffff` 1; `#ffb482` 1; `#ff7fb5` 1; `#ff4f9a` 1; `#ff4f9a` 0.72; `#ffb482` 0.56; `#ffffff` 0.45;
  `#ffb482` 0.82.
- **Five flames** (`C/game/hushFx/cutInLook.ts`): five groups, group i moved to (1 + 6.2 i, 9); each a flame path
  `M3 1 C4.6 3.6 5.6 5 5.6 6.8 A2.6 2.6 0 0 1 0.4 6.8 C0.4 5 1.4 3.6 3 1 Z` filled `#ffb85c` and a candle
  rectangle x 1.6, y 10.4, width 2.8, height 4.4 filled `#ede6d8`.
- **Lux eye** (`C/game/luxFx/cutInLook.ts`): circle centre (14, 18) radius 9, no fill, line `#fff4e4` 2.2; circle
  centre (14, 18) radius 5.4, no fill, line `#f2d39b` 1; circle centre (14, 18) radius 1.8 filled `#fff4e4`; path
  `M20.4 11.6 C24 9.6 27 6.6 29.4 2.6 C28.4 7.6 25.6 11.4 21.8 13.2 Z` filled `#fff4e4`.
- **Oval** (`C/game/opalFx/cutInLook.ts`): no vector glyph; the glyph box is 24 px wide and 34 px high, an
  ellipse with a 2 px border in the accent, filled with a 160° gradient `rgba(255, 255, 255, 0.5)` to
  `rgba(255, 255, 255, 0.08)` and over it a highlight: an elliptical gradient at (36 %, 30 %) with radii 30 % of
  the width and 22 % of the height, `#ffffff` to transparent.
- **VOLTY** (`CutIn.cpp`, `EGlyph::Higgsfield`): two overlapping rectangles and four corner discs draw a
  stationary lime tile (`#D1FE17`, corner radius 7 in the 32 × 32 view box). The Unreal HUD displays the
  sponsor tag alongside it. Only the frozen browser reference (`C/game/voltyFx/cutInLook.ts`) expects
  a separate SVG for the black mark.

Looks of their own:
- **lux**: the frame's top 3 px are `#fff4e4` and its body runs from `rgba(10, 9, 14, 0.97)` to
  `rgba(22, 18, 16, 0.97)`; the image fades out to the right (fully shown up to 52 % of the width, gone at 86 %);
  the title's glow is `rgba(242, 211, 155, 0.7)`; a flash: P filled `#fffaf0` over everything, opacity 0.95 to 0
  over 260 ms ease-out, starting 200 ms after the start, invisible before and after.
- **opal**: the oval glyph above.

**Strings.** Tag from the table (`CutIn::tag`); title = the Program's name in capitals (`CutIn::title`).

**Pointer and keyboard.** None.

**Layer.** 38.

**Reference.** `C/game/sudoFx/cutIn.ts`, `C/game/hushFx/cutInLook.ts`, `C/game/luxFx/cutInLook.ts`,
`C/game/opalFx/cutInLook.ts`, `C/game/voltyFx/cutInLook.ts`, the `cutIn` entries of `C/game/*Fx/*Kit.ts`,
`C/game/game.ts:4380-4381`.

**Missing in the view.** Nothing.

## WorldBars.cpp
**Purpose.** The Integrity bars over units and structures: instanced quads turned to the camera, sized in
metres so that they grow and shrink with the zoom like the units, drawn over everything.

**View fields.** `Entity::bar` and `Structure::bar` (`shown`, `integrity`, `maxIntegrity`, `segments`,
`recentLoss`, `lastHitMark`, `rank`, `dimmed`); `Entity::kind`, `subtype`, `team`, `pos`, `radius`, `inert`;
`Structure::kind`, `team`, `pos`, `status`.

**Sizes per kind** (`C/game/units.ts:86-99, 876-878, 1115-1132`). Height = metres above the ground of the bar's
centre; width and thickness = the inner bar in metres. The frame adds 0.045 m on every side.

| Kind (how it is found) | Height | Width | Thickness |
|---|---|---|---|
| Operative (`Entity::kind` Operative) | 2.35 × size + lift | 1.5 × (1 + (size − 1) × 0.3) | 0.20 |
| Own Operative | 2.35 × size + lift | 1.5 × 1.25 × (1 + (size − 1) × 0.3) | 0.28 |
| Drone, melee (subtype not ranged, siege or wrecker) | 1.15 | 0.85 | 0.11 |
| Drone, ranged | 1.3 | 0.85 | 0.11 |
| Drone, siege | 1.6 | 1.1 | 0.11 |
| Mech (a Drone of subtype wrecker) | 4.75 | 2.3 | 0.11 |
| Neutral strays (and any unknown neutral) | 1.1 | 0.9 | 0.11 |
| Neutral discs | 1.7 | 0.8 | 0.11 |
| Neutral hounds | 1.75 | 0.95 | 0.11 |
| Neutral vendor | 2.35 | 1.2 | 0.11 |
| Neutral relay | 5.8 | 2 | 0.11 |
| Neutral wrecker | 5.75 | 2.8 | 0.11 |
| Sensor | 1.95 | 0.6 | 0.11 |
| Ward (a sensor of subtype ward) | 2.05 | 0.72 | 0.11 |
| Summon turret (a Drone of subtype turret) | 1.72 | 0.85 | 0.11 |
| Summon pet (a Drone of subtype pet) | 1.48 | 0.85 | 0.11 |
| Summon clone, decoy (a Drone of subtype clone or decoy) | 2.32 × size + lift of the figure it shows | 1.5 × (1 + (size − 1) × 0.3) | 0.11, no segments |
| Pickup, projectile | no bar | | |
| Structure, Outer or Middle Node | model height + 1.1 (without a model: 6.2 outer, 6.8 middle) | 2 | 0.30 |
| Structure, Gate | model height + 1.1 (without a model: 6.6) | 3 | 0.30 |
| Structure, Core | model height + 0.9 (without a model: 7.2) | 4 | 0.30 |

size = max(1, `Entity::radius` / 0.5) (the Chassis Augment). lift = the figure's bar lift from the Figures
module's table: hush 0.54, magpie 0, afk 0.3, opal 0.42, volty 0.46, sudo 1.24, every other figure 0. A unit
with `inert` has no bar. A structure has a bar only while it is up. At most 320 bars.

**Drawing rules** (`C/game/bars.ts:56-97`). The quad is the inner bar plus the frame. u runs 0 to 1 from the
inner bar's left to its right end, v runs 0 to 1 from its bottom to its top. `team` = the unit's team colour
(A `#ff4f9a`, B `#d8f53a`, neutral `#e9edf4`) × `dim` (1; 0.45 for a structure in ground the viewer does not see
now, `Bar::dimmed`). The colour triples below are the shader's own values in linear light, with the sRGB colour
in brackets.
1. **Frame**: everything outside the inner bar, `(0.035, 0.043, 0.075)` (`#353a4d`); for the own bar
   `(0.86, 0.93, 1.0)` (`#eff7ff`). The inner edge is smoothed over one pixel. Opacity of the frame 0.92, of
   the inside 1, both × min(1, dim × 1.8).
2. **Track**: `team × 0.16 + (0.03, 0.035, 0.06)`.
3. **Lost band**: where u < (integrity + recently lost) / max: `(1.0, 0.97, 0.92)` (`#fffcf6`).
4. **Fill**: where u < integrity / max: `team`, and in the upper part, v ≥ 0.56, `team` mixed 28 % × dim towards
   white (the lighter band of the two tones). Edges of fill and band smoothed over one pixel.
5. **Own bar**: its fill is `(0.09, 0.84, 0.74)` (`#55ecdf`) for v > 0.21 and `team` in the strip below; near its
   left end a diamond mark: with c = |u − 0.068| × 11 + |v − 0.5|, the colour `(0.06, 0.08, 0.13)` (`#455065`)
   where c < 0.55 (fading out to 0.65) and inside it `(0.92, 0.98, 1.0)` (`#f6fdff`) where c < 0.32 (fading out
   to 0.44).
6. **Segments** (`Bar::segments` = n > 1; Operatives, one per 100 Integrity): a divider at every u = k / n for
   k = 1 … n − 1: the frame's dark colour at 80 % strength, full within 0.6 pixels of the line and fading out
   at 1.6 pixels; drawn only over the fill (not over track or lost band) and only for v ≤ 0.62.
7. **Last-hit mark** (`Bar::lastHitMark` = m with 0 < m < 1; enemy Drones with the setting on): a white vertical
   line at u = m over the full height, full within 1 pixel of it and fading out at 2 pixels.
8. No depth test and no depth write: a figure never hides a bar.

**Lost band timing** (`bars.ts:160-176`), per bar, with f = integrity / max and `lag` the band's right end:
- first frame of a bar: lag = f;
- f > lag: lag = f at once (healing shows no band);
- f < lag − 0.0001: add the frame's time to `hold`; once `hold` > 0.22 s, lag falls by 0.9 of the whole bar per
  second and stops at f;
- lag ≤ f + 0.0001: `hold` = 0;
- a bar not drawn in a frame forgets its state.
`Bar::recentLoss` is this band as the client's logic sees it (band's right end = (integrity + recentLoss) /
max); see Not determinable for who runs the clock.

**Placement.** Centre at `MapToWorld(pos.x, pos.y, height)`, facing the camera, moved on the screen by its
plate's offset (PlateLayout). A unit whose plate is off the screen has no bar. A structure's bar is in addition
kept inside the viewport sideways: its centre is clamped so that the whole bar stays 12 × `ws` px from the left
and right edges (a bar wider than the viewport minus the margins is narrowed to it).

**States.** As above: own, dimmed, segments, last-hit mark, lost band.

**Transitions.** The lost band; all else instant.

**Strings.** None.

**Pointer and keyboard.** None.

**Layer.** World marks 0.

**Reference.** `C/game/bars.ts`, `C/game/units.ts:80-105, 855-885, 1077-1133`, `C/game/field/objects.ts:21-24`,
`C/game/world/programs/objects.ts:14`, `C/game/colors.ts:3`.

**Missing in the view.**
A structure's bar height needs the height of its model as it stands on the map (Figures' table and its
scale); the view has no height.

## NameTags.cpp
**Purpose.** The player's name over each visible Operative.

**View fields.** `Entity` of kind Operative: `pos`, `radius`, `team`, `statuses`, `buffs`, `bar.label`,
`bar.rank`, `presence`; `Self::entity`, `Self::alive`.

**Anchor and size.** The tag's bottom centre is the screen point of (x, height, y) with
height = 2.35 × size + lift + 0.22 + (0.44 with a row of marks between bar and name), size and lift as in
WorldBars; then moved by the unit's plate offset (PlateLayout). "A row of marks": for the own Operative, alive
and holding a camp buff; for any other, a camp buff or any status other than a shield. Size by content.

**Structure** (`C/game/world.css:12-24`). One line: `--font` 700, 11 × `ws` px, line height 1, tracking 0.1 em,
upper case, `--c-ink`; padding 3 `ws` top, 7 `ws` right, 3 `ws` bottom, 6 `ws` left; fill `#090d1a`; a left
border of 3 `ws` px in `--c-ink-3`; clipped to the polygon (0, 0), (W − 5, 0), (W, 5), (W, H), (0, H) (the 5 px
cut does not scale).

**States.**
- Team A: left border `--c-team-a`, text `#ffd3e5`. Team B: left border `--c-team-b`, text `#f1fbb9`.
- Own: text `#ffffff`, fill `#141c34` (the border stays the team's).
- No plate this frame (the bar is off the screen): the tag is hidden.
- Order among tags: by the plate's priority (own 3, focus 2, Operative 1); a higher one is drawn over a lower.
- A tag of priority below 2 gives way: where its box overlaps the plate box of a priority 2 or 3 unit, that
  part of the tag is not drawn (cut out, not moved).

**Transitions.** Instant (it follows its unit every frame).

**Strings.** The player's name (`Bar::label`), shown in capitals.

**Pointer and keyboard.** None.

**Layer.** World marks 0.

**Reference.** `C/game/game.ts:3325-3398`, `C/game/world.css:12-24`.

**Missing in the view.** Nothing.

## StatusRows.cpp
**Purpose.** The row of camp buff badges and status glyphs just above a unit's bar.

**View fields.** `Entity::statuses` (`kind`, `hostile`), `Entity::buffs` (`name`, `endsAt`), `Entity::hidden`,
`Entity::kind`, `subtype`, `team`, `pos`, `radius`; `Self::entity`, `Self::alive`, `Self::hidden`.

**Anchor and size.** The row's bottom centre is the screen point of (x, h + lift + 0.22, y) moved by the unit's
plate offset; without a plate there is no row. h (`C/game/programFx.ts:42, 211-212`): Operative 2.35 × size;
melee Drone 1.15; ranged Drone 1.35; siege Drone 1.65; mech 4.75; neutral 1.7; neutral wrecker 5.75; any other
1.5. lift only for Operatives (WorldBars). Shown for Operatives, Drones and neutrals.

**Structure** (`C/ui/hud-status.css`). A row, gap 2 `ws` px, items centred. First the buff badges in the order
of `buffs`, then the glyphs.
- Glyph box: 16 `ws` px square, radius 2 px, fill `--hud-surface`, border 1 px `--hud-border`, the glyph at 76 %
  of the box in `--c-ink` (SIcon, `StatusGlyph`). A kind without a glyph: its first letter in capitals,
  `--font` 700, 9 `ws` px.
- Buff badge: a disc of 22 `ws` px without a border; its outer ring shows the share of the buff's time that is
  left, clockwise from 12 o'clock in `--c-accent`, the rest of the ring `rgba(220, 239, 255, 0.2)`; inside the
  ring a disc `--hud-surface` out to 76 % of the radius (soft to 79 %); the buff's glyph at 62 % in
  `--c-accent` (SIcon, `BuffGlyph`); an unknown buff shows its first letter.

**Order and choice of glyphs.**
- An Operative of the own team that is hidden from the enemy (`Entity::hidden`): the glyph `hidden` first.
- Then each status kind once, in the order of `statuses`; shields are left out.
- The own Operative shows only its buff badges and `hidden` (its statuses are not repeated over its bar).
- Nothing to show: no row.

**States.**
- Hostile (`Status::hostile`): fill `#5e1020`, border `--c-bad`, glyph `#ffe3e5`.
- `stun`: the glyph turns, one turn per 1.1 s, linear, endless.
- `hidden`: glyph `--c-conceal`, border `--c-conceal-line`, dashed.
- Buff badge low (less than 12 % of its time left): it blinks, period 0.5 s in two steps: opacity 1 for the
  first half, 0.35 for the second.

**Transitions.** The turn and the blink; all else instant.

**Strings.** Tooltips in the browser were the kind's name and the buff's name; the row takes no pointer, so
they never show.

**Pointer and keyboard.** None.

**Layer.** World marks 0.

**Reference.** `C/game/statusMarks.ts:241-345`, `C/ui/hud-status.css`, `C/ui/concealment.css:8-12`,
`C/game/programFx.ts:204-226`.

**Missing in the view.** The share of a camp buff's time that is left on `CampBuff` (it has `endsAt` only; the
ring and the 12 % blink need the buff's whole duration).

## CombatNumbers.cpp
**Purpose.** The numbers that rise from a unit when it is hit, healed or shielded.

**View fields.** `Hud::numbers` (`CombatNumber`: `serial`, `target`, `pos`, `height`, `offset`, `kind`, `rank`,
`text`, `heavy`, `since`, `until`); the entities and structures of the frame (as obstacles); the setting
"Damage numbers" and reduced motion.

**Look** (`C/game/combatFeedback.css`). Sizes are plain pixels (not scaled by `ws`). One line, centred on its
point. `--font` 800, line height 1, tabular. An outline behind the glyphs' fill and soft dark shadows.

| Class | Size | Colour | Outline | Shadows |
|---|---|---|---|---|
| base (observed) | 14 px | `--c-ink-2` | 3 px `#10121c` | (0, 2) blur 2 `#080b13`; (0, 0) blur 6 `#05070d` twice |
| personal | 20 px | `--c-ink` | as base | as base |
| danger | 20 px | `--c-bad` | 4 px `#0a0c14` | (0, 2) blur 2 `#080b13`; (0, 0) blur 9 `#05070d` twice; (0, 0) blur 14 `#05070d` |
| personal or danger, and heavy or crit | 24 px | | | |
| heal (personal or danger) | | `--c-ok` | | |
| shield (personal or danger) | | `--c-tech` | | |

An observed number is always 14 px and `--c-ink-2`, whatever its kind.

**Text** (`C/game/combatNumbersModel.ts:74-78`; worded by the view as `text`): a prefix by kind (basic none,
tick "·", Program "◆", crit "✦", shield "⬡", heal "+"), then "−" for a danger number that is not a heal, then
the amount rounded, at least 1. Examples "64", "◆212", "✦340", "·12", "+85", "⬡40", "−96", "◆−180".

**Which numbers exist** (the client's model; here for tests and stills). Priorities: ambient (never shown),
observed (others' fights), personal (dealt by the viewer), danger (taken by the viewer).
1. A receipt with amount ≤ 0 or priority ambient is dropped.
2. A receipt of a Program, personal or observed: if a living number on the same target has the same Program,
   kind and rounded amount, then an observed receipt beside a personal number is dropped, and a personal
   receipt removes the observed number.
3. Merge: a number on the same target updated at most 120 ms ago with the same kind, source, Program and heavy
   flag takes the amount on top, moves to the new point, and its end is set anew. It keeps its `serial`.
4. Rank value = by priority (observed 2, personal 12, danger 12) + 3 if heavy + by kind (tick 0, basic 1, heal 2,
   shield 2, Program 3, crit 4). Life: 780 ms at rank value ≥ 8, 650 ms at ≥ 5, else 450 ms.
5. Crowding, for receipts that are not personal or danger: if the target already has two numbers, or 24 numbers
   live in all, the weakest observed number of that pool (lowest rank value, then oldest update) is replaced,
   and only if its rank value is not above the new one; otherwise the receipt is dropped.
6. Slot: the lowest whole number from 0 not used by a living number on the same target.

**Layout, each frame** (`C/game/combatNumbersView.ts:18-86`, `C/game/combatNumberLayout.ts`), with viewport
w × h, `now`, and per number a remembered offset (x, y) in pixels and anchor height:
1. Obstacles = the plate boxes of the frame (PlateLayout's list: `FixedBounds`, the own body box, last frame's
   personal number boxes, every plate box). If any number lives, add:
   - per unit with a bar and not inert: p = screen of (x, bar height, y); skip if not visible;
     e = screen of (x + 0.62 × bar width, bar height, y); f = screen of the feet (x, 0, y);
     half = max(e.x − p.x + 4, 56 for an Operative, 0 otherwise); box = left p.x − half, right p.x + half,
     top p.y − 38 for an Operative or p.y − 6 otherwise, bottom f.y + 8;
   - per visible structure: head = screen of (x, H, y) with H = 2.6 if it is not up, 7.5 for a Core, else 6.6;
     foot = screen of (x + radius, 0, y + radius); skip if neither is visible; half = |foot.x − head.x| + 8;
     box = left head.x − half, right head.x + half, top head.y − 10, bottom foot.y + 7.
2. Clear the list of personal boxes. Sort the numbers by rank value descending, then by `serial` ascending.
3. For each number:
   1. Anchor height: the remembered one; for a new number max(`height`, the target's bar height) if the target
      is drawn, else `height`. p = screen of (the target's drawn position, or `pos`; anchor height). If p is not
      visible, skip the number this frame.
   2. half = max(18, characters of the text × (9 if heavy, else 8) + 7).
   3. No remembered offset yet: side = −1 for an odd slot, +1 for an even one;
      place = `PlaceNumber(p.x, p.y, side, half, obstacles, w, h)`. If there is no place and the number is not
      personal or danger: skip it this frame (it is tried again next frame). Remember
      offset = place − p if there is a place, else (side × (half + 18), −52 − 26 × floor(slot / 2)); remember the
      anchor height.
   4. x = clamp(half, p.x + offset.x, w − half).
      rise = 0 with reduced motion, else `Rise(now − since)`.
      y = clamp(14, p.y + offset.y − rise, h − 14); then y = `ClearOfPanels(x, y, half, 13, FixedBounds, h)`.
   5. box = (x − half, y − 13) to (x + half, y + 13). An observed number whose box is not `ClearOf` the
      obstacles is skipped this frame. Otherwise add the box to the obstacles; add it to the personal boxes if
      the number is personal or danger.
   6. Draw the text centred at (x, y) with opacity min(1, (until − now) / 150 ms), for danger
      min(1, (until − now) / 65 ms).
4. A number skipped this frame is not drawn. Forget the remembered offsets of numbers that no longer live.

`PlaceNumber(x, y, side, half, obstacles, w, h)`: for reach in 0, 14, 34, 60; for dy in −52, −78, −104, −26, 0;
for sign in (0) when reach = 0, else (side, −side): cx = x + sign × (half + reach) (cx = x at reach 0),
cy = y + dy; box = (cx − half, cy − 13) to (cx + half, cy + 13); reject it if box.left < 2, box.right > w − 2,
box.top < 2 or box.bottom > h − 2; accept the first whose box, with its top raised by 18 px (the whole rise), is
`ClearOf` the obstacles. None: no place.

`ClearOfPanels(x, y, half, halfHeight, panels, h)`: for each panel in order that the box (x ± half,
y ± halfHeight) overlaps: if the panel's vertical centre is above h / 2, y = panel.bottom + halfHeight + 2,
else y = panel.top − halfHeight − 2. Return y.

`Rise(age)`: 18 × (1 − (1 − min(1, age / 800 ms))²) px upward.

`ClearOf`: TransientLayout.

**States.** The setting "Damage numbers" off: nothing is drawn and all remembered offsets are dropped.

**Transitions.** The rise and the fade at the end, as above. A number appears at full opacity.

**Pointer and keyboard.** None.

**Layer.** World marks 0, over name tags.

**Tests** (`Cyberlane.UI.CombatNumbers`): the cases of the browser's `combatNumberLayout` tests.

**Reference.** `C/game/combatNumbersView.ts`, `C/game/combatNumberLayout.ts`, `C/game/combatNumbersModel.ts`,
`C/game/combatFeedback.css`, `C/game/game.ts:3078-3080`.

**Missing in the view.**
A number's slot (it decides the side and the fallback row of the layout).

## ObjectiveLabels.cpp
**Purpose.** The labels over pickups, the Relay and the empty Wrecker pit.

**View fields.** `Frame::objectives` (`Objective`: `type`, `pos`, `visible`, `up`, `opensAt`, `owned`, `owner`,
`ownerRelation`, `lockedUntil`, `capturing`, `capturingRelation`, `captureProgress`, `respawnAt`); entities of
kind Pickup (`pos`, `buffs`, `expiresAt`, `buffLasts`, `dropped`); `Self::team`; `Frame::now`.

**Anchor and size.** A label's bottom centre is the screen point of (x, height, y), rounded to whole pixels:
pickup 1.72 m; Relay 6.4 m; pit 3.85 m for the first 0.9 s after the Wrecker fell, then down to 1.2 m over the
next 1.2 s along 3.85 − 2.65 × k² (3 − 2k) with k = (seconds since the fall − 0.9) / 1.2 clamped to 0…1. Then
`AttachedPlate(p.x, p.y, half 85, above 32, below 5, viewport height, limit 16, obstacles, fixed count, not
essential)` of PlateLayout with PlateLayout's obstacle list: without a free place the label is hidden this
frame, else it moves by the returned dy. Size by content.

**Structure** (`C/game/objectiveLayer.ts:160-175`). A row, items centred, gap 4 px, one line: `--font` 700,
11 `ws` px (13 `ws` for the Relay and the pit), line height 1.1, tracking 0.1 em, in the label's colour; padding
3 `ws` top, 8 `ws` right, 3 `ws` bottom, 6 `ws` left; fill `#0b1020`; border 1 px in the label's colour, its left
side 3 `ws` px; clipped to (0, 0), (W − 6, 0), (W, 6), (W, H), (0, H) (the 6 px cut does not scale). Parts in
order, each absent when empty:
1. icon: the buff's glyph, 13 `ws` px, in the label's colour;
2. name: in the label's colour;
3. time: `#eef1fb`, tracking 0.04 em, weight 700, tabular;
4. sub: `#eef1fb`, tracking 0.04 em, weight 600, 0.88 em, opacity 0.8, tabular;
5. tag: `#eef1fb`, tracking 0.04 em, 0.8 em, padding 1 px 4 px, fill `rgba(220, 239, 255, 0.18)`.

**Labels and their strings.**

| Label | Colour | Name | Time | Sub | Tag |
|---|---|---|---|---|---|
| Pickup | BITE `#ff7340`, ESCORT `#4beaff`, OVERCLOCK `#6eabff`, other `#dcefff` | the buff ("BITE") with its glyph | how long the buff will last, "m:ss" | "<n>s" until the pickup disappears, shown from 15 s down | "DROPPED" for a buff a holder dropped |
| Relay, closed | owner's team colour, `#dcefff` without | "RELAY" | | "opens m:ss" or "closed" | |
| Relay, capture seen | the capturing team's colour | "CAPTURING" (own team) or "ENEMY CAPTURING" | "<p>%" | | |
| Relay, locked | owner's team colour | "RELAY" | "locked m:ss" | | |
| Relay, open | owner's team colour, `#dcefff` without | "RELAY" | | "open", "yours" or "enemy" | |
| Pit (Wrecker away) | `#dcefff` | "WRECKER" | "m:ss" until it returns | "taken by you" or "taken by enemy" | |

"m:ss" counts whole seconds rounded up.

**States.** A dropped pickup's label has a dashed border. A label whose point is not visible is hidden.

**Transitions.** Instant; the pit label's descent as above.

**Pointer and keyboard.** None.

**Layer.** World marks 0.

**Reference.** `C/game/objectiveLayer.ts:24-35, 156-283, 450-538`, `C/game/game.ts:3685-3692`,
`C/game/objectives.ts:498-501`.

**Words.** Composed by this file from the view's numbers, as the browser's layer composed them (the view carries
no wording): the Relay's from `up`, `opensAt` (when it opens, given while it is closed), the capture while seen,
`lockedUntil` and the owner; a pickup's from its buff, `buffLasts` and `expiresAt`. The countdowns ("opens m:ss",
"locked m:ss", a pickup's times) count against `Frame::now` and are worded again when their whole seconds change.

**Missing in the view.**
- For the pit: when the Wrecker fell (the label's descent). The pit's label is not drawn yet.

## ScriptTexts.cpp
**Purpose.** The texts the player's own script draws: on the map or at three fixed places of the screen.

**View fields.** `Hud::script.texts` (`ScriptText`: `pos`, `text`, `rgb`).

**Anchor and size.** A text on the map is centred on the screen point of (x, 0, y); hidden when that point is
not visible. Screen texts sit in three centred columns (gap 4 px): "top" with its top at 23 % of the viewport
height, "center" with its top at 36 %, "bottom" with its bottom 26 % above the lower edge; all centred
horizontally.

**Structure** (`C/ui/hud-scripts.css:39-52`). Plain text without a box: `--font` 700, `--t-body` (14 px, not
scaled), line height 1.2, tracking 0.08 em, one line, in the text's colour (`rgb`; `--c-ink` without), opacity
0.88, shadows (0, 0) blur 2 `#000000` and (0, 1) blur 3 `#000000`.

**States.** None. The script's ground shapes are drawn by the world's hologram layer as outlines at opacity
0.5 (not this file).

**Transitions.** Instant.

**Pointer and keyboard.** None.

**Layer.** World marks 0, under every other mark.

**Reference.** `C/game/scriptOverlayView.ts`, `C/ui/hud-scripts.css:39-52`.

**Missing in the view.** A text's screen anchor (top, center, bottom, or none for a text on the map).

## CreditFloats.cpp
**Purpose.** The Credits a kill, a last hit or an objective pays, rising from the place it happened; and the
same beside the Credits of the own panel when that place is off the screen.

**View fields.** `Hud::numbers` entries of `kind` Credits (`pos`, `height`, `text`, `since`, `until`).

**Anchor and size.** Centred on the screen point of (x, height + rise × t, y), t = age / life.
Start heights: Wrecker taken 3.8 m; a kill or assist 3.05 m; a last hit 1.35 m; any other 1.6 m.

**Structure** (`C/game/world.css:26-41`). One line: `--font` 800, line height 1, tabular, tracking 0.01 em, an
outline of 3.5 `ws` px `#070a14` behind the fill.

| Kind | Size | Colour | Other | Life | Rise |
|---|---|---|---|---|---|
| gold ("+<n> CR") | 19 `ws` px | `--c-gold` | | 1100 ms | 1.4 m |
| "Last hit" (a last hit that paid nothing) | 11 `ws` px | `--c-ink-2` | tracking 0.14 em, upper case | 1100 ms | 1 m |
| "denied" (an enemy denied the Drone) | 11 `ws` px | `--c-ink-2` | tracking 0.14 em, upper case; start height 1.6 m | 900 ms | 1 m |

**Motion** (`C/game/effects.ts:229-247`). Scale 1 + 0.25 × max(0, 0.15 − t) × 6: 1.225 at the start, 1 from
t = 0.15. Opacity min(1, 2.5 × (1 − t)): full until t = 0.6, then down to 0 at the end.
A gold text keeps clear of the viewer's own combat numbers: with the box (x ± 40, y ± 12), if it overlaps one of
CombatNumbers' personal boxes, `PlaceNumber(x, y, −1, 40, personal boxes, w, h)` gives its place for this frame
when it finds one.

**Off the screen** (`C/game/vfxLastHit.css`, `C/game/vfxLastHitModel.ts:12-14`). A Drone's last-hit reward
whose point is not visible or lies outside the viewport shows as a chip beside the Credits of the own panel:
a column to the right of the Credits block (8 px from it), centred on it vertically, chips left-aligned with gap
4 px. A chip: padding 4 px 8 px; border 1 px `--hud-border`, its left side `--c-gold`; fill `--hud-inset`;
`--c-gold`, mono 750, 14 u (19.6), line height 1; one line. It holds 650 ms, fades to 0 over 200 ms linear and
is removed.

**Strings.** "+<n> CR" (rounded), "Last hit", "denied".

**Pointer and keyboard.** None.

**Layer.** World marks 0 (over combat numbers); the chip HUD 10.

**Reference.** `C/game/effects.ts:12, 96-115, 229-247`, `C/game/world.css:26-45`, `C/game/vfxLastHit.ts`,
`C/game/vfxLastHit.css`, `C/game/game.ts:2149-2198`.

**Missing in the view.** Nothing, if the view lists "Last hit" and "denied" as numbers of kind Credits with
their texts; `NumberKind` has no value that tells the two grey texts from the gold one.

## PlateLayout.cpp
**Purpose.** Keeps bars with their name tags ("plates") apart on the screen and out of the HUD's panels:
priority own, focus, Operative, other; smoothed over time. WorldBars, NameTags and StatusRows draw at a plate's
offset; CombatNumbers and ObjectiveLabels use its boxes as obstacles. Not a registrant.

**View fields.** `Entity::bar.rank`, `Entity::kind`, `subtype`, `statuses`, `buffs`; the bars' world positions
and sizes (WorldBars); `FixedBounds` (TransientLayout); `ws`.

All lengths are screen pixels; y grows downward; w × h is the viewport; `ClearOf` is TransientLayout's.

**Step 1: a plate per bar** (`C/game/game.ts:2761-2792`). Bars are visited structures first, then units by
priority ascending and id ascending. For a bar centred at (x, height, y) of inner width W metres:
1. p = its screen point. Not visible: no bar, no plate.
2. e = screen of the point W / 2 to the side (x + W / 2, height, y); ppm = |e.x − p.x| × 2 / W (pixels per
   metre).
3. half = max((W + 0.09) × ppm / 2 + 1, 58 × `ws` for an Operative, 0 otherwise).
4. below = (0.39 for a structure, 0.37 for an Operative, 0.2 otherwise) × ppm / 2 + 1.
5. above = for an Operative max(below, (0.78 with a row of marks, 0.34 without) × ppm + 18 × `ws`); otherwise
   below. "A row of marks": a camp buff or any status other than a shield.
6. If p.x + half < 0 or p.x − half > w: no bar, no plate.
7. clamp = `ClampUnitPlate(p.x, p.y, half, above, below, w, h, FixedBounds, margin)` with margin 12 × `ws` for a
   structure, else 2. The plate = { offset (clamp.x, clamp.y), box clamp.box, priority }.
8. Priority: own Operative 3; the own attack or cast target if it is not a structure 2; any other Operative 1;
   everything else 0 (`BarRank` Own, Focus, Operative, Other; a structure is always 0).
9. Plates that take part in the separation of step 2: Operatives, structures, the Wrecker and mechs, and the
   focus. The others keep the offset of 7.
10. For the own Operative add to the obstacle list its body: with f = the screen point of its feet,
    left f.x − half, right f.x + half, top p.y + 6 × `ws`, bottom f.y + half × 0.65; and CombatNumbers' personal
    boxes of the last frame.
The obstacle list of the frame = `FixedBounds`, the additions of 10, and after step 3 every plate's box.

`ClampUnitPlate(x, y, half, above, below, w, h, hud, margin = 2)` (`C/game/plateLayout.ts:4-22`):
1. m = max(2, margin). cx = clamp(half + m, x, w − half − m). cy = clamp(above + m, y, h − below − m).
   box(px, py) = left px − half, right px + half, top py − above, bottom py + below.
2. best = (cx, cy). If box(cx, cy) is not `ClearOf` hud: candidates px in [cx, and per hud box r:
   r.left − half − 2, r.right + half + 2] and py in [cy, and per r: r.top − below − 2, r.bottom + above + 2]; over
   all pairs (px outer, py inner, in that order) take the one with the smallest (px − x)² + (py − y)² (a later
   pair must be strictly nearer) that lies inside the margins (half + m ≤ px ≤ w − half − m,
   above + m ≤ py ≤ h − below − m) and whose box is `ClearOf` hud.
3. Return offset (best.x − x, best.y − y) and box(best).

**Step 2: separation** (`separateCombatPlates`, `plateLayout.ts:82-208`), called with limit = 24 `ws`,
leadX = 24 `ws`, leadY = 16 `ws`, operativeLimit = 78 `ws`, structureMargin = 12 `ws` (at least 2), hud =
`FixedBounds`, and `sides` (per plate the side it chose last frame: −1 up, +1 down).
Helpers: horizGap(a, b) = max(a.left − b.right, b.left − a.right); vertGap(a, b) = max(a.top − b.bottom,
b.top − a.bottom); smooth(t) = c² (3 − 2c) with c = t clamped to 0…1;
ramp(a, b) = smooth(1 − max(max(0, horizGap) / leadX, max(0, vertGap) / leadY));
"near" a box q: horizGap < leadX and vertGap < max(2, leadY); "moving" a plate by (dx, dy) changes its offset
and its box alike.
Visit the plates by priority descending, then id ascending. `occupied` and `protected` start empty.
- **A plate of priority 0** (structures; also the Wrecker and mechs):
  1. half = half width, halfH = half height of its box. Clamp its centre into the viewport with
     structureMargin: cx = clamp(half + sm, centre x, w − half − sm), cy likewise with halfH; move it there.
  2. near = the boxes in `occupied` that are near it. None: forget its side; done.
  3. r = the largest ramp against a near box. blockers = hud + occupied. A place (cx, py) is legal when its box
     lies inside the viewport by structureMargin on all four sides and is `ClearOf` blockers.
  4. upY = the smallest top of the near boxes − halfH − 4. downY = the largest bottom + halfH + 4. Try up, then
     down; if last frame's side was down, try down first. The first legal one: move by (0, (py − cy) × r) and
     remember its side.
  5. Neither is legal: c = `ClampUnitPlate(cx, cy, half, halfH, halfH, w, h, blockers, structureMargin)`; move by
     (c.x × r, c.y × r); remember the side if |c.y| > 1.
  A plate of priority 0 is never added to `occupied` or `protected`.
- **Any other plate.** b = its box. A shift dy is legal when the shifted box has top ≥ 1 and bottom ≤ h − 1 and
  is `ClearOf` hud.
  - **The first plate, if its priority is 3** (the own Operative):
    1. near = the other plates of priority above 0 that are near b. None: forget its side.
    2. Else r = the largest ramp; closest = the near plate with the largest ramp (the earlier one on a tie).
       up = clamp(0, (b.bottom − closest.top + 4) / 2, limit). down = clamp(0, (closest.bottom − b.top + 4) / 2,
       limit). Order of tries: last side down: [down, −up]; last side up: [−up, down]; no last side: [−up, down]
       if up ≤ down + 8, else [down, −up]. The first legal one, if it is not 0: move by (0, dy × r), remember
       the side.
  - **Otherwise:**
    1. near = the boxes in `occupied` that are near b. None: forget its side.
    2. Else r = the largest ramp. touching = some near box has horizGap ≤ 0 and vertGap ≤ 2.
       padded = every box of `occupied` widened by leadX to the left and right.
       candidates = per box q of `occupied` the two shifts q.top − b.bottom − 4 and q.bottom − b.top + 4, kept
       when |shift| ≤ operativeLimit and legal; sorted by cost = |shift| + 28 if it leaves last frame's side
       + 6 if it goes down.
    3. dy = the first candidate that is `ClearOf` (`occupied` if touching, else `padded`); else the first that
       is `ClearOf` `occupied`; else the first that is `ClearOf` `protected`. Found: move by (0, dy × r);
       remember the side if dy ≠ 0.
    4. None and the plate's priority is 2: c = `ClampUnitPlate` for its box's centre with its own half width
       and half heights against hud + occupied (margin 2); move by (c.x × r, c.y × r); remember the side if
       |c.y| > 1.
    5. None and any other priority: of the shifts 0, −operativeLimit, +operativeLimit that are legal take the
       one with the smallest overlapping area with `occupied` (the first on a tie); if it is not 0 move by
       (0, shift × r) and remember the side.
  - Add the plate's box to `occupied`; if its priority is 2 or 3 also to `protected`.

**Step 3: smoothing** (`PlateSmoother.apply`, `plateLayout.ts:218-260`), per plate of step 2, with
dt = the frame's time clamped to 0…0.1 s and the state of the last frame (offset, anchor):
1. anchor = the box's centre − the offset.
2. No state yet, or the anchor jumped more than 140 px since the last frame: take the offset as it is.
3. Else (and dt > 0): tau = 0.08 s for a priority 0 plate; for the others 0.025 s while the offset grows in
   length against the last frame's (separating), 0.08 s while it shrinks. a = 1 − exp(−dt / tau).
   sx = last.x + (offset.x − last.x) × a; sy likewise; a component closer than 0.2 px to its target snaps to it.
4. A priority 0 plate is then clamped again so that its box stays structureMargin inside the viewport on all
   sides (centre = anchor + smoothed offset).
5. Move the plate to the smoothed offset and store it with the anchor. Plates that were not seen this frame
   lose their state and their remembered side.

**Step 4: use.** A bar is moved on the screen by its plate's offset; NameTags and StatusRows add the same
offset; a unit without a plate has no tag and no row. After step 3 every plate's box joins the frame's obstacle
list.

`AttachedPlate(x, y, half, above, below, h, limit, occupied, fixed, essential)` (`plateLayout.ts:25-39`), for a
secondary label that must stay near its anchor (ObjectiveLabels):
1. near = the boxes of `occupied` that overlap the label's column (r.left < x + half and r.right > x − half).
2. shifts = [0, above − y, h − below − y, and per near box r: r.top − below − y − 2, r.bottom + above − y + 2],
   kept when |shift| ≤ limit, sorted by |shift| ascending.
3. For blockers in [near] (for an essential label then also [the first `fixed` boxes of `occupied`]): the first
   shift whose box (x ± half, y + shift − above to y + shift + below) has top ≥ 0 and bottom ≤ h and is `ClearOf`
   blockers: add that box to `occupied` and return the shift.
4. None: no place (the label is not shown).

**Transitions.** The smoothing of step 3.

**Tests** (`Cyberlane.UI.PlateLayout`): the cases of the browser's `plateLayout` tests.

**Reference.** `C/game/plateLayout.ts`, `C/game/game.ts:2761-2805, 3353-3368, 3685-3692`,
`C/game/bars.ts:44-52, 191-198`.

**Missing in the view.** Nothing.

## Vignette.cpp
**Purpose.** The one piece of finishing over the picture: the frame's corners fall off towards the blue-hour
dark, so that the eye stays in the middle third. A still layer; nothing is blurred.

**View fields.** `Frame::screen` only.

**Anchor and size.** The whole viewport (inset 0).

**Structure** (`C/game/world.css:5-10`: `radial-gradient(ellipse 78% 74% at 50% 46%, rgba(5, 7, 16, 0) 58%,
rgba(5, 7, 16, 0.3) 100%)`). One colour, `#050710` (sRGB 5, 7, 16; style member `VignetteInk`), whose alpha
depends on the place. For a point (x, y) of a viewport W × H, origin top left:
`d = sqrt(((x − 0.5 W) / (0.78 W))² + ((y − 0.46 H) / (0.74 H))²)`;
alpha = 0 for d ≤ 0.58; alpha = 0.3 × (d − 0.58) / 0.42 for 0.58 < d < 1; alpha = 0.3 for d ≥ 1. At 1920 × 1080
the centre is (960, 496.8) and the radii are 1497.6 and 799.2; the top-left corner has d = 0.893 and alpha 0.224,
the bottom-left corner d = 0.971 and alpha 0.279, the middle of the lower edge d = 0.730 and alpha 0.107, the
middle of the left and right edges d = 0.643 and alpha 0.045, the middle of the upper edge d = 0.622 and alpha
0.030. Painted as a mesh of 48 × 27 cells over the viewport with the alpha at each vertex (free: a material with
the same formula).

**States.** Shown while `Frame::screen` is `Loading`, `Match` or `Result` (the browser's match root carries it
from the loading on; the loading screen covers it). No other state; no setting switches it.

**Transitions.** Instant.

**Strings.** None.

**Pointer and keyboard.** None; it takes no pointer events.

**Layer.** −10: over the picture, under the world marks and everything else of the interface (the browser adds
it after the canvas and before the marks' overlay, `C/game/game.ts:578-587`).

**Reference.** `C/game/world.css:5-10`, `C/game/game.ts:578-587`.

**Missing in the view.** Nothing.

## CaptureHint.cpp
**Purpose.** One line that says the mouse can be given to the match, while the match could hold it and does not.

**View fields.** `Frame::screen`; `Frame::settings` (the `Setting` with id `mouseCapture`: `on`); `Shop::open`;
`Self::aim` (`shown`, `slot`). From the context: `Open.bMenu`, `MouseHeld()`.

**Anchor and size.** left = `Edge`, top = `Edge` + 44 px (20 and 64 at 1920; the 44 px do not scale). Width by
its text; height 26.8 px (12 px text at line height 1.4, padding, border).

**Structure** (`C/ui/hud.css:172-178`). One box: padding 4 px 8 px (`--s-1`, `--s-2`); fill `--c-panel-glass`;
border 1 px `--c-line`; the text in `--font` at `--t-small` (12 px), weight 400, line height 1.4, colour
`--c-ink-2`, one line, never wrapped.

**States.** Shown when all of these hold, hidden otherwise (`C/game/input.ts:155-159, 216-222`,
`C/game/game.ts:818-819, 2371`):
- `Frame::screen` is `Match` (the browser: the match is live and has not ended);
- the setting `mouseCapture` is on;
- the game's window is the active one (`FSlateApplication::Get().IsActive()`);
- the shop is closed (`Shop::open` false) and the in-match menu is closed (`Open.bMenu` false);
- the match does not hold the mouse (`MouseHeld()` false);
- no Program is being aimed (not: `Self::aim.shown` with `Self::aim.slot` ≥ 0).

**Transitions.** Instant.

**Strings.** "Click the field to capture the mouse" (own).

**Pointer and keyboard.** None; it takes no pointer events. The click that gives the mouse to the match is
CyberlaneGame's.

**Layer.** 11: over the HUD's panels (CSS z-index 4 in the match root).

**Reference.** `C/game/input.ts:43-47, 155-159, 216-222`, `C/ui/hud.css:172-178`, `C/game/pointer.ts:36-64`.

**Missing in the view.** Nothing. Whether the match holds the mouse is the drawing side's own state (the hook
`MouseHeld` of `UI.md` section 3).

## Fixed and free
Per file: what the sheet binds, and what may look better than the browser did.
- `TeamStrip.cpp`: fixed: sides, order, sizes, the five pip states, the three portrait states, strings; free:
  the metal of the frame, the bevel, sharper icons.
- `OperativePanel.cpp`: fixed: layout, meter colours and the 80 ms fill, stat order, chip texts and colours;
  free: the gloss of the meter fill, the portrait's fade, the frame's metal.
- `ActionBar.cpp`: fixed: width rule, two groups of six, the head's order and strings; free: the frame's metal.
- `ProgramSlot.cpp`: fixed: every overlay's place, text and colour, the sweep's direction and darkness, the
  states and the 260 ms flash; free: the cell's material, a sheen on hover.
- `ProgramTip.cpp`: fixed: width, order of parts, text sizes and colours, the Uplink note; free: the card's
  surface.
- `ToolsPanel.cpp`: fixed: three buttons, order, the glow's meaning and colour, tooltips; free: the glow's
  softness.
- `HelpPanel.cpp`: fixed: place, width, the sixteen rows and their wording; free: the surface.
- `Minimap.cpp`: fixed: the layers' order, shapes, sizes and colours, pointer behaviour; free: smoother fog,
  crisper lines, drawing every frame.
- `ScriptChip.cpp`: fixed: state colours, the panel's order and strings; free: the surface.
- `KillFeed.cpp`: fixed: place, four rows, 7.5 s, order of a row's parts, colours; free: a row's entrance of at
  most 120 ms.
- `Banner.cpp`: fixed: place, 2.85 s hold, one at a time, colours; free: an entrance of at most 120 ms.
- `Toast.cpp`: fixed: place, look, durations; free: an entrance of at most 120 ms.
- `RelayChip.cpp`: fixed: place, it yields to the banner, wording; free: the surface.
- `Threats.cpp`: fixed: labels, colours, order, sides of edge cues, 1.6 s; free: the pills' shadow.
- `Subtitles.cpp`: fixed: two captions, the three scales, colours by kind, the place on the result screen;
  free: the shadow.
- `TransientLayout.cpp`: fixed: everything (stacks, bands, precedence, the surface rule, the boxes).
- `Scoreboard.cpp`: fixed: columns, order, the own row, widths, strings; free: the surface.
- `ResultScreen.cpp`: fixed: the timeline, the centred layout, title sizes, strings; free: the stage's shading,
  the head's glow, the display face's rendering.
- `DeathRecap.cpp`: fixed: place, the two lists, damage inks, the reopen button, strings; free: the surface.
- `Guides.cpp`: fixed: wording, places, the lane placement rule, the key caps; free: the marker's ellipse and
  arrow rendering, a soft pulse of the marker.
- `InMatchMenu.cpp`: fixed: place, width, order of rows, strings; free: the surface.
- `CutIn.cpp`: fixed: the layout, the keyframes and their times, the per-figure table, the badge; free: the
  plate's material, the sheen's softness, the dim's falloff.
- `WorldBars.cpp`: fixed: sizes per kind, colours, the two tones, the own bar, segments, last-hit mark, the lost
  band's timing; free: edge smoothing.
- `NameTags.cpp`: fixed: text, colours, the cut corner, its height over the bar, the cut-out under protected
  plates; free: crisper text.
- `StatusRows.cpp`: fixed: order, box sizes, the hostile colours, the ring, the spin and the blink; free:
  sharper glyphs.
- `CombatNumbers.cpp`: fixed: the layout algorithm and its numbers, sizes, colours, prefixes, rise and fade;
  free: the softness of the dark halo.
- `ObjectiveLabels.cpp`: fixed: texts, colours, heights, the pit label's descent; free: crisper text.
- `ScriptTexts.cpp`: fixed: font, opacity, the three screen anchors; free: nothing.
- `CreditFloats.cpp`: fixed: texts, heights, life, rise, pop and fade, the chip beside the Credits; free: the
  outline's softness.
- `PlateLayout.cpp`: fixed: everything (the algorithm and its numbers).
- `Vignette.cpp`: fixed: the colour, the centre, the two radii, where the fall-off starts and its strength;
  free: mesh or material.
- `CaptureHint.cpp`: fixed: place, look, text, when it shows; free: nothing.

## Not determinable
What the code read does not settle.
- **The cut-in's face.** Its tag and title name "Chakra Petch" and "Space Grotesk", which the browser neither
  ships nor loads; what was seen there was the system's fallback. `UI.md` ships Inter, Inter Black Italic and
  JetBrains Mono only.
- **System faces in general.** Threat pills, edge cues and subtitles name `--font-ui`, which no stylesheet
  defines, so they fell back to the system's sans; the minimap's timers use the system's sans as well. The sheet
  puts `--font` in their place.
- **The Program tip's surface.** The tip wears two classes that both set border and fill (`.ptip`: `--c-panel`
  with a border `--c-line-strong`; `.hud-frame`: the metal with the seam border). Which wins depends on the
  order in which the bundler emits `style.css` and `hud.css`; the sheet takes the HUD frame (the later import).
- **A queued Program** (`ProgramSlot::queued`) and a **borrowed** one (`borrowed`) have no look of their own in
  the browser's bar; the queued cast shows on the ground only.
- **A bad toast** (`Toast::bad`) has no look of its own in the browser; every toast has the accent left border.
- **`Bar::attackCharge`** (the weapon charge of Operatives) is not drawn by the browser's bars that were read.
- **Who times the lost band.** `Bar::recentLoss` may already drain by the rule given under WorldBars (0.22 s
  hold, then 0.9 of the bar per second); if it does, the widget must not run a second clock.
- **`CombatNumber::offset`** says the client placed the number "in bar heights". The browser places numbers in
  screen pixels against plates, units, structures and panels, which the client's logic does not know. The sheet
  gives the screen layout; which side owns it has to be decided before `CombatNumbers.cpp` is written.
- **`Hud::script.chip`** is one worded text, the browser's chip shows name and state apart with the state
  coloured; the sheet takes `ScriptPanel::name` and `state`.
- **`OperativePanel::relay`** and `relayRelation` have no place in the browser's own panel (the Relay's line is
  the RelayChip).
- **`Hud::cursor` = `Aim`** has no cursor shape of its own in the browser.
- **The open list of a select** and the **scrollbar's width** were the platform's.
- **The stage painting** of the result screen (`menu/stageArt.ts`) and the **graphics status lines**,
  **key list** and **sound panel** of the in-match menu were not read for this sheet; they belong to
  `ui/menus.md`.
- **The number of status glyphs.** `UI.md` says 50; `statusMarks.ts` holds 49 status glyphs and 3 buff glyphs.
- **Unknown scores.** How `ScoreRow` says "the viewer does not know this figure" for kills, deaths, assists and
  last hits.
- **Bar and status row heights differ** for ranged and siege Drones (bars 1.3 and 1.6 m, status rows 1.35 and
  1.65 m) in the browser; the sheet keeps both as they are.
