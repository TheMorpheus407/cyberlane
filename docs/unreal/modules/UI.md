# CyberlaneUI: HUD, shop, build orders, menus, loading screen

Conventions: `README.md` of this directory. Reference paths: `C/` = `packages/client/src/`. This file is the module's
frame: rules, shared pieces, the list of files. The layout of every element (anchors, sizes, fonts, colours, states,
timings, exact strings) is in the sheets under `ui/`: `ui/tokens.md`, `ui/hud.md`, `ui/shop.md`, `ui/menus.md`. A file
of the module rests on this file, the sheet of its area and the view headers named in its entry.

## 1. What the module is
The interface is written anew in Slate (C++ widgets, no widget assets, no HTML). It is the largest piece of the
port that cannot be translated and has no oracle but the eye, and its layout is fixed as the browser had it: every screen,
panel and row keeps its place, size, order, wording and behaviour. What the interface shows it reads from the
view (`native/client/view/hud.h`, `self.h`, `shop.h`, `editor.h`, `screens.h`, `entities.h` for bars and rings);
what the player does there goes out as intents (`intents.h`). **A widget computes nothing of the game**: no
price, no cooldown, no lock reason, no ordering of rows, no wording of anything that depends on the game's
state.

**Whose a text is.** A quoted text in a sheet is the widget's own only if the sheet marks it `(own)` directly
after its closing quote: then it is a literal in the widget's file, exactly as quoted (a panel's title, a column
head, a button's label, an accessible name). Every text without the mark is an example of what the view carries:
the widget shows the field its section names under "View fields" and holds no copy of the wording. A text without
the mark for which the view has no field is listed under the section's "Missing in the view"; the field is added to
the view and the widget derives nothing. A mark covers the one quoted text it follows; in a list each own text has its
mark. Key labels are neither: they come from `KeyMap` (`ui/tokens.md`).

