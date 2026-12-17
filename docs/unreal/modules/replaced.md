# Browser files a module replaces that no design named

The sorting of the browser client (`port/client/sort.ts`) found 65 files and five style sheets that are replaced
by an Unreal module while no design named them. This file says for each what it does and where it went: (a) an
existing file of a design answers to it, (b) a new file is needed, (c) nothing replaces it, with the reason. It is
an index for whoever asks "where did this file go"; it defines no file. **Where this file and a design's own
tables disagree, the design holds.** For World the designs were made exact in the same step (`World.md`, sections
1, 2, 3 and 5); for Figures see `Figures.md` 9.1; the Fx and UI rows are not yet in `Fx.md`, `UI.md` or their
sheets, and the notes say what would have to be added there.

The Unreal file names are the designs' (the plan); where the tree as built holds a responsibility in a file of
another name, the design of the module says so. Paths are below `packages/client/src/`. `:n` is a line of the browser file. Lines are counted with `wc -l`.

| Module | (a) existing file | (b) new file | (c) nothing |
|---|---|---|---|
| World (26) | 11 | 1 | 14 |
| Figures (1) | | | 1 |
| Fx (16) | 4 | | 12 |
| UI (22) | 15 | | 7 |
| style sheets (5) | 4 | | 1 |

## World

