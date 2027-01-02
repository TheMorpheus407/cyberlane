# Sheet: menus, room, account, settings panels, loading screen

Sheet of `CyberlaneUI/Private/Menu/`. Conventions: `../README.md` and `../UI.md`. One `## <File>.cpp` section per
file. A file rests on its section, section 0 (shared values) and the view headers it names.

Reference: `C/` = `packages/client/src/`; `L/` = the same path, for the files of the loading screen; `Q/` = the
same path in the browser client's variant with the graphics menu (graphics tile), which is not in this tree: its
files are named for the record. `S/` = `packages/server/src/`. References are given as `file:line` so that a
number can be checked.

Conventions of this sheet:
- "at 1080p" = the value of a rule on the 1920 × 1080 reference (1 vw = 19.2 px, 1 vh = 10.8 px).
- A colour is named by its token of `ui/tokens.md` with the browser's value in brackets. A widget uses the token.
- Texts in quotation marks are exact, including case, punctuation, "…" (one character, U+2026), "·" (U+00B7),
  "→" (U+2192), "▶" (U+25B6) and "’" (U+2019) where written so. Upper case produced by a style ("shown upper
  case") is a transform of the widget, the string itself stays as written.
- At run time every game text comes from the view (UI.md section 1). Where the view has no field yet, the item is
  listed under "Missing in the view" of the section; the field is added to the view, the widget does not
  word the text itself. Fixed labels of controls (button captions, field names, headings) are listed so that a
  still can be judged and so that the logic side can be checked against them.

## 0. Shared values

### 0.1 Tokens used by the menus (`C/ui/tokens.css`)

| Token | Value | Use |
|---|---|---|
| `--c-void` | #05070d | page behind everything |
| `--c-bg` | #0a0e1a | field background, disabled figure tile |
| `--c-panel` | #10162a | panel fill, option list of a select |
| `--c-raised` | #182039 | button fill |
| `--c-hover` | #212c4d | button hover |
| `--c-panel-glass` | rgba(13, 18, 34, 0.9) | voice button fill |
| `--c-line` | #2a3557 | hairlines, borders |
| `--c-line-strong` | #4a5a8c | hover borders, checkbox border, slider track |
| `--c-ink` | #eef1fb | text |
| `--c-ink-2` | #aab4d2 | secondary text |
| `--c-ink-3` | #8390b5 | labels, placeholders, disabled text |
| `--c-accent` | #a8dcff | focus, selection, links, kickers |
| `--c-accent-ink` | #06101c | text on an accent fill |
| `--c-accent-wash` | rgba(168, 220, 255, 0.1) | own seat row |
| `--c-ok` | #7be0a2 | online mark, "Ready" |
| `--c-warn` | #ffb347 | connecting mark, warnings, "Reconnecting", "Joins late" |
| `--c-bad` | #ff6b6b | errors, danger buttons |
| `--c-bad-wash` | rgba(255, 107, 107, 0.1) | alert fill |
| `--c-bw` #4f9dff, `--c-tech` #7fd4ff, `--c-en` #b07cff, `--c-override` #c9a0ff | | automation level badges |
| `--c-team-a` | #ff4f9a | team A ("Magenta") |
| `--c-team-b` | #d8f53a | team B ("Lime") |
| `--alloy-edge` | #527591 | hero's lower edge, featured figure's border |
| `--alloy-glint` | #94bfd3 | border of Play and Start match |
| `--terminal-blue` | #73daf1 | chosen figure, kicker bar, own loading card |
| `--terminal-seam` | #294c68 | tile border |
| `--terminal-metal` | linear-gradient(155deg, #24394e -8%, #102338 15%, #071625 45%, #07121e 78%, #14273a) | page and rail fill |
| `--terminal-cell` | linear-gradient(135deg, #142e47, #0b2037 38%, #0b1a2d 86%, #132941) | tile and card fill |
| `--terminal-edge` | inset 0 1px 0 #6b91a7, inset 1px 0 0 #314d67, inset -1px -2px 0 #030c16 | inner edge of rail and room boxes |
| `--menu-paper` | #f4f6ff | wordmark |
| `--menu-hero-ink` | #060a14 | hero background, wordmark shadow |
| `--menu-hero-shade` | rgba(6, 10, 20, 0.9) | caption plate |
| `--hud-inset` | #080f19 | text on Play and Start match |
| `--hud-border` | #34465c | loading card border, minimap border |
| `--hud-track` | #0b1320 | loading bar track |
| `--hud-scrim` | rgba(5, 10, 18, 0.78) | loading label and status plate |
| `--hud-shadow` | 0 5px 18px rgba(4, 8, 14, 0.34) | minimap shadow |
| `--loading-glow` | rgba(115, 218, 241, 0.16) | loading background glow, countdown glow (`L/ui/tokens.css:148-151`) |

Type (`C/ui/tokens.css:42-52`): text family `--font` (Inter); numbers and labels `--font-mono` (JetBrains Mono);
display `--menu-display` (browser: Arial Black; the game: Inter Black Italic, UI.md section 2). Sizes: `--t-micro`
10 px, `--t-small` 12 px, `--t-body` 14 px, `--t-lead` 17 px, `--t-title` 22 px, `--t-display` 40 px. Tracking:
`--track-label` 0.14 em, `--track-display` 0.32 em. Body line height 1.4.

Space: `--s-1` 4, `--s-2` 8, `--s-3` 12, `--s-4` 16, `--s-5` 24, `--s-6` 32 px. Controls: `--h-control` 30 px,
`--h-control-sm` 24 px. Shape: `--cut` 10 px (one cut corner top right: polygon 0 0, 100%−10 0, 100% 10, 100% 100%,
0 100%, with a 1.3 px line of `--c-line` along the cut). Ease `--ease` cubic-bezier(0.2, 0.8, 0.2, 1); `--fast`
90 ms.

### 0.2 Shared controls as the menus use them (`C/ui/components.css`)

These are `Private/Common/` widgets; the numbers are repeated so that a still can be judged.

- **Button** (`SButton`): 12 px, weight 600, letter-spacing 0.02 em, height 30 px, padding 0 12 px, fill
  `--c-raised`, border 1 px `--c-line`, square corners, never wraps. Hover: fill `--c-hover`, border
  `--c-line-strong`. Pressed: fill `--c-panel`, moved down 1 px. Disabled: text `--c-ink-3`, no fill, border
  `--c-line`. Transitions of fill, border, text colour: 90 ms `--ease`. Focus ring: 2 px `--c-accent`, offset 1 px.
  - `primary`: accent fill with a 6 px cut at the top right (drawn by the fill), text `--c-accent-ink`, weight 800,
    letter-spacing 0.06 em, shown upper case, no border; hover fill #d2ecff; disabled fill `--c-raised`, text
    `--c-ink-3`.
  - `danger`: text `--c-bad`, border rgba(255, 107, 107, 0.5), no fill; hover fill `--c-bad-wash`, border `--c-bad`.
  - `ghost`: no fill, no border, text `--c-ink-2`; hover fill `--c-raised`, border `--c-line`, text `--c-ink`.
  - `small`: height 24 px, padding 0 8 px, 11 px.
- **Field and select** (`SField`, `SSelect`): 12 px, text `--c-ink`, fill `--c-bg`, border 1 px `--c-line`, height
  30 px, padding 0 8 px; hover border `--c-line-strong`; focus border `--c-accent`; placeholder `--c-ink-3`;
  disabled: text `--c-ink-2`, no fill. A select has a 5 px two-triangle arrow in `--c-ink-2` 8 px from the right,
  right padding 26 px; its list is `--c-panel` with `--c-ink` text. Border transition 90 ms.
- **Checkbox** (`SCheck`): 14 × 14 px, fill `--c-bg`, border 1 px `--c-line-strong`; on: fill and border
  `--c-accent` with a 2 px inner frame of `--c-bg`; disabled border `--c-line`.
- **Slider** (`SSlider`): 16 px high, hairline track `--c-line-strong`, the part left of the handle `--c-accent`,
  handle 8 × 16 px `--c-accent`, square; hover handle and fill #d2ecff; disabled `--c-ink-3` and `--c-line`; focus
  ring 1 px `--c-accent`, offset 2 px.
- **Label** (`ui-label`): 10 px, weight 700, letter-spacing 0.14 em, shown upper case, `--c-ink-3`.
- **Field with label** (`lobby-field`): the label above the control, gap 4 px.
- **Fold** (`SFold`): a summary line with a chevron at the right end (7 × 7 px, two 2 px strokes of `--c-ink-2`,
  pointing down when closed, up when open; `--c-ink` on hover). Opening and closing are instant.
- **Key cap** (`SKeyCap`): min-width 16 px, height 16 px, padding 0 3 px, fill `--c-void`, border 1 px
  `--c-line-strong`, text `--c-ink` 10 px weight 800.
- **Alert** (`ui-alert`): 12 px, weight 600, text `--c-bad`, fill `--c-bad-wash`, border 1 px rgba(255, 107, 107,
  0.45), padding 8 px 12 px.
- **Note** (`room-note`): 12 px, `--c-ink-2`, no margin.
- **Kicker** (`menu-kicker`): mono, 10 px, weight 600, line height 1.4, letter-spacing 0.14 em, shown upper case,
  `--c-accent`.
- **Level badge** (`script-level`, `C/scripts/scripts.css:6-10`): height 18 px, padding 0 6 px, 11 px, weight 700,
  letter-spacing 0.04 em, border 1 px. By level: human border `--c-ink-3`, text `--c-ink-2`; base border `--c-bw`,
  text `--c-tech`; noMovement border and text `--c-warn`; full border `--c-en`, text `--c-override`.
- Scrollbars are thin, thumb `--c-line-strong`, no track.

### 0.3 Pictures

| Picture | File | Used by |
|---|---|---|
| Main image of the home screen | `art/ui/gen/keyart.webp` | MenuShell (home) |
| Deck behind the room (and under the live figure) | `art/ui/gen/deck.webp`, 1920 × 1080 | MenuShell (room), FigureStage |
| Portrait of a figure (splash, 1536 × 2048) | `art/ui/gen/portraits/<id>.webp` | FigurePicker, RoomTeams, LoadingCard |
| Face crop table | `art/characters/splash/faces.json` | `SPortrait` |
| Stage painting of a figure | `art/ui/gen/stages/<id>.webp` | FigureStage |
| Main image of a map | `art/ui/gen/loading/district.webp`, `art/ui/gen/loading/backstreet.webp` | LoadingScreen |
| Bezel | `art/ui/gen/bezel.webp` | in-match menu frame (Hud) |

`<id>` is one of the ten figure ids, in this order everywhere a list of figures is drawn
(`packages/protocol/src/messages.ts:36`): lux, hush, magpie, halo, afk, oma, opal, volty, mvp, sudo.

Fallback of a portrait (`C/menu/art.ts:12-33`): if `portraits/<id>.webp` is missing or fails, the figure's bust cut
from its texture atlas is shown instead (browser: `portraits/<id>.png` of the page), drawn "contain", anchored
centre bottom, where the splash is drawn "cover".

### 0.4 The figures (`C/menu/operativeModel.ts:4-15`)

| id | Name shown | One line |
|---|---|---|
| lux | LUX | "She streams after her label dropped her." |
| hush | HUSH | "A former hospice worker who apologises before he hits." |
| magpie | MAGPIE | "A mechanic rebuilt from stolen parts." |
| halo | HALO | "A pop idol who scripts in secret." |
| afk | AFK | "His rig plays. He eats noodles." |
| oma | OMA | "She tears down the Gates she built." |
| sudo | SUDO | "An admin who knows every bug." |
| opal | OPAL | "Built from Lux’s scans to replace her." |
| volty | VOLTY | "The generator's own mascot. Exhausted." |
| mvp | MVP | "Theatre automaton, rebuilt in a garage." |

(The apostrophe of opal's line is U+2019, the one of volty's line is the plain U+0027, as in the source.)

### 0.5 Labels of modes, maps, bots and levels

- Modes (`C/menu/playModel.ts:3`): "4v4" → "4 vs 4"; "4v4-human" → "4 vs 4 (human window)"; "2v2" → "2 vs 2";
  "1v1" → "1 vs 1"; any other id is shown as the id.
- Maps (`C/menu/playModel.ts:4`): "district" → "District"; "backstreet" → "Backstreet"; any other id as the id.
- Free seats (`C/menu/room.ts:23-25`): "programs" → "Program bots"; "default" → "Augment bots".
- Automation levels, in this order (`C/scripts/levels.ts:15-30`, `packages/protocol/src/messages.ts:49`):

| id | Label | Sentence |
|---|---|---|
| human | "Human" | "No scripts: every command comes from a hand." |
| base | "Base scripts" | "Scripts may buy and set up Programs in the base, nothing else." |
| noMovement | "No movement" | "Scripts may do everything except move the Operative." |
| full | "Fully scripted" | "Scripts may do everything a hand can. The only level that is rated." |

- Enforcement note (`C/scripts/levels.ts:33-34`): "The official client keeps to the level. The server cannot tell a
  hand from a script, so against a modified client only "Fully scripted" can be enforced; the other levels are an
  agreement between the players in the room." (the inner quotation marks are plain U+0022).

### 0.6 The flow between screens (`C/main.ts`, `C/lobby.ts`)

`Frame::screen` decides which screen is up; the widgets below never switch screens themselves.

1. **Boot → Home.** The client connects as a guest named by the stored name, or "Player" when that is empty
   (`C/main.ts:136`). Menu music plays from the start (`C/main.ts:34`).
2. **Home → Room.** "Create room" (sends `CreateRoom`), "Join" (sends `JoinRoom`), or a queue match found by the
   server. When the room arrives the page scrolls to the top (`C/lobby.ts:146`).
3. **Home → Loading directly.** "Play" (sends `QuickPlay`): the client creates a room of mode "1v1" on that mode's
   first map (if no "1v1" mode with a map exists: the default mode, see Home) and starts it at once when the room
   arrives and the player is its host (`C/lobby.ts:155`, `C/menu/playModel.ts:13,19`). The room screen is not meant
   to be seen on this path. A mode chosen before with `ChooseMode`, which no menu sends (trials and tests do), is
   played instead, on the map of `ChooseMap` if that mode has it.
4. **Room → Loading.** The host's "Start match" (sends `RoomStart`); free seats are filled with bots by the server.
5. **Loading → Match.** The loading screen stays until the own client is ready and the server counts down or the
   clock already runs (LoadingScreen). The countdown is drawn over the match (StartCountdown).
6. **Match → Result → Home or Room.** Leaving the match view (`LeaveMatch`) brings the menu back with menu music; a
   queue room is left automatically at that point (`C/main.ts:73-85`), a hosted room is returned to.
7. While a match of the same seat and map is still running, a new start message reconnects into it
   (`C/main.ts:114-115`).
8. A dropped connection ends a search and a party; the menu is redrawn (`C/main.ts:127-132`).

No place in the native client: the room code in the address bar (`#ABCD`) with joining a room from it at start
(`C/lobby.ts:59, 133-137, 147, 166`), and the error text "This page is older than the server. Reload it." needs a
native wording (see "Not determinable").

### 0.7 Error texts of the status line (`C/lobby.ts:26-37`)

Shown by MenuShell as one alert under the top bar. By the server's error code:

| Code | Text |
|---|---|
| unknownRoom | "There is no room with this code." |
| roomFull | "This room is full." |
| serverFull | "The server is full." |
| seatTaken | "That seat is taken." |
| notHost | "Only the host can do that." |
| noHumans | "Take a seat before you start." |
| notInLobby | "The match is already running." |
| version | "This page is older than the server. Reload it." |
| queueRoom | "This match was made by the queue. Its seats are fixed." |
| scriptLevel | "This room’s automation level does not permit that script package." |

Any other code shows the server's detail text, or the code itself (`C/lobby.ts:175`). The line is cleared when a
room arrives or the client returns to the lobby (`C/lobby.ts:143, 163`). The eleven codes of queue and party
(section QueuePanel) are not shown here while signed in: they open the Account panel and appear in the queue card
(`C/lobby.ts:38, 171-174`).

---

## MenuShell.cpp

**Purpose.** The one screen of the menu: the hub at home, the room, and the drawer at the right over both. The hub
lies on the key image: the top bar with the player's name and the four settings, the wordmark with the notices under
it, three large cards (Quick match, With friends, Local network) and three small ones (Account, Scripts, Build
orders). Every entry opens its panel in the drawer; the page under the drawer never moves. No browser reference:
the browser's home (hero, play rail, shelf of tiles) is replaced by this hub; the parts it holds keep their
sections (LanRail, HomeTiles, Room and the panels).

**View fields.** `Frame::screen` (Home or Room), `Frame::connected`, `Home::connection`, `Home::error`,
`Room::error`, `Home::name`, `Home::code`, `Home::identity`, `Home::canPlay`, `Home::canQueue`,
`Home::searching`, `Home::modes`, `Home::notice`, `Home::canReconnect`, `Home::result`, `Lan::state`,
`Lan::available`; the small cards' notes `Home::accountNote`, `Home::ordersNote` and the Scripts entry's
(ScriptsPanel).

**Anchor and size.**
- Page: the whole viewport. At home: fill `--menu-hero-ink`, the key image `art/ui/gen/keyart.webp` "cover",
  anchored centre horizontally and at 30% from the top, under two shades: from the left (the hero's shade ink at
  0, its mid ink at 40%, transparent at 67%) and from the bottom (its bottom ink, transparent at 62%). In a room:
  the deck picture `art/ui/gen/deck.webp`, cover, anchored centre top, under linear-gradient(105deg, #071321d9,
  #071321e8 60%, #071321f5); the room scrolls as a page.
- Content box at home: full width and height, padding 0 2.3 vw 3 vh. In a room: max-width 1680 px, centred,
  padding 0 clamp(16 px, 3.4 vw, 64 px) 32 px.

**Structure of the hub, top to bottom.**
1. **Top bar**: height clamp(46 px, 6.5 vh, 70 px), a row:
   - Brand: a mark 22 × 20 px in `--c-accent` (two parallel slanted bars: polygon 25% 0, 47% 0, 22% 100%, 0 100%
     and 78% 0, 100% 0, 75% 100%, 53% 100%), gap 8 px, then "CYBERLANE" in the display face, tracking 0.045 em,
     14 px, `--c-ink`.
   - Location, 24 px after the brand: "Main menu" at home, "Match lobby" in a room; mono 10 px weight 600,
     tracking 0.14 em, shown upper case, `--c-ink-2`.
   - Pushed to the right, at home only: the label "Player name", the name field (180 px wide, placeholder
     "Player", at most 16 characters, disabled while the name is the account's), `Home::identity` as a Label
     shown upper case, then 16 px later the four settings as buttons in this order: "Sound", "Graphics",
     "Settings", "Keys" (gap 8 px).
   - Connection, 24 px after the tools: a 6 × 6 px square turned 45°, gap 8 px, then the text in the location's
     style: "Server online" (mark `--c-ok`), "Connecting…" (mark `--c-warn`), "Server offline" (mark `--c-warn`).
2. **Status alert** (only when there is an error text): the Alert of 0.2; texts of 0.7.
3. **Wordmark block**, 32 px under the bar, left aligned: the kicker "A MOBA without champions" (Kicker style,
   shown upper case); 12 px under it the wordmark "CYBERLANE" (display face, size clamp(40 px, 6 vw, 112 px), line
   height 0.92, tracking −0.075 em, shifted left by 0.055 em, `--menu-paper`, shadow 0 4 px 22 px
   `--menu-hero-ink`); 12 px under it the line "One district. One night. No excuses." (17% of the wordmark's
   size, at least 14 px, `--c-ink`).
4. **Notices** under the wordmark, at most 560 px wide: the reconnect notice (an Alert with `Home::notice`, weight
   600, `--c-bad`, and the button "Reconnect", only when `Home::canReconnect`), then 12 px lower the result note
   (`Home::result`, Note style).
5. Free space.
6. **Large cards**: a row of three equal cards, gap 12 px, height clamp(240 px, 34 vh, 520 px). A card: the
   terminal box, a picture "cover" anchored centre and 18% from the top, a shade from the bottom (`--c-void` at
   0.94 to transparent at 62%), and at the foot, 16 px in from the edges: the title (display face, 30 px,
   `--menu-paper`), 12 px under it a row of controls 52 px high.
   - **Quick match** (picture: the stage painting of volty): the button "Play" with the arrow "→" (go style,
     17 px, filling the row), then, only when `Home::canQueue`, 8 px after it the button "Matchmaking"
     ("Searching…" while `Home::searching`).
   - **With friends** (stage painting of lux): "Create room", 16 px after it the room code field (fills the
     row; hint "ABCD", at most 4 characters, shown upper case), 8 px after it "Join".
   - **Local network** (the loading key image of District): "Host a game", 8 px after it "Find games".
7. **Small cards**, 12 px under the large ones: a row of three equal entry cards, gap 12 px: "Account", "Scripts",
   "Build orders". A card: padding 12 px 16 px, the title (15 px, weight 750, `--c-ink`), 8 px after it the note
   (12 px, `--c-ink-2`) and, for Scripts, its level badge. The entry whose panel the drawer shows is drawn current:
   accent wash, dim accent border and a 3 px accent bar at its left edge.

**The drawer**: over the whole page, a backdrop of `--c-void` at 0.62, and at the right edge a box of 46% of the
viewport's width and its full height: the terminal box, padding 16 px 24 px, its title (display face, 22 px,
`--c-ink`) with the button "Close" at the right, 12 px under them the body, which scrolls. It comes in from the
right edge in 0.22 s (the style's easing); the backdrop fades in with it. One panel at a time: opening another
entry replaces the body. A click on the backdrop does nothing (the page below takes no pointer while the drawer is
open). The drawer's titles are the entries' titles; the Local network drawer's is "Local network".

**In a room** the page is the room (Room.cpp) under the bar ("Match lobby", no tools), with the status alert
under it; the seven entries are a row of buttons under the figure picker (the titles, gap 8 px), each opening its
panel in the same drawer.

**States.** Home or Room; connection online, connecting, offline; alert shown or not; drawer closed or showing one
entry's panel or the Local network panel; "Play" disabled unless `Home::canPlay` and not searching; "Create room"
disabled when `Home::modes` is empty or while searching; "Join" disabled while searching; "Host a game" disabled
unless the local network is off, available and not searching.

**Transitions.** The drawer's slide (0.22 s); button colours 90 ms. Going between home and room closes an open
drawer, and a room that arrives is seen from its top.

**Pointer and keyboard.** A click on a card's button, a small card or a settings button opens its panel; Close or
Escape closes it and gives the keyboard back to what had it before. Enter in the code field joins, unless a
search runs. Typing in a field never triggers a game key. Enter on the page plays a quick match at home and is
"Start match" in a room (the game's own keys, `MatchInput.cpp`).

**Sends.**
- "Play" → `QuickPlay`. "Matchmaking" sends nothing: it opens the Account panel at the queue's mode select.
- Name field, on every change → `SetName{name}`. Code field, on every change → `SetCode{code}`. "Create room" →
  `CreateRoom` (the room's mode and map are set in the room, RoomSetup). "Join" and Enter in the code field →
  `JoinRoom`.
- "Host a game" on the card → opens the Local network drawer and sends `LanHost`. "Find games" → opens it.
- "Reconnect" → `Reconnect`.

**Missing in the view.** None.

## LanRail.cpp
**Purpose.** The body of the Local network drawer: a game in the local network (`cl::view::Lan`, `Game.md` 7.1).
New with the engine's game; no browser reference. One column, every control under its label.

**Layout.** The button "Host a game" ("Starting…" while the server starts; disabled where the installation has no
match server). 16 px lower the label "Host's address" over a mono field filling the row (hint
`192.168.1.20:<port>`, at most 64 characters, Enter joins) with the button "Connect", and a ghost button "Cancel"
while a try to host or join runs. 16 px lower the label "Games in this network" over up to three buttons "Join
<host's name> · <mode> · <map> · <n>/<m> players" (disabled for a host of another version), or the note "None found
yet." Below, only when there is something to say: the status (second ink),
the notice of how the last game ended (warning colour, weight 600), the error (bad colour, weight 600), each
wrapped. The game listens for hosted games all the time; the list is seen when the drawer is open.

**Intents.** `LanHost`, `LanAddress{text}` on every change, `LanJoin{}` (the field) or `LanJoin{address}` (a listed
game), `LanLeave` ("Cancel").

**The room of such a game** (`Room.cpp`): the kicker reads "Local network · your address" (host) or "Local network
· host" (guest), the heading is the address at 0.56 of the code's size and without tracking, the host's box adds the
note how friends join and which port a firewall has to allow, and the host's "Leave room" reads "End game".

## HomeTiles.cpp

**Purpose.** The seven entries of the menu: their ids, titles, the small cards' notes and the panels they hold.
It owns nothing but the composition; MenuShell lays the entries out and opens their panels in the drawer.

**The entries.**

| Entry | Where at home | Title | Note (small card) | Panel |
|---|---|---|---|---|
| account | small card | "Account" | `Home::accountNote` | AccountPanel, then the figure for matchmaking (below) |
| scripts | small card | "Scripts" | see ScriptsPanel, with the level badge | ScriptsPanel |
| orders | small card | "Build orders" | `Home::ordersNote` | `Shop/OrderTile.cpp` |
| sound | top bar | "Sound" | none | SoundPanel |
| graphics | top bar | "Graphics" | none | GraphicsPanel |
| settings | top bar | "Settings" | none | SettingsPanel |
| keys | top bar | "Keys" | none | KeyPanel |

The Account panel holds, in order: "This server plays as guests only." (Note style) when the server takes no
accounts, else AccountPanel (which includes the queue card, QueuePanel), then, only when signed in and at home, a
figure picker (FigurePicker without the stage's description) titled "Operative for matchmaking", 16 px lower; its
tiles are disabled while a search runs (`C/lobby.ts:264-265, 277`).

**Sends.** Nothing itself.

**Missing in the view.** The figure cards of the matchmaking picker at home: `Room::figures` exists only for a
room; `Home` has no list of figure cards and no chosen figure.

## Room.cpp

**Purpose.** The room screen's layout: figure picker on the left, sidebar on the right (heading, actions,
RoomSetup, RoomTeams, notes), the row of the menu's entries under the picker (MenuShell). Reference: `C/menu/room.ts:72-90`,
`C/menu/roomModel.ts`, `C/ui/menu-room.css:4-8, 63-70, 86`.

**View fields.** `Room::code`, `Room::status`, `Room::canConfigure`, `Room::canStart`, `Room::seated`,
`Room::running`.

**Anchor and size.** A grid inside the content box (1552 px at 1080p): columns minmax(0, 1fr) and minmax(310 px,
26%) (1080p: 1132.5 px and 403.5 px), gap 16 px, items aligned to the top. Rows: auto, 1fr. Left column row 1: the
figure picker (FigurePicker with FigureStage). Left column row 2: the row of the menu's entries (no margin above). Right
column, spanning both rows: the sidebar. A queue room has no picker: the layout is one column of at most 780 px
(sidebar, then the row of entries).

**Sidebar** (`.room-sidebar`): a column with gap 6 px.
1. **Heading box**: padding 8 px 12 px, border 1 px `--c-line`, fill `--terminal-metal` with `--terminal-edge`. A
   grid 1fr auto, baseline aligned:
   - Kicker across both columns: "Room code" (a hosted room) or "Matchmaking" (a queue room).
   - The code: mono, weight 800, size clamp(29 px, 2.8 vw, 40 px) (1080p: 40 px), line height 1.08, letter-spacing
     0.09 em; selectable text. A hosted room shows its four-letter code; a queue room shows "Ranked match" or
     "Queue match".
   - Context at the right in Note style: "Host: " + the host's name; in a queue room the mode label + " · " + the
     map label.
2. **Actions** (`.lobby-actions`): a row that wraps, gap 4 px, centred vertically:
   - "Start match" (only when `Room::canConfigure`): primary, grows to fill the row, min-height 40 px, with the
     same override as Play (text `--hud-inset`, border 1 px `--alloy-glint`, fill linear-gradient(160deg, #ecfbff,
     `--c-accent` 55%, #64b6d1), cut corner; hover fill `--c-ink`). Shown upper case.
   - Status (only when `Room::status` is not empty), Note style. Values: "Joining match…" (match running, own seat
     taken), "Match in progress" (running, no seat), "Waiting for host" (not the host, not a queue room), else
     empty (`C/menu/roomModel.ts:36`).
   - Leave: ghost button "Leave room"; in a queue room whose match runs: "Leave match (counts as defeat)".
   - "Stand up": ghost button, only in a hosted room that is not running while `Room::seated`.
3. RoomSetup.
4. RoomTeams.
5. Watching note (only when somebody is in the room without a seat): "Without a seat: " + the names joined by
   ", " (Note style).
6. Result note (only when there is one): the room's last result, "Last match: draw" or "Last match: Team Magenta
   won" / "Last match: Team Lime won"; if the room has none, the last queue result line (QueueResult's text)
   (`C/menu/roomModel.ts:35`, `C/menu/room.ts:88`).

**States.** Hosted or queue room; host or guest; running or not; seated or not.

**Transitions.** None.

**Pointer and keyboard.** Tab order: picker tiles, featured figure's voice button, then the sidebar top to bottom,
then the row of entries.

**Sends.** "Start match" → `RoomStart`. Leave → `RoomLeave`. "Stand up" → `RoomSeatTake{id: -1}`.

**Missing in the view.**
- Whether the room is a queue room (decides kicker, leave caption, picker, "Stand up").
- The context line ("Host: …" or mode · map).
- The watching line and the last result line.
- `Room::canStart` exists while the browser shows "Start match" by `canConfigure` and lets the server refuse
  ("Take a seat before you start."); which of the two the button follows is the logic side's to state.

## RoomSetup.cpp

**Purpose.** The "Match setup" box of the sidebar: mode, map, free seats and automation level, editable for the
host, read-only for everybody else. Reference: `C/menu/room.ts:16-44`, `C/ui/menu-room.css:64-65, 81-87`.

**View fields.** `Room::canConfigure`, `Room::modes`, `Room::maps`, `Room::bots`, `Room::levels`.

**Anchor and size.** Full width of the sidebar; padding 8 px 12 px, border 1 px `--c-line`, fill
`--terminal-metal` with `--terminal-edge`.

**Structure.**
1. Heading "Match setup" (Kicker style).
2. Host: a row of three selects with labels above (grid minmax(0, 1fr) auto auto, gap 4 px, margin above 8 px;
   left padding of the selects 4 px): "Mode" (options `Room::modes`), "Map" (options `Room::maps`), "Free seats"
   (options "Program bots", "Augment bots").
   Everybody else: one Note line instead: mode label + " · " + map label + " · " + "Bots with Programs" or "Bots
   without Programs" (`C/menu/roomModel.ts:23`).
3. Level block (a column, gap 4 px, margin above 8 px):
   - Host: select "Automation level" with the four labels of 0.5.
   - Everybody else: Label "Automation level", then the level's badge (0.2), left aligned.
   - The level's sentence (0.5), Note style.
   - A fold "How levels are enforced" (10 px, `--c-ink-3`), closed at first; its body is one Note: one of "Set by
     the server for this mode.", "You set it as the host.", "Set by the host.", then a space and the enforcement
     note of 0.5 (`C/menu/roomModel.ts:33`).

**States.** Host (selects) or not (texts).

**Transitions.** None.

**Pointer and keyboard.** Standard selects; the fold toggles on click, Enter or Space.

**Sends.** Each select sends `RoomConfigure{mode, map, bots, level}` on change with the changed value and the
room's current values for the others. In the browser a mode change sends the current map and the client replaces
it by the new mode's first map if the mode does not have it (`C/lobby.ts:285-289`); the bots choice is also stored
as the player's default for rooms he creates.

**Missing in the view.**
- The summary line for non-hosts.
- The level's sentence and the enforcement text (who set it + the note).
- Whether the level was set by the server, by the viewer as host, or by another host.

## RoomTeams.cpp

**Purpose.** The two teams with their seats in the sidebar. Reference: `C/menu/room.ts:46-70`,
`C/menu/roomModel.ts:37-58`, `C/ui/menu-room.css:44-45, 71-80`.

**View fields.** `Room::teams` (`RoomTeam::name`, `team`, `seats`; `RoomSeat::id`, `own`, `empty`, `bot`, `name`,
`figure`, `tier`, `canSit`, `reconnecting`).

**Anchor and size.** A column of two team boxes, gap 8 px, full width of the sidebar. Team A first, then team B.

**A team box**: border 1 px `--c-line`, left border 2 px in the team's colour (`--c-team-a` or `--c-team-b`), fill
`--terminal-metal`.
- Title row: padding 5 px 8 px, 12 px, in the team's colour; the team's name at the left ("Magenta" for A, "Lime"
  for B), at the right the count as a Label: humans seated + "/" + seats of the team, for example "1/4".
- One row per seat (`.lobby-seat`): min-height 24 px, padding 0 8 px, top border 1 px `--c-line`, items centred,
  horizontal gap 4 px, wraps. The own seat's row has the fill `--c-accent-wash`.
  1. Portrait 22 × 22 px of `RoomSeat::figure` (the splash, cover, anchored centre and 15% from the top, on
     `--c-bg`).
  2. Name: 12 px, `--c-ink-2`, one line with an ellipsis, takes the free width; own seat: `--c-ink`, weight 700.
     A bot's seat reads "Bot · " + the bot's name + " (" + its lane + ")". Tooltip: the full name.
  3. Tier (only when not empty): a Label; an account without a tier reads "Account".
  4. "Reconnecting" (only when `RoomSeat::reconnecting`): 10 px, `--c-warn`.
  5. Button "Sit" (only when `RoomSeat::canSit`): small ghost button.
  6. Script claim (only when the seat's player announced a script package): a second line across the row, indented
     28 px, 10 px, `--c-ink-2`, wraps anywhere: the package's name + " · ", the level's badge, then " " + the first
     12 characters of the package's hash + " · Unverified". Tooltip: "Stated by the client, unverified. SHA-256: "
     + the full hash.

**States.** Own seat; bot seat; seat that can be taken (a seat without a human, in a hosted room that is not
running); reconnecting.

**Transitions.** None.

**Pointer and keyboard.** "Sit" by click, Enter or Space.

**Sends.** "Sit" → `RoomSeatTake{id}`.

**Missing in the view.**
- The team's count ("1/4").
- The script claim of a seat (package name, level, hash).

## FigurePicker.cpp

**Purpose.** The choice of the Operative: a heading, a description, the grid of the ten figures and the featured
figure beside it. Used in the room (left column) and, without description, in the Account panel at home
("Operative for matchmaking"). Reference: `C/menu/operative.ts`, `C/menu/operativeModel.ts`,
`C/ui/menu-room.css:10-49`.

**View fields.** `Room::figures` (`FigureCard::id`, `label`, `line`, `selected`, `others`), `Room::featured`,
`Room::seated`, `Room::running`.

**Anchor and size.** Fills its column (room at 1080p: 1132.5 px wide).

**Structure.**
1. **Heading** (`.menu-section-title`): display font, weight 800, size clamp(22 px, 3 vw, 42 px) (1080p: 42 px),
   line height 1.08, letter-spacing −0.05 em, margin below 8 px in the room (12 px elsewhere). Texts: "Choose your
   operative" when seated, "Take a seat to choose an operative" when not; at home "Operative for matchmaking".
2. **Description** (room only): 14 px, line height 1.5, `--c-ink`, margin below 12 px: "Your pick sets your look
   and voice. Everyone starts with the same stats. Buy Programs and stat upgrades in the match shop."
3. **Line-up** (`.figure-lineup`): a grid of two columns minmax(185 px, 0.94fr) and minmax(0, 1.85fr), gap 12 px
   (room at 1080p: 377.5 px and 743 px). Left: the featured figure (FigureStage). Right: the grid.
4. **Grid** (`.figure-grid`): 5 equal columns, rows of equal height, gap 8 px; ten figures in the order of 0.3, so
   two rows of five. The grid is as tall as the featured figure (1080p: 637.2 px, each tile 142.2 × 314.6 px).

**A figure tile** (a button filling its cell):
- Fill `--terminal-cell`, border 1 px `--c-line`, no padding, content clipped.
- Portrait filling the tile (splash, cover, anchored centre top) over radial-gradient(ellipse at 50% 33%,
  `--c-raised`, `--c-bg` 83%).
- Caption at the bottom: padding 18 px 0.5 vw 6 px over linear-gradient(transparent, #07111cec 77%); the name
  (`FigureCard::label`) in the display font, weight 800, size clamp(12 px, 0.94 vw, 18 px) (1080p: 18 px),
  letter-spacing 0.045 em.
- Seat marks at the top left (4 px from the edges, at most 60% of the width, wrapping, gap 3 px): one 7 × 7 px
  square per other seat of the room that plays this figure, border 1 px in that seat's team colour, filled with the
  team colour for a human and with `--c-void` for a bot.
- Voice button at the top right (4 px from the edges): 23 × 23 px, "▶" at 9 px, text `--c-accent`, fill
  `--c-panel-glass`. Tooltip: "Preview " + name + "’s voice".
- Tooltip of the tile: the figure's line, then the names of the others who chose it, joined by " · " (a bot is
  named "bot " + its name).

**States.**
- Chosen (`FigureCard::selected`): border `--terminal-blue` plus a 1 px outer ring of `--terminal-blue`; the name
  in `--c-accent`.
- Disabled: fill `--c-bg`; in the room while the match runs, at home while a search runs. The voice buttons stay
  enabled.
- Pressed: no 1 px shift (unlike other buttons).
- Hover and focus: the Button's (border `--c-line-strong`; focus ring 2 px `--c-accent`).

**Transitions.** Border and fill 90 ms.

**Pointer and keyboard.** Click, Enter or Space on a tile chooses the figure. The voice button is a separate
button after its tile in tab order.

**Sends.** A tile → `RoomFigure{id}`. In the browser a pick also stores the figure as the player's figure for
later rooms and plays the figure's voice preview (`C/lobby.ts:183-188`); the stored figure is sent again when a
room is entered (`C/lobby.ts:149-153`). The voice button plays the preview only.

The preview line (`C/menu/operativeModel.ts:33-36`, `C/menu/voice.ts`): the figure's line `<id>_match_start`, or
the first line whose id starts with `<id>_`; a running preview is stopped by the next one, by entering or leaving
a room and by hiding the menu; it plays at master volume × voice volume and is silent while muted.

**Missing in the view.**
- The other seats per figure: `FigureCard::others` is a count; the marks need team and human-or-bot per seat, the
  tooltip their names.
- The heading and the disabled state of the picker (derivable from `seated` and `running` only for the room).
- An intent for the voice preview of a figure (none in `intents.h`).

## FigureStage.cpp

**Purpose.** The featured figure shown large beside the grid: the stage painting, or the live figure when the
setting `stage3d` is on. Reference: `C/menu/operative.ts:40-47`, `C/menu/stageArt.ts`, `C/menu/stageLayout.ts`,
`C/menu/stage3d.ts` (what it shows), `C/ui/menu-room.css:50-61`.

**View fields.** `Room::featured`, `Room::figures` (the featured card's `label`, `line`, `selected`); the setting
`stage3d`.

**Anchor and size.** The left cell of the line-up; min-height clamp(330 px, 59 vh, 645 px) (1080p: 637.2 px);
width at 1080p 377.5 px. Border 1 px `--alloy-edge`, fill `--terminal-metal`, content clipped.

**Which figure.** The chosen figure; if none is chosen, the first of the list (lux) (`C/menu/operativeModel.ts:28`).

**Structure.**
1. **Scene**, filling the box:
   - Painting `art/ui/gen/stages/<id>.webp`, "cover", anchored 14% from the left and centred vertically. If the
     file is missing or fails: the figure's portrait (0.3) instead.
   - With `stage3d` on and a close model of the figure available: the live figure in place of the painting. What
     the browser showed: the deck picture behind (cover), the figure standing on the deck's round lit pad (at
     u 0.205, v 0.690 of the 1920 × 1080 picture) with a soft round shadow under it (colour (0.015, 0.04, 0.095),
     strongest alpha 0.58), in its stage pose or, without one, its idle clip, with small breathing motion; camera
     field of view 26°, the figure's height taking 0.59 of the box's height (scaled by clamp(0.95 + (height in m −
     1.7) × 0.12, 0.90, 1.04)), turned by −0.14 rad or the figure's own stage yaw (sudo −0.10, hush 0.08). In the
     room the stage takes no pointer input (turning by dragging exists only in the shop). In the port this is the
     real figure of CyberlaneFigures in the world behind the menu (UI.md section 4); the widget leaves the scene
     transparent then and draws only the copy.
2. **Copy** at the bottom, full width: padding 23 px 12 px 12 px over linear-gradient(0deg, #06111efa 3%,
   #06111ef2 52%, transparent):
   - Kicker: "Selected operative" when the card is chosen, "Operative preview" when not.
   - Name: display font, italic, weight 900, size clamp(24 px, 3 vw, 55 px) (1080p: 55 px), line height 0.95,
     letter-spacing −0.055 em, margin above 4 px.
   - The figure's line: 12 px, `--c-ink-2`, margin 8 px above and below.
   - Voice button: "▶  Preview voice" (two spaces after the triangle), text `--c-accent`, fill `--c-panel-glass`,
     normal button size. Tooltip: "Preview " + name + "’s voice".

**States.** Painting or live figure; chosen or preview.

**Transitions.** None; a change of the featured figure is instant.

**Pointer and keyboard.** Only the voice button takes input.

**Sends.** Nothing (the voice preview has no intent, see FigurePicker).

**Missing in the view.** The voice preview intent. Whether a close model exists for the figure is the Figures
module's, not the view's.

## AccountPanel.cpp

**Purpose.** The body of the Account panel: who is signed in, the tiers, the single-passkey warning, sign-in and
sign-out, and folded away the name, the passkeys, rating and history, and the account's data. Reference:
`C/account/panel.ts` (layout "lobby"), `C/account/account.css`, `C/account/api.ts:93-123`.

**View fields.** `Account::available`, `signedIn`, `signingIn`, `name`, `tiers`, `warning`, `message`,
`messageBad`, `passkeys` (`AccountPasskey::id`, `label`, `removable`), `recentMatches`.

**Anchor and size.** Fills the drawer's body (no max width inside the drawer; 44 rem on a page of its own). A column of
cards with gap 12 px. Text 12 px, line height 1.45, `--c-ink`; text in the panel can be selected.

**A card** (`.acc-card`): border 1 px `--c-line`, fill `--c-panel` with the cut corner and its line, padding 12 px.
A card's heading: a strip across the card's full width at its top (it cancels the padding), min-height 28 px,
padding 0 12 px, bottom border 1 px `--c-line`, 10 px weight 700, tracking 0.14 em, shown upper case, `--c-ink-2`,
with a 6 × 6 px square of `--c-accent` before the text (gap 8 px). A second heading inside a card has 12 px above
it and a top border too. Paragraphs have 4 px above and below. Bold text is 14 px. Rows of controls
(`.acc-row`): wrap, gap 8 px, centred, 8 px above and below; a text field in a row grows, min-width 160 px. Small
print (`.acc-small`): 11 px, `--c-ink-3`. Notice (`.acc-notice`): left border 2 px `--c-line-strong`, padding left
8 px, `--c-ink-2`. Warning `--c-warn`; error `--c-bad`; confirmation `--c-ok`. Lists (`.acc-list`): rows of
min-height 30 px, padding 2 px 0, gap 12 px, a 1 px `--c-line` line between rows. Links `--c-accent`.

### The browser's layout

**Message line** (when there is one), above all cards: `Account::message`, in `--c-bad` when
`Account::messageBad`, else `--c-ok`.

**Signed out** (one card):
1. Heading "Account".
2. "You can play without an account as a guest in rooms for free play. An account keeps a rating, your ownership
   records and a match history, and lets you use the queue."
3. Notice (the recovery notice): "Your account is its passkey and nothing else. This server knows no e-mail
   address, no password and no name of yours, so there is no reset and no support desk that could let you back in:
   if every passkey of the account is lost, the account is lost for good. Add a second passkey on another device or
   a security key, and keep it somewhere else."
4. Only where the browser could not use passkeys, an error: "This browser or this address cannot use passkeys (they
   need https, or localhost for development)." (not ported).
5. A row with two buttons, both with accent border and accent text while enabled: "Create account with a passkey"
   (absent when the server takes no new accounts) and "Sign in with a passkey".
6. Only when the server takes no new accounts: "This server does not take new accounts at the moment."
7. Small print: "Creating an account asks for nothing. The server stores the passkey's public key, a generated name
   you can change, and what you play. Passkeys of this server are bound to " + the server's passkey domain (or "its
   address") + " and do not work on another server."
8. Legal links (small print), when the server names them: "Privacy notice" and "Operator (Impressum)", joined by
   " · "; only https addresses and paths of the server become links.

**Signed in**, three parts in order:

*A. Header card.*
1. Heading "Account".
2. "Signed in as " + the name in bold + " (a generated name; change it below)" while the name is still the
   generated one.
3. Tiers line (`Account::tiers`): "No ranked matches yet. A tier appears here after your first ranked match.", or
   per ranked mode mode + ": " + tier + " (" + n + " match)" / "(" + n + " matches)", joined by " · ".
4. Warning, when the account has one passkey (`Account::warning`): "This account has one passkey and no other way
   back in. If that passkey is lost, the account is lost for good. Add a second passkey below."
5. A row with the button "Sign out".

*B. The queue card* (QueuePanel), when the client has matchmaking.

*C. A fold* "Name, passkeys, history and your data": summary min-height 32 px, 10 px weight 700, tracking 0.14 em,
shown upper case, `--c-ink-2` (`--c-ink` on hover), with "+" in `--c-accent` before it when closed and "-" when
open (14 px wide). Closed at first; its open state is kept across redraws. Open, it shows four cards with gap
12 px:

- **Name card.** Heading "Name". The name in bold + " (generated; you can pick your own)" while generated. A row:
  text field (placeholder "3 to 16 characters", at most 16 characters) and button "Change name". Small print:
  "Letters, digits and single spaces, dots, dashes or underscores. The name is shown to other players. It is not
  needed to sign in." Success message: "Name changed."; the field is emptied.
- **Passkeys card.** Heading "Passkeys". With one passkey a warning: "This account has one passkey. If it is lost,
  the account is lost." The recovery notice again. A list, one row per passkey: its label, or "Passkey " + its
  number in the list (from 1) when it has none, + " (signed in with this one)" for the current one; small print
  "added " + date, and ", last used " + date when it was used; a danger button "Remove" on every passkey but the
  current one (`AccountPasskey::removable`). A row: text field (placeholder "a note for yourself, e.g. phone", at
  most 24 characters) and button "Add a passkey on this device". Small print: "Adding a passkey, removing one and
  deleting the account each ask for one of the account's passkeys first, every time; being signed in is not enough.
  Adding therefore shows two dialogs: an existing passkey confirms, then the new one is created. To add a passkey
  on another device, sign in there with a passkey that is synced to it or use a security key, then add one here. To
  remove a lost passkey, sign in with another one." Success messages: "The passkey was removed. It no longer opens
  this account."; "The passkey was added."
- **Record card.** Heading "Rating": without ranked matches "No ranked matches yet. Only the fully scripted modes
  are ranked; the other modes are rated for matchmaking only and show no tier."; else a list, one row per ranked
  mode: mode + ": ", the tier in bold, small print n + " match(es), " + w + " won, " + l + " lost" and ", " + d +
  " drawn" when there were draws. Small print: "A tier is a rough statement, not a number" + (when the server says
  it) ": " + placement tier + " for the first " + n + " matches, then " + the tiers joined by ", " + ".". Heading
  "Ownership": "Characters: " + the names joined by ", " or "none"; when other things are owned: "Also: " + item +
  " (" + kind + ")" joined by ", ". Heading "Recent matches": "None yet." or a list of `Account::recentMatches`,
  each row date + " " + mode + " on " + map + ": " + result ("aborted" for an aborted match without a result) +
  " (left early)" when so + ", " + minutes + " min" + ", ranked" when so.
- **Data card.** Heading "Your data". "Everything this server stores about the account as one file, and the way to
  delete all of it." A row: "Download my data" (a link drawn as a button: height 30 px, padding 0 12 px, 12 px
  weight 600, fill `--c-raised`, border 1 px `--c-line`; hover `--c-hover`, `--c-line-strong`; it saves
  `cyberlane-account.json`), danger button "Delete account", button "Sign out". Deleting asks first, in a
  confirmation dialog: "Delete this account for good? Rating, ownership records and history go with it, and the
  passkeys stop working here. This cannot be undone." Success message: "The account was deleted." Legal links as
  above.

**While an action runs** every button of the panel is disabled and the message line is cleared
(`C/account/panel.ts:76-90`).

**Error texts** of the message line (`C/account/api.ts:93-123`): "The server cannot be reached."; "Too many
attempts. Try again in " + n + " minute(s)." or "Too many attempts. Try again in a while."; "This server does not
take new accounts at the moment."; "The passkey could not be registered. Nothing was created."; "This passkey does
not open an account on this server, or it is not a passkey of the account you are signed in to. Nothing was
changed."; "You are not signed in (any more)."; "This needs a confirmation with your passkey, and the confirmation
did not arrive or was too old. Nothing was changed."; "A name has 3 to 16 characters."; "This name is reserved.";
"A name may contain letters, digits and single spaces, dots, dashes or underscores inside it."; "Somebody already
carries this name."; "The last passkey cannot be removed: nothing else opens the account. Delete the account
instead if that is what you want."; "This is the passkey you are signed in with. Sign in with another one to remove
it."; "The account has the largest number of passkeys it can have."; "The server could not do this."; anything
else: "Something went wrong." A cancelled passkey dialog shows no message.

No accounts on the server: in the drawer the panel is empty and MenuShell shows "This server plays as guests only." (On
a page of its own the browser showed a card "Account" with "This server keeps no accounts. You play as a guest."
and, while loading, "Loading ..."; neither is part of the drawer.)

### In the game (UI.md section 4)

Sign-in happens in the system browser. The signed-out card keeps its heading, its two paragraphs (items 2 and 3),
item 6, the small print and the legal links; its two passkey buttons become **one button "Sign in in your
browser"** with the accent border and accent text of the browser's two. Item 4 is dropped.

- Click → `AccountSignIn`. The client opens the account service's sign-in page in the system browser and waits for
  its one-time code on a loopback address.
- **Waiting state** (`Account::signingIn`): the button is disabled, and so is every other button of the panel, as
  while an action runs. What the panel shows while waiting comes from `Account::message` (not an error); the widget
  adds no text of its own.
- The wait ends when `Account::signingIn` falls: signed in (the header card appears), or an error in
  `Account::message` with `messageBad`.

Everything else of the layout stays: header card, queue card, the fold with its four cards, all texts above.
"Download my data" saves the file through the platform's save dialog. The confirmation before deleting is a dialog
of the game with the same text and the buttons of the platform's confirm (the browser's own dialog: its button
captions are not in the code).

**States.** No accounts; signed out; waiting for the browser; signed in with the fold closed or open; busy;
message shown (good or bad).

**Transitions.** None.

**Pointer and keyboard.** Standard; the fold toggles by click, Enter or Space; text fields keep their text across
redraws (`C/account/panel.ts:61-62`).

**Sends.** "Sign in in your browser" → `AccountSignIn`. Both "Sign out" buttons → `AccountSignOut`. "Change name"
→ `AccountRename{name}` with the field's text.

**Missing in the view.**
- Intents for "Add a passkey on this device" (with its note), "Remove" (a passkey by id), "Delete account" and
  "Download my data".
- Whether the name is still the generated one (the two bracketed additions).
- Whether the server takes new accounts, the server's passkey domain, the legal links.
- Per passkey: whether it is the current one, the added and last-used dates (unless `AccountPasskey::label`
  carries the whole row's text; the header does not say).
- The rating rows of the record card (per mode: tier, matches, won, lost, drawn) and the placement sentence;
  `Account::tiers` is one line.
- Ownership (characters, other items).
- The second wording of the single-passkey warning (the passkeys card's shorter one); `Account::warning` is one
  text.
- A busy flag for actions other than sign-in.

## QueuePanel.cpp

**Purpose.** The queue card inside the account panel: party, mode, search, the search's status, the last result.
Reference: `C/account/panel.ts:259-306`, `C/account/matchmaking.ts`, `C/account/account.css:82-87, 124-126`.

**View fields.** `Home::searching`, `Home::queueLine`, `Home::result`, `Room::partyCode`, `Room::partyMembers`,
`Room::partyLeader`, `Account::signedIn`.

**Anchor and size.** A card of the account panel (AccountPanel, "A card"), second in the signed-in column.

**Structure.**
1. Heading "Queue".
2. Warning, only when the connection is not the account's: "This connection is not signed in. Reconnect after
   signing in."
3. Party:
   - In a party: "Party " + the party's code in bold + ": " + the members joined by ", ", the leader marked
     " (leader)"; below it a row with the button "Leave party".
   - Not in a party: a row with button "Create a party", a text field (placeholder "party code", at most 6
     characters), button "Join". Both buttons are disabled while searching.
4. A row: the mode select and the search button.
   - Mode select: one option per queue of the server, labelled mode id + " (" + team size + " per team, ranked)" or
     "…, not ranked)", for example "4v4 (4 per team, ranked)". The first queue is chosen at first. Disabled while
     searching. This is the control the home screen's "Matchmaking" button focuses.
   - Not searching: button "Find a match" for the leader or a player without a party, with accent border and accent
     text while enabled; for a party member who is not the leader the caption is "The leader starts the search" and
     the button is disabled. Also disabled when the connection is not signed in or the server has no queue.
   - Searching: button "Stop searching".
5. Status, only while searching: "Searching " + mode + ": " + seconds waited + " s, " + players waiting + " waiting.
   " + either "Free seats go to bots after " + n + " s." or "This server fills no seats with bots."
6. Result, only when there is one: bold "Last match: " + the result line (QueueResult's text).
7. Error, only when there is one, in `--c-bad`: one of
   - "Sign in to use the queue."
   - "The sign-in for this connection has expired. Reconnect."
   - "Leave the room first."
   - "You are already searching."
   - "You are not searching."
   - "This server has no queue for that mode."
   - "No party has this code."
   - "The party is full."
   - "Only the party's leader starts the search."
   - "The party is larger than a team of this mode."
   - "Somebody in the party is not connected, not signed in, or still in a room."
8. Small print: "A party stays on one team. The search starts with players of similar strength and widens while you
   wait. Leaving a queue match before it ends counts as a defeat."

Below the account panel, still inside the Account panel, HomeTiles places the matchmaking figure picker.

**States.** Party or none; leader or member; searching or not; connection signed in or not.

**Transitions.** None.

**Pointer and keyboard.** Standard. The party code is sent trimmed and in upper case
(`C/account/matchmaking.ts:97`).

**Sends.** "Create a party" → `PartyCreate`. "Join" → `PartyJoin{code}`. "Leave party" → `PartyLeave`. "Find a
match" → `QueueSearch{search: true, mode}` with the select's mode. "Stop searching" → `QueueSearch{search: false}`.
Starting a search clears the last result and the error; creating or joining a party clears the error.

**Missing in the view.**
- The server's queues as choices for the mode select (id, label, which is chosen).
- The queue or party error text (`Home::error` is the status alert's; whether it also carries these is not said).
- Whether the connection counts as the account's.
- The party fields are in `Room`, while the card is shown at home; a place for them outside a room is needed.
- `Home::queueLine`'s example in the header ("Searching 0:12, 3 waiting") differs from the browser's wording above;
  the logic side words it.

## SettingsPanel.cpp

**Purpose.** The Settings panel holds mouse and camera controls and the game credits. The same panel is the first block of the in-match
menu. Reference: `Q/menu/settingsPanel.ts` (in `C/menu/settingsPanel.ts` the panel also held the quality
select and the status lines, which are now GraphicsPanel's), `C/ui/menu.css:137-140`,
`C/game/hud/settingsMenu.ts`.

**View fields.** `Settings::settings`, the entries with ids `mouseCapture`, `edgePan`, `quickCast`, `panSpeed`, and outside a match
`language`.

**Anchor and size.** A column with gap 8 px inside the drawer's body.

**Structure.**
1. Checkbox row (checkbox, gap 8 px, text): "Capture mouse during matches" (`mouseCapture`, default on).
2. Checkbox row: "Move camera at screen edge" (`edgePan`, default on).
3. Checkbox row: "Quick cast (cast on key release)" (`quickCast`).
4. Slider row: "Camera pan speed", a slider from 12 to 72 in steps of 1 (default 36), width min(220 px, 40 vw)
   (1080p: 220 px), then the value as a whole number in tabular figures.

**Outside a match**, open Settings in the top bar, even as a guest. The first row is "Language" with a select 260 px
wide: "System", "English", then every language the game has by its own name (a language that is not finished says so
in the tooltip). A choice holds at once: the screens are built anew and the drawer stands open again on this
panel. In a match the row is missing. A Credits heading follows the slider.
Three paragraphs wrap to the drawer width. They name Higgsfield as the source of the assets and give the
Unreal Engine trademark and copyright notices. They use text only and require no logo file.

**In a match** (`Hud/InMatchMenu.cpp` hosts the panels; listed here because the panels are shared): after the four
rows above follow five checkbox rows, in this order: "Last-hit mark on enemy Drones" (`lastHitMarker`), "Damage
numbers" (`damageNumbers`), "Camera impulse on heavy hits" (`screenShake`), "Ultimate cut-in announcement"
(`ultimateCutIn`), "Reduce combat motion" (`reducedMotion`); then a fold "Graphics" (GraphicsPanel), a fold "Keys"
(KeyPanel), the title "Sound" with SoundPanel (no padding), a button "Fullscreen (F11)" or "Exit fullscreen", and
a danger button "Leave match". Titles of the in-match menu: mono 12 px weight 650, `--c-accent`, a 1 px
`--hud-border` line under them with 4 px padding. The in-match menu's heading is "Settings" with a close button
(tooltip "Close settings"). These five toggles have no place in the main menu's panel in the browser.

**States.** Each control on or off; the slider's value.

**Transitions.** None.

**Pointer and keyboard.** Checkbox: click or Space. Slider: drag; arrow keys change by 1.

**Sends.** Each control → `SettingSet{id, on}` or `SettingSet{id, value}`. Every change applies and is stored at
once; the slider sends on every movement, not only on release.

**Missing in the view.** None, provided the four entries are in `Settings::settings` with their labels.

## SoundPanel.cpp

**Purpose.** The body of the Sound panel and the "Sound" block of the in-match menu: mute, mix preset, five
volumes, announcer voice with preview, more lines, accessibility. Reference: `C/audio/panel.ts`,
`C/audio/settingsModel.ts:24-60`, `C/audio/sound.css:121-182`, `C/style.css:6-10`.

**View fields.** `Settings::settings`, the entries with ids `muted`, `mixPreset`, `masterVolume`, `sfxVolume`,
`announcerVolume`, `voiceVolume`, `musicVolume`, `announcer`, `moreLines`, `monoAudio`, `subtitles`,
`subtitleScale`, `visualCues`.

**Anchor and size.** A column with gap 8 px, padding 12 px (0 in the in-match menu). Rows are 13 px.

**Structure, top to bottom.**
1. Checkbox row "Mute all sound" (`muted`, default off).
2. Select row "Mix preset" (`mixPreset`): grid 82 px, 1fr, auto with gap 8 px; name in `--c-ink-2`. Options with
   their tooltips:

   | Value | Label | Tooltip |
   |---|---|---|
   | standard (default) | "Standard" | "Balanced competitive mix (-24 LUFS target)" |
   | focused | "Focused" | "Higher combat & alert clarity, quieter music and bed" |
   | broadcast | "Broadcast" | "Fuller MERIDIAN music and prominent announcer" |
   | night | "Night / Quiet" | "Reduced peaks and softer overall dynamics" |

3. Five slider rows (grid 82 px, 1fr, auto; gap 8 px): name in `--c-ink-2`, slider 0 to 100 in steps of 1, value
   as number + "%" right aligned in `--c-ink-2`, tabular figures, 40 px wide.

   | id | Name | Default |
   |---|---|---|
   | masterVolume | "Master" | 85% |
   | sfxVolume | "Effects" | 85% |
   | announcerVolume | "Announcer" | 95% |
   | voiceVolume | "Voices" | 85% |
   | musicVolume | "Music" | 65% |

   The setting's value is the slider's value / 100.
4. A section (4 px above, top border 1 px rgba(140, 170, 220, 0.16), 6 px padding above, rows with gap 6 px):
   - Select row "Announcer" (`announcer`) with a ghost button "Preview" at the right (padding 4 px 9 px, 12 px).
     Options in this order:

     | Value | Label |
     |---|---|
     | robot_system (default) | "Robot · System" |
     | stadium | "Stadium · Harrison" |
     | anchor | "Anchor · Nolan" |
     | system | "System · Vera" |
     | robot_arena | "Robot · Arena" |
     | robot_mascot | "Robot · Mascot (Arcade)" |

   - Checkbox row "More lines (figures speak on every occasion, not only after a take-down)" (`moreLines`, default
     off).
5. A section of the same form, headed "Accessibility" (11 px, tracking 0.08 em, shown upper case, opacity 0.72):
   - Checkbox row "Mono audio downmix" (`monoAudio`, default off).
   - Checkbox row "Subtitles (announcer & voices)" (`subtitles`, default on).
   - Select row "Text size" (`subtitleScale`): "100%" (1, default), "150%" (1.5), "200%" (2).
   - Checkbox row "Visual threat & direction cues" (`visualCues`, default on).

Selects inside this panel in the browser: fill rgba(14, 19, 32, 0.9), border 1 px rgba(140, 170, 220, 0.3), radius
5 px, padding 4 px 6 px, 12.5 px. These three values have no token; the port uses the shared Select (0.2), see
"Fixed and free".

**States.** As the settings stand.

**Transitions.** None.

**Pointer and keyboard.** Standard controls. A row's text is part of its control's click target.

**Sends.** Every control → `SettingSet` with the entry's id (`on`, `value` 0..1, or `choice`). Each change applies
to the sound at once and is stored; sliders send on every movement. "Preview" plays the announcer voice now chosen
(what it plays is in `audio/sheet.md`).

**Missing in the view.**
- The tooltip of a choice: `Choice` has id and label only (mix preset notes).
- An intent for the announcer preview.

## GraphicsPanel.cpp

**Purpose.** The body of the Graphics panel and the "Graphics" fold of the in-match menu. Its model is the Settings
module's, not the view's; the complete content (every option, choice, cost line, the lines below the options, the
notice) is in `settings/sheet.md`. This section fixes only its place and form in the menu. Reference:
`Q/menu/graphicsMenu.ts`, `Q/menu/graphicsPanel.ts`, `Q/ui/graphics.css`.

**View fields.** None; `CyberlaneSettings`' public interface.

**Anchor and size.** A column with gap 8 px, max-width 640 px, 12 px, `--c-ink`.

**Structure, top to bottom.**
1. Row "Preset" with a select; the title in `--c-accent`, weight 650.
2. The line saying who chose (`--c-ink-2`).
3. Twelve option rows and the "Match start" row, gap 8 px. A row is a grid of two columns minmax(0, 13 em) and
   minmax(0, 1fr), gap 4 px 12 px: title (`--c-ink`) and select in the first line, the cost line (`--c-ink-2`)
   under the select in the second column. In the in-match menu a row is one column (title, select, cost stacked
   with gap 2 px) and rows have gap 12 px.
4. The download line (`--c-ink-2`).
5. The pending line (`--c-accent`).
6. Button "Reload now" (main menu only, only while a change waits for a restart), left aligned.
7. The kept-downloads line and its two buttons in a wrapping row with gap 8 px (see `settings/sheet.md` for their
   fate in a native client).
8. The adapter lines: a grid of two columns auto and minmax(0, 1fr), gap 4 px 12 px, max-width 560 px: names in
   `--c-ink-2`, values in `--c-ink`, tabular figures; a value saying "software" is `--c-warn`, weight 700.

**States, strings, when a change applies.** `settings/sheet.md`.

**Transitions.** None. The frame-time line refreshes every 500 ms in a match.

**Sends.** Nothing through the view; it calls the Settings module.

**Missing in the view.** Nothing (not the view's).

## KeyPanel.cpp

**Purpose.** The body of the Keys panel and the "Keys" fold of the in-match menu: the list of actions with their
keys, rebinding, the attack-move click option, reset. Reference: `C/menu/keyPanel.ts`, `C/menu/keyPanelModel.ts`,
`C/keybindings.ts`, `C/ui/keys.css`.

**View fields.** `Settings::settings`: the entries of kind `Key` (`id`, `label`, `key`, `shift`) and the toggle
`attackMoveClick`.

**Anchor and size.** A column with gap 12 px. The list is a grid of two columns minmax(0, 1fr) and auto, gap
4 px 12 px, max-width 460 px, rows centred.

**Structure.**
1. **The list**, one row per action: the title at the left (12 px, `--c-ink-2`), the key button at the right end.
   Rows in this order with their default keys:

   | # | Action | Title | Default key (label) |
   |---|---|---|---|
   | 1 | attackMove | "Attack-move (then click)" | A |
   | 2 | stop | "Stop" | S |
   | 3 | program1 | "Program slot 1" | Q |
   | 4 | program2 | "Program slot 2" | W |
   | 5 | program3 | "Program slot 3" | E |
   | 6 | program4 | "Program slot 4" | R |
   | 7 | program5 | "Program slot 5" | D |
   | 8 | program6 | "Program slot 6" | F |
   | 9 | program7 | "Program slot 7" | 1 |
   | 10 | program8 | "Program slot 8" | 2 |
   | 11 | program9 | "Program slot 9" | 3 |
   | 12 | program10 | "Program slot 10" | 4 |
   | 13 | program11 | "Program slot 11" | 5 |
   | 14 | program12 | "Program slot 12" | 6 |
   | 15 | shop | "Shop" | P |
   | 16 | uplink | "Uplink to base" | B |
   | 17 | scoreboard | "Scoreboard (hold)" | Tab |
   | 18 | cameraCenter | "Camera on your Operative (hold)" | Space |
   | 19 | cameraLock | "Camera lock" | Y |
   | 20 | panUp | "Camera up" | Up |
   | 21 | panDown | "Camera down" | Down |
   | 22 | panLeft | "Camera left" | Left |
   | 23 | panRight | "Camera right" | Right |
   | 24 | pauseScripts | "Pause or resume your script" | X |
   | 25 | menu | "Cancel / settings" | Esc |

   Program slots 13 to 24 (the second layer) have no rows: they are always the key of slots 1 to 12 with Shift.
   Where another list names such a slot it is called "Program slot N with Shift" (N = slot − 12).
2. **Script keys** (only when a script package with key actions is chosen, or locked in a match): a group line
   across both columns, 12 px, `--c-ink`, 8 px above: "Script " + the package's name; then one row per action of
   the script. If its key is also a game action's key, the title gets " (in its matches before " + that action's
   title + ")".
3. Checkbox row "Shift + right click attack-moves" (`attackMoveClick`, default on).
4. Button "Reset keys", left aligned.
5. Note (max-width 460 px): "Shift + a Program key is the second Program layer. A script's keys reach only your own
   script while it runs; they do nothing without it. Captions inside a running match follow at the next match."

**The key button** (a key cap as a button): min-width 64 px, height 24 px, padding 0 8 px; fill `--c-void`, border
1 px `--c-line-strong`, text `--c-ink` 10 px weight 800. Hover and focus: border `--c-accent`.

**Key labels** (the drawing side's, `C/keybindings.ts:159-185`): the letter the key carries on the player's
keyboard layout in upper case where the platform knows it; otherwise from the key's position code: "KeyQ" → "Q",
"Digit1" → "1", "ArrowUp" → "Up", "Escape" → "Esc", any other code as it is ("Tab", "Space", "F5"). With Shift:
"Shift+" before it.

**States.**
- Waiting (after a click on a key button): the button reads "Press a key", border and text `--c-accent`. Only one
  button waits at a time; clicking another moves the wait there.
- Normal: the button shows the key's label.

**Rebinding rules** (`C/menu/keyPanelModel.ts:46-49`, `C/keybindings.ts:78-100`).
- While waiting, the next key press is taken before the game sees it (inside a match it orders nothing).
- Escape ends the wait and leaves the key as it was. Escape itself can therefore not be bound to anything.
- Refused, the wait goes on: a press with Ctrl, Alt or the system key held; a modifier alone (Shift, Control, Alt,
  Meta, OS, left or right); CapsLock; F11; a key without a position code.
- Shift + a key binds "Shift+key" for every action except the Program slots: a Program slot takes the plain key,
  because Shift is its second layer.
- The action that held the new key gets the key this action had before (the two swap), so no action is ever
  without a key. Binding a first-layer Program slot also gives its second-layer twin the same key with Shift, by
  the same swapping rule.
- A change is stored at once. "Reset keys" ends a wait, restores every default and resets the script's keys.

**Transitions.** None.

**Pointer and keyboard.** Click, Enter or Space on a key button starts the wait.

**Sends.** A taken key → `KeyBind{action, key}`. "Reset keys" → `KeysReset`. The checkbox →
`SettingSet{id: "attackMoveClick", on}`.

**Missing in the view.**
- The script package's key actions (group title, rows, the "before" remark) and an intent to rebind one.

The key and its Shift state are `Setting::key` and `Setting::shift`, and go out as `KeyBind{action, key, shift}`;
labels and the code of a pressed key come from `CyberlaneKeyMap` (`ui/tokens.md`, section KeyMap). `Setting` has
no conflict field: the client swaps (`settings/sheet.md`, section 8.3) and the list shows the result.

## ScriptsPanel.cpp

**Purpose.** The Scripts entry: its small card at home and its panel in the drawer (the script library: the
room's level, what a running match locked, the chosen package, the list, the actions, the editor, the fold on
levels). Everything shown is the view's (`Frame::scripts`, `cl::view::ScriptsTile`). Reference:
`C/scripts/lobbyPanel.ts:80-105`, `C/ui/menu.css:110-134`, `C/ui/menu-room.css:9`.

**Small card.** The entry card of MenuShell: title "Scripts", then the note, then, when a package is chosen, that
package's level badge (0.2; "no level" when the package names none). It is the second of the three small cards.
In a room the entry is a plain button "Scripts" without note and badge.

The note is one of:
- empty: the script host is not loaded.
- "loading...": the script host is being loaded (three plain dots).
- the chosen package's name;
- "locked: " + the chosen package's name, while a match has locked it;
- "Manual control": the host is loaded and no package is chosen.

**Panel.** The library's layout has no sheet of its own yet; `ScriptsPanel.cpp` follows `C/scripts/lobbyPanel.ts`
and `scripts.css`.

**Sends.** The library's intents (the view's `Script*` intents); the small card itself sends nothing.

## LoadingScreen.cpp

**Purpose.** The screen between the start of a match and its clock: the map, both teams with every player's
progress, the status line. It covers the match, which is built and drawn behind it. It also reports the drawing
side's own progress to the client. Layer 120. Reference: `L/game/loading/loadingView.ts`,
`L/game/loading/loadingModel.ts`, `L/game/loading/matchLoader.ts`, `L/ui/loading.css:1-77, 138-147`,
`S/loading.ts`.

**View fields.** `Frame::screen` (Loading), `Loading::phase`, `map`, `mode`, `seats`, `status`, `joiningLate`,
`countdownEndsAt`; `Frame::map` (`MapInfo::id` for the key image), `Frame::world` (for the map picture),
`Frame::players`.

**Anchor and size.** The whole viewport. A grid of three rows auto, 1fr, auto with gap 24 px; padding clamp(24 px,
4 vh, 56 px) top and bottom and clamp(24 px, 4 vw, 72 px) left and right (1080p: 43.2 px and 72 px). Text
`--c-ink`, text family.

**Background, back to front.**
1. radial-gradient(ellipse at 50% 0%, `--loading-glow`, transparent 60%) over linear-gradient(180deg, `--c-bg`,
   `--c-void`).
2. The map's key image `art/ui/gen/loading/<map id>.webp` (district, backstreet), filling the viewport, "cover". It
   is invisible until it is decoded and then fades in over 400 ms (`--ease`), so that half a picture is never
   seen. A map without key image shows only the gradient.
3. A darkening over the image: a vertical gradient of `--c-void` at 62% opacity at the top, 22% at 32% of the height,
   40% at 68%, 88% at the bottom.

**Structure.**
1. **Head** (row 1): a row, items centred, pushed to both ends, gap 24 px.
   - Left, a column with gap 4 px, with a text shadow 0 1 px 2 px `--c-void` and 0 0 16 px `--c-void`:
     - Kicker "Match found": 12 px, weight 700, tracking 0.14 em, shown upper case, `--terminal-blue`.
     - The map's name (`Loading::map`: "District", "Backstreet"): display font, weight 900, 40 px, line height 1,
       letter-spacing 0.32 em, shown upper case.
     - The mode (`Loading::mode`, labels of 0.5): 17 px, `--c-ink-2`.
   - Right: **the map picture**: height clamp(84 px, 13 vh, 150 px) (1080p: 140.4 px), width by the map's
     proportions, border 1 px `--hud-border`, shadow `--hud-shadow`. It shows the minimap's ground, lanes, cover and
     bases with every structure standing in its team's colour, all of it in sight (no fog), no units, no pings. The
     browser painted it once on a canvas 280 px wide and (280 × map height / map width) px high
     (`L/game/loading/mapPreview.ts`); the port draws it with the minimap's layers (`Hud/Minimap.cpp`'s drawing of
     ground and structures).
2. **Board** (row 2, centred both ways): the own team first, then "VS", then the enemy team.
   - With at most 2 seats per team: the teams stand side by side in a row with gap 32 px.
   - With more: the teams stand one above the other with gap 16 px (four a side: two rows of four cards).
   - "VS": display font, weight 900, 22 px, letter-spacing 0.32 em, `--c-ink-3`, with the titles' text shadow.
   - **A team**: a column with gap 8 px: its title, then its cards in a centred row with gap 16 px. Title: "Your
     team" or "Enemy team"; 12 px, weight 700, tracking 0.14 em, shown upper case, in the team's colour
     (`--c-team-a` or `--c-team-b`), with the text shadow. Cards: LoadingCard, in seat order.
3. **Status line** (row 3, centred): `Loading::status`; 17 px, tabular figures, centred, padding 8 px 16 px on
   `--hud-scrim`.

**Status strings** (`L/game/loading/loadingModel.ts:57-66, 131-133`).
- Own client still loading, the others too: percent + " % · " + detail, percent = min(99, floor(own progress ×
  100)).
- Own client still loading while the countdown runs or the clock already runs: "The match has started · you join
  when loaded · " + detail.
- Own client ready, others still loading: "Waiting for " + n + " player" (n = 1) or " players" + " · the match
  starts at the latest in " + s + " s"; n = the other humans still loading, s = the server's remaining wait in
  whole seconds, rounded up, counted down locally between the server's messages.
- Own client ready and the countdown runs or the clock runs: "Everybody is in" (the screen is hidden then).
- The detail, in the browser:
  - while models are missing and nothing was announced yet: "Starting the downloads · building " + done + " of " +
    total + " models", or, when everything came from kept copies, "Loading from this computer · " + MB + " MB ·
    building " + done + " of " + total + " models";
  - while models are missing and downloads run: "Downloading " + received + " of " + expected + " MB" + (" · " +
    rate + " MB/s" when the rate is above 0) + (" · " + kept + " MB from this computer" when some came from kept
    copies) + " · building " + done + " of " + total + " models";
  - all models built: "Drawing the match", and "Ready" once settled.
  - Megabytes are bytes / 1,000,000, written whole from 10 up and with one decimal below.
  A native client downloads nothing during loading; which of these wordings it keeps is the logic side's (the
  header's example: "62 % · building 14 of 31 models").

**When the screen is shown.** While `Frame::screen` is Loading and not (the own seat is ready and the phase is
Countdown or Go) (`L/game/loading/loadingModel.ts:135`). It is removed at once, without a fade, when the own
client is ready and the server counts down; the countdown is then seen over the match (StartCountdown). A player
who is not ready when the countdown starts keeps the screen through the countdown and into the running match
until he is ready.

**The own progress and its report** (`L/game/loading/matchLoader.ts`).
- The browser's bar is a weighted sum of six parts (`L/game/loading/loadingModel.ts:32`):

  | Part | Weight | Value |
  |---|---|---|
  | download | 0.45 | (bytes received + bytes from kept copies) / (bytes announced + bytes from kept copies); 1 once every model is built; 0 while nothing is announced |
  | models | 0.25 | models built or failed / models the match needs (world parts + the figures of the roster, each figure once) |
  | sounds | 0.05 | 1 once the match's sounds are loaded |
  | built | 0.05 | 1 once the world stands with its whole kit and the warm-up began |
  | frames | 0.10 | frames drawn behind the screen / 12 |
  | settled | 0.10 | 1 once built, 12 frames drawn, and nothing has been loading for 300 ms |

  The sum is rounded to three decimals and never goes backwards.
- Order of work behind the screen: when the world's parts are there, the match starts drawing (the world streams
  in what the start view shows); when the figures and the sounds are there too, the warm-up starts: for 4 frames
  one figure of every seat and one model of every Drone and neutral of the map stand at the camera, alternating
  near and far detail, and for the first of these frames nothing is culled, so that no shader is compiled and no
  texture uploaded in the first seconds of play (`L/game/loading/warmStand.ts`). 12 frames are needed in all (the
  effect kits warm their shaders over twelve). While loading, 6 building files stream at once; in play 2.
- Ready: when the sum reaches 1, or when the warm-up has begun and neither a byte nor a model has arrived for
  15 s (a part that never settles does not hold the match). Before the warm-up, 15 s without a byte or a model
  start the drawing and the warm-up with what is there.
- Cadence: the loader works every 100 ms. It reports progress when the whole percent differs from what the server
  last knew, at most every 250 ms. Ready is reported once and repeated every 250 ms until the server shows the
  seat as ready (after a reconnect the server has forgotten it).
- In the port this is the intent `LoadingProgress{models, sounds, built, warm, ready}`, sent on the same cadence
  (on change of a whole percent of any part, at most every 250 ms; `ready` once the world stands and frames are
  steady, by the rules above). `models` = models built / needed, `sounds` 0 or 1, `built` 0 or 1, `warm` = warm-up
  frames / 12.

**The server's side, for the numbers the screen shows** (`S/loading.ts`).
- Bots are ready at once (progress 1). A human's reported progress is rounded to two decimals.
- Stall: a player whose progress has not risen for 60,000 ms is no longer waited for.
- Cap: nobody is waited for longer than 600,000 ms from the start of loading.
- The "at the latest in" time is the latest of the deadlines of the seats still awaited: min(last progress +
  60 s, start + 600 s). It moves on while those players make progress.
- When no seat is awaited any more (all ready, stalled, capped or left), the countdown of 3,000 ms starts, then
  the clock starts for everybody at the same moment. A faster match clock shortens stall, cap and countdown alike.
- A player who reconnects while the others still load is loaded again from 0 and waited for again.
- The status goes to every client after the start, on every change, and once more when the clock runs.

**Late join.** A player not ready when the clock starts joins when he is: his screen stays until then, his status
line is the "The match has started · you join when loaded · …" form, and on the others' screens (while they are
still up) his card is in the "late" state. When he becomes ready after the clock started, his match view starts at
the server's current time with no countdown (`L/game/loading/matchLoader.ts:208-212`); `Loading::joiningLate` is
this state.

**States.** Phase Loading, Countdown, Go; own seat ready or not; key image decoded or not; board in row or column
form.

**Transitions.** Key image fade-in 400 ms. Nothing else; the screen appears and disappears at once.

**Pointer and keyboard.** None; the screen takes no input and blocks input to what is under it.

**Sends.** `LoadingProgress` as described.

**Missing in the view.**
- `LoadingProgress` has four parts where the browser's bar has six (no download share, no "settled" share); the
  weights of the four parts are the logic side's to set. The browser's are listed above.
- The detail text depends on what the drawing side loads (models done and total); `LoadingProgress` carries
  fractions, not counts ("building 14 of 31 models").

## LoadingCard.cpp

**Purpose.** One player's card on the loading screen: portrait, figure, name, progress bar, state label.
Reference: `L/game/loading/loadingView.ts:48-61, 73-80`, `L/game/loading/loadingModel.ts:112-120`,
`L/ui/loading.css:79-136`.

**View fields.** `LoadingSeat::seat`, `name`, `figure`, `team`, `progress`, `ready`, `own`; `Loading::phase`;
`Frame::players` (`Player::bot`).

**Anchor and size.** Width clamp(130 px, 14 vw, 240 px), proportions 3 : 4, at most 34 vh high (1080p: 240 ×
320 px). With one seat per team: width clamp(180 px, 19 vw, 320 px), at most 54 vh (1080p: 320 × 426.7 px). With
two per team: width clamp(150 px, 16 vw, 270 px), at most 46 vh (1080p: 270 × 360 px). Fill `--terminal-cell`,
border 1 px `--hud-border`, top border 3 px in the team's colour, the cut corner top right (10 px), content
clipped.

**Structure, back to front.**
1. Portrait of `LoadingSeat::figure` filling the card (the splash, "cover", anchored centre and 12% from the top;
   the bust fallback "contain", centre bottom).
2. Name plate at the bottom, full width: padding 32 px 8 px 14 px over linear-gradient(transparent, `--hud-scrim`
   45%, `--c-void`); a column with gap 2 px:
   - the figure's id in upper case ("LUX"): display font, weight 800, 17 px, line height 1, letter-spacing
     0.05 em;
   - the player's name: 12 px, `--c-ink-2`, one line with an ellipsis.
3. Progress bar along the bottom edge, full width, 4 px high: track `--hud-track`, fill in the team's colour, as
   wide as the percent.
4. State label at the top right (8 px from the edges): padding 2 px 6 px on `--hud-scrim`; mono, 10 px, weight
   700, line height 1.4, letter-spacing 0.06 em, shown upper case, `--c-ink`.
5. The own card: a frame 2 px `--terminal-blue` over everything, inside the card's edge.

**States** (`L/game/loading/loadingModel.ts:116-118`).

| State | When | Percent (bar) | Label | Label colour | Portrait |
|---|---|---|---|---|---|
| bot | the seat is a bot | 100 | "Bot" | `--c-ink` | full colour |
| ready | a human who is ready | 100 | "Ready" | `--c-ok` | full colour |
| loading | a human not ready while the phase is Loading | min(99, floor(progress × 100)) | percent + " %" (for example "37 %") | `--c-ink` | saturation 0.35, brightness 0.62 |
| late | a human not ready once the countdown or the clock runs | min(99, floor(progress × 100)) | "Joins late · " + percent + " %" | `--c-warn` | saturation 0.35, brightness 0.62 |

For the own seat, progress and ready are the own client's (not what the server last echoed).

**Transitions.** Bar width: 160 ms, linear. Portrait's colour (the dimming): 240 ms `--ease`.

**Pointer and keyboard.** None.

**Sends.** Nothing.

**Missing in the view.**
- Whether a seat is a bot (`LoadingSeat` has no flag; `Frame::players` has `Player::bot` by seat).
- The label text ("Bot", "Ready", "37 %", "Joins late · 37 %") is worded nowhere in the view.

## StartCountdown.cpp

**Purpose.** The number counting down to the match clock, drawn over the match once the loading screen is gone.
Layer 110. Reference: `L/game/loading/loadingView.ts:65-66, 82-83`, `L/game/loading/loadingModel.ts:141`,
`L/game/loading/matchLoader.ts:97-102, 208-212`, `L/ui/loading.css:149-159`.

**View fields.** `Loading::phase` (Countdown), `Loading::countdownEndsAt`, the own `LoadingSeat::ready`,
`Frame::now`.

**Anchor and size.** Centred horizontally; its centre at 24% of the viewport's height (1080p: 259 px from the
top). Display font, weight 900, size 3 × `--t-display` = 120 px, line height 1, `--c-ink`, text shadow 0 0 24 px
`--loading-glow` and 0 4 px 18 px `--c-void`.

**What it shows.** The whole seconds left, rounded up, never less than 1: with the server's countdown of 3,000 ms
it reads "3", "2", "1". Shown only while the own client is ready, the phase is Countdown and time is left; it
disappears the moment the countdown ends (the browser redraws exactly at that moment and does not wait for its
next 100 ms step). Seconds left = `Loading::countdownEndsAt` − `Frame::now`.

**Rules.**
- Length: 3,000 ms of match time from the moment nobody is awaited any more (`S/loading.ts:25, 145-156`).
- The match clock's tick 0 falls on the end of the countdown (`startClock(status time + ms, anchored)`).
- A player who becomes ready during the countdown sees the rest of it. A player who becomes ready after it sees no
  countdown (late join).
- There is no "Go" text and no sound attached to the number in the code.

**States.** Hidden; showing 3, 2 or 1.

**Transitions.** None; each number replaces the last at once.

**Pointer and keyboard.** None; it lets input through.

**Sends.** Nothing.

**Missing in the view.** None.

## QueueResult.cpp

**Purpose.** The banner over the match's end screen saying what a queue match did to the rating. Layer 50.
Reference: `C/main.ts:65-69, 102-106, 113`, `C/account/matchmaking.ts:105-110`, `C/style.css:12-16`.

**View fields.** `Result::tierLine`, `Result::shown`.

**Anchor and size.** Centred horizontally, its top edge at 17% of the viewport's height (1080p: 183.6 px); as wide
as its text, at most min(720 px, 90 vw) (1080p: 720 px). Padding 8 px 16 px; fill `--c-panel`; border 1 px
`--c-line-strong`; an inner bar 3 px `--c-accent` along the left edge; text 14 px, weight 700, centred, `--c-ink`.

**The text**: three parts joined without separators (`resultText`):
1. the outcome: "Victory.", "Defeat.", "A draw.", or "The match was aborted; your rating is unchanged.";
2. only when the player left before the end: " You left before the end, which counts as a defeat.";
3. only for a ranked match with a tier after it: " Tier: " + tier + "." when the tier did not change, " Tier: " +
   tier before + " to " + tier after + "." when it did.

Examples: "Victory. Tier: Silver to Gold."; "Defeat. You left before the end, which counts as a defeat. Tier:
Bronze."; "A draw."

The same line is shown as "Last match: " + line in the queue card and, for a guest, as the home screen's result
note.

**When it is shown.** From the moment the server has booked the match's result while the match view is up, until
the match view is left or the next match starts. Never outside a match view. While the result screen shows, the
banner is hidden and the same line stands in the result as its note (`ui/hud.md`, ResultScreen.cpp): at 17 % of the
height the banner lay across the result's head.

**States.** Hidden or shown.

**Transitions.** None.

**Pointer and keyboard.** None; it lets the pointer through.

**Sends.** Nothing.

**Missing in the view.** None (`Result::tierLine` carries the whole line; it is empty for matches outside the
queue).

---

## Fixed and free

**Fixed** (UI.md section 1):
- Every anchor, size rule, gap and order of this sheet; the hub's three large and three small cards, the four
  settings in the top bar, one panel at a time in the drawer at the right while the page under it stays where it
  is; the room's two columns; the figure grid of five by two in the order
  lux, hush, magpie, halo, afk, oma, opal, volty, mvp, sudo.
- Every string, including punctuation and the special characters named at the top.
- Colours by token and their meaning: team A magenta and team B lime only for teams; `--c-accent` and
  `--terminal-blue` for selection and the way in; `--c-warn` for connecting, reconnecting and late; `--c-bad` for
  errors and destructive buttons; `--c-ok` for online and ready.
- States and what each shows; disabled rules of every button.
- Durations: control colours 90 ms; loading key image fade 400 ms; loading bar 160 ms linear; loading portrait
  dimming 240 ms. Everything else is instant.
- Loading numbers: weights of the bar, 12 warm frames, 300 ms quiet, 15 s own stall, 100 ms step, 250 ms report
  spacing, 60 s server stall, 600 s cap, 3 s countdown.
- Key rebinding rules and the refused keys; the order of the key list.
- The loading screen is layer 120, the countdown 110, the queue result banner 50.

**Free** (may look better than the browser, UI.md section 1):
- How surfaces are rendered: the metal of the cards, the drawer and the room boxes, the inner edge highlights, the
  key image's shade, the glow of the countdown.
- Hover sheen on cards, entries and figure tiles.
- Sharper portraits and paintings; the live figure on the stage (lighting, shadow, idle motion) when `stage3d` is
  on.
- The sound panel's selects use the shared Select instead of the browser's three one-off values (rounded 5 px
  corners, rgba fills), so that one control looks the same everywhere.
- The fonts (UI.md section 2): Inter Black Italic stands in for Arial Black in the wordmark, headings, figure names
  and the countdown.

**Dropped against the browser** (no place in a native client): the room code in the address bar and joining from
it; the passkey buttons and the "cannot use passkeys" error; the placeholder key image with its caption; the page of
its own for the account ("Loading ...", "This server keeps no accounts. You play as a guest.").

## Not determinable

- not determinable from the code: the native wording of the error for a protocol version mismatch (the browser's
  "This page is older than the server. Reload it." speaks of a page and of reloading).
- not determinable from the code: the height of boxes whose height follows from their
  content and the font's metrics; the values given as "approximately" are sums of the rules.
- not determinable from the code: the pixel sizes of `keyart.webp`, the stage paintings and the loading key image
  (the code scales them "cover"; only the portrait's 1536 × 2048 and the deck's 1920 × 1080 are stated).
- not determinable from the code: what the panel shows while it waits for the system browser beyond the disabled
  button (no browser counterpart; UI.md names only the state `Account::signingIn`).
- not determinable from the code: the button captions of the confirmation before deleting an account (the browser
  used its own confirm dialog).
- not determinable from the code: the tooltip, if any, of the "Sit" button (the browser set only an accessibility
  name, "Sit in " + team name + " seat " + (seat id + 1)).
- not determinable from the code: the note of the Build orders entry and the layout of the Scripts panel (other
  sheets).
- not determinable from the code: whether the loading status keeps any of the download wordings in a client that
  downloads nothing while loading.
- not determinable from the code: which revision of the browser's loading screen is the reference (UI.md
  section 7); this sheet takes the last revision.
- not determinable from the code: the size of the wordmark's and the headings' glyphs in the replacement display
  font; the sizes given are the CSS font sizes.
- not determinable from the code: whether "Start match" should follow `Room::canStart` or `Room::canConfigure`
  (the browser shows it to every host and lets the server refuse).
