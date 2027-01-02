# Sheet: settings, graphics quality, key bindings

Sheet of `CyberlaneSettings` and of the settings the client's logic keeps (`view::Settings`). Conventions:
`../README.md`. Reference: `C/` = `packages/client/src/`; `Q/` = the same path in the browser client's variant with the
graphics menu (the graphics options the port takes; that variant is not in this tree, so `Q/` paths name its files
for the record). Numbers and strings are complete here.

Who owns what in the port:
- **Graphics settings** are `CyberlaneSettings`' own (on Unreal's scalability; `screens.h` says so). Sections 3 to
  7.
- **Every other setting** is kept by the client's logic and shown through `view::Settings`; a change goes out as
  `SettingSet`, `KeyBind` or `KeysReset`. Sections 1, 2 and 8.
- The panels that show them are in `ui/menus.md` (SettingsPanel, SoundPanel, GraphicsPanel, KeyPanel).

## 1. Every setting

`C/settings.ts:12-58`, `C/audio/settingsModel.ts:46-60`. "Shown": M = main menu tile, G = in-match menu
(`C/game/hud/settingsMenu.ts`). "Applies": when a change is in force.

### 1.1 Input and camera

| id | Type | Default | Range or options | What it changes | Shown | Applies |
|---|---|---|---|---|---|---|
| `mouseCapture` | toggle | on | | the match captures the mouse (the game draws its own cursor) | M Settings, G: "Capture mouse during matches" | at once (the match re-reads its input state) |
| `edgePan` | toggle | on | | the camera moves when the pointer touches a screen edge; never while the camera is locked, the in-match menu is open or the shop is open (`C/game/game.ts:2807`) | M Settings, G: "Move camera at screen edge" | at once |
| `panSpeed` | slider | 36 | 12 to 72, step 1; metres per second | speed of edge panning and arrow-key panning | M Settings, G: "Camera pan speed" with the number beside it | at once, while dragging |
| `cameraLocked` | toggle | off | | the camera starts a match locked on the own Operative (`C/game/game.ts:575`) | no control in any panel | at the next match |
| `quickCast` | toggle | on | | Program keys cast at the pointer at once | no control in any panel; read by no code in `C/` | not determinable from the code: where it takes effect |
| `attackMoveClick` | toggle | on | | Shift + right click is an attack-move click without pressing the attack-move key first (`C/game/game.ts:1907`) | M Keys, G Keys: "Shift + right click attack-moves" | at once |

A stored `panSpeed` outside 12 to 72 is clamped; one that is no number becomes 36 (`C/settings.ts:95`).

### 1.2 Combat display (in-match menu only)

| id | Type | Default | What it changes | Label | Applies |
|---|---|---|---|---|---|
| `lastHitMarker` | toggle | on | the mark on enemy Drones' health bars below which one basic attack kills | "Last-hit mark on enemy Drones" | at once |
| `damageNumbers` | toggle | on | floating numbers for own damage | "Damage numbers" | at once |
| `screenShake` | toggle | on | the camera's impulse on heavy hits, own kills, own blinks and ultimates; always off while motion is reduced | "Camera impulse on heavy hits" | at once |
| `ultimateCutIn` | toggle | on | the diagonal cut-in banner on own ultimate casts; shown in its simple form while motion is reduced | "Ultimate cut-in announcement" | at once |
| `reducedMotion` | toggle | off | reduces combat motion; also in force when the system asks for reduced motion (`C/game/combatFeedback.ts:33`) | "Reduce combat motion" | at once |

Order in the in-match menu: the three rows of 1.1's panel (mouse capture, edge pan, pan speed), then these five in
the order of the table, then the folds "Graphics" and "Keys", the title "Sound" with the sound panel, the
fullscreen button and "Leave match".

### 1.3 Sound

All shown in the Sound tile (M) and under "Sound" in the in-match menu (G); all apply at once and are stored on
every change (sliders while dragging).

| id | Type | Default | Options | Label |
|---|---|---|---|---|
| `muted` | toggle | off | | "Mute all sound" |
| `mixPreset` | choice | standard | standard "Standard", focused "Focused", broadcast "Broadcast", night "Night / Quiet" | "Mix preset" |
| `masterVolume` | slider | 0.85 | 0 to 1, shown 0 to 100 in steps of 1 with "%" | "Master" |
| `sfxVolume` | slider | 0.85 | as above | "Effects" |
| `announcerVolume` | slider | 0.95 | as above | "Announcer" |
| `voiceVolume` | slider | 0.85 | as above | "Voices" |
| `musicVolume` | slider | 0.65 | as above | "Music" |
| `announcer` | choice | robot_system | robot_system "Robot · System", stadium "Stadium · Harrison", anchor "Anchor · Nolan", system "System · Vera", robot_arena "Robot · Arena", robot_mascot "Robot · Mascot (Arcade)" | "Announcer", with a "Preview" button |
| `moreLines` | toggle | off | | "More lines (figures speak on every occasion, not only after a take-down)" |
| `monoAudio` | toggle | off | | "Mono audio downmix" |
| `subtitles` | toggle | on | | "Subtitles (announcer & voices)" |
| `subtitleScale` | choice | 1 | 1 "100%", 1.5 "150%", 2 "200%" | "Text size" |
| `visualCues` | toggle | on | | "Visual threat & direction cues" |

The announcer voices in this order, by the id the setting stores and the directory of `art/audio/announcer/` it
plays from: Robot · System (`robot_system`), Stadium · Harrison (`stadium`), Anchor · Nolan (`anchor`),
System · Vera (`system`), Robot · Arena (`robot_arena`), Robot · Mascot (Arcade) (`robot_mascot`).

Tooltips of the mix presets: "Balanced competitive mix (-24 LUFS target)"; "Higher combat & alert clarity, quieter
music and bed"; "Fuller MERIDIAN music and prominent announcer"; "Reduced peaks and softer overall dynamics".
Parsing of stored values (`C/audio/settingsModel.ts:62-78`): an unknown mix preset becomes standard, an unknown
announcer robot_system, a subtitle scale other than 1.5 or 2 becomes 1, a volume is clamped to 0..1 and falls back
to its default when it is no number. What each of these does to the sound is in `audio/sheet.md`.

### 1.4 Switches of the build, not of a player

| id | Type | Default | What it changes | Shown |
|---|---|---|---|---|
| `world` | toggle | on | the world as models (kit map, Node, Gate, Core, Drones, neutrals); off: the graybox | no control |
| `figures` | toggle | on | the Operatives as their figures; off: the placeholder bodies | no control |
| `stage3d` | toggle | off | the live figure on the shop, room and result stages; off: the stage painting | no control |

`world` and `figures` are read once at start (`C/main.ts:37-40`); `stage3d` each time a stage is shown
(`C/menu/stageArt.ts:34`). In the port `stage3d` decides `Menu/FigureStage.cpp`; `world` and `figures` have no
counterpart (there is no graybox client).

### 1.5 Graphics

In `C/`: one setting, `worldQuality` (choice, default "auto"; options auto, high, medium, low), section 3.
In `Q/` (taken by the port): `graphics` (the twelve options of section 4 plus who chose them) and
`matchStart` (choice, default "everything"; options everything, quick), section 4.3.