| Browser file | Lines | What it does | Replaced by | Note |
|---|---|---|---|---|
| `game/mapmesh.ts` | 55 | the graybox ground: one plane over the map with the lane texture every 9 m (`:42`), ground that is not walkable at 42 % (`:43`); owns the fog texture (`:19-22`); `WALL_HEIGHT = 0.8` (`:8`) | (a) `FogOfWarLayer.cpp` for the fog texture (one byte per cell, linear filter); the plane: (c) | the plane is hidden as soon as the kit is drawn (`game/game.ts:3707, 3956`), `GroundLayer.cpp` draws the real ground; no importer of `WALL_HEIGHT` was found |
| `game/world/assetUrl.ts` | 7 | the URL of a picture `art/world/gen/<name>.webp` | (c) | the import brings the textures; the names it knows (`:3`) are the shops' pictures and road, paving, roof, hedge, plant, service, tenement, skyline, grate, manhole |
| `game/world/atmosphere/hash.ts` | 5 | a number in 0..1 from a number: fract(sin(127.1 n + 311.7) × 43758.5453) (`:3`) | (a) `native/client/world/` (the lamps' and vents' plans) where it decides a fact (a vent is warm above 0.45, `atmosphere.ts:142`); `SteamLayer.cpp` for the puffs' seeds (free) | sin-based: the rule for `Math.sin` in a seed applies (`World.md`, section 2). Its other uses (glow radius 0.42 + 0.24 × hash of a bollard, cone seeds: `atmosphere.ts:79-119`) fed glow cards and cones, which are not built |
| `game/world/atmosphere/holoAuras.ts` | 107 | at the highest quality (`atmosphere.ts:161`) a glowing card before each sign of `SIGN_GLOW_RGB`: 2.95 × 1.55 m, blades 1.15 × 2.55 m (`:39-40`), 0.14 m before the sign (`:41`); alpha 0.13 in the picture and 0.80 in the road's mirror (`:87`) | (c) | glow cards and the planar mirror are not built again; signs light the wet road through Lumen. Its motion (scan 0.88 ± 0.12 at 5.2 rad/s, pulse 0.92 ± 0.08 at 2.1 rad/s, `:82-83`) is faster than the approved hum of signs (`World.md` 5.1), which holds |
| `game/world/buildings/windowCatalog.json` | 36 | per building kind (34 kinds) its spans and its lit windows: place, size, colour, power, facing | (c) | data for the baked window reflections (`windowReflections.ts:239`) and a dropped test survey; windows light through their delivered emissive maps. If a still shows fronts that light too little, this is the data for window lights (`view::LampKind` has no window kind today) |
| `game/world/buildings/windowSockets.ts` | 46 | scales the catalogue's windows to a placed building with the same uniform fit as the mesh (`:39`) | (c) | as above; for objective landmarks it takes the lamps of `objectiveLandmarks.ts` (translated) instead of the catalogue (`:17-22`) |
| `game/world/exchangeLights.ts` | 7 | places `fixtures/inset-beacon.glb` at the exchange's guide points with `GUIDE_BOX` (`:5-6`) | (a) `PlacedModelsLayer.cpp` | they are `view::Placed` of family `guide` |
| `game/world/exchangePaint.ts` | 43 | the exchange mark from the paint sheet, lifted gold, kept in fog | (a) `MarkingsLayer.cpp` (`MarkKind::ExchangeMark`) | numbers in `World.md` 5.4. The mark's alpha is its opacity × 0.94 (`:35`); 5.4 gives opacity 0.95 and a gold #ffd34d, which is not in this file: the mark's colours are the sheet's |
| `game/world/installedFixture.ts` | 97 | loads one fixture model and draws it at many sites through the buildings' mesh code; culls with a margin of 8 m (`:19`) or 0.5 m (`:24`); a reduced copy for shadow and mirror passes | (a) `PlacedModelsLayer.cpp` (install `Box`) for the fit; the rest (c) | culling, shadow meshes and loading are the engine's |
| `game/world/kitNearField.ts` | 17 | 14 m (`:11`): nearer than that a repeating street piece drew at its full mesh, beyond at the reduced one | (c) | Nanite draws the delivered mesh; `CyberlaneAssets::TierFor` picks the tier by the setting only |
| `game/world/kitOutlines.ts` | 75 | merges the outline hulls of static kit pieces into one mesh per tile | (c) | the ink outline of the toon shader is not built again |
| `game/world/lettering.ts` | 49 | the road's texts as one mesh of glyph quads from `enamel/type.webp` | (a) `MarkingsLayer.cpp` (`MarkKind::Text`) | numbers in `World.md` 5.4 |
| `game/world/markings.ts` | 36 | paints every road print except the exchange into one texture of 16 px per metre (`:8`) from `enamel/paint.webp` | (a) `MarkingsLayer.cpp`; where the ground material carries baked markings, `Build/bake_ground_map.py` | cells and order of the sheet in `World.md` 5.4 |
| `game/world/packedInstances.ts` | 95 | packs the instances of visible cells into one instanced mesh, repacking when the visible set changes | (c) | instanced static meshes and the engine's culling |
| `game/world/paint.ts` | 10 | a 2D canvas to paint on | (c) | a helper of the page |
| `game/world/plates/faceSource.ts` | 1 | two constants (plate 0, deck 3) for the painted plates' geometry | (c) | painted ground plates are not built again |
| `game/world/plates/layout.ts` | 46 | the grid of painted ground plates: 43.2 m wide (`:3`), pitch 52° (`:4`), stride 0.75 (`:6`) | (c) | painted ground plates are not built again. `PITCH` is also read by the baked window reflections; the camera's own pitch is CyberlaneGame's |
| `game/world/plates/specimens.ts` | 91 | draws the crowns of the brush beds per species: fit, wind, leaf lift, fog | (a) `BrushLayer.cpp` | numbers in `World.md` 5.6 |
| `game/world/plates/steam.ts` | 52 | a plume above each kitchen flue of `bao` and `bao-corner`, shown while that building is loaded (`:50`) | (a) `SteamLayer.cpp` | numbers in `World.md` 5.6; `view::Vent` has no height: it is a field to add to the view |
| `game/world/plates/surfaceFinish.ts` | 20 | two repeating textures (`finishes/pavement-grain.webp`, `footway.webp`) for the painted plates, anisotropy 4, or 1 at low (`:8`) | (c) | painted ground plates are not built again |
| `game/world/shopInteriors.ts` | 39 | the rooms behind the glazing of six shop fronts: two textures, the pane's box and the room's depth per front (`:18-23`) | (b) `Private/Layers/ShopInteriorsLayer.cpp` [21] with the material `M_ShopInterior` | `World.md` 5.11 has the table and the shader's numbers (`kitShader.ts:333-367`). Whether the fronts as delivered now still need it cannot be told from the code |
| `game/world/sky.ts` | 42 | a sky from `skyline.webp` with a mist gradient | (c) | no file of the browser client imports it; the background is `World.md` 5.1's |
| `game/world/streamTexture.ts` | 27 | a texture that shows a flat coat until its picture has arrived | (c) | nothing is fetched while playing |
| `game/world/streetLamps.ts` | 9 | places `fixtures/quay-lantern-<tier>.glb` at the lamp sites; at ultra the low file for shadow and mirror (`:8`) | (a) `PlacedModelsLayer.cpp`, `CyberlaneAssets::TierFor` | they are `view::Placed` of family `lantern` |
| `game/world/structureShader.ts` | 176 | the material and the outline of Nodes, Gates and Cores: light mask (red high = team light, red middle = core light, green = sequenced light lit while blue ≤ level, `:63-66`), unlit lamp glass (`:62`), white core of lit texels 0.25 (`:101`), drawn two-sided (`:117`) | (a) CyberlaneFigures: `Bodies/StructureBody.{h,cpp}` | `Figures.md` section 7 has the masks and the parameters `Level`, `LedPower`, `SeqPower`, `CorePower`; it does not say that the armour is drawn two-sided ("open shells once they come off", `:116`) nor the mask's thresholds (team light from red 0.62–0.8, core light red 0.2–0.4, sequenced green 0.25–0.6) |
| `game/worldShaders.ts` | 4 | re-exports the world's shader files | (c) | a list of names |