**Fixed:** layout (anchors, sizes on the 1920 × 1080 reference and how they scale), order of elements and rows,
every string, colours and their meaning, which states exist and what each shows, timings of flashes, fades and
holds, keyboard and pointer behaviour, the order in which Escape closes things.
**Free:** how a surface is rendered (the metal of panels, bevels, glow, soft shadows, a blur behind dialogs),
motion of secondary things (a panel's entrance of at most 120 ms, hover sheen), sharper icons, crisper text. No
element changes its place or size for it, and nothing animates that the sheet says is instant.

## 2. Rules for every widget
- **Scaling.** The browser's sizes are fluid in the viewport. `FCyberlaneUiScale` (below) gives the same
  numbers: `Unit = clamp(1, 0.076 vw, 1.4)` px, `Edge = clamp(12, 1.05 vw, 20)` px, and `Clamp(min, vw or vh share,
  max)`. Sheets give the CSS rule and the value at 1920 × 1080; a widget uses the rule.
- **World-anchored marks** (bars, name tags, status rows, combat numbers, objective labels) scale by
  `WorldScale = clamp(0.7, 1.5, (24 / camera distance) × clamp(0.8, 1.5, viewport height / 900))`.
- **One style table.** Colours, fonts, spacings and brushes come from `FCyberlaneUiStyle` (`ui/tokens.md`); a
  widget names a token, never a number of its own for a colour or a font.
- **Fonts**: the game ships Inter for text, Inter Black Italic for display
  (where the browser asked for Arial Black) and JetBrains Mono for numbers and labels, all under the SIL Open Font
  License, as files under `art/ui/fonts/` with their licence texts, imported by the build script. The browser
  shipped none, so what was seen there depended on the machine; the sheets' sizes, weights and tracking apply to
  these faces. The cut-in's "Chakra Petch" and the cues' undefined face become Inter.
- **Team colours** are absolute (A magenta #ff4f9a, B lime #d8f53a); words are relative ("Allies", "Rivals",
  "Your", "Enemy"), which the view decides (`Relation`).
- **Show and hide are instant** unless a sheet names a transition.
- **Input.** Widgets get keys and the pointer from Slate; game keys are ignored while a text field has the focus.
  The pointer is the game's own cursor widget (the match captures the mouse). Tooltips appear after 650 ms.
  Escape closes in this order: shop, aim, queued cast, attack-move mode, help, script panel, damage recap, else
  the in-match menu.
- **Screens register themselves** (`CYBERLANE_REGISTER(Screen, <Name>)`) with their layer; `ScreenHost.cpp` shows
  every screen whose `Shown` answers true for the frame (`ui/tokens.md`, section ScreenHost). Layers back to
  front: vignette −10, world marks 0, HUD 10, capture hint 11, transient stacks 11–12, recap 13, script chip 14, scoreboard 15, help and in-match menu 16, shop 20, result 30, cut-in 38,
  queue result banner 50, cursor 100, loading countdown 110, loading screen 120.

## 3. Files
`Public/`: `CyberlaneUISubsystem.h` (exists, grows: `ApplyFrame` stays as it is; new are
`void Bind(FCyberlaneUiHooks Hooks)`, `FCyberlaneUiContext& Context()`, `bool IsMenuOpen() const`,
`void SetMenuOpen(bool bOpen)`, `bool CloseOnEscape()` and `virtual void Deinitialize() override`, declared and
explained in `ui/tokens.md`, section ScreenHost),
`CyberlaneScreenRegistry.h` (exists, grows:
`FCyberlaneScreenEntry { int32 Layer; TFunction<TSharedRef<SWidget>(FCyberlaneUiContext&)> Make; TFunction<bool(const view::Frame&)> Shown; TFunction<void(SWidget& Screen, const FCyberlaneUiContext& Context)> Update; }`; `Update` is how a screen follows the frame: the host calls it once per frame for every shown screen, with the widget the entry's `Make` returned and the context while its `Frame` is set; it may be unset),
`CyberlaneUiStyle.h` (`FCyberlaneUiStyle` with `FCyberlaneUiShadow`, `FCyberlaneUiGradient` and
`FCyberlaneUiGradientStop`: every token of `ui/tokens.md` as colours, fonts, spacings, shadows and gradients; the
declaration is in `ui/tokens.md`, section UiStyle; it includes `CoreMinimal.h`, `Fonts/SlateFontInfo.h` and
`client/view/types.h`),
`CyberlaneUiScale.h` (`FCyberlaneUiScale`: `Unit`, `Edge`, `Clamp`, `WorldScale` and the other rules of
`ui/tokens.md` section 9; the declaration is in `ui/tokens.md`, section UiScale; it includes `CoreMinimal.h` only),
`CyberlaneUiContext.h` (`FCyberlaneUiContext`, `FCyberlaneUiHooks` and `FCyberlaneUiOpen` as declared below; it includes the style's
and the scale's header, `client/view/frame.h` and `client/view/intents.h`).

The context is what every screen's `Make` gets and keeps a reference to. The subsystem owns the one instance and
refreshes it at the start of every `ApplyFrame`. `CyberlaneUiContext.h` declares exactly:

```cpp
/** What CyberlaneGame gives the interface once per world (UI is below Game and cannot call it). */
struct FCyberlaneUiHooks {
  /** UCyberlaneMatchSubsystem::Send. */
  TFunction<void(const cl::view::Intent&)> Send;
  /** ACyberlaneCameraRig::ToScreen for the viewport: map x, height, map y to Slate units; false outside the view. */
  TFunction<bool(double MapX, double Height, double MapY, FVector2D& OutScreen)> ScreenOf;
  /** ACyberlaneCameraRig::Distance in metres. */
  TFunction<double()> CameraDistance;
  /** ACyberlaneCameraRig::Footprint: the four ground points of the view, for the minimap. */
  TFunction<TArray<FVector2D>()> CameraFootprint;
  /** The camera goes to this map point (the minimap's left button). */
  TFunction<void(double MapX, double MapY)> LookAt;
  /** The match holds the mouse (the pointer is confined and the game draws its cursor). */
  TFunction<bool()> MouseHeld;
};

/** What is open on the interface's side and is no state of the view. Widgets read and write it. */
struct FCyberlaneUiOpen {
  bool bMenu = false;         // the in-match menu (InMatchMenu.cpp)
  bool bHelp = false;         // the controls list (HelpPanel.cpp)
  bool bScriptPanel = false;  // the script chip's panel (ScriptChip.cpp)
};

struct CYBERLANEUI_API FCyberlaneUiContext {
  /** The current frame: set during ApplyFrame, null outside it. A widget reads it in its update only. */
  const cl::view::Frame* Frame = nullptr;
  /** The viewport in Slate units (pixels divided by the DPI scale). */
  FVector2D Viewport = FVector2D(1920.0, 1080.0);
  /** &FCyberlaneUiStyle::Get(). */
  const FCyberlaneUiStyle* Style = nullptr;
  /** Updated from Viewport and the camera's distance before the screens are updated. */
  FCyberlaneUiScale Scale;
  FCyberlaneUiHooks Hooks;
  FCyberlaneUiOpen Open;
  /** Each calls its hook. Without the hook: Send and LookAt do nothing, ScreenOf returns false,
      CameraDistance returns 24, CameraFootprint returns an empty array, MouseHeld returns true. */
  void Send(const cl::view::Intent& Intent) const;
  bool ScreenOf(double MapX, double Height, double MapY, FVector2D& OutScreen) const;
  double CameraDistance() const;
  TArray<FVector2D> CameraFootprint() const;
  void LookAt(double MapX, double MapY) const;
  bool MouseHeld() const;
  /** A context for one frame and one size outside the subsystem (stills, tests): Frame, Viewport, Style and
      Scale (camera distance 24) are set, no hooks. The frame must outlive the context. */
  static FCyberlaneUiContext ForPicture(const cl::view::Frame& Frame, FVector2D Viewport);
};
```

The members of `FCyberlaneUiContext` are defined in `Private/Common/ScreenHost.cpp`.

`Private/Common/` (shared pieces the screens build on; their declarations are frozen):

| File | Purpose | Reference |
|---|---|---|
| `UiStyle.cpp` | the body of `Public/CyberlaneUiStyle.h`: `FCyberlaneUiStyle::Get()` and its functions; every token of `ui/tokens.md` as colours, fonts, spacings, shadows, gradients | `C/ui/tokens.css` |
| `UiScale.cpp` | the body of `Public/CyberlaneUiScale.h`: `FCyberlaneUiScale::Update`, `Clamp`, `Vw`, `Vh` | `C/ui/hud.css:1-12`, `C/game/game.ts:2333-2338` |
| `UiBrushes.{h,cpp}` | `namespace CyberlaneUiBrushes`: the paint functions `CutPanel`, `OctagonShell`, `Bezel`, `Gradient`, `TerminalEdge`, `Shadow`, `HudFrame`, `KeyCap`, `PrimaryFill`, `CreditMark`, `Polygon`, `CutLine` with the signatures of `ui/tokens.md`, section UiBrushes; the bezel from `art/ui/gen/bezel.webp` (nine-slice, slice 45) | `C/ui/tokens.css:63-127`, `C/ui/components.css` |
| `SPanel.{h,cpp}`, `SButton.{h,cpp}`, `SField.{h,cpp}`, `SSelect.{h,cpp}`, `SCheck.{h,cpp}`, `SSlider.{h,cpp}`, `STab.{h,cpp}`, `SChip.{h,cpp}`, `SKeyCap.{h,cpp}`, `SFold.{h,cpp}`, `SScroll.{h,cpp}` | the shared controls with their states (hover, pressed, disabled, focus ring) | `C/ui/components.css` |
| `SIcon.{h,cpp}` | the 16 line icons, the 49 status glyphs and the 3 buff glyphs as vector paths drawn in code | `C/game/hud/icons.ts`, `C/game/statusMarks.ts:40-227, 369-386` |
| `SPortrait.{h,cpp}` | a figure's face cropped from its portrait by `art/characters/splash/faces.json`; states own, offline, unknown | `C/menu/art.ts`, `C/game/hud/portrait.ts` |
| `SProgramIcon.{h,cpp}` | a Program's tile tinted by damage type (a tint in the material, not a filter) | `C/programs/iconUrls.ts` |
| `STooltip.{h,cpp}`, `SCursor.{h,cpp}` | the tooltip after 650 ms; the game's cursor with its three modes | `C/game/virtualPointer.ts`, `C/ui/menu.css:157-208` |
| `ScreenHost.{h,cpp}` | `class FCyberlaneScreenHost`: the layers, which registered screens are up, the open state of the in-match menu and of the help, what Escape closes on the interface's side; also the members of `FCyberlaneUiContext`; signatures in `ui/tokens.md`, section ScreenHost | `C/game/game.ts:578-589, 1978-1985` |
| `KeyMap.{h,cpp}` | `namespace CyberlaneKeyMap`: `FText Label(cl::view::Text Code, bool bShift)`, `FString CodeOf(const FKey& Key)`, `bool IsRefused(const FKey& Key)`: the label of a key code of `view::Setting::key`, and the code of a pressed key for `KeyBind`; tables in `ui/tokens.md`, section KeyMap | `C/keybindings.ts:155-185`, `C/menu/keyPanelModel.ts` |

`Private/CyberlaneUISubsystem.cpp` (exists, grows) holds one `FCyberlaneScreenHost` and forwards to it; its lines
are given in `ui/tokens.md`, section ScreenHost. Keys and buttons of the match become intents in CyberlaneGame
(`Game.md`, section 6), not here: the interface sends what its own widgets do.

`Private/Hud/` (sheet `ui/hud.md`; each a `Screen` registrant unless marked as part of another):

| File | Element | Model it draws |
|---|---|---|
| `TeamStrip.cpp` | top strip: both teams' portraits and structure pips, clock and score | `Hud::own`, `Hud::other`, `Hud::clock` |
| `OperativePanel.cpp` | own panel: portrait, name, credits, three meters, six stats, status chip, buff chips | `Hud::panel`, `Self` |
| `ActionBar.cpp`, `ProgramSlot.cpp`, `ProgramTip.cpp` | the bar, one slot with its overlays and states, the tooltip | `Self::programs`, `Hud::overclock`, `Hud::shifted` |
| `ToolsPanel.cpp`, `HelpPanel.cpp` | shop, help and menu buttons; the controls list | `Shop::affordable`, `Hud::controls` |
| `Minimap.cpp` | the minimap with its thirteen layers, drag to look, right click to move | `Hud::minimap`, `Frame::fog`, `Frame::world` |
| `ScriptChip.cpp` | the script chip and its panel | `Hud::script`, `Hud::scriptPanel` |
| `KillFeed.cpp`, `Banner.cpp`, `Toast.cpp`, `RelayChip.cpp`, `Threats.cpp`, `Subtitles.cpp` | the transient elements | `Hud::killFeed`, `banner`, `toast`, `relayChip`, `threats`, `subtitles` |
| `TransientLayout.cpp` | the stacks and slots transient elements sit in; what hides behind what | `C/game/hud/transientLayoutModel.ts`, `transientLayoutView.ts` |
| `Scoreboard.cpp`, `ResultScreen.cpp` | the scoreboard while its key is held; the result | `Hud::scoreboard`, `Frame::result` |
| `DeathRecap.cpp` | the damage recap | `Hud::recap` |
| `Guides.cpp` | move, first Program, first cast and lane guides | `Hud::guides` |
| `InMatchMenu.cpp` | the settings menu inside a match | `Frame::settings` |
| `CutIn.cpp` | the ultimate's banner and its badge form | `Hud::cutIn` |
| `WorldBars.cpp` | bars over units and structures (instanced quads with material code: sizes per kind, segments, lost band, last-hit mark) | `Entity::bar`, `Structure::bar` |
| `NameTags.cpp`, `StatusRows.cpp`, `CombatNumbers.cpp`, `ObjectiveLabels.cpp`, `ScriptTexts.cpp`, `CreditFloats.cpp` | the other world-anchored marks | `Entity`, `Hud::numbers`, `Objective`, `Hud::script` |
| `PlateLayout.cpp` | keeps bars and name tags apart on the screen and out of panels (priority own, focus, Operative, other; smoothing) | `C/game/plateLayout.ts` |
| `Vignette.cpp`, `CaptureHint.cpp` | the picture's vignette under the HUD; the hint "Click the field to capture the mouse" | `C/game/world.css:7-10`, `C/ui/hud.css:172-178` |

`Private/Shop/` (sheet `ui/shop.md`): `ShopWindow.cpp` (shell, top bar, hero, footer, switch between sheet and
editor), `SheetPanel.cpp` (a panel of rows with its scroll and keyboard cursor), `SheetSplit.cpp` (Programs over Passives
with the grip the player drags, his share kept in the user settings; no browser file), one file per row kind
(`RowStat.cpp`, `RowGroup.cpp`, `RowEmptySlot.cpp`, `RowStarter.cpp`, `RowEquipped.cpp`, `RowInnate.cpp`,
`RowSelector.cpp`, `RowSelectorOption.cpp`, `RowSection.cpp`, `RowRecharge.cpp`, `RowEffect.cpp`, `RowStep.cpp`,
`RowRemoval.cpp`, `RowChoice.cpp`, `RowActions.cpp`, `RowFamilyBar.cpp`, `RowNote.cpp`; a family's heading is drawn
by `RowSection.cpp`, a row's own search box by `RowNote.cpp`), `RowControls.cpp` (pips,
price column, the − and + with hold to repeat, refund pop, notices), `Inspector.cpp`, `EditorList.cpp`,
`EditorForm.cpp` (header, notice, problems), `EditorCard.cpp`, `EditorParam.cpp` (the six control kinds),
`EditorAddMenu.cpp`, `OrderTile.cpp` (the body of the menu's Build orders panel), `OrderEditor.cpp`, `OrderShare.cpp` (file,
clipboard and drop for import and export: the platform side only).

`Private/Menu/` (sheet `ui/menus.md`): `MenuShell.cpp` (the hub: top bar, cards, the drawer at the right),
`MenuPieces.cpp` (the pieces drawn alike, the drawer among them), `LanRail.cpp` (the Local network drawer's body),
`HomeTiles.cpp` (the menu's entries and their panels), `Room.cpp`,
`RoomSetup.cpp`, `RoomTeams.cpp`, `FigurePicker.cpp`, `FigureStage.cpp` (the featured figure: the painting, or
the live figure from CyberlaneFigures when the setting is on), `AccountPanel.cpp`, `QueuePanel.cpp`,
`SettingsPanel.cpp`, `SoundPanel.cpp`, `GraphicsPanel.cpp` (from CyberlaneSettings), `KeyPanel.cpp`,
`ScriptsPanel.cpp`, `LoadingScreen.cpp`, `LoadingCard.cpp`, `StartCountdown.cpp`, `QueueResult.cpp`.

## 4. What changes against the browser, and why
- **Sign-in.** The browser asked for the passkey itself. The game opens the system browser on the account
  service's sign-in page and receives a one-time code on a loopback address; `Account::signingIn` is that wait.
  The account panel keeps its layout; its two passkey buttons become one "Sign in in your browser". Needs one
  endpoint in the accounts service (`docs/unreal/architecture.md`, section 6).
- **Files and clipboard** for build orders go through the platform's dialogs (`OrderShare.cpp`); the format and
  every message stay.
- **The live 3D stage** of the figure picker is the real figure in the world behind the menu, not a second renderer.
- **Fullscreen** and **renderer status** are the Settings module's.
- **The home page is a hub.** The browser's home was a play rail over a shelf of tiles that opened in place. The
  game's home shows three large cards (Quick match, With friends, Local network) and three small ones (Account,
  Scripts, Build orders); Sound, Graphics, Settings and Keys sit in the top bar. Every entry and the Local network
  card open their panel in one drawer at the right, so the page under it never moves. Mode and map are chosen in
  the room.
- **Known faults of the browser shop are not copied** (`ui/shop.md` lists them): typing "p" into the editor's name
  field closed the shop; Escape closed the whole shop instead of the editor's add menu; removing a Program in the
  editor said "Buying…".
- **Localisation.** The game is written in English: texts are literals in the client's logic, and in the widgets for
  the labels their sheet marks `(own)` (section 1). Each is looked up where it is used, by its English wording: `say` and
  its kin in `native/client/words/say.h`, `CyberlaneWords::Say` and its kin in the widgets. A language is a folder below
  `content/locales/` and nothing else (`content/locales/README.md`); the client reads it (`native/client/view/words.h`) and
  gives the widgets the same object. Whole sentences with named places, never glued parts; numbers of things by
  `sayCount`. Capitals come from `CyberlaneUiText::Upper` alone. No widget decides by a word it shows: what an icon, a
  colour or an effect goes by has a field of its own (`CampBuff::id`, `EditorCard::kind`). A choice of another
  language builds the screens anew (`Common/ScreenHost.cpp`), so a widget says its texts when it is built. So far the
  Settings panel goes this way; the other screens follow one by one. `tools/words-check` holds the languages against
  the sources.

## 5. Texts that spoke of the browser
The game is installed on the machine; these get new wording. The sheets quote
the browser's text; this table holds. The logic's files that carry the strings take the new ones when they are
translated.

| Where | Browser | Game |
|---|---|---|
| Build orders, storage line | "Stored in this browser. Sign in to keep them with your account." | "Stored on this computer. Sign in to keep them with your account." |
| Build orders, storage line | "Not saved to your account yet (the server did not answer); kept in this browser." | "Not saved to your account yet (the server did not answer); kept on this computer." |
| Build orders, copy | "The browser refused the clipboard. Use Export instead." / "… Use Export file instead." | "The clipboard could not be written. Use Export file instead." |
| Build orders, paste | "The browser did not hand out the clipboard. Click into this tile and press Ctrl+V instead." | "The clipboard holds no build order. Copy one as text and paste again." |
| Home, notice | "The account signed out or connected from another page." | "The account signed out or connected from another device." |
| Home, notice | "The server sees this browser as a guest." | "The server sees this game as a guest." |
| Connection error | "This page is older than the server. Reload it." | "This game is older than the server. Update it." |
| Account, passkeys | "This browser or this address cannot use passkeys (they need https, or localhost for development)." | not shown: sign-in happens in the system browser |
| Graphics, pending change | "After a reload" and the button "Reload now" | "After a restart" and "Restart now" |
| Loading, status | "Downloading X of Y MB · Z MB/s" as part of the line | left out: nothing is downloaded; the line starts at "building a of b models" |
| HUD, shop button tooltip | "Browse shop · purchases in base or while offline" | unchanged ("browse" is the verb, not the program) |

## 6. Checks
- Build with warnings as errors; `make_registries.py --check`.
- Automation tests (`Cyberlane.UI`): `UiScale` against the CSS rules at 1280 × 720, 1920 × 1080, 2560 × 1440 and
  3440 × 1440; `TransientLayout` and `PlateLayout` against cases taken from the browser's tests
  (`packages/client/test/`: the tests of `transientLayoutModel`, `plateLayout`, `combatNumberLayout` name the cases).
- Stills per file: the widget fed with a fixed frame (a view written by the test, later a recorded match) at
  1920 × 1080 and 3428 × 1624, beside the browser's still of the same state; every state the sheet lists.
- Each file is read against its sheet: no number for a colour or font outside the style, no game
  fact computed.

## 7. Open
- **Who places what on the screen.** Decided here: placing marks against each other on the screen is the
  interface's (`PlateLayout.cpp` for bars and name tags, `CombatNumbers.cpp` for numbers, `TransientLayout.cpp`
  for the stacks), because it depends on the camera and the panels; which marks exist, their rank and their
  lifetimes are the view's. The three algorithms are in `ui/hud.md` with their numbers.
- The sheets list, per element, what they still found missing in the view (`ui/hud.md`: tooltip
  texts of a few elements, a Program's cost in Integrity and Credits; `ui/menus.md`: rating rows' wording). A
  missing field is added to the view; a widget does not derive the value.
- The browser's home has six tiles, and seven in the variant with the graphics menu; the game has the same
  seven entries as cards and top-bar buttons, Graphics fed by CyberlaneSettings.
- The scripts library panel of the menu (`C/scripts/lobbyPanel.ts`, 619 lines) has no sheet and no model in the
  view yet; it is designed with the script host's port.
- The compiler's validation messages shown in the editor are produced by the rules core (`native/sim`); the
  interface shows what the view hands it.
- Which revision of the browser's loading screen is the reference is not recorded; the sheet takes the last one.