## 2. Storage and overrides

**Storage in the browser.** One JSON object under the key `cyberlane.settings.v1` holds every setting of section
1 (`C/settings.ts:60, 102-108`); it is rewritten whole on every change. When loading, a stored value is taken only
if its type matches the default's type; a missing or wrong one keeps its default; an unreadable store gives all
defaults (`C/settings.ts:62-69, 97-99`). Further keys:

| Key | Holds | Reference |
|---|---|---|
| `cyberlane.settings.v1` | the settings | `C/settings.ts:60` |
| `cyberlane.bindings.v1` | the key bindings that differ from the defaults | `C/keybindings.ts:71` |
| `cyberlane.name` | the guest's name | `C/lobby.ts:22` |
| `cyberlane.figure.v1` | the figure last chosen | `C/lobby.ts:23` |
| `cyberlane.bots.v1` | the free-seat setting last used in a room ("default" or "programs") | `C/lobby.ts:24` |
| `cyberlane.frame.v1` | the last match's frame-time figure (average, 95th percentile) | `C/game/render/rendererProbe.ts:28` |
| `cyberlane.renderer-notice.v1` | the renderer the software notice was last dismissed for | `C/game/render/rendererProbe.ts:29` |

In the port the logic's settings (input, camera, combat display, sound, keys: everything `view::Settings` lists,
sections 1.1 to 1.3 and 8) are stored by the client's logic in its own file under its `userDir`; this module
neither stores nor applies them, and they are changed only with the intents `SettingSet`, `KeyBind` and
`KeysReset`. The graphics choice and the last frame-time figure are stored by `CyberlaneSettings` in the game's
user settings file (sections 2.1 and 2.2). The figure last chosen (`cyberlane.figure.v1`) is kept by the client's
logic in the same file (`native/client/session/session.cpp`, `FIGURE_KEY`), as `C/lobby.ts` kept it.

**URL overrides** (`C/settings.ts:70-88`, `Q/settings.ts:75-94`). Each applies to the page it was opened with,
after the stored values, and is not stored unless a setting is changed afterwards (which writes the whole object).

| Parameter | Sets | Values |
|---|---|---|
| `quality` | the quality tier (`C/`); in `Q/` that preset, as if the player had chosen it | low, medium, high (and ultra in `Q/`); anything else: unchanged (`C/`: automatic) |
| `start` (`Q/`) | `matchStart` | everything, quick |
| `world` | `world` | 1 on, anything else off |
| `capture` | `mouseCapture` | 1 / other |
| `edgepan` | `edgePan` | 1 / other |
| `figures` | `figures` | 1 / other |
| `stage3d` | `stage3d` | 1 / other |
| `stage` | `stage3d` | 3D on, image off |
| `mute` | `muted` | 1 / other |
| `preset` | `mixPreset` | standard, focused, broadcast, night |
| `announcer` | `announcer` | the six voice ids |
| `mono` | `monoAudio` | 1 / other |
| `subtitles` | `subtitles` | 1 / other |
| `subscale` | `subtitleScale` | 1, 1.5, 2 |
| `visualcues` | `visualCues` | 1 / other |
| `cutin` | `ultimateCutIn` | 1 / other |
| `shake` | `screenShake` | 1 / other |

Render switches read by the match, not settings (`C/game/game.ts:585-590`, `Q/game/game.ts:596-597`):
`noOptics=1` (no road mirror, no cast shadows), `noBloom=1`, `noGrade=1`, and in `Q/` `ultraBudget=off`
(section 6).

**None of these has a place in a native client.** They exist for the browser's test scripts and quick checks. If
the port's tests need them, they become command-line switches of the game (`-quality=high` and the like), which is
the Game module's decision; no menu shows them. `world`, `figures` and the three `no…` switches have no
counterpart at all.

### 2.1 In the port: the store (`Private/Store.cpp`)

`UCyberlaneSettingsSubsystem::Load` and `Save`. The file is the game's user settings file, `GGameUserSettingsIni`
(`GameUserSettings.ini` in the saved configuration of the game), read and written through `GConfig`, section
`Cyberlane`:

| Key | Value |
|---|---|
| the id of each of the fifteen settings of section 4.5 (`world.detail`, …, `display.vsync`) | the chosen option's `Value` as text (`high`, `off`, `75`, `borderless`, `2560x1440`, or `desktop` for `display.resolution`) |
| `By` | `unset`, `hardware` or `player` |
| `Adapter` | the adapter's name the hardware chose for; empty before |
| `CpuIndex`, `GpuIndex` | the benchmark's two indices as numbers; 0 before |
| `FrameAverageMs`, `FrameP95Ms` | the last match's frame-time figure; both absent while none was measured |
| `StoreVersion` | `2` (`display.mode` defaults to full screen); absent in a store of an earlier game |

- `Load` fills `ChosenValue`, `Machine` (`Adapter`, `CpuIndex`, `GpuIndex`, `By`) and `LastAverageMs`, `LastP95Ms`,
  `bLastMeasured`. A key that is missing leaves what `Initialize` put there (the setting's `Default`, `By` unset).
  A value that is none of the setting's options is dropped the same way (`display.resolution` keeps any text of
  the form `<w>x<h>` and `desktop`). An unknown `By` is `unset`. Nothing is written while loading.
- `Save` writes every key above (the two frame keys only when `bLastMeasured`) and flushes the file
  (`GConfig->Flush(false, GGameUserSettingsIni)`).
- One rule reads the store of an earlier game: until `StoreVersion` 2 the default of `display.mode` was
  `borderless`, and the first start stored it with the hardware's choice although nobody had chosen it. A stored
  `borderless` without `StoreVersion` 2 is left out like an unknown value, so the default `fullscreen` stands; any
  other stored mode is kept. The launcher reads the file by the same rule. Nothing else is migrated, and the browser's
  store is not read.
- The file takes the spelling of a value from the engine's name table, which may hold it capitalised already
  (`Desktop`, `Fullscreen`, `bY` for the key `By`): values and keys are compared without regard to case.
- `display.mode`, `display.resolution` and `display.vsync` are also kept by the engine's `UGameUserSettings` once
  applied; the section `Cyberlane` is what this module reads.
- Not stored here: every setting of `view::Settings` (the client's logic stores those), and the dismissed
  software notice (its native wording is open, "Not determinable").

### 2.2 In the port: `Private/CyberlaneSettingsSubsystem.cpp`

`UCyberlaneSettingsSubsystem` is a game instance subsystem: one for the whole run, across menu and matches. It
keeps two things per setting: the **chosen** option (`ChosenValue`, the option's `Value`; what the menu shows and
the store holds) and the level **in force** (`InForce`, an index into the options; what the modules read). A
level is always an index into `Options(Id)`.

- `Initialize`: (1) `ChosenValue[Id]` = the entry's `Default` for every id of `CyberlaneSettingRegistry().Ids()`;
  (2) `Load()`; (3) if `Machine.By` is `Unset`, or it is `Hardware` and `Machine.Adapter` differs from the
  adapter's name now (`GRHIAdapterName`): `ChooseByHardware()` (section 5; it sets the eleven settings of the
  picture, `By`, the adapter and the indices, and saves); (4) every `-CyberlaneSetting=<id>=<value>` of the
  command line replaces that id's chosen value if the value is one of its options (tests only; not saved by
  itself); (5) `Enforce(Id)` for every id in registration order. This is the only moment a setting with
  `When == Restart` comes into force.