## Figures

| Browser file | Lines | What it does | Replaced by | Note |
|---|---|---|---|---|
| `game/heroMaps.ts` | 102 | loads the ramp, face and hair maps of the browser's figure shader per figure and supplies neutral ones | (c) | the figure shader and its ramp are not built again: `Figures.md` 9.1 |

## Fx

Six of these files are a figure's shading and three are clip timings: they lie in the kits' directories and belong
to CyberlaneFigures.

| Browser file | Lines | What it does | Replaced by | Note |
|---|---|---|---|---|
| `game/figureFx/uplinkRenderer.ts` | 181 | the Uplink's ring and column for a figure without a kit: channel ring of radius 1.40 (enemy 1.48) and a column 5.2 m high (`:148-150`), break, depart and arrive bursts (`:158-166`) | (c) | it skips every figure that has a kit (`:146, 155`) and all ten have one; `Fx.md` section 7 lists "the shared Uplink rings" as not built, without the file's name |
| `game/figureFx/uplinkShader.ts` | 226 | the shaders of those rings and columns | (c) | as above |
| `game/haloFx/heroRender.ts` | 49 | HALO's styles on the browser's figure shader: ramp row, highlight, rim, outline and team-light scale per part | (c) | `Figures.md` section 1 does not build that shader. Kept as intent: collar piping × 1.5 as the largest lit shape from above (`:21-22`), outline tint cobalt #141c52 (`:6`), bounce #3f6bff (`:46`) |
| `game/heroFx/heroKit.ts` | 123 | the interface of a kit: its hooks per beat, its pools, what it replaces of the shared effects, the stage it keeps per match | (a) `Public/CyberlaneKitRegistry.h`, `CyberlaneAbilityRegistry.h`, `CyberlaneFxPoolRegistry.h`, `Runtime/BeatDispatch.cpp` | the hooks are the beats of `Fx.md` section 4; `HeroPoolSpec` (`:13-24`) is `FCyberlaneFxPoolEntry`; the five replaceable shared effects (`:113-123`: shot bolt, hand trails, respawn column, basic impact, telegraph fill) are `Replaces`; the budget in 0.45..1 (`:102`) is `Budget()`. A kit's stage (`:97, 106-110`: objects of its own, stepped every frame, reporting how many are alive for the budget) has no declaration in section 5; the beat `figure` and the kit's own files stand for it |
| `game/hushFx/attackSync.ts` | 15 | HUSH's clip timings: fire 0.20 s (`:5`), hit 0.25 s (`:7`), wind-up leads equal to them (`:9, 11`), trail lead 0.10 s (`:13`), release tolerance 0.008 s (`:15`) | (a) CyberlaneFigures: `Operatives/Hush.cpp` | the row of `Figures.md` 4.9 has the same values; the release tolerance has no column there |
| `game/hushFx/heroRender.ts` | 138 | HUSH's styles on the figure shader, eight parts | (c) | as HALO's. Kept as intent: the black parts carry lift and a strong rim so that he keeps his outline at 55 px (`:4-5`); respirator × 1.85 and forearm × 1.70 team light (`:88, 103`); bounce #ffdcae (`:127`) |
| `game/luxFx/heroRender.ts` | 157 | LUX's styles, ten parts; the only figure here with face and hair maps (`:137`) | (c) | as HALO's. Kept as intent: black hair lives from its rim (`:52-53`), hands with a thinner line so that fingers do not clump (`:42-43`); bounce #ffd9a0 (`:143`) |
| `game/magpieFx/heroRender.ts` | 73 | MAGPIE's styles, three parts | (c) | as HALO's. Kept as intent: DOLORES carries the strongest rim and the team light in her seams (`:4-5, 45-58`); bounce #ff7a2e (`:67`) |
| `game/mvpFx/attackSync.ts` | 14 | MVP's clip timings: fire 0.2 s (`:6`), hit 0.25 s (`:8`), leads 0.175 and 0.25 s (`:10, 12`), release tolerance 0.008 s (`:14`) | (a) CyberlaneFigures: `Operatives/Mvp.cpp` | same values in `Figures.md` 4.9; the tolerance as for HUSH |
| `game/mvpFx/heroRender.ts` | 50 | MVP's styles, two parts | (c) | as HALO's. Kept as intent: only her rim is inked, a line around every plate turns to noise at 55 to 80 px (`:3`); chest window × 1.7 team light (`:19-20`); bounce #ffd27a (`:44`) |
| `game/opalFx/attackSync.ts` | 6 | OPAL's wind-up leads: ranged 0.195 s, melee 0.215 s (`:5-6`) | (a) CyberlaneFigures: `Operatives/Opal.cpp` | same values in `Figures.md` 4.9 |
| `game/opalFx/heroRender.ts` | 130 | OPAL's styles, eight parts | (c) | as HALO's. Kept as intent: ink only on the crest's outer edge (`:52-53`); bounce #cdb6ff (`:119`) |
| `game/vfxOpeningActor.ts` | 40 | a figure or the Core in its idle pose from data packed into the client, shown before the first model has arrived, with a round shadow | (c) | `Fx.md` section 7 names `G/vfxOpening*` as not built: the models are there when the loading screen ends |
| `game/vfxOpeningData.ts` | 70 | unpacks those meshes and their palette pictures | (c) | as above |
| `game/vfxOpeningKit.ts` | 15 | the same for flat kit pieces of the world | (c) | as above |
| `game/vfxOpeningMesh.ts` | 59 | builds geometry and textures from the unpacked data | (c) | as above |