- `Level(Id)`: the level in force; 0 for an unknown id. `Chosen(Id)`: the index of `ChosenValue[Id]` in
  `Options(Id)`; if it is not among them the index of the entry's `Default`; if that is not among them 0. For
  `display.resolution` the value `desktop` and any value not among the options mean the option of the desktop's
  resolution, and the last option if the desktop's is not listed.
- `Options(Id)`: the entry's `Options`; for `display.resolution`, whose entry registers none, the monitor's modes
  as section 4.5 gives them. Empty for an unknown id.
- `Choose(Id, Level)`: nothing for an unknown id or a level outside the options. Otherwise the option becomes the
  chosen one; if the id is one of the eleven settings of the picture `Machine.By` becomes `Player`; `Save()`; if
  the entry's `When` is `Now`, `Enforce(Id)`.
- `ChoosePreset(Preset)` (in `Presets.cpp`): nothing for `Custom`. Otherwise each of the eleven settings gets
  `PresetValue(Preset, Id)` as its chosen value, `Machine.By` becomes `Player`, one `Save()`, then `Enforce(Id)`
  for those with `When == Now`. `Preset()`: the preset whose eleven values all equal the chosen ones, else
  `Custom`.
- `BeginMatch()` (called by CyberlaneGame when a match's loading starts): if `FrameMs` holds at least 10 frames,
  their figure becomes `LastAverageMs`, `LastP95Ms`, `bLastMeasured` and is saved; `FrameMs` is emptied; then
  `Enforce(Id)` for every id whose chosen level differs from the level in force and whose `When` is `NextMatch`.
- `Enforce(Id)`: the chosen level becomes the level in force; the entry's `Apply(Level)` is called if it is set;
  `OnChanged.Broadcast(Id, Level)`.
- **How a level reaches its module.** The entry's `Apply` function, written in the setting's own file
  (`Private/Settings/<Name>.cpp`), does what is the engine's: console variables, scalability groups,
  `UGameUserSettings` (the column "Applying" of section 4.5). What belongs to a module above this one (the World
  module's counts for `world.weather` and `world.plants`, its tiers for `world.detail` and `world.light`, the
  effect runtime's ceiling for `fx.density`) that module does itself: it reads `Level(Id)` when it builds and
  listens to `OnChanged`. This module calls no module above it.
- `Waiting(When)`: the ids, in the menu's order, whose chosen level differs from the level in force and whose
  `When` is the one asked for (the panel's pending line, section 7).
- `MenuOrder()`: the fifteen ids in the order of section 4.5's table.
- `Hardware()`: `Machine`. `Status()` and `NoteFrame` are `RendererStatus.cpp`'s (section 7): `NoteFrame` appends
  a frame's time in milliseconds to `FrameMs` (at most 240; a time of 0 or above 1000 ms is no frame); `Status`
  gives the figure of `FrameMs` when it holds at least 10 frames, else the last match's.
- When a choice applies: `Now` at once, also inside a match; `NextMatch` at the next `BeginMatch`; `Restart` at
  the next start of the game. Which setting has which is the column "Applies" of section 4.5.

## 3. The quality tiers of the browser client (`C/`)

One setting `worldQuality`: "auto", "high", "medium", "low" (`C/game/render/quality.ts`). The select's label is
"Graphics quality (next match)" and its options are "Automatic", "High · live reflections, shadows and bloom",
"Medium · baked light and reflections", "Low · reduced resolution and simpler streets"
(`C/menu/settingsPanel.ts:8-13, 43`). The tier is fixed when a match is created; a change applies to the next
match.

**Automatic** takes the tier from the renderer's name (`C/game/render/rendererInfo.ts:19-33`), tested in this
order:

| Class | Name matches (case-insensitive) | Hardware | Tier |
|---|---|---|---|
| none | empty name (no WebGL 2) | no | low |
| software | swiftshader, llvmpipe, softpipe, lavapipe, software, "basic render", the word "warp" | no | low |
| mobile | the word "mali", adreno, powervr, "apple a" + digits | yes | medium |
| dedicated | nvidia, geforce, quadro, the words "rtx" or "gtx", "radeon rx", "radeon pro", the word "arc", firepro, the word "titan" | yes | high |
| integrated | intel, "radeon … graphics", "radeon … vega", the words "uhd" or "iris", "hd graphics" | yes | medium |
| hardware | any other name | yes | high |

**What the three tiers switch** (every place in `C/` that reads the tier):

| What | Low | Medium | High | Reference |
|---|---|---|---|---|
| Anisotropic filtering of world textures | 1 | 4 | 16 | `C/game/game.ts:582` |
| Anisotropy of painted ground tiles | 1 | 4 | 4 | `C/game/world/plates/scenery.ts:80` |
| Multisampling of the canvas | off | on | on | `C/game/game.ts:584` |
| Road mirror and its largest size | none | 800 × 450 | 1600 × 900 | `C/game/game.ts:591`, `C/game/render/streetOptics.ts:35-36` |
| Cast shadows of figures, Drones, structures on the road | none | none | on | `C/game/render/streetOptics.ts:48` |
| Rim light on actors | off | on (needs a float colour buffer) | on (same) | `C/game/game.ts:592` |
| Bloom and colour grade pass | none | on | on | `C/game/game.ts:593-595` |
| Bloom: levels, strength, multisamples of its frame | none | 2 levels, 0.15, 0 | 4 levels, 0.20, 4 | `C/game/render/streetBloom.ts:180-225` |
| Depth pass for the heroes' rim (scale 0.75) | off | off | on | `C/game/game.ts:596` |
| Ink outlines on figures, Drones, structures | off | on | on | `C/game/game.ts:625-627` |
| Ability and projectile light on the road; contact patches under what stands on it | off | on | on | `C/game/game.ts:3033, 3489` |
| Atmosphere (rain, steam, distant traffic) | none at all | traffic; rain 480 streaks and 280 splashes; 14 steam puffs per vent group | traffic; rain 1100 and 640; 28 steam puffs; hologram auras; vent steam of the buildings | `C/game/world/atmosphere.ts:45-52, 150, 160`, `C/game/world/plates/scenery.ts:35` |
| Finest building file | low | medium | the generator's full delivery ("ultra") where a building has one, else high | `C/game/world/buildings/detail.ts:8-12`, `lodFiles.ts:13-21` |
| Building file by camera | within 46 m of the camera's focus and with the eye below 30 m: the finest; within 80 m: medium at most; beyond: low | same | same | `C/game/world/buildings/detail.ts:9` |
| Cover planting: plants per bed (factor), spacing, model set | 1.3, 0.42, low | 1.85, 0.42, low | 2.6, 0.32, high | `C/game/world/plates/brushPlan.ts:63-73`, `cover.ts:70` |
| Yards | simple surfaces | full | full | `C/game/worldView.ts:140` |
| Painted ground: surface finish, material detail | simple finish | normal | detailed material | `C/game/world/plates/scenery.ts:18-21` |
| Building foundations | no normal map, simplified material | no normal map | full | `C/game/world/buildings/foundations.ts:47-48` |

**Resolution in `C/`** (`C/game/viewportModel.ts`): the frame is drawn at the display's pixel ratio, at most 2;
on a software renderer at 0.75 of the layout's pixels instead ("three quarters of the resolution"; the HUD stays
sharp).

**Status lines in `C/`** (`C/menu/graphicsPanel.ts:15-46`, `C/game/render/rendererInfo.ts:84-97`): "Drawn by",
"Renderer", "Quality in force" and "Frame time" (in a match) or "Frame time, last match" (in the menu). "Quality
in force" reads tier name ("Low", "Medium", "High") + " (" + one of "chosen automatically for this renderer", "set
by you", "set to " + tier + " for the next match" + ")". `Q/` drops this line (section 7).

## 4. The graphics options of the graphics variant (`Q/`)

`Q/game/render/graphicsOptions.ts`, `Q/game/render/graphicsText.ts`, `Q/game/render/renderPlan.ts`. The
idea behind it: a graphics menu as every game has one; the earlier budgets (60
FPS at 1600 × 900, 40 MB per map, three levels) are void. Tiers are named low, medium, high, ultra everywhere;
ultra is what the generator delivered, nothing thrown away.

### 4.1 The twelve options

In the menu's order. "Applies": now = at once, also in a match; match = with the next match; reload = after the
game is loaded again.

| # | id | Title | Choices (value → label) | Cost line | Applies |
|---|---|---|---|---|---|
| 1 | `models` | "Model quality" | low "Low", medium "Medium", high "High", ultra "Ultra" | "Ultra loads every model as Meshy delivered it: the largest download and the most triangles to draw." | reload |
| 2 | `textures` | "Texture quality" | low "Low (up to 1024 px)", medium "Medium (up to 2048 px)", high "High (up to 4096 px)", ultra "Ultra (as delivered)" | "Graphics memory: each step up keeps four times the texels of the one below." | reload |
| 3 | `shadows` | "Shadows" | off "Off", on "On" | "Figures, Drones and structures cast shadows on the road: one more pass over them every few frames." | now |
| 4 | `reflections` | "Reflections on the wet road" | off "Off", low "Low (800 x 450)", high "High (1600 x 900)", ultra "Ultra (full resolution)" | "The street is drawn a second time from below; Ultra draws that mirror at the full resolution." | now |
| 5 | `effects` | "Effects density" | low "Low", medium "Medium", high "High" | "Rain, steam, light haze, combat light on the road and rim light on the figures: Low leaves them out." | match |
| 6 | `bloom` | "Bloom" | off "Off", on "On" | "The glow of signs and lights: a few passes at reduced size." | now |
| 7 | `grade` | "Colour grade" | off "Off", on "On" | "The night's colour finish: one full-screen pass." | now |
| 8 | `outlines` | "Ink outlines" | off "Off", on "On" | "The outline around figures, Drones and structures: each of them is drawn twice." | match |
| 9 | `antialias` | "Anti-aliasing" | 0 "Off", 2 "MSAA 2x", 4 "MSAA 4x", 8 "MSAA 8x" | "Smooth edges: each step doubles the samples per pixel (with bloom and grade both off, the browser's own)." | match |
| 10 | `anisotropy` | "Anisotropic filtering" | 1 "1x", 2 "2x", 4 "4x", 8 "8x", 16 "16x" | "Sharp roads and walls at a slant: a little texture bandwidth, nearly free on a graphics card." | reload |
| 11 | `renderScale` | "Render scale" | 0.5 "50 %", 0.67 "67 %", 0.75 "75 %", 0.85 "85 %", 1 "100 %", 1.25 "125 %", 1.5 "150 %", 2 "200 %" | "Pixels drawn against the display: 200 % draws four times the pixels of 100 %, 50 % a quarter." | now |
| 12 | `frameLimit` | "Frame limit" | 0 "Off (the display's rate)", 30 "30 FPS", 60 "60 FPS", 120 "120 FPS", 144 "144 FPS", 165 "165 FPS", 240 "240 FPS" | "A lower limit saves power and heat; it never draws faster than the display." | now |

A stored option is checked against its choices; a missing or unknown value takes the fallback's (the High
preset's) (`Q/game/render/graphicsOptions.ts:82-90`).

### 4.2 The four presets

| Option | Low | Medium | High | Ultra |
|---|---|---|---|---|
| models | low | medium | high | ultra |
| textures | low | medium | high | ultra |
| shadows | off | off | on | on |
| reflections | off | low | high | ultra |
| effects | low | medium | high | high |
| bloom | off | on | on | on |
| grade | off | on | on | on |
| outlines | off | on | on | on |
| antialias | 0 | 2 | 4 | 8 |
| anisotropy | 1 | 4 | 16 | 16 |
| renderScale | 0.75 | 1 | 1 | 1 |
| frameLimit | 0 | 0 | 0 | 0 |

The preset shown is the one whose twelve values all match; as soon as one option differs from every preset it is
"Custom". Preset names: "Low", "Medium", "High", "Ultra", "Custom". Before anything is chosen the options are the
High preset's (`Q/game/render/graphicsChoice.ts:19`).

**In the port** (`Private/Presets.cpp`: `PresetValue(Preset, Id)`, `ChoosePreset`, `Preset`). The four presets
as option values of the eleven settings of the picture (section 4.5); each column follows the browser's column
above, with the port's levels where the browser had fewer:

| Setting | Browser option | Low | Medium | High | Ultra |
|---|---|---|---|---|---|
| `world.detail` | `models` | low | medium | high | ultra |
| `world.textures` | `textures` | low | medium | high | ultra |
| `world.shadows` | `shadows` | off | low | high | ultra |
| `world.light` | `reflections` | low | medium | high | ultra |
| `fx.density` | `effects` | low | medium | high | high |
| `world.weather` | none | off | light | full | full |
| `world.plants` | none | on | on | on | on |
| `post.bloom` | `bloom` | off | on | on | on |
| `post.grade` | `grade` | off | on | on | on |
| `post.antialias` | `antialias` | off | taa | tsr | tsr |
| `display.scale` | `renderScale` | 75 | 100 | 100 | 100 |

`display.frameLimit`, `display.mode`, `display.resolution` and `display.vsync` belong to no preset: a preset never changes them, and
they do not count for "Custom". `PresetValue` of one of these four, and of any id for `Custom`, is `NAME_None`.
The preset shown is the one whose eleven values all equal the chosen ones, else "Custom"; the names are those
above. `ChooseByHardware` (section 5) sets a preset through the same table.

### 4.3 The match start

A thirteenth row below the options, a setting of its own (`matchStart`, `Q/game/render/graphicsText.ts:70-74`,
`Q/game/world/buildings/loadOrder.ts`):
- Title "Match start"; choices everything "Load everything first" (default), quick "Start at once".
- Cost line: "Load everything first: the loading screen waits for every model at its quality. At once: the match
  starts on the tier below, and the better models stream in while you play."
- Rule: with "everything" each plot fetches the level it should draw and the loading screen waits for it. With
  "quick" a plot that draws nothing yet fetches the level below the one it should draw (never below the lowest) and
  the match starts once that is drawn; the wanted level is then fetched behind the running match and nothing waits
  for it.
- Applies to the next loading.

### 4.4 What the options switch (the render plan)

`Q/game/render/renderPlan.ts:36-57`. This is what each option must reach in the port; where Unreal has the
feature (Lumen, virtual shadow maps, scalability groups) the option drives that, not a rebuilt pass (README).

| Switched | Rule |
|---|---|
| Multisampling of the output | on when `antialias` > 0 |
| Road mirror | size by `reflections`: off none; low at most 800 × 450; high at most 1600 × 900; ultra the full resolution |
| Cast shadows on the road | `shadows` |
| Bloom, grade | `bloom`, `grade`; their frame has `antialias` samples; their detail follows `effects` |
| Depth pass for the heroes' rim | only with `effects` high |
| Rim light on actors | `effects` not low (and a float colour buffer) |
| Ink outlines | `outlines` |
| Ability and projectile light on the road, contact patches | `effects` not low |
| World models | tier `models`; families without an ultra level (planting, yards) take high at ultra |
| Shader material detail (interiors, wet film, edge finish) | follows `textures`; ultra counts as high |
| Atmosphere (rain, steam, haze) | `effects`, as the three tiers of section 3 |
| Figures and Drones keep their full mesh at every camera distance | only with `models` ultra; below it the distance reduction stays |
| Structures use their reduced version | only with `models` low |
| Largest texture side kept | `textures`: low 1024, medium 2048, high 4096, ultra unlimited (a larger texture is scaled down by width, the height in proportion) |
| Anisotropy | `anisotropy` |
| Pixels drawn | display pixel ratio (at most 2) × `renderScale` |
| Frame limit | `frameLimit` frames per second; 0 follows the display. A frame is skipped while less than (1000 / limit − 0.5) ms have passed since the last one let through; the cadence is held (the next slot is the last plus one interval, or now when more than two intervals have passed) |

Building files by distance (`Q/game/world/buildings/detail.ts`): the level wanted for a plot is the lower of the
`models` tier (low 0, medium 1, high 2, ultra 3) and the camera's: 3 within 46 m of the camera's focus while the
eye is below 30 m, 1 within 80 m, 0 beyond. High and ultra start on the medium file, so that no low shell is
fetched on the way up. Missing tiers fall back: the best installed tier at or below the one asked for, else the
lowest above; a part with one file counts as high.

### 4.5 The fifteen settings of the port

One file each (`Private/Settings/<Name>.cpp`), in the menu's order (`MenuOrder()`). The file registers its id
with `CYBERLANE_REGISTER(Setting, <Name>)`: `Category` = `graphics`, `Label` = the title, `Cost` = the cost
line, `Options` in the order given (the first is level 0), `Default`, `When`, and `Apply` doing what the column
"Applying" says for the level it gets. "Browser option" names the option of section 4.1 a setting takes its
title and wording from; "new" in the last column marks a text the browser did not have. Applies: `Now`,
`NextMatch` or `Restart` (section 2.2).

| id | Browser option | File | Title | Options (value "label") | Default | Cost line | Applies | Applying | Wording |
|---|---|---|---|---|---|---|---|---|---|
| `world.detail` | `models` | `WorldDetail` | "Model quality" | low "Low", medium "Medium", high "High", ultra "Ultra" | high | "Ultra draws every model as Meshy delivered it: the most triangles to draw." | `NextMatch` | `r.Nanite.MaxPixelsPerEdge` = 4, 2, 1.5, 1; the texture tier's cap and the fallback meshes are the World module's | cost line shortened (no download) |
| `world.textures` | `textures` | `WorldTextures` | "Texture quality" | low "Low (up to 1024 px)", medium "Medium (up to 2048 px)", high "High (up to 4096 px)", ultra "Ultra (as delivered)" | high | "Graphics memory: each step up keeps four times the texels of the one below." | `Now` | `sg.TextureQuality` = 0, 1, 2, 3; `r.MaxAnisotropy` = 1, 4, 16, 16 | browser's |
| `world.shadows` | `shadows` | `WorldShadows` | "Shadows" | off "Off", low "Low", high "High", ultra "Ultra" | high | "Shadows of figures, Drones, structures and the street: each step up draws them finer and farther." | `Now` | `sg.ShadowQuality` = 0, 1, 2, 3; `r.ShadowQuality` = 0 at off, 5 otherwise | cost line new |
| `world.light` | `reflections` | `WorldLight` | "Lighting and reflections" | low "Low (no reflections)", medium "Medium (screen space)", high "High (Lumen)", ultra "Ultra (Lumen, ray traced)" | high | "Light between the street's surfaces and the mirror of the wet road: the largest share of graphics time." | `Now` | `sg.GlobalIlluminationQuality` and `sg.ReflectionQuality` = 0, 1, 3, 3; `r.DynamicGlobalIlluminationMethod` = 0, 2, 1, 1; `r.ReflectionMethod` = 0, 2, 1, 1; `r.Lumen.HardwareRayTracing` = 0, 0, 0, 1 | title, labels and cost line new |
| `fx.density` | `effects` | `FxDensity` | "Effects density" | low "Low", medium "Medium", high "High" | high | "Sparks, trails and bursts of the fight: Low draws six in ten, Medium eight in ten." | `NextMatch` | `sg.EffectsQuality` = 1, 2, 3; the budget ceiling 0.6, 0.8, 1 is the effect runtime's | cost line new |
| `world.weather` | none | `WorldWeather` | "Weather" | off "Off", light "Light", full "Full" | full | "Rain and steam: a small cost per frame." | `NextMatch` | nothing of the engine's: the World module reads the level (off: none; light: 480 drops, 280 splashes, 14 steam puffs per vent group; full: 1,100, 640, 28) | title new; the rest is the port's own |
| `world.plants` | none | `WorldPlants` | "Plants" | off "Off", on "On" | on | "Planters and trees: more to draw." | `NextMatch` | nothing of the engine's: the World module reads the level (off: no crowns and no trees, the beds stay; on: 2.6 crowns per m²) | title new; the rest is the port's own |
| `post.bloom` | `bloom` | `PostBloom` | "Bloom" | off "Off", on "On" | on | "The glow of signs and lights: a few passes at reduced size." | `Now` | `r.BloomQuality` = 0, 5 | browser's |
| `post.grade` | `grade` | `PostGrade` | "Colour grade" | off "Off", on "On" | on | "The night's colour finish: one full-screen pass." | `Now` | nothing of the engine's: the World module's post-process volume reads the level (off: its grade's blend weight 0) | browser's |
| `post.antialias` | `antialias` | `PostAntialias` | "Anti-aliasing" | off "Off", taa "TAA", tsr "TSR" | tsr | "Smooth edges: TAA blends frames, TSR also rebuilds a lower render scale." | `Now` | `r.AntiAliasingMethod` = 0, 2, 4 | labels and cost line new |
| `display.scale` | `renderScale` | `DisplayScale` | "Render scale" | 50 "50 %", 67 "67 %", 75 "75 %", 85 "85 %", 100 "100 %" | 100 | "Pixels drawn against the display: 50 % draws a quarter of the pixels of 100 %." | `Now` | `r.ScreenPercentage` = 50, 67, 75, 85, 100 | cost line shortened (no values above 100 %) |
| `display.frameLimit` | `frameLimit` | `DisplayFrameLimit` | "Frame limit" | 0 "Off", then every whole number from 30 to 500; the menu offers a field to type it into (`bNumber`), empty is 0, text that is no number changes nothing | 0 | "Frames per second, 30 to 500; empty for no limit. A lower limit saves power and heat." | `Now` | `t.MaxFPS` = the value (0 = no limit); with vertical sync on Linux the display's rate when that is lower (`FramePacing.cpp`) | any number instead of six steps; no part of a preset |
| `display.mode` | none | `DisplayMode` | "Display mode" | windowed "Windowed", borderless "Borderless", fullscreen "Fullscreen" | fullscreen | none (empty) | `Now` | `UGameUserSettings::SetFullscreenMode` (`EWindowMode::Windowed`, `WindowedFullscreen`, `Fullscreen`), then `ApplyResolutionSettings(false)` and `SaveSettings()`; on Linux the engine shows both full-screen modes as a full-screen window of the desktop's size (SDL's desktop full screen, the screen's mode is never changed) | title new; the rest is the port's own; the default is full screen (it was borderless) |
| `display.resolution` | none | `DisplayResolution` | "Resolution" | the monitor's modes, see below | `desktop` | "More pixels cost graphics time in proportion." | `Now` | `UGameUserSettings::SetScreenResolution` of the option, then `ApplyResolutionSettings(false)` and `SaveSettings()`; in the mode borderless the engine draws at the desktop's resolution whatever is chosen | title new; the rest is the port's own |
| `display.vsync` | none | `DisplayVsync` | "Vertical sync" | off "Off", on "On" | on | "On: no tearing, never faster than the display. Off: lower delay, tearing possible." | `Now` | `r.VSync` and `UGameUserSettings::SetVSyncEnabled`; on Linux the rate of the window's display as a frame limit (60 where it is not known: a display that does not say, the editor), because the engine's Vulkan pacer there always holds 60 (`r.Vulkan.CPURHIThreadFramePacer=0` in `Config/Linux/LinuxEngine.ini`) | title new; the rest is the port's own |

- **`display.resolution`'s options** are not registered (its entry's `Options` is empty): `Options("display.resolution")`
  asks `UKismetSystemLibrary::GetSupportedFullscreenResolutions` and gives one option per mode, ascending by width
  then height: value `<w>x<h>` (`2560x1440`), label "<w> × <h>" ("2560 × 1440"). The default `desktop` is no
  option: it stands for the mode of the desktop's resolution (`FDisplayMetrics`: the primary display's width and
  height), see `Chosen` in section 2.2. Its `Apply` reads the same list for the level it gets.
- **Console variables** are set with `IConsoleManager::Get().FindConsoleVariable(name)->Set(value, ECVF_SetByGameSetting)`;
  the numbers per level are given in the order of the options. Which engine switches a level sets is a free
  field (Settings.md, section 1): the numbers here are the start, to be corrected by the measurements.
- A setting whose "Applying" is another module's registers `Apply` empty; its level reaches that module through
  `Level(Id)` and `OnChanged` (section 2.2).
- The browser's `outlines` and `anisotropy` have no setting (dropped; folded into `world.textures`), and
  `matchStart` (section 4.3) has none: nothing is downloaded.

## 5. The first start: the hardware chooses

`Q/main.ts` (start), `Q/game/render/gpuProbe.ts`, `Q/game/render/graphicsChoice.ts`,
`C/game/render/rendererInfo.ts`.

**The stored choice**: `graphics = { options, by, adapter, score }` with `by` one of "unset", "hardware",
"player"; `adapter` the renderer's name the hardware chose for; `score` the measurement or none.

**When it measures** (`needsMeasure`): at the first start (`by` is "unset"), and again when the choice is still
the hardware's and the adapter's name differs from the stored one (a new graphics card). It runs when the game
first opens, before the menu is drawn, because the preset must be known before models are fetched; it takes about
0.1 to 0.2 s. The result is stored at once.

**The probe** (browser): on a surface of 1920 × 1080 that is never shown, without multisampling and without a
depth buffer, a grid of 400 × 300 quads (240,000 triangles of a few pixels each) covering the whole frame is drawn
again and again; each pixel runs 96 rounds of shading arithmetic. The first pass (compiling, uploading) is not
counted. Then passes are drawn in groups of 4, each group followed by reading one pixel back (so that the work is
really done), until 180 ms have passed or 400 passes are drawn. Score = passes per second × (1920 × 1080) /
(pixels of the player's display), the display's pixels being width × height × min(pixel ratio, 2). No score when
the pass cannot run or reports an error.

**Thresholds** (`PRESET_SCORES`): Ultra from 250, High from 90, Medium from 25, below that Low.

**Rules** (`hardwarePreset`), in this order:
1. A renderer that is no graphics chip (class none or software of section 3's table) gets Low and is not
   measured.
2. No score (the probe could not run): the preset of the renderer's class (mobile and integrated Medium, dedicated
   and other hardware High).
3. Otherwise the preset by score.
4. A mobile chip never gets more than Medium, whatever it scored ("a phone's chip can draw a small screen fast for
   a moment, but not for a match").

**Never overriding a player's choice.** Any change in the graphics menu (a preset or a single option) makes the
choice the player's (`by: "player"`); adapter and score stay as recorded. Nothing measures or changes it again,
also not with a new graphics card.

**Migration of the old value** (`parseChoice`): a stored `graphics` with `by` "hardware" or "player" is taken, its
options checked one by one against High. Without one, the old single setting `worldQuality` is looked at: "low",
"medium" or "high" set there by hand becomes the player's choice of that preset (adapter empty, no score); "auto"
or nothing leaves the choice unset, so the hardware chooses at this start.

**Measured** (an RTX 5090 on a machine with other load, five runs each): Firefox
headless 3,008 to 6,452 passes per second at 1920 × 1080, a score of 1,259 to 2,701 at 3440 × 1440; Chromium on
Vulkan 3,033 to 3,795 and 1,269 to 1,589. Estimates for other cards, not measured on them: an RTX 4070 lands at
Ultra, an RTX 3060 at High, Iris Xe at Medium, UHD 620 at Low.

**In the port** (`Private/HardwareChoice.cpp`: `ChooseByHardware`, `Hardware`; Settings.md, section 3, is the
design). The module keeps the record of section 2.1 (the chosen values, `By`, the adapter, the engine's CPU and
GPU index in place of the score), measures with the engine's benchmark in place of the probe, and keeps "never
over the player" and "again only for a new adapter while the hardware's choice stands" (`Initialize`, section
2.2). Nothing is migrated. `ChooseByHardware` sets the eleven settings of the picture to a preset's values
(section 4.2), `Machine.By` to `Hardware`, `Machine.Adapter` to `GRHIAdapterName`, the two indices and
`bRayTracing`, and saves; it enforces nothing itself. The adapter's name comes from the engine, and a software
adapter is the engine's software rasteriser (WARP and its kin; the name patterns of section 3 are the browser's).
The thresholds 250, 90 and 25 belong to the browser's probe: the thresholds from the engine's indices to the
presets are set against measurements on known cards (see "Not determinable"; until then the engine's own
mapping, Settings.md, section 6).

## 6. The limit on ultra models per frame

`Q/game/world/buildings/tierBudget.ts`. The top level of a building is the generator's full delivery, about
290,000 triangles each, and the match camera can see twenty and more plots.

- Budget: at most **3,000,000 triangles** of top-level building models per frame.
- A top-level model that has not arrived yet counts as **300,000** triangles.
- Rule: the plots are taken nearest first. A plot that wants the top level gets it while the sum of the top-level
  triangles spent so far plus its own stays within the budget; otherwise it draws the level below (high). A plot
  that wants less than the top level, or whose top level is no other file than the one below, is not counted and
  draws what it wants.
- Only with model quality Ultra, and only for plots within 46 m of the camera's focus with the eye below 30 m
  (section 4.4).
- `?ultraBudget=off` lifted the limit for measuring.

Measured at 3440 × 1440 (triangles per frame over all passes; GPU time per frame):

| Camera | High | Ultra, bounded | Ultra, unbounded |
|---|---|---|---|
| Own base, default zoom | 1.19 M, 1.9 ms | 6.40 M, 2.2 ms | 6.40 M, 2.5 ms |
| Own base, zoomed out to 33 m | 1.64 M, 1.8 ms | 7.63 M, 2.8 ms | 11.30 M, 3.2 ms |
| Middle lane, zoomed out | 3.42 M, 1.8 ms | 9.55 M, 3.1 ms | 25.36 M, 5.5 ms |

In Unreal the full deliveries are Nanite meshes (README: what Unreal has is used); whether a per-frame count is
still needed there is for the World design. The numbers above are the bound of the browser.

## 7. The graphics panel

`Q/menu/graphicsMenu.ts`, `Q/menu/graphicsPanel.ts`, `Q/ui/graphics.css`. Shown as the Graphics tile of the main
menu (its head shows the preset's name and follows every change) and as the fold "Graphics" of the in-match menu.
Sizes and colours of the rows are in `ui/menus.md` (GraphicsPanel).

Top to bottom:
1. **Preset** row: title "Preset"; select with "Ultra", "High", "Medium", "Low" in this order, and "Custom" as a
   fifth entry only while the options are custom. Choosing a tier sets all twelve options to that preset and makes
   the choice the player's.
2. **Who chose**: preset name + ", set by you"; or preset name + ", chosen for this machine at the first start" +
   (when a score exists) " (measured " + the score rounded to a whole number + ")"; or the preset name alone while
   unset.
3. **The twelve option rows** of 4.1: title, select, cost line. Changing one makes the choice the player's and
   applies what applies now.
4. **The match start row** of 4.3.
5. **Download line**: "At " + preset name of the model quality + " model quality: " + per map: map name + " " +
   size + (when measured) " (its buildings take " + size + " of graphics memory)", the maps joined by ", ", then
   "; kept by the browser after the first time"; or "… model quality: not measured" when no map has a size. Sizes:
   from 1 GB up with two decimals and "GB", below as whole "MB". Map names "District", "Backstreet". The sizes in
   `Q/` (its `art/quality.json`, bytes):

   | Map | Low | Medium | High | Ultra |
   |---|---|---|---|---|
   | District, download | 337,509,426 | 363,644,788 | 448,593,924 | 1,225,466,764 |
   | Backstreet, download | 89,663,446 | 110,712,620 | 183,582,616 | 827,455,040 |
   | District, buildings' graphics memory | 76,242,746 | 316,690,941 | 2,162,335,280 | 5,059,975,652 |
   | Backstreet, buildings' graphics memory | 64,559,514 | 270,386,198 | 1,812,068,282 | 4,193,602,722 |

6. **Pending line**: "After a reload: " + the titles of the changed options that wait for a reload, joined by
   ", " + "." and "With the next match: " + the titles of those that wait for the next match + "." (the second
   only inside a match, compared with what the match started with), joined by a space; when nothing waits:
   "Everything chosen is drawn now."
7. **"Reload now"** button: main menu only, shown only while something waits for a reload.
8. **Kept downloads**: one of "This browser keeps no downloads between starts here: every start downloads the
   models."; "Nothing kept yet: the first match downloads its models and keeps them here."; size + " in " + n +
   " files kept on this machine" + ("; the browser keeps them" or "; the browser may clear them when space runs
   low") + ".". Buttons "Keep them permanently" (only while the browser may clear them) and "Clear kept downloads"
   (only when files are kept).
9. **Adapter lines** (three name and value pairs): "Drawn by": one of "No WebGL: nothing can be drawn", "Software
   renderer: drawn on the CPU", "GPU (mobile chip)", "GPU (integrated graphics)", "GPU (graphics card)", "GPU"; in
   the warning colour and bold when no graphics chip draws. "Adapter": the renderer's name without the browser's
   wrapper, or "none". "Frame time" (in a match, refreshed every 500 ms) or "Frame time, last match" (menu):
   average with one decimal + " ms (" + whole frames per second + " FPS), 95 % under " + the 95th percentile with
   one decimal + " ms"; "not measured yet" when there is none.

**The frame-time figure** (`C/game/render/rendererInfo.ts:119-147`): the last 240 frame times; a gap of 0 or of
more than 1000 ms (a pause) is not a frame; no figure before 10 frames; average = mean; the 95th percentile = the
value at index floor(count × 0.95) of the sorted times. The last match's figure is kept for the menu.

**The software notice** (`C/game/render/rendererInfo.ts:99-116`, `C/menu/graphicsPanel.ts:49-62`): a panel above
the shelf of tiles (border 1 px in the warning colour, padding 12 px, 12 px text) shown when no graphics chip
draws, until "Understood" is pressed; it is remembered per renderer name and shown again for another one.
- Title (warning colour, 14 px, bold): "The game is drawn on the CPU (" + renderer name + "), not on a graphics
  chip. It runs, at low quality and a low frame rate."; without any renderer: "This browser offers no WebGL, so
  the match cannot be drawn."
- Three numbered steps (secondary ink): "Turn on hardware acceleration in the browser's settings (Chrome and Edge:
  System, "Use graphics acceleration when available"; Firefox: General, Performance) and restart the browser.";
  "Open chrome://gpu (Firefox: about:support) and look at what it says about WebGL; a blocked or missing graphics
  driver shows there."; "Install or update the graphics driver. On a laptop with two graphics chips, let the
  browser use the dedicated one (system graphics settings)."
- Button "Understood".

**What changes in a native client.**
- "After a reload" becomes "After a restart" and "Reload now" becomes "Restart now" (UI.md, section 5). No
  setting of section 4.5 needs a restart as designed, so the line and the button show only if a later setting
  registers `Restart`; what waits is `Waiting(ECyberlaneApply::Restart)` and `Waiting(ECyberlaneApply::NextMatch)`
  with the titles of section 4.5. The rule "say what waits" stays.
- The rows are the fifteen settings of section 4.5 in `MenuOrder()`, each with title, select and cost line (none
  for `display.mode`); the match start row of 4.3 is gone. A setting that is a number (`bNumber`: `display.frameLimit`)
  has a field to type it into in place of the select.
- The adapter lines come from `Status()`: "Adapter" = `Adapter`, the frame-time figure from `AverageMs`,
  `P95Ms`, `bMeasured`; a software adapter is `bSoftware`.
- The download line's "kept by the browser after the first time", the whole kept-downloads block with its two
  buttons, and the match start's word "download" describe the browser's delivery. A native client has its models
  installed: the block has no place; the download line can only state installed size and graphics memory.
- The notice's title speaks of "this browser" and its first two steps are browser instructions; only the third
  step (the driver, the dedicated chip) applies natively.
- "No WebGL" has no counterpart.
- Fullscreen: the browser's F11 and the in-match button "Fullscreen (F11)" / "Exit fullscreen" toggle fullscreen
  for the match view (`C/game/input.ts:103-106`). In the port fullscreen and the window mode are this module's
  (UI.md section 4).

## 8. Key bindings

`C/keybindings.ts`, `C/menu/keyPanelModel.ts`. Keys are named by their position on the keyboard, so QWERTZ and
QWERTY players press the same physical keys. Only plain keys and Shift.

### 8.1 Defaults

| Action | Default key (position code) | Held | Title in the key list |
|---|---|---|---|
| attackMove | KeyA | | "Attack-move (then click)" |
| stop | KeyS | | "Stop" |
| program1 … program6 | KeyQ, KeyW, KeyE, KeyR, KeyD, KeyF | | "Program slot 1" … "Program slot 6" |
| program7 … program12 | Digit1, Digit2, Digit3, Digit4, Digit5, Digit6 | | "Program slot 7" … "Program slot 12" |
| program13 … program18 | Shift + KeyQ, KeyW, KeyE, KeyR, KeyD, KeyF | | no row ("Program slot 1 with Shift" … "6 with Shift") |
| program19 … program24 | Shift + Digit1 … Digit6 | | no row ("Program slot 7 with Shift" … "12 with Shift") |
| shop | KeyP | | "Shop" |
| uplink | KeyB | | "Uplink to base" |
| scoreboard | Tab | yes | "Scoreboard (hold)" |
| cameraCenter | Space | yes | "Camera on your Operative (hold)" |
| cameraLock | KeyY | | "Camera lock" |
| panUp | ArrowUp | yes | "Camera up" |
| panDown | ArrowDown | yes | "Camera down" |
| panLeft | ArrowLeft | yes | "Camera left" |
| panRight | ArrowRight | yes | "Camera right" |
| pauseScripts | KeyX | | "Pause or resume your script" |
| menu | Escape | | "Cancel / settings" |

24 Program slots; the list shows 25 rows in this order: attackMove, stop, program1 to program12, shop, uplink,
scoreboard, cameraCenter, cameraLock, panUp, panDown, panLeft, panRight, pauseScripts, menu.

### 8.2 Matching a key press

- A press with Ctrl, Alt or the system key held is no action.
- The action bound to exactly this key and Shift state is taken.
- If there is none: a held action (scoreboard, cameraCenter, the four pans) bound to the plain key also matches
  while Shift is down.
- Game keys are ignored while a text field has the focus (UI.md section 2).
- A key of the running script comes before the game's own binding of the same key (`C/game/input.ts:109-117`).
- F11 is fullscreen and reaches no action.

### 8.3 Rebinding

- Clicking an action's key in the list waits for the next key press ("Press a key"); the press is taken before
  the match sees it.
- Escape ends the wait without a change.
- **Refused keys** (the wait goes on): a press with Ctrl, Alt or the system key; a modifier alone (Shift, Control,
  Alt, Meta, OS, left or right); CapsLock; F11; a key without a position code.
- Shift + key becomes a Shift binding for every action except the Program slots, which take the plain key (Shift
  is their second layer).
- **Swap**: if another action held the new key (same key, same Shift state), that action gets the key the
  rebound action had before. Nothing is ever left without a key.
- **Second layer follows**: binding a slot of the first layer (1 to 12) to a plain key gives its twin (slot + 12)
  the same key with Shift, by the same swap rule.
- Stored at once: only the bindings that differ from the defaults (key `cyberlane.bindings.v1`). When loading, an
  entry is taken if its action exists and its key is a text; everything else is the default.
- "Reset keys" restores all defaults and the script's own keys.
- Since Escape always ends the wait, Escape can be bound to nothing by the list, and "Cancel / settings" can be
  moved away from Escape but not back except by "Reset keys".

### 8.4 Labels of keys

In the browser: the letter the key carries on the player's keyboard layout, in upper case, where the platform
tells it; otherwise from the position code: "KeyQ" → "Q", "Digit1" → "1", "ArrowUp" → "Up", "Escape" → "Esc", any
other code as it is. With Shift: "Shift+" + label. In the port the label always comes from the position code
(`ui/tokens.md`, section KeyMap: `CyberlaneKeyMap::Label`). Captions inside a
running match follow at the next match (the list's note says so).

### 8.5 In the port

`view::Settings` lists each action as a `Setting` of kind `Key` (`key`, `shift`); a taken key goes out as
`KeyBind{action, key, shift}`, the reset as `KeysReset`. Keys become intents in CyberlaneGame (`Game.md`, section
6: `Input/Bindings`); `UI/Common/KeyMap.cpp` gives a code's label and the code of a pressed key. These settings
are the client's: `CyberlaneSettings` neither stores nor applies them (section 2). Open in `ui/menus.md`
(KeyPanel, "Missing in the view"): no model for a script's keys.

## Fixed and free

**Fixed:** ids, defaults, ranges and labels of every setting; the twelve options with their choices, labels and
cost lines; the four presets; the rules of the first start (software and mobile, never over the player, measured
again only for a new adapter while the hardware's choice stands, migration of the old tier); what "applies now"
must mean for shadows, reflections, bloom, grade, render scale and frame limit (in force at once, also in a
match); the key defaults and the rebinding rules; the panel's order and strings where they are not the browser's
own matter (section 7's last list).

**Free:** how an option reaches the picture (Unreal's scalability groups, Lumen, virtual shadow maps, Nanite, the
engine's frame limit and screen percentage); the native probe and its thresholds; whether model and texture
quality need a restart.

## Not determinable

- not determinable from the code: the score thresholds for a native probe (250, 90 and 25 are reference passes of
  the browser's probe; the estimates for other cards are unmeasured).
- not determinable from the code: where `quickCast` takes effect (it is stored with default on; no code in `C/`
  reads it and no panel shows it).
- not determinable from the code: a control for `cameraLocked`. It is read at a match's start and no panel sets
  it; the camera-lock key toggles the lock for the running match only, shows the toast "Camera locked" or "Camera
  free", and does not write the setting (`C/game/game.ts:1974-1977`).
- not determinable from the code: the native wording of the software notice, of "After a reload" and of the
  download line.
- not determinable from the code: the size of the shadow map as an option (the shadow map has one size,
  4096).
- not determinable from the code: the adapter name patterns for a native client (the patterns of section 3 match
  browser renderer strings).
- not determinable from the code: whether the per-frame limit on full-delivery models is needed with Nanite.
- fullscreen and window mode: the browser has only the F11 toggle; `display.mode`, `display.resolution` and
  `display.vsync` of section 4.5 are the port's own.
- not determinable from the code: the engine's console variables and numbers per level (section 4.5, "Applying")
  are a start and unmeasured; the titles and cost lines marked "new" there are the port's wording, not the
  browser's.