## UI

| Browser file | Lines | What it does | Replaced by | Note |
|---|---|---|---|---|
| `game/guide/firstCastGuide.ts` | 24 | the hint "Release <key> to cast" above the slot's column | (a) `Hud/Guides.cpp` | `ui/hud.md`, "Guides.cpp", has look and string |
| `game/guide/firstProgramGuide.ts` | 18 | the hint "Buy your first Program in base" with the shop's key | (a) `Hud/Guides.cpp` | as above |
| `game/guide/laneGuide.ts` | 49 | the marker "To lane" on the ground, or the line "Hold <key> to follow the lane" when the marker would lie under a transient element (`:36-39`) | (a) `Hud/Guides.cpp`, `Hud/TransientLayout.cpp` | as above |
| `game/guide/moveGuide.ts` | 25 | the hint "Right-click the ground to move", hidden when its anchor is off the screen (`:18`) | (a) `Hud/Guides.cpp` | as above |
| `game/hud/dom.ts` | 15 | makes an element, sets a text or a style value only when it changed | (c) | a helper of the page |
| `game/loading/downloads.ts` | 42 | counts the bytes of the models as they arrive, for the loading line | (c) | nothing is downloaded while loading (`UI.md` section 5) |
| `game/loading/inFlight.ts` | 29 | counts loads under way; the loading screen ends when none is left | (c) | when loading ends is CyberlaneGame's (`Game.md`); the engine knows what it still loads |
| `game/portraitRender.ts` | 80 | renders a figure's bust to a picture: field of view 18° (`:45`), turned by −18° (`:48`), outline 2.2 px (`:56`), three times oversampled (`:16`) | (c) | a tool, used only by `scripts/renderPortraits.ts`; `Common/SPortrait` shows the pictures it wrote. Portraits rendered from the delivered models would need a script of their own |
| `menu/dom.ts` | 37 | makes elements, buttons, labelled fields and select boxes | (c) | a helper of the page |
| `menu/stagePoses.ts` | 185 | the pose of the live figure in the menu for sudo and hush: a yaw (−0.10 and 0.08, `:35, 122`), angles per bone, small breathing motion (`:90-96, 145-150`), sudo's tail curve (`:98-115`) | (a) `Menu/FigureStage.cpp` | `ui/menus.md` has the yaws and "in its stage pose or, without one, its idle clip". The poses name bones of the earlier rigs (fingers, skirt panels); whether the delivered skeletons carry them cannot be told from the code. Posing a body is CyberlaneFigures' and no file there is named for it |
| `presets/orderList.ts` | 33 | the purchase list of a build order: one row per entry with price and running total, the empty text, "Keep as a second copy", the remove button; stays scrolled to the end if it was there (`:8, 32`) | (a) `Shop/OrderEditor.cpp` | `ui/shop.md`, "OrderEditor.cpp" |
| `presets/shareView.ts` | 89 | saving a text as a file, picking or dropping a file, the clipboard | (a) `Shop/OrderShare.cpp` | `ui/shop.md`, "OrderShare.cpp", has both messages (`:22, 68`); a file larger than the limit is not read (`:19`) |
| `programs/visuals.ts` | 58 | what the HUD shows of a Program, cached per definition (`:14-45`); an icon element with its tint (`:48-57`) | (a) `Common/SProgramIcon.{h,cpp}` for the icon | the first part computes (description, icon, price alone): it is the view's, which carries the icon id and the texts; no widget does it |
| `scripts/center.ts` | 185 | the script centre: loads the script host, tells the server which package the client will run, locks the package when a match starts | (c) in this module | logic, not interface: it belongs to `native/client` with `match/scripts` and the session. Rules it holds: nothing is told while a match runs or the library is locked (`:133`); a package the room's level refuses is told as none (`:135`); nothing is told twice (`:137`); the package is locked in the same turn as the start message (`:149-150`). Whether the design of `native/client` covers them was not checked here |
| `shop/elements.ts` | 14 | makes an element or a button | (c) | a helper of the page |
| `shop/sellLockControl.ts` | 28 | wraps a locked sell button so that it can take the focus; shows the seconds and "Locked for <n>s after use" (`:19-21`) | (a) `Shop/RowControls.cpp` | `ui/shop.md`, "The sell-lock countdown" |
| `shop/sheetControls.ts` | 297 | the parts every row shares: stat and atlas icons, Program icon, pips, price and price change, the − and + with hold, the remove button, notices, and updating what is affordable in place | (a) `Shop/RowControls.cpp`; icons: `Common/SIcon`, `Common/SProgramIcon` | `ui/shop.md`, "RowControls.cpp" and "Icons". The tooltips it puts together (`:171-172, 193-194, 240`) are the view's texts |
| `shop/sheetDrawers.ts` | 287 | family chips and headings, the selector pills with their tray, the recharge section, starter and passive choices | (a) `Shop/RowFamilyBar.cpp`, `RowSection.cpp`, `RowSelector.cpp`, `RowSelectorOption.cpp`, `RowRecharge.cpp`, `RowStarter.cpp`, `RowChoice.cpp`, `RowNote.cpp` | `ui/shop.md`, the table "Browser row, `RowKind`, File" |
| `shop/sheetEffectRows.ts` | 221 | parameter and scaling rows with their scaling chooser, effect blocks, block removal and block addition | (a) `Shop/RowStep.cpp`, `RowEffect.cpp`, `RowRemoval.cpp`, `RowChoice.cpp`, `RowActions.cpp`, `RowNote.cpp` | as above |
| `shop/sheetHold.ts` | 90 | hold to repeat: once at the press, again after 380 ms (`:20`), then every 140 ms (`:21`); a step waits while one is pending and the hold ends when it cannot fire (`:70-74`) | (a) `Shop/RowControls.cpp` | `ui/shop.md`, "Hold to repeat" |
| `shop/sheetIconUrls.ts` | 22 | the file of a shop tile `shop/<name>` or of a tile `<set>/<nn>`; a missing shop tile is `utility/15` (`:18`) | (a) `Common/SProgramIcon.{h,cpp}` | `ui/shop.md`, "Icons" |
| `shop/sheetRows.ts` | 260 | body stat rows, empty slots with their starter drawer, equipped Programs and passives with their action line, the Uplink's row, the three columns with their empty texts | (a) `Shop/RowStat.cpp`, `RowGroup.cpp`, `RowEmptySlot.cpp`, `RowEquipped.cpp`, `RowInnate.cpp`, `RowActions.cpp`, `RowNote.cpp`, `SheetPanel.cpp` | as above |

## Style sheets

| Browser file | Lines | What it does | Replaced by | Note |
|---|---|---|---|---|
| `account/demo.css` | 80 | the page frame of the try-out page of the accounts service | (c) | its page (`account/demo.ts`) is dropped |
| `ui/shop.css` | 283 | the shop's window, top bar, hero, panels and footer | (a) `Shop/ShopWindow.cpp`, `SheetPanel.cpp`, with `Common/UiStyle` | `ui/shop.md` names its reference as `C/ui/shop*.css` and holds the values |
| `ui/shop-controls.css` | 306 | rows, pips, price, the − and +, the refund pop, notices, the sell lock | (a) `Shop/RowControls.cpp` and the row files | as above |
| `ui/shop-drawers.css` | 146 | drawers, family bar, selectors, recharge section, effect blocks, the inspector | (a) the row files, `Shop/Inspector.cpp` | as above |
| `ui/shop-scaling.css` | 11 | the scaling search field and its list (height clamp(90 px, 17 vh, 180 px), `:7`) | (a) `Shop/RowNote.cpp`, `RowStep.cpp` | as above |
