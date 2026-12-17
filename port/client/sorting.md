# The browser client, sorted for the port

Written by `node port/client/sort.ts` from `port/client/decisions.tsv` and what every file imports; do not edit by hand.
Client as on the working tree; designs as on this branch.

| | files of src | lines | files of test | lines |
|---|---|---|---|---|
| rule | 166 | 18876 | 56 | 6511 |
| new | 20 | 8756 | 0 | 0 |
| unreal | 420 | 52023 | 0 | 0 |
| dropped | 40 | 3739 | 85 | 9965 |
| of these with declarations lifted out | 9 | | | |

`rule`: translated by the guide's rules (target below `native/client/`, tests below `native/tests/client/`). `new`: its logic is written anew in `native/client` (`port/design/port-client.md`). `unreal`: replaced by a module of `unreal/Cyberlane` (its design is named). `dropped`: only the browser needed it.

## Finding: replaced by an Unreal module, but no design names the file

A module is written from its design and nothing else; what these files do is in no design yet. A file whose directory a design names is marked so.


## Lifted out of files that draw

- `src/audio/matchBridge.ts` -> `native/client/audio/matchBridge`: TIER1_SFX, TIER1_ANN
- `src/game/holograms.ts` -> `native/client/game/holoShape`: HoloShape, HoloStyle (with HoloLook)
- `src/game/pointer.ts` -> `native/client/game/point`: Point
- `src/game/render/quality.ts` -> `native/client/game/render/quality`: QualityPreference, WorldQuality (with WORLD_QUALITIES)
- `src/game/world/plates/proxies.ts` -> `native/client/world/plates/proxies`: Proxy
- `src/keybindings.ts` -> `native/client/keybindings`: KeyBinding, Action, programDefaults, DEFAULT_BINDINGS, sameKey, bindable, assign, rebound, overridesOf, key, codeLabel (with ProgramSlot, ROW_1, ROW_2, PROGRAM_SLOTS)
- `src/presets/storage.ts` -> `native/client/presets/syncState`: SyncState
- `src/scripts/runtime.ts` -> `native/client/scripts/runtimeView`: RuntimeView, INSTRUCTION_LIMIT, SWITCHES, median (with RuntimeState, RuntimeStats)
- `src/settings.ts` -> `native/client/settings`: Settings, DEFAULT_SETTINGS

## Written anew in native/client

- `native/client/figureTable` <- `src/figureTable.ts`
- `native/client/frame/audio` <- `src/audio/matchBridge.ts`
- `native/client/frame/bars` <- `src/game/bars.ts`
- `native/client/frame/editor` <- `src/shop/advancedEditor.ts`, `src/shop/editor.ts`
- `native/client/frame/frame` <- `src/game/game.ts`, `src/game/units.ts`
- `native/client/frame/hud` <- `src/game/combatFeedback.ts`, `src/game/hud.ts`
- `native/client/frame/screens` <- `src/account/panel.ts`
- `native/client/frame/shop` <- `src/shop/sheetView.ts`, `src/shop/shop.ts`
- `native/client/match/match` <- `src/game/attackPredict.ts`, `src/game/game.ts`, `src/presets/matchAutoBuy.ts`
- `native/client/match/scripts` <- `src/scripts/runtime.ts`, `src/scripts/session.ts`
- `native/client/session/account` <- `src/account/account.ts`, `src/account/api.ts`
- `native/client/session/client` <- `src/main.ts`
- `native/client/session/connection` <- `src/net.ts`
- `native/client/session/netTransport` <- `src/net.ts`
- `native/client/session/seamClient` <- `src/main.ts`
- `native/client/session/session` <- `src/game/loading/matchLoader.ts`, `src/lobby.ts`
- `native/client/session/store` <- `src/game/guide/guideProgress.ts`, `src/keybindings.ts`, `src/presets/storage.ts`, `src/settings.ts`
- `native/client/world/lamps` <- `src/game/world/atmosphere.ts`, `src/game/world/windowReflections.ts`
- `native/client/world/marks` <- `src/game/world/kitShader.ts`, `src/game/world/nodeHalo.ts`, `src/game/world/pavingStock.ts`

## Names that collide in namespace cl::client

- `operativeModel` of `src/game/hud/operativeModel.ts` is written `hudOperativeModel`
- `CastShape` of `src/game/sudoFx/castShape.ts` is written `SudoFxCastShape`
- `Placement` of `src/game/world/placements.ts` is written `WorldPlacement`
- `Placement` of `src/shop/purchase.ts` is written `PurchasePlacement`

## Every file

| file | lines | verdict | where | reaches | why |
|---|---|---|---|---|---|
| `src/account/account.css` | 0 | unreal | UI: ui/menus.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/account/account.ts` | 57 | new | new -> session/account | dom,net,platform,async | the sign-in state and the hello's ticket |
| `src/account/api.ts` | 123 | new | new -> session/account | net,async | requests to the accounts service |
| `src/account/demo.css` | 0 | unreal | UI: replaced.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/account/demo.ts` | 119 | dropped |  | dom,net,platform,async,asset | a demo page of the accounts service |
| `src/account/matchmaking.ts` | 110 | rule | native/client/account/matchmaking | - | the queue's and party's texts |
| `src/account/panel.ts` | 384 | unreal | UI: ui/menus.md, native/client/view/intents.h, native/client/view/screens.h; new -> frame/screens | dom,net,platform,async | the account panel |
| `src/account/webauthn.ts` | 125 | dropped |  | dom,platform,async | passkeys in the page; the game signs in through the system browser (UI.md section 4) |
| `src/assets.ts` | 125 | dropped |  | net,platform,asset | URLs of files the page fetches; Unreal imports the files |
| `src/audio/announcerModel.ts` | 328 | rule | native/client/audio/announcerModel | - | pure decisions of the sound |
| `src/audio/bank.ts` | 112 | unreal | Audio: Audio.md, audio/sheet.md | async | loading the sound files |
| `src/audio/cuesModel.ts` | 189 | rule | native/client/audio/cuesModel | - | pure decisions of the sound |
| `src/audio/cuesView.ts` | 69 | unreal | UI: ui/hud.md | dom,async,asset | subtitles and edge cues drawn |
| `src/audio/engine.ts` | 864 | unreal | Audio: Audio.md, audio/sheet.md | dom,webaudio,net,async | Web Audio graph |
| `src/audio/matchBridge.ts` | 854 | new | lift 2 -> audio/matchBridge; new -> frame/audio | dom,webaudio,net,async,asset | the match's sound decisions (events and frames to sounds, loops, lines, music) fill view::Audio |
| `src/audio/matchEnd.ts` | 28 | rule | native/client/audio/matchEnd | - | stillFighting |
| `src/audio/mixModel.ts` | 240 | rule | native/client/audio/mixModel | - | pure decisions of the sound |
| `src/audio/musicDirector.ts` | 82 | rule | native/client/audio/musicDirector | - | music state |
| `src/audio/musicPlayer.ts` | 271 | unreal | Audio: Audio.md, audio/sheet.md | dom,webaudio,async | playing the music stems |
| `src/audio/panel.ts` | 192 | unreal | UI: ui/hud.md, ui/menus.md | dom,storage | the sound tile |
| `src/audio/pool.ts` | 168 | rule | native/client/audio/pool | - | voice budget and stealing |
| `src/audio/relayContest.ts` | 27 | rule | native/client/audio/relayContest | - | the Relay's contest cue |
| `src/audio/settingsModel.ts` | 78 | rule | native/client/audio/settingsModel | - | pure decisions of the sound |
| `src/audio/sound.css` | 0 | unreal | UI: ui/hud.md, ui/menus.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/audio/soundMap.ts` | 779 | rule | native/client/audio/soundMap | - | which sound for which event |
| `src/audio/speechChannel.ts` | 90 | rule | native/client/audio/speechChannel | - | one spoken line at a time |
| `src/audio/voiceDirector.ts` | 264 | rule | native/client/audio/voiceDirector | - | which voice line when |
| `src/figureTable.ts` | 11 | new | new -> figureTable | - | the figures' display names, read from the table under art/ as JSON (its shape is the Figures module's) |
| `src/game/actionGate.ts` | 81 | rule | native/client/game/actionGate | - | holding actions for an open cast |
| `src/game/actionbar.ts` | 109 | unreal | UI: ui/hud.md, ui/tokens.md | dom,storage,platform,async,asset | the action bar drawn |
| `src/game/afkFx/afkKit.ts` | 57 | unreal | Fx: fx/afk.md | three,dom,net,node | kit AFK (fx/afk.md) |
| `src/game/afkFx/attackSync.ts` | 11 | unreal | Fx: fx/afk.md | - | kit AFK (fx/afk.md) |
| `src/game/afkFx/basicAttack.ts` | 156 | unreal | Fx: fx/afk.md | three | kit AFK (fx/afk.md) |
| `src/game/afkFx/casts.ts` | 163 | unreal | Fx: fx/afk.md | three | kit AFK (fx/afk.md) |
| `src/game/afkFx/heroRender.ts` | 132 | unreal | Fx: Fx.md, fx/afk.md | - | kit AFK (fx/afk.md) |
| `src/game/afkFx/palette.ts` | 50 | unreal | Fx: fx/afk.md | - | kit AFK (fx/afk.md) |
| `src/game/afkFx/reactions.ts` | 128 | unreal | Fx: fx/afk.md | three | kit AFK (fx/afk.md) |
| `src/game/afkFx/selfDash.ts` | 79 | unreal | Fx: fx/afk.md | three | kit AFK (fx/afk.md) |
| `src/game/afkFx/shaders.ts` | 212 | unreal | Fx: fx/afk.md, fx/shared.md | - | kit AFK (fx/afk.md) |
| `src/game/afkFx/shapes.ts` | 98 | unreal | Fx: fx/afk.md | three | kit AFK (fx/afk.md) |
| `src/game/assetCache.ts` | 70 | dropped |  | dom,net,platform,async | the browser's file cache |
| `src/game/attackPredict.ts` | 91 | new | new -> match/match | three,dom,net,node | the predicted basic attack without its meshes (its logic is AttackFlights) |
| `src/game/bars.ts` | 229 | unreal | UI: ui/hud.md; new -> frame/bars | three | bars drawn |
| `src/game/basicAttackSync.ts` | 275 | unreal | Figures: Figures.md, fx/shared.md | - | clip timing of attacks |
| `src/game/bodyContact.ts` | 73 | unreal | Fx: Fx.md, fx/shared.md | three | contact flashes |
| `src/game/camera.ts` | 214 | unreal | Game: Game.md, README.md, fx/shared.md | three | the match camera |
| `src/game/cameraFocus.ts` | 124 | rule | native/client/game/cameraFocus | - | relocations of the own Operative (the Relocation beat); the camera's glide is CyberlaneGame's |
| `src/game/castAim.ts` | 186 | rule | native/client/game/castAim | - | aim and readiness of a cast |
| `src/game/castPredict.ts` | 1152 | rule | native/client/game/castPredict | - | prediction of the own casts |
| `src/game/castQueue.ts` | 122 | rule | native/client/game/castQueue | - | a targeted cast that walks into range |
| `src/game/colors.ts` | 28 | unreal | UI: fx/shared.md, ui/hud.md, ui/tokens.md | - | colours by team |
| `src/game/combatFeedback.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/combatFeedback.ts` | 72 | unreal | UI: Fx.md, fx/shared.md, settings/sheet.md; new -> frame/hud | three,dom,net,platform,async,asset,node | numbers drawn |
| `src/game/combatNumberLayout.ts` | 40 | unreal | UI: ui/hud.md | - | numbers placed on the screen |
| `src/game/combatNumbersModel.ts` | 78 | rule | native/client/game/combatNumbersModel | - | which numbers rise |
| `src/game/combatNumbersView.ts` | 95 | unreal | UI: ui/hud.md | three,dom,asset | numbers drawn |
| `src/game/concealLook.ts` | 72 | unreal | Figures: Figures.md | three | concealment drawn |
| `src/game/concealModel.ts` | 40 | rule | native/client/game/concealModel | - | concealment as shown |
| `src/game/contactBeat.ts` | 20 | unreal | Fx: fx/shared.md | - | contact flashes |
| `src/game/contactIntegrity.ts` | 22 | rule | native/client/game/contactIntegrity | - | integrity at contact |
| `src/game/contactViews.ts` | 19 | rule | native/client/game/contactViews | - | views at contact |
| `src/game/dashContact.ts` | 65 | rule | native/client/game/dashContact | - | contact times of strikes and dashes |
| `src/game/drawnSpeed.ts` | 31 | rule | native/client/game/drawnSpeed | - | drawn speed |
| `src/game/effects.ts` | 262 | unreal | Fx: Fx.md, fx/shared.md, ui/hud.md | three,dom,asset | markers and floating texts |
| `src/game/field/enamel.ts` | 65 | unreal | Fx: fx/shared.md | three | the Program field kit |
| `src/game/field/fieldKit.ts` | 466 | unreal | Fx: Fx.md, fx/shared.md | three,dom,net,platform,async,node | the Program field kit |
| `src/game/field/hologram.ts` | 76 | unreal | Fx: fx/shared.md | three | the Program field kit |
| `src/game/field/ink.ts` | 39 | unreal | Fx: fx/shared.md | three | the Program field kit |
| `src/game/field/material.ts` | 99 | unreal | Fx: fx/shared.md | three | the Program field kit |
| `src/game/field/objects.ts` | 24 | unreal | Fx: fx/shared.md, ui/hud.md | - | the Program field kit |
| `src/game/fieldOpening.ts` | 36 | unreal | Fx: fx/shared.md | three,platform | field opening |
| `src/game/figureAnim.ts` | 915 | unreal | Figures: Figures.md, fx/shared.md | - | figures |
| `src/game/figureFx/afk.ts` | 72 | unreal | Fx: fx/afk.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/arcPaths.ts` | 164 | unreal | Fx: Fx.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/boltShader.ts` | 196 | unreal | Fx: Fx.md, fx/shared.md | three | figure effects |
| `src/game/figureFx/catalog.ts` | 67 | unreal | Fx: fx/shared.md | - | figure effects |
| `src/game/figureFx/halo.ts` | 97 | unreal | Fx: fx/halo.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/hush.ts` | 102 | unreal | Fx: fx/hush.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/lux.ts` | 72 | unreal | Fx: fx/lux.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/magpie.ts` | 97 | unreal | Fx: fx/magpie.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/mvp.ts` | 97 | unreal | Fx: fx/mvp.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/oma.ts` | 97 | unreal | Fx: fx/oma.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/opal.ts` | 97 | unreal | Fx: fx/opal.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/passives.ts` | 254 | unreal | Fx: Fx.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/planner.ts` | 224 | unreal | Fx: Fx.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/pools.ts` | 94 | unreal | Fx: fx/shared.md | - | figure effects |
| `src/game/figureFx/renderer.ts` | 312 | unreal | Fx: Fx.md, fx/shared.md | three,dom,net,node | figure effects |
| `src/game/figureFx/ribbonShader.ts` | 88 | unreal | Fx: Fx.md, fx/shared.md | - | figure effects |
| `src/game/figureFx/sudo.ts` | 98 | unreal | Fx: fx/shared.md, fx/sudo.md | - | figure effects |
| `src/game/figureFx/types.ts` | 223 | unreal | Fx: fx/shared.md | - | figure effects |
| `src/game/figureFx/uplinkRenderer.ts` | 181 | unreal | Fx: Fx.md, replaced.md | three,dom,net,node | figure effects |
| `src/game/figureFx/uplinkShader.ts` | 226 | unreal | Fx: Fx.md, replaced.md | - | figure effects |
| `src/game/figureFx/volty.ts` | 97 | unreal | Fx: fx/shared.md, fx/volty.md | - | figure effects |
| `src/game/figureLighting.ts` | 79 | unreal | Figures: Figures.md | three | figures |
| `src/game/figureShader.ts` | 1111 | unreal | Figures: Figures.md | three | figures |
| `src/game/figures.ts` | 1085 | unreal | Figures: Figures.md | three,dom,async | figures drawn |
| `src/game/fog.ts` | 198 | rule | native/client/game/fog | - | fog of war as seen |
| `src/game/fullscreen.ts` | 54 | dropped |  | dom,net,platform,async | the page's fullscreen |
| `src/game/fxLights.ts` | 265 | unreal | Fx: Fx.md, fx/oma.md, fx/shared.md, fx/volty.md | three | effect lights |
| `src/game/game.ts` | 4619 | new | new -> match/match; new -> frame/frame | three,dom,webaudio,storage,net,timer,frame,worker,platform,async,asset,node | the match without drawing: messages, the clock, orders and casts, beats, the frame |
| `src/game/glb.ts` | 88 | dropped |  | three,dom,net,platform,async | glTF loading |
| `src/game/guide/chargeWaitModel.ts` | 39 | rule | native/client/game/guide/chargeWaitModel | - | the guides' models |
| `src/game/guide/emptySlotModel.ts` | 3 | rule | native/client/game/guide/emptySlotModel | - | the guides' models |
| `src/game/guide/firstCastGuide.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/guide/firstCastGuide.ts` | 24 | unreal | UI: replaced.md | dom,asset | the guides drawn |
| `src/game/guide/firstCastGuideModel.ts` | 20 | rule | native/client/game/guide/firstCastGuideModel | - | the guides' models |
| `src/game/guide/firstProgramGuide.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/guide/firstProgramGuide.ts` | 18 | unreal | UI: replaced.md | dom,asset | the guides drawn |
| `src/game/guide/firstProgramGuideModel.ts` | 9 | rule | native/client/game/guide/firstProgramGuideModel | - | the guides' models |
| `src/game/guide/guideProgress.ts` | 24 | new | new -> session/store | storage | which guides the player has done, kept in the user directory |
| `src/game/guide/laneGuide.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/guide/laneGuide.ts` | 49 | unreal | UI: replaced.md | three,dom,asset | the guides drawn |
| `src/game/guide/laneGuideModel.ts` | 81 | rule | native/client/game/guide/laneGuideModel | - | the guides' models |
| `src/game/guide/laneGuidePlacement.ts` | 22 | rule | native/client/game/guide/laneGuidePlacement | - | where the lane guide stands |
| `src/game/guide/moveGuide.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/guide/moveGuide.ts` | 25 | unreal | UI: replaced.md | three,dom,asset | the guides drawn |
| `src/game/guide/moveGuideModel.ts` | 57 | rule | native/client/game/guide/moveGuideModel | - | the guides' models |
| `src/game/haloFx/basicAttackFx.ts` | 127 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/coneFx.ts` | 35 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/countInFx.ts` | 40 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/draw.ts` | 299 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/dropFx.ts` | 39 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/encoreFx.ts` | 50 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/geometries.ts` | 143 | unreal | Fx: fx/halo.md, fx/shared.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/haloKit.ts` | 76 | unreal | Fx: fx/halo.md | three,dom,net,node | kit HALO (fx/halo.md) |
| `src/game/haloFx/heroRender.ts` | 49 | unreal | Fx: Fx.md, replaced.md | - | kit HALO (fx/halo.md) |
| `src/game/haloFx/lineFx.ts` | 47 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/lockFx.ts` | 43 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/micFx.ts` | 135 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/programHitFx.ts` | 43 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/reactionFx.ts` | 53 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/shaders.ts` | 200 | unreal | Fx: fx/halo.md, fx/shared.md | - | kit HALO (fx/halo.md) |
| `src/game/haloFx/slideFx.ts` | 37 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/haloFx/stageShaders.ts` | 230 | unreal | Fx: fx/halo.md | - | kit HALO (fx/halo.md) |
| `src/game/haloFx/uplinkFx.ts` | 87 | unreal | Fx: fx/halo.md | three | kit HALO (fx/halo.md) |
| `src/game/heroFx/heroKit.ts` | 123 | unreal | Fx: Fx.md, replaced.md | three,dom | hero kits |
| `src/game/heroFx/registry.ts` | 35 | unreal | Fx: Fx.md, fx/shared.md | three,dom,net,node | hero kits |
| `src/game/heroMaps.ts` | 102 | unreal | Figures: Figures.md, replaced.md | three,async | hero texture maps |
| `src/game/heroRenderConfig.ts` | 301 | unreal | Figures: Figures.md | - | hero shading table |
| `src/game/hitFeedbackModel.ts` | 47 | rule | native/client/game/hitFeedbackModel | - | heavy hits and hit priority |
| `src/game/holoPatterns.ts` | 369 | unreal | Fx: Fx.md, fx/shared.md | - | holograms of Programs |
| `src/game/holograms.ts` | 417 | unreal | Fx: Fx.md, fx/shared.md; lift 2 -> game/holoShape | three | holograms drawn |
| `src/game/hud.ts` | 233 | unreal | UI: ui/hud.md; new -> frame/hud | dom,storage,net,timer,platform,async,asset | the HUD |
| `src/game/hud/actionBarModel.ts` | 108 | rule | native/client/game/hud/actionBarModel | - | the HUD's models |
| `src/game/hud/announcementsModel.ts` | 80 | rule | native/client/game/hud/announcementsModel | - | the HUD's models |
| `src/game/hud/controlsModel.ts` | 24 | rule | native/client/game/hud/controlsModel | - | the HUD's models |
| `src/game/hud/creditFeedbackModel.ts` | 37 | rule | native/client/game/hud/creditFeedbackModel | - | the HUD's models |
| `src/game/hud/deathRecap.ts` | 74 | unreal | UI: ui/hud.md | dom | the HUD's views (ui/hud.md) |
| `src/game/hud/dom.ts` | 15 | unreal | UI: replaced.md | dom | the HUD's views (ui/hud.md) |
| `src/game/hud/feedback.ts` | 96 | unreal | UI: ui/hud.md | dom,net,platform,async,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/formatModel.ts` | 14 | rule | native/client/game/hud/formatModel | - | the HUD's models |
| `src/game/hud/icons.ts` | 34 | unreal | UI: UI.md, ui/tokens.md | dom | the HUD's views (ui/hud.md) |
| `src/game/hud/killFeedModel.ts` | 16 | rule | native/client/game/hud/killFeedModel | - | the HUD's models |
| `src/game/hud/messageModel.ts` | 15 | rule | native/client/game/hud/messageModel | - | the HUD's models |
| `src/game/hud/minimapCanvas.ts` | 161 | unreal | UI: ui/hud.md | dom | the HUD's views (ui/hud.md) |
| `src/game/hud/minimapModel.ts` | 40 | rule | native/client/game/hud/minimapModel | - | the HUD's models |
| `src/game/hud/minimapObjectives.ts` | 81 | unreal | UI: ui/hud.md | dom | the HUD's views (ui/hud.md) |
| `src/game/hud/noticeClearance.ts` | 7 | rule | native/client/game/hud/noticeClearance | - | notice clearance |
| `src/game/hud/operativeModel.ts` | 52 | rule | native/client/game/hud/operativeModel | - | the HUD's models |
| `src/game/hud/operativePanel.ts` | 96 | unreal | UI: ui/hud.md | dom,net,platform,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/portrait.ts` | 13 | unreal | UI: UI.md, ui/tokens.md | dom,net,platform,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/programBar.ts` | 235 | unreal | UI: ui/hud.md | dom,async,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/programTip.ts` | 22 | unreal | UI: ui/hud.md, native/client/view/self.h | dom | the HUD's views (ui/hud.md) |
| `src/game/hud/recapModel.ts` | 67 | rule | native/client/game/hud/recapModel | - | the HUD's models |
| `src/game/hud/scoreboard.ts` | 95 | unreal | UI: ui/hud.md | dom,storage,net,platform,async,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/scoreboardModel.ts` | 49 | rule | native/client/game/hud/scoreboardModel | - | the HUD's models |
| `src/game/hud/scriptChip.ts` | 134 | unreal | UI: ui/hud.md | dom,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/scriptChipModel.ts` | 38 | rule | native/client/game/hud/scriptChipModel | - | the HUD's models |
| `src/game/hud/settingsMenu.ts` | 63 | unreal | UI: settings/sheet.md, ui/hud.md, ui/menus.md, native/client/view/intents.h | dom,storage,net,platform,async,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/teamStrip.ts` | 85 | unreal | UI: ui/hud.md | dom,net,platform,asset | the HUD's views (ui/hud.md) |
| `src/game/hud/teamsModel.ts` | 67 | rule | native/client/game/hud/teamsModel | - | the HUD's models |
| `src/game/hud/toolsPanel.ts` | 82 | unreal | UI: ui/hud.md | dom,storage,platform,async | the HUD's views (ui/hud.md) |
| `src/game/hud/transientLayoutModel.ts` | 60 | rule | native/client/game/hud/transientLayoutModel | - | the HUD's models |
| `src/game/hud/transientLayoutView.ts` | 130 | unreal | UI: UI.md, ui/hud.md | dom,async,asset | the HUD's views (ui/hud.md) |
| `src/game/hushFx/areaFx.ts` | 49 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/attackSync.ts` | 15 | unreal | Fx: Figures.md, Fx.md, replaced.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/basicAttackFx.ts` | 137 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/coneFx.ts` | 69 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/cutInLook.ts` | 40 | unreal | Fx: fx/hush.md, ui/hud.md | dom,net,node | kit HUSH (fx/hush.md) |
| `src/game/hushFx/dashFx.ts` | 52 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/flameShader.ts` | 54 | unreal | Fx: fx/hush.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/groundShader.ts` | 144 | unreal | Fx: fx/hush.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/heroRender.ts` | 138 | unreal | Fx: Fx.md, replaced.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/hushKit.ts` | 77 | unreal | Fx: fx/hush.md, fx/shared.md | three,dom,net,node | kit HUSH (fx/hush.md) |
| `src/game/hushFx/layout.ts` | 115 | unreal | Fx: fx/hush.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/lineFx.ts` | 69 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/palette.ts` | 48 | unreal | Fx: fx/hush.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/pools.ts` | 26 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/reactionFx.ts` | 72 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/selfCastFx.ts` | 59 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/shaderCommon.ts` | 91 | unreal | Fx: fx/hush.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/shapes.ts` | 168 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/slabShader.ts` | 126 | unreal | Fx: fx/hush.md | - | kit HUSH (fx/hush.md) |
| `src/game/hushFx/targetFx.ts` | 39 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/hushFx/uplinkFx.ts` | 72 | unreal | Fx: fx/hush.md | three | kit HUSH (fx/hush.md) |
| `src/game/input.ts` | 290 | unreal | Game: Game.md, settings/sheet.md, ui/hud.md, ui/shop.md, native/client/view/intents.h | dom,storage,net,platform,async | keys and pointer become intents |
| `src/game/lineHandoff.ts` | 5 | unreal | Fx: fx/shared.md | - | hand-off of a line |
| `src/game/loading/downloads.ts` | 42 | unreal | UI: replaced.md | dom,net,async | the loading screen and the warm-up (ui/menus.md) |
| `src/game/loading/inFlight.ts` | 29 | unreal | UI: replaced.md | three | the loading screen and the warm-up (ui/menus.md) |
| `src/game/loading/loadingModel.ts` | 143 | rule | native/client/game/loading/loadingModel | - | the loading screen's model |
| `src/game/loading/loadingView.ts` | 90 | unreal | UI: ui/menus.md | dom,net,platform,asset | the loading screen and the warm-up (ui/menus.md) |
| `src/game/loading/mapPreview.ts` | 26 | unreal | UI: ui/menus.md | dom | the loading screen and the warm-up (ui/menus.md) |
| `src/game/loading/matchLoader.ts` | 221 | new | new -> session/session | three,dom,net,platform,async,asset | loading progress sent, ready, countdown, the clock's anchor |
| `src/game/loading/warmStand.ts` | 86 | unreal | UI: ui/menus.md | three,dom,async | the loading screen and the warm-up (ui/menus.md) |
| `src/game/luxFx/basicAttackFx.ts` | 168 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/coneKeyLightFx.ts` | 82 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/crownFx.ts` | 152 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/cutInLook.ts` | 65 | unreal | Fx: fx/lux.md, ui/hud.md | dom,net,node | kit LUX (fx/lux.md) |
| `src/game/luxFx/draw.ts` | 64 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/geometries.ts` | 85 | unreal | Fx: fx/lux.md, fx/shared.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/glyphShader.ts` | 157 | unreal | Fx: fx/lux.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/groundShader.ts` | 94 | unreal | Fx: fx/lux.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/heroRender.ts` | 157 | unreal | Fx: Fx.md, replaced.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/lightShader.ts` | 143 | unreal | Fx: fx/lux.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/lineBeamFx.ts` | 122 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/luxFxManager.ts` | 384 | unreal | Fx: fx/lux.md, fx/shared.md | three,dom,net,node | kit LUX (fx/lux.md) |
| `src/game/luxFx/luxKit.ts` | 79 | unreal | Fx: fx/lux.md | three,dom,net,node | kit LUX (fx/lux.md) |
| `src/game/luxFx/marks.ts` | 110 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/palette.ts` | 26 | unreal | Fx: fx/lux.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/programHitFx.ts` | 65 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/reactionFx.ts` | 133 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/ribbonShader.ts` | 81 | unreal | Fx: fx/lux.md, fx/shared.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/runwayDashFx.ts` | 77 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/socketTrail.ts` | 175 | unreal | Fx: Fx.md, fx/lux.md, fx/shared.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/sockets.ts` | 43 | unreal | Fx: fx/lux.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/spotlightFx.ts` | 79 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/targetLockFx.ts` | 80 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/luxFx/trailPath.ts` | 146 | unreal | Fx: Fx.md, fx/lux.md, fx/shared.md | - | kit LUX (fx/lux.md) |
| `src/game/luxFx/uplinkFx.ts` | 171 | unreal | Fx: fx/lux.md | three | kit LUX (fx/lux.md) |
| `src/game/maceContact.ts` | 11 | unreal | Fx: fx/shared.md | - | contact of a mace |
| `src/game/magpieFx/attackSync.ts` | 14 | unreal | Fx: fx/magpie.md | - | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/basicAttackFx.ts` | 100 | unreal | Fx: fx/magpie.md | three | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/castFx.ts` | 163 | unreal | Fx: fx/magpie.md | three | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/geometries.ts` | 130 | unreal | Fx: fx/magpie.md, fx/shared.md | three | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/groundShader.ts` | 186 | unreal | Fx: fx/magpie.md | - | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/heroRender.ts` | 73 | unreal | Fx: Fx.md, replaced.md | - | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/magpieKit.ts` | 66 | unreal | Fx: fx/magpie.md | three,dom,net,node | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/moveFx.ts` | 75 | unreal | Fx: fx/magpie.md | three | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/palette.ts` | 55 | unreal | Fx: fx/magpie.md | - | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/reactionFx.ts` | 123 | unreal | Fx: fx/magpie.md | three | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/scrap.ts` | 143 | unreal | Fx: fx/magpie.md | three | kit MAGPIE (fx/magpie.md) |
| `src/game/magpieFx/scrapShader.ts` | 86 | unreal | Fx: fx/magpie.md | - | kit MAGPIE (fx/magpie.md) |
| `src/game/mapmesh.ts` | 55 | unreal | World: World.md, replaced.md | three,dom,net,node | the graybox map |
| `src/game/minimap.ts` | 84 | unreal | UI: ui/hud.md | dom | the minimap drawn |
| `src/game/mvpFx/attackSync.ts` | 14 | unreal | Fx: Figures.md, Fx.md, replaced.md | - | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/basicAttackFx.ts` | 157 | unreal | Fx: fx/mvp.md | three | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/castFx.ts` | 152 | unreal | Fx: fx/mvp.md | three | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/draw.ts` | 177 | unreal | Fx: fx/mvp.md | three | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/geometries.ts` | 36 | unreal | Fx: fx/mvp.md, fx/shared.md | three | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/heroRender.ts` | 50 | unreal | Fx: Fx.md, replaced.md | - | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/mvpKit.ts` | 67 | unreal | Fx: fx/mvp.md | three,dom,net,node | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/palette.ts` | 36 | unreal | Fx: fx/mvp.md | - | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/reactionFx.ts` | 56 | unreal | Fx: fx/mvp.md | three | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/shaders.ts` | 312 | unreal | Fx: fx/mvp.md, fx/shared.md | - | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/stageFx.ts` | 105 | unreal | Fx: fx/mvp.md | three | kit MVP (fx/mvp.md) |
| `src/game/mvpFx/uplinkFx.ts` | 85 | unreal | Fx: fx/mvp.md | three | kit MVP (fx/mvp.md) |
| `src/game/nav.ts` | 91 | rule | native/client/game/nav | - | paths for the prediction |
| `src/game/objectiveBurst.ts` | 29 | unreal | Fx: Fx.md, fx/shared.md | - | objective bursts |
| `src/game/objectiveLayer.ts` | 594 | unreal | World: World.md, ui/hud.md, ui/tokens.md | three,dom | objectives drawn |
| `src/game/objectives.ts` | 501 | rule | native/client/game/objectives | - | objectives, camps, announcements |
| `src/game/omaFx/basicAttackFx.ts` | 101 | unreal | Fx: fx/oma.md | three | kit OMA (fx/oma.md) |
| `src/game/omaFx/castFx.ts` | 132 | unreal | Fx: fx/oma.md | three | kit OMA (fx/oma.md) |
| `src/game/omaFx/draft.ts` | 117 | unreal | Fx: fx/oma.md | three | kit OMA (fx/oma.md) |
| `src/game/omaFx/omaKit.ts` | 54 | unreal | Fx: fx/oma.md | three,dom,net,node | kit OMA (fx/oma.md) |
| `src/game/omaFx/selfFx.ts` | 72 | unreal | Fx: fx/oma.md | three | kit OMA (fx/oma.md) |
| `src/game/omaFx/shaders.ts` | 398 | unreal | Fx: fx/oma.md, fx/shared.md | - | kit OMA (fx/oma.md) |
| `src/game/omaFx/stateFx.ts` | 92 | unreal | Fx: fx/oma.md | three | kit OMA (fx/oma.md) |
| `src/game/omaTimingSync.ts` | 64 | unreal | Figures: Figures.md | - | clip timing of casts |
| `src/game/opalFx/areaFx.ts` | 129 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/attackSync.ts` | 6 | unreal | Fx: Figures.md, Fx.md, replaced.md | - | kit OPAL (fx/opal.md) |
| `src/game/opalFx/basicAttackFx.ts` | 152 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/cutInLook.ts` | 25 | unreal | Fx: fx/opal.md, ui/hud.md | dom,net,node | kit OPAL (fx/opal.md) |
| `src/game/opalFx/geometries.ts` | 155 | unreal | Fx: fx/opal.md, fx/shared.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/heroRender.ts` | 130 | unreal | Fx: Fx.md, replaced.md | - | kit OPAL (fx/opal.md) |
| `src/game/opalFx/lineFx.ts` | 90 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/opalKit.ts` | 84 | unreal | Fx: fx/opal.md | three,dom,net,node | kit OPAL (fx/opal.md) |
| `src/game/opalFx/pools.ts` | 109 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/presentFx.ts` | 116 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/reactionFx.ts` | 76 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/opalFx/shaders.ts` | 226 | unreal | Fx: fx/opal.md, fx/shared.md | - | kit OPAL (fx/opal.md) |
| `src/game/opalFx/uplinkFx.ts` | 116 | unreal | Fx: fx/opal.md | three | kit OPAL (fx/opal.md) |
| `src/game/orderGate.ts` | 59 | rule | native/client/game/orderGate | - | following the server's attack-move |
| `src/game/plateLayout.ts` | 261 | unreal | UI: UI.md, ui/hud.md | - | plates placed on the screen |
| `src/game/pointer.ts` | 73 | unreal | Game: Game.md, ui/hud.md; lift 1 -> game/point | - | pointer lock |
| `src/game/portraitRender.ts` | 80 | unreal | UI: replaced.md | three,dom,async | portraits |
| `src/game/predict.ts` | 410 | rule | native/client/game/predict | - | prediction of the own Operative |
| `src/game/programFx.ts` | 323 | unreal | Fx: Fx.md, fx/shared.md, ui/hud.md | three,dom,net,platform,async,node | Program effects |
| `src/game/programLaunch.ts` | 34 | unreal | Fx: Fx.md, fx/shared.md | - | Program launch |
| `src/game/recap.ts` | 59 | unreal | UI: ui/hud.md | dom | the death recap drawn |
| `src/game/render/actorRim.ts` | 275 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/celShadow.ts` | 289 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/combatLights.ts` | 113 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/groundPresence.ts` | 57 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/heroDepthPass.ts` | 117 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/occlusionCull.ts` | 271 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/passVisibility.ts` | 35 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/presenceSelect.ts` | 21 | dropped |  | - | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/quality.ts` | 14 | unreal | Settings: Settings.md, settings/sheet.md; lift 2 -> game/render/quality | - | the tier chosen by hardware |
| `src/game/render/rendererInfo.ts` | 147 | unreal | Settings: Settings.md, settings/sheet.md | - | frame times for the graphics tile |
| `src/game/render/rendererProbe.ts` | 68 | unreal | Settings: settings/sheet.md | dom,storage | which renderer runs |
| `src/game/render/roadMirror.ts` | 46 | dropped |  | - | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/roughReflection.ts` | 231 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/shaderPrecompile.ts` | 31 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/skeletonFrameCache.ts` | 46 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/streetBloom.ts` | 328 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/render/streetOptics.ts` | 144 | dropped |  | three | passes Unreal has (light, shadow, bloom, culling, reflections): README of the modules, "What Unreal has, is used" |
| `src/game/scriptOverlayView.ts` | 75 | unreal | UI: fx/shared.md, ui/hud.md | three,dom,asset | what a script draws |
| `src/game/selfSilhouette.ts` | 23 | unreal | Figures: Figures.md | three | silhouette through walls |
| `src/game/sharedSkeletons.ts` | 23 | unreal | Figures: Figures.md | three | skeletons |
| `src/game/shownMatrices.ts` | 26 | unreal | Figures: Figures.md, World.md | three | matrices |
| `src/game/spring.ts` | 229 | unreal | Figures: Figures.md | three | spring bones |
| `src/game/springColliders.ts` | 21 | unreal | Figures: Figures.md | - | spring bones |
| `src/game/statusMarks.ts` | 404 | unreal | UI: UI.md, ui/hud.md, ui/tokens.md | dom | status glyphs over units |
| `src/game/structureDirector.ts` | 223 | unreal | Figures: Figures.md | - | structure animation |
| `src/game/structureModels.ts` | 266 | unreal | Figures: Figures.md | three,dom,async | structure models |
| `src/game/sudoAttackSync.ts` | 79 | unreal | Figures: Figures.md | - | clip timing of attacks |
| `src/game/sudoFx/basicAttackFx.ts` | 283 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/bodyMotion.ts` | 121 | unreal | Fx: fx/shared.md | - | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/castShape.ts` | 26 | rule | native/client/game/sudoFx/castShape | - | a Program's cast shape (ProgramLook) |
| `src/game/sudoFx/cutIn.ts` | 320 | unreal | UI: fx/sudo.md, ui/hud.md, ui/tokens.md, native/client/view/hud.h | dom,frame | the ultimate's cut-in (hud.h CutIn) |
| `src/game/sudoFx/dashFx.ts` | 114 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/eSlamFx.ts` | 111 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/fLockFx.ts` | 89 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/figureWindow.ts` | 93 | unreal | Fx: Fx.md, fx/shared.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/fxKit.ts` | 98 | unreal | Fx: Fx.md, fx/shared.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/geometries.ts` | 615 | unreal | Fx: Fx.md, fx/halo.md, fx/oma.md, fx/shared.md, fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/ghostSnapshot.ts` | 198 | unreal | Fx: Fx.md, fx/shared.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/instancedShader.ts` | 64 | unreal | Fx: fx/shared.md | - | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/meshEngine.ts` | 348 | unreal | Fx: Fx.md, fx/magpie.md, fx/mvp.md, fx/oma.md, fx/opal.md, fx/shared.md, fx/volty.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/programHitFx.ts` | 78 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/qLanceFx.ts` | 120 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/reactionFx.ts` | 224 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/shaderWarmup.ts` | 72 | unreal | Fx: fx/shared.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/shaders.ts` | 572 | unreal | Fx: fx/halo.md, fx/shared.md, fx/sudo.md | - | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/sparks.ts` | 438 | unreal | Fx: Fx.md, fx/shared.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/strokeShader.ts` | 99 | unreal | Fx: fx/oma.md, fx/shared.md, fx/sudo.md | - | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/sudoFxManager.ts` | 420 | unreal | Fx: Fx.md, fx/halo.md, fx/oma.md, fx/shared.md, fx/sudo.md | three,dom,net,node | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/sudoKit.ts` | 67 | unreal | Fx: fx/sudo.md | three,dom,net,node | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/textures.ts` | 65 | unreal | Fx: fx/shared.md | three,dom,net,node | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/ultimateFx.ts` | 142 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/uplinkFx.ts` | 206 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/sudoFx/wConeFx.ts` | 96 | unreal | Fx: fx/sudo.md | three | kit SUDO (fx/sudo.md) |
| `src/game/timeline.ts` | 133 | rule | native/client/game/timeline | - | server time, view buffer, interpolation |
| `src/game/toon.ts` | 401 | unreal | Figures: Figures.md, fx/shared.md | three,dom | toon shading |
| `src/game/unitAnim.ts` | 236 | unreal | Figures: Figures.md | - | unit animation |
| `src/game/unitModels.ts` | 388 | unreal | Figures: Figures.md | three,dom,async | unit models |
| `src/game/units.ts` | 1145 | unreal | Figures: Figures.md, Fx.md, fx/shared.md, ui/hud.md; new -> frame/frame | three,dom,net,platform,async,node | units drawn |
| `src/game/uplink.ts` | 48 | rule | native/client/game/uplink | - | the Uplink's choice and channel |
| `src/game/uplinkState.ts` | 304 | rule | native/client/game/uplinkState | - | Uplink transitions |
| `src/game/vfx.ts` | 336 | unreal | Fx: Fx.md, fx/shared.md | three | effects |
| `src/game/vfxAttackFlight.ts` | 208 | rule | native/client/game/vfxAttackFlight | - | AttackFlights: the own predicted basic attack |
| `src/game/vfxBolt.ts` | 46 | unreal | Fx: Fx.md, fx/shared.md | three | effects |
| `src/game/vfxCoreOcclusion.ts` | 87 | unreal | Fx: Fx.md, fx/shared.md | three | effects |
| `src/game/vfxCoreShader.ts` | 95 | unreal | Fx: Fx.md, fx/shared.md | - | effects |
| `src/game/vfxCoreWindow.ts` | 22 | unreal | Fx: Fx.md, fx/shared.md | - | effects |
| `src/game/vfxElimination.ts` | 21 | unreal | Figures: Figures.md, fx/shared.md | - | the fall of a unit |
| `src/game/vfxFallPose.ts` | 44 | unreal | Figures: Figures.md | three | the fall of a unit |
| `src/game/vfxFallenBody.ts` | 94 | unreal | Figures: Figures.md, fx/shared.md | three | the fallen body |
| `src/game/vfxGearSeams.ts` | 66 | unreal | Fx: Fx.md, fx/shared.md | three | effects |
| `src/game/vfxLastHit.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/vfxLastHit.ts` | 15 | unreal | Fx: ui/hud.md | dom,asset | effects |
| `src/game/vfxLastHitModel.ts` | 14 | rule | native/client/game/vfxLastHitModel | - | the Drone reward of a last hit |
| `src/game/vfxOpeningActor.ts` | 40 | unreal | Fx: Fx.md, replaced.md | three,platform | the opening effect |
| `src/game/vfxOpeningData.ts` | 70 | unreal | Fx: Fx.md, replaced.md | platform | the opening effect |
| `src/game/vfxOpeningKit.ts` | 15 | unreal | Fx: Fx.md, replaced.md | three,platform | the opening effect |
| `src/game/vfxOpeningMesh.ts` | 59 | unreal | Fx: Fx.md, replaced.md | three,platform | the opening effect |
| `src/game/vfxParticle.ts` | 52 | unreal | Fx: fx/shared.md | - | effects |
| `src/game/vfxShaders.ts` | 161 | unreal | Fx: Fx.md, fx/shared.md | - | effects |
| `src/game/vfxShotContacts.ts` | 56 | rule | native/client/game/vfxShotContacts | - | where a shot is drawn at contact |
| `src/game/vfxWarningCircle.ts` | 30 | unreal | Fx: fx/shared.md | - | effects |
| `src/game/viewport.ts` | 28 | dropped |  | dom,net | the canvas size |
| `src/game/viewportModel.ts` | 12 | unreal | Settings: settings/sheet.md | - | resolution scaling |
| `src/game/virtualPointer.ts` | 153 | unreal | Game: UI.md, ui/tokens.md | dom | the captured pointer |
| `src/game/voltyFx/attackSync.ts` | 16 | unreal | Fx: fx/volty.md | - | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/basicAttackFx.ts` | 90 | unreal | Fx: fx/volty.md | three | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/castFx.ts` | 140 | unreal | Fx: fx/volty.md | three | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/cutInLook.ts` | 41 | unreal | Fx: fx/volty.md, ui/hud.md | dom,net,node | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/fizz.ts` | 175 | unreal | Fx: fx/volty.md | three | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/selfFx.ts` | 47 | unreal | Fx: fx/volty.md | three | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/shaders.ts` | 402 | unreal | Fx: fx/shared.md, fx/volty.md | - | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/stateFx.ts` | 122 | unreal | Fx: fx/volty.md | three | kit VOLTY (fx/volty.md) |
| `src/game/voltyFx/voltyKit.ts` | 71 | unreal | Fx: fx/volty.md | three,dom,net,node | kit VOLTY (fx/volty.md) |
| `src/game/wallMarks.ts` | 39 | unreal | Fx: Fx.md, fx/shared.md | - | marks on walls |
| `src/game/world.css` | 0 | unreal | UI: UI.md, ui/hud.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/game/world/accessCovers.ts` | 87 | unreal | World: World.md | three,dom,net,node | the world drawn |
| `src/game/world/accessPlan.ts` | 88 | rule | native/client/world/accessPlan | - | World.md section 2 |
| `src/game/world/assetUrl.ts` | 7 | unreal | World: World.md, replaced.md | net,node | the world drawn |
| `src/game/world/atmosphere.ts` | 178 | new | new -> world/lamps | three | lamp colours become Lamp entries (World.md section 2) |
| `src/game/world/atmosphere/distantTraffic.ts` | 136 | unreal | World: World.md | three | the world drawn |
| `src/game/world/atmosphere/hash.ts` | 5 | unreal | World: World.md, replaced.md | - | the world drawn |
| `src/game/world/atmosphere/holoAuras.ts` | 107 | unreal | World: World.md, replaced.md | three | the world drawn |
| `src/game/world/atmosphere/lampGlow.ts` | 75 | unreal | World: World.md | three | the world drawn |
| `src/game/world/atmosphere/lightCones.ts` | 118 | unreal | World: World.md | three | the world drawn |
| `src/game/world/atmosphere/rain.ts` | 169 | unreal | World: World.md | three | the world drawn |
| `src/game/world/atmosphere/steam.ts` | 132 | unreal | World: World.md, native/client/view/world.h | three | the world drawn |
| `src/game/world/buildings/bankPlan.ts` | 72 | rule | native/client/world/buildings/bankPlan | - | World.md section 2 |
| `src/game/world/buildings/blockCourts.ts` | 34 | rule | native/client/world/buildings/blockCourts | - | World.md section 2 |
| `src/game/world/buildings/catalog.ts` | 51 | rule | native/client/world/buildings/catalog | - | World.md section 2 |
| `src/game/world/buildings/cornerLots.ts` | 84 | rule | native/client/world/buildings/cornerLots | - | World.md section 2 |
| `src/game/world/buildings/detail.ts` | 12 | rule | native/client/world/buildings/detail | - | detail levels by quality (lodFiles.ts reads them; switching by distance is Nanite's) |
| `src/game/world/buildings/dimensions.ts` | 24 | rule | native/client/world/buildings/dimensions | - | World.md section 2 |
| `src/game/world/buildings/edges.ts` | 48 | rule | native/client/world/buildings/edges | - | World.md section 2 |
| `src/game/world/buildings/foundations.ts` | 116 | unreal | World: settings/sheet.md | three,dom,net,platform,async,node | foundation meshes |
| `src/game/world/buildings/frontageRows.ts` | 108 | rule | native/client/world/buildings/frontageRows | - | World.md section 2 |
| `src/game/world/buildings/frontageSurvey.ts` | 86 | dropped |  | - | a survey for tests of the TypeScript game |
| `src/game/world/buildings/interiorLots.ts` | 49 | rule | native/client/world/buildings/interiorLots | - | World.md section 2 |
| `src/game/world/buildings/layout.ts` | 142 | rule | native/client/world/buildings/layout | - | World.md section 2 |
| `src/game/world/buildings/lodFiles.ts` | 24 | rule | native/client/world/buildings/lodFiles | - | World.md section 2 |
| `src/game/world/buildings/lowerCity.ts` | 84 | rule | native/client/world/buildings/lowerCity | - | World.md section 2 |
| `src/game/world/buildings/mesh.ts` | 255 | unreal | World: World.md, fx/shared.md | three | building meshes |
| `src/game/world/buildings/neighbourShops.ts` | 42 | rule | native/client/world/buildings/neighbourShops | - | World.md section 2 |
| `src/game/world/buildings/objectiveLandmarks.ts` | 62 | rule | native/client/world/buildings/objectiveLandmarks | - | World.md section 2 |
| `src/game/world/buildings/plantedFurniture.ts` | 23 | rule | native/client/world/buildings/plantedFurniture | - | World.md section 2 |
| `src/game/world/buildings/plots.ts` | 47 | rule | native/client/world/buildings/plots | - | World.md section 2 |
| `src/game/world/buildings/residences.ts` | 46 | rule | native/client/world/buildings/residences | - | World.md section 2 |
| `src/game/world/buildings/streets.ts` | 128 | unreal | World: World.md | three,dom,net,platform,async,node | street meshes |
| `src/game/world/buildings/streetside.ts` | 39 | rule | native/client/world/buildings/streetside | - | World.md section 2 |
| `src/game/world/buildings/windowCatalog.json` | 0 | unreal | World: World.md, replaced.md | - | window data of the meshes |
| `src/game/world/buildings/windowSockets.ts` | 46 | unreal | World: World.md, replaced.md | - | window sockets of the meshes |
| `src/game/world/cityPlan.ts` | 55 | rule | native/client/world/cityPlan | - | a test proxy (World.md section 2), translated because worldPlanStreets.test.ts checks the translated streets with it |
| `src/game/world/contours.ts` | 176 | rule | native/client/world/contours | - | World.md section 2 |
| `src/game/world/drawnGround.ts` | 71 | rule | native/client/world/drawnGround | - | World.md section 2 |
| `src/game/world/edgeFinish.ts` | 44 | unreal | World: World.md | - | the world drawn |
| `src/game/world/edgeStock.ts` | 29 | rule | native/client/world/edgeStock | - | World.md section 2 |
| `src/game/world/enamelPlan.ts` | 116 | rule | native/client/world/enamelPlan | - | World.md section 2 |
| `src/game/world/exchangeGuides.ts` | 20 | rule | native/client/world/exchangeGuides | - | World.md section 2 |
| `src/game/world/exchangeLights.ts` | 7 | unreal | World: World.md, replaced.md | three,dom,net,platform,async,node | the world drawn |
| `src/game/world/exchangePaint.ts` | 43 | unreal | World: World.md, replaced.md | three,net,node | the world drawn |
| `src/game/world/fields.ts` | 144 | rule | native/client/world/fields | - | World.md section 2 |
| `src/game/world/filteredStock.ts` | 21 | rule | native/client/world/filteredStock | - | World.md section 2 |
| `src/game/world/fixtures.ts` | 17 | rule | native/client/world/fixtures | - | World.md section 2 |
| `src/game/world/floorClearance.ts` | 8 | rule | native/client/world/floorClearance | - | World.md section 2 |
| `src/game/world/foregroundBank.ts` | 13 | rule | native/client/world/foregroundBank | - | World.md section 2 |
| `src/game/world/framePort.ts` | 47 | rule | native/client/world/framePort | - | World.md section 2 |
| `src/game/world/furniturePlan.ts` | 30 | rule | native/client/world/furniturePlan | - | World.md section 2 |
| `src/game/world/galleryPlan.ts` | 13 | dropped |  | - | test proxy (World.md section 2) |
| `src/game/world/groundAudit/inventory.ts` | 108 | rule | native/client/world/layout | - | World.md section 2: becomes layout, which fills view::World |
| `src/game/world/groundAudit/measure.ts` | 168 | dropped |  | - | checks of the TypeScript game (World.md section 2) |
| `src/game/world/groundAudit/placed.ts` | 84 | dropped |  | - | checks of the TypeScript game (World.md section 2) |
| `src/game/world/groundAudit/shape.ts` | 128 | dropped |  | - | checks of the TypeScript game (World.md section 2) |
| `src/game/world/groundAudit/tolerances.ts` | 66 | dropped |  | - | checks of the TypeScript game (World.md section 2) |
| `src/game/world/installedFixture.ts` | 97 | unreal | World: World.md, replaced.md | three,dom,net,platform,async | the world drawn |
| `src/game/world/kit.ts` | 161 | unreal | World: World.md | three,dom | the world drawn |
| `src/game/world/kitDelivery.ts` | 52 | rule | native/client/world/kitDelivery | - | World.md section 2 |
| `src/game/world/kitNearField.ts` | 17 | unreal | World: World.md, replaced.md | net,platform | the world drawn |
| `src/game/world/kitOutlines.ts` | 75 | unreal | World: World.md, replaced.md | three | the world drawn |
| `src/game/world/kitShader.ts` | 607 | new | new -> world/marks | three,dom,net,platform,async,node | the Core ring and berths (lines 252-268) become Mark entries (World.md section 2) |
| `src/game/world/kitVisibility.ts` | 72 | unreal | World: World.md | three | the world drawn |
| `src/game/world/kitchenVents.ts` | 19 | rule | native/client/world/kitchenVents | - | World.md section 2 |
| `src/game/world/lampSites.ts` | 38 | rule | native/client/world/lampSites | - | World.md section 2 |
| `src/game/world/lettering.ts` | 49 | unreal | World: World.md, replaced.md | three,net,node | the world drawn |
| `src/game/world/lightBake.ts` | 59 | unreal | World: World.md | three,dom | the world drawn |
| `src/game/world/lightScreens.ts` | 154 | unreal | World: World.md | - | the world drawn |
| `src/game/world/markings.ts` | 36 | unreal | World: World.md, replaced.md | three,dom,net,node | the world drawn |
| `src/game/world/materialLayer.ts` | 112 | unreal | World: World.md | three | the world drawn |
| `src/game/world/modelTier.ts` | 49 | rule | native/client/world/modelTier | - | the tier of a delivered model by quality (propFiles.ts reads it) |
| `src/game/world/nodeHalo.ts` | 121 | new | new -> world/marks | three | the hexes of Nodes and Gates become Mark entries (World.md section 2) |
| `src/game/world/overlook.ts` | 81 | rule | native/client/world/overlook | - | World.md section 2 |
| `src/game/world/packedInstances.ts` | 95 | unreal | World: World.md, replaced.md | three | the world drawn |
| `src/game/world/paint.ts` | 10 | unreal | World: World.md, replaced.md | dom | the world drawn |
| `src/game/world/pavingStock.ts` | 74 | unreal | World: World.md; new -> world/marks | - | the paving drawn |
| `src/game/world/placements.ts` | 148 | rule | native/client/world/placements | - | World.md section 2 |
| `src/game/world/plates/arcade.ts` | 38 | dropped |  | - | test proxy of plates/ (World.md section 2: seven test-only files) |
| `src/game/world/plates/brushPlan.ts` | 115 | rule | native/client/world/plates/brushPlan | - | World.md section 2 |
| `src/game/world/plates/canopyExposure.ts` | 24 | unreal | World: World.md | - | the world drawn |
| `src/game/world/plates/canopyLight.ts` | 24 | unreal | World: World.md | three | the world drawn |
| `src/game/world/plates/commercial.ts` | 31 | rule | native/client/world/plates/commercial | - | World.md section 2 |
| `src/game/world/plates/concourse.ts` | 46 | dropped |  | - | test proxy of plates/ |
| `src/game/world/plates/cover.ts` | 118 | unreal | World: World.md, settings/sheet.md | three,dom,net,platform,async,node | the world drawn |
| `src/game/world/plates/curb.ts` | 31 | rule | native/client/world/plates/curb | - | World.md section 2 |
| `src/game/world/plates/exchanges.ts` | 27 | dropped |  | - | test proxy of plates/ |
| `src/game/world/plates/faceSource.ts` | 1 | unreal | World: World.md, replaced.md | - | the world drawn |
| `src/game/world/plates/frontages.ts` | 30 | dropped |  | - | test proxy of plates/ |
| `src/game/world/plates/geometry.ts` | 55 | unreal | World: World.md | three | the world drawn |
| `src/game/world/plates/landmarks.ts` | 59 | rule | native/client/world/plates/landmarks | - | World.md section 2 |
| `src/game/world/plates/laneSection.ts` | 11 | rule | native/client/world/plates/laneSection | - | World.md section 2 |
| `src/game/world/plates/layout.ts` | 46 | unreal | World: World.md, replaced.md | - | the world drawn |
| `src/game/world/plates/library.ts` | 22 | unreal | World: World.md | asset | the world drawn |
| `src/game/world/plates/material.ts` | 128 | unreal | World: World.md | three | the world drawn |
| `src/game/world/plates/nodeShops.ts` | 27 | dropped |  | - | test proxy of plates/ |
| `src/game/world/plates/promenade.ts` | 20 | dropped |  | - | test proxy of plates/ |
| `src/game/world/plates/proxies.ts` | 38 | dropped | lift 1 -> world/plates/proxies | - | the proxy volumes of the test-only plates |
| `src/game/world/plates/scenery.ts` | 99 | unreal | World: World.md, settings/sheet.md | three,dom,net,node | the world drawn |
| `src/game/world/plates/specimens.ts` | 91 | unreal | World: World.md, replaced.md | three | the world drawn |
| `src/game/world/plates/steam.ts` | 52 | unreal | World: World.md, replaced.md | three | the world drawn |
| `src/game/world/plates/surfaceFinish.ts` | 20 | unreal | World: World.md, replaced.md | three,dom,net,node | the world drawn |
| `src/game/world/printFrame.ts` | 13 | rule | native/client/world/printFrame | - | World.md section 2 |
| `src/game/world/programs/coat.ts` | 107 | unreal | World: fx/shared.md | three | the world drawn |
| `src/game/world/programs/fieldKit.ts` | 125 | unreal | World: fx/shared.md | three,dom,net,platform,async,node | the world drawn |
| `src/game/world/programs/objects.ts` | 27 | unreal | Fx: fx/shared.md, ui/hud.md | - | Program objects drawn |
| `src/game/world/programs/summonSkins.ts` | 41 | unreal | World: fx/shared.md | three,dom,net,platform,async,node | the world drawn |
| `src/game/world/propFiles.ts` | 7 | rule | native/client/world/propFiles | - | the tier files of a prop (lodFiles.ts reads them) |
| `src/game/world/rainFilm.ts` | 122 | unreal | World: World.md | three,dom,net,node | the world drawn |
| `src/game/world/random.ts` | 11 | rule | native/client/world/random | - | World.md section 2 |
| `src/game/world/sceneryCutaway.ts` | 15 | unreal | World: World.md | - | the world drawn |
| `src/game/world/shaderCommon.ts` | 113 | unreal | World: World.md | three | the world drawn |
| `src/game/world/shopInteriors.ts` | 39 | unreal | World: World.md, replaced.md | three,dom,net,node | the world drawn |
| `src/game/world/shopPlan.ts` | 88 | rule | native/client/world/shopPlan | - | World.md section 2 |
| `src/game/world/sky.ts` | 42 | unreal | World: World.md, replaced.md | three,dom,net,node | the world drawn |
| `src/game/world/solidFootprints.ts` | 84 | rule | native/client/world/solidFootprints | - | World.md section 2 |
| `src/game/world/solidSurvey.ts` | 40 | rule | native/client/world/solidSurvey | - | a survey that solidFootprints.test.ts checks the translated layout with |
| `src/game/world/spatialCells.ts` | 11 | unreal | World: World.md | - | the world drawn |
| `src/game/world/streamTexture.ts` | 27 | unreal | World: World.md, replaced.md | three,dom | the world drawn |
| `src/game/world/streetClearance.ts` | 71 | rule | native/client/world/streetClearance | - | street pieces that step aside (streetDressing and streetSigns place with it) |
| `src/game/world/streetDressing.ts` | 75 | rule | native/client/world/streetDressing | - | World.md section 2 |
| `src/game/world/streetLamps.ts` | 9 | unreal | World: World.md, replaced.md | three,dom,net,platform,async,node | the world drawn |
| `src/game/world/streetPlan.ts` | 99 | rule | native/client/world/streetPlan | - | World.md section 2 |
| `src/game/world/streetSigns.ts` | 831 | rule | native/client/world/streetSigns | - | World.md section 2 |
| `src/game/world/structureFootprint.ts` | 7 | rule | native/client/world/structureFootprint | - | World.md section 2 |
| `src/game/world/structureLight.ts` | 59 | unreal | World: World.md | three | the world drawn |
| `src/game/world/structureLightPlan.ts` | 13 | rule | native/client/world/structureLightPlan | - | World.md section 2 |
| `src/game/world/structureShader.ts` | 176 | unreal | World: Figures.md, World.md, replaced.md | three | the world drawn |
| `src/game/world/surfaces.ts` | 21 | unreal | World: World.md | three,dom,net,node | floor textures (World.md lists it as data; it holds only textures: finding) |
| `src/game/world/teamRing.ts` | 71 | unreal | World: Figures.md | three | the world drawn |
| `src/game/world/unitShader.ts` | 309 | unreal | World: Figures.md, fx/shared.md | three,dom | the world drawn |
| `src/game/world/utilityPlan.ts` | 26 | dropped |  | - | test proxy (World.md section 2) |
| `src/game/world/wetRoad.ts` | 139 | unreal | World: World.md | - | the world drawn |
| `src/game/world/wetness.ts` | 111 | unreal | World: World.md | - | the world drawn |
| `src/game/world/windowReflections.ts` | 744 | unreal | World: World.md, replaced.md; new -> world/lamps | three,dom | window reflections baked (Unreal lights them) |
| `src/game/world/yardSurfacePlan.ts` | 47 | rule | native/client/world/yardSurfacePlan | - | World.md section 2 |
| `src/game/world/yardSurfaces.ts` | 62 | unreal | World: World.md | three,dom,net,platform,async,node | the world drawn |
| `src/game/worldCheck.ts` | 259 | dropped |  | - | a check of the browser's ground shaders against the grid |
| `src/game/worldLibrary.ts` | 229 | unreal | World: Figures.md | three,dom,net,platform,async | the world drawn |
| `src/game/worldLight.ts` | 42 | unreal | World: World.md | three | the world drawn |
| `src/game/worldPlan.ts` | 328 | rule | native/client/world/worldPlan | - | the layout's first stage (World.md section 2) |
| `src/game/worldShaders.ts` | 4 | unreal | World: World.md, replaced.md | - | the world drawn |
| `src/game/worldView.ts` | 505 | unreal | World: World.md, settings/sheet.md | three,dom,net,platform,async,asset,node | the world drawn |
| `src/keybindings.ts` | 208 | new | lift 11 -> keybindings; new -> session/store | dom,storage,platform,async | loading and saving the bindings; key events are the drawing side's |
| `src/lobby.ts` | 290 | new | new -> session/session | dom,webaudio,storage,net,worker,platform,async,asset | home, room, queue and the start of a match: the session's state machine |
| `src/main.ts` | 188 | new | new -> session/client; new -> session/seamClient | three,dom,webaudio,storage,net,timer,frame,worker,platform,async,asset,node | the boot and the screen flow become Client::create and the session; the DOM boot is dropped |
| `src/menu/art.ts` | 33 | unreal | UI: UI.md, ui/menus.md, ui/tokens.md | dom,net,platform,asset | the menu's views (ui/menus.md) |
| `src/menu/dom.ts` | 37 | unreal | UI: replaced.md | dom | the menu's views (ui/menus.md) |
| `src/menu/graphicsPanel.ts` | 62 | unreal | UI: Settings.md, settings/sheet.md, ui/menus.md | dom,storage,asset | the menu's views (ui/menus.md) |
| `src/menu/home.ts` | 72 | unreal | UI: ui/menus.md, native/client/view/intents.h | dom,asset | the menu's views (ui/menus.md) |
| `src/menu/keyPanel.ts` | 75 | unreal | UI: ui/hud.md, ui/menus.md | dom,storage,net,platform,async,asset | the menu's views (ui/menus.md) |
| `src/menu/keyPanelModel.ts` | 56 | rule | native/client/menu/keyPanelModel | - | the menu's models |
| `src/menu/operative.ts` | 48 | unreal | UI: ui/menus.md | dom,storage,net,platform,async,asset | the menu's views (ui/menus.md) |
| `src/menu/operativeModel.ts` | 36 | rule | native/client/menu/operativeModel | - | the menu's models |
| `src/menu/playModel.ts` | 47 | rule | native/client/menu/playModel | - | the menu's models |
| `src/menu/room.ts` | 90 | unreal | UI: ui/menus.md, native/client/view/intents.h | dom,storage,net,platform,async,asset | the menu's views (ui/menus.md) |
| `src/menu/roomModel.ts` | 62 | rule | native/client/menu/roomModel | - | the menu's models |
| `src/menu/settingsPanel.ts` | 52 | unreal | UI: settings/sheet.md, ui/hud.md, ui/menus.md | dom,storage,asset | the menu's views (ui/menus.md) |
| `src/menu/shell.ts` | 63 | unreal | UI: ui/menus.md | dom,storage,net,platform,async,asset | the menu's views (ui/menus.md) |
| `src/menu/stage3d.ts` | 615 | unreal | UI: ui/menus.md | three,dom,net,frame,platform,async,asset | the 3D stage of the menu |
| `src/menu/stageArt.ts` | 38 | unreal | UI: settings/sheet.md, ui/hud.md, ui/menus.md | dom,storage,net,platform,async,asset | the menu's views (ui/menus.md) |
| `src/menu/stageLayout.ts` | 106 | unreal | UI: ui/menus.md | - | layout of the 3D stage (presentation) |
| `src/menu/stagePoses.ts` | 185 | unreal | UI: Figures.md, replaced.md | - | poses of the 3D stage (presentation) |
| `src/menu/voice.ts` | 32 | unreal | Audio: ui/menus.md | dom,webaudio,net,platform,asset | a figure's voice sample in the menu |
| `src/meshopt.d.ts` | 0 | dropped |  | - | types of a WebAssembly decoder |
| `src/net.ts` | 248 | new | new -> session/connection; new -> session/netTransport | dom,storage,net,worker,platform,async | the connection's life: hello, token, reconnect, ping, command numbers |
| `src/presets/autoBuy.ts` | 164 | rule | native/client/presets/autoBuy | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/autoBuyPlan.ts` | 117 | rule | native/client/presets/autoBuyPlan | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/editorView.ts` | 215 | unreal | UI: native/client/view/intents.h, native/client/view/shop.h | dom,storage,net,platform,async,asset | the build-order editor |
| `src/presets/entries.ts` | 169 | rule | native/client/presets/entries | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/library.ts` | 115 | rule | native/client/presets/library | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/matchAutoBuy.ts` | 19 | new | new -> match/match | storage | auto-buy started with the match from the stored library |
| `src/presets/menuModel.ts` | 58 | rule | native/client/presets/menuModel | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/menuPanel.ts` | 165 | unreal | UI: native/client/view/intents.h, native/client/view/shop.h | dom,storage,net,platform,async,asset | the build-order tile |
| `src/presets/orderList.ts` | 33 | unreal | UI: replaced.md | dom | the list of entries |
| `src/presets/orderModel.ts` | 138 | rule | native/client/presets/orderModel | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/referencePreview.ts` | 14 | rule | native/client/presets/referencePreview | - | the reference shop outside a match |
| `src/presets/share.ts` | 119 | rule | native/client/presets/share | - | build orders: entries, library, order model, auto-buy, sharing |
| `src/presets/shareView.ts` | 89 | unreal | UI: replaced.md | dom,net,platform,async | import and export (file and clipboard are the platform's) |
| `src/presets/storage.ts` | 101 | new | lift 1 -> presets/syncState; new -> session/store | storage,net,async | the library kept in the user directory instead of localStorage |
| `src/programs/describe.ts` | 1099 | rule | native/client/programs/describe | - | tooltips and summaries of Programs |
| `src/programs/focus.ts` | 238 | rule | native/client/programs/focus | - | what a Program is about |
| `src/programs/iconUrls.ts` | 66 | unreal | UI: UI.md, ui/tokens.md | asset | icon files and their tint |
| `src/programs/model.ts` | 193 | rule | native/client/programs/model | - | ProgramBook, ProgramInfo |
| `src/programs/visual.ts` | 14 | rule | native/client/programs/visual | - | look of a Program by pattern |
| `src/programs/visuals.ts` | 58 | unreal | UI: replaced.md | dom,asset | icons drawn |
| `src/scripts/center.ts` | 185 | unreal | UI: replaced.md | dom,storage,async,asset | the scripts tile |
| `src/scripts/handOrder.ts` | 139 | rule | native/client/scripts/handOrder | - | levels, library, keys, hand order, overlay model |
| `src/scripts/hostApi.ts` | 64 | dropped |  | net,worker,asset,node | the Web Worker's side of the script host |
| `src/scripts/levels.ts` | 62 | rule | native/client/scripts/levels | - | levels, library, keys, hand order, overlay model |
| `src/scripts/library.ts` | 377 | rule | native/client/scripts/library | - | levels, library, keys, hand order, overlay model |
| `src/scripts/lobbyPanel.ts` | 619 | unreal | UI: UI.md, ui/menus.md | dom,storage,platform,async,asset | the scripts panel of the room |
| `src/scripts/node-stub.d.ts` | 0 | dropped |  | - | types for the bundler |
| `src/scripts/overlayModel.ts` | 94 | rule | native/client/scripts/overlayModel | - | levels, library, keys, hand order, overlay model |
| `src/scripts/runtime.ts` | 426 | new | lift 4 -> scripts/runtimeView; new -> match/scripts | async | the match's script on the native script host (no worker, no WebAssembly) |
| `src/scripts/scriptKeys.ts` | 107 | rule | native/client/scripts/scriptKeys | - | levels, library, keys, hand order, overlay model |
| `src/scripts/scripts.css` | 0 | unreal | UI: ui/menus.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/scripts/session.ts` | 262 | new | new -> match/scripts | dom,storage,async,asset | the script side of a match |
| `src/scripts/worker.ts` | 6 | dropped |  | platform | the Web Worker's entry |
| `src/settings.ts` | 108 | new | lift 2 -> settings; new -> session/store | storage,net,platform | where they are kept: localStorage becomes a file in the user directory |
| `src/shop/advancedEditor.ts` | 153 | unreal | UI: ui/shop.md, native/client/view/editor.h, native/client/view/intents.h; new -> frame/editor | dom,timer,frame,asset | the editor's frame |
| `src/shop/characterModel.ts` | 293 | rule | native/client/shop/characterModel | - | the shop's and the editor's models |
| `src/shop/editor.css` | 0 | unreal | UI: ui/shop.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/shop/editor.ts` | 1140 | unreal | UI: ui/shop.md, native/client/view/editor.h, native/client/view/intents.h; new -> frame/editor | dom,timer,frame,asset | the advanced editor's form |
| `src/shop/editorAmounts.ts` | 53 | rule | native/client/shop/editorAmounts | - | the shop's and the editor's models |
| `src/shop/editorContext.ts` | 110 | rule | native/client/shop/editorContext | - | the shop's and the editor's models |
| `src/shop/editorDefaults.ts` | 243 | rule | native/client/shop/editorDefaults | - | the shop's and the editor's models |
| `src/shop/editorEdits.ts` | 96 | rule | native/client/shop/editorEdits | - | the shop's and the editor's models |
| `src/shop/editorErrors.ts` | 118 | rule | native/client/shop/editorErrors | - | the shop's and the editor's models |
| `src/shop/editorHistory.ts` | 71 | rule | native/client/shop/editorHistory | - | the shop's and the editor's models |
| `src/shop/editorLabels.ts` | 193 | rule | native/client/shop/editorLabels | - | the shop's and the editor's models |
| `src/shop/editorModel.ts` | 12 | rule | native/client/shop/editorModel | - | the shop's and the editor's models |
| `src/shop/editorNodes.ts` | 195 | rule | native/client/shop/editorNodes | - | the shop's and the editor's models |
| `src/shop/editorNumbers.ts` | 93 | rule | native/client/shop/editorNumbers | - | the shop's and the editor's models |
| `src/shop/editorPaths.ts` | 63 | rule | native/client/shop/editorPaths | - | the shop's and the editor's models |
| `src/shop/editorPrimitives.ts` | 42 | rule | native/client/shop/editorPrimitives | - | the shop's and the editor's models |
| `src/shop/elements.ts` | 14 | unreal | UI: replaced.md | dom | DOM helpers |
| `src/shop/programIds.ts` | 38 | rule | native/client/shop/programIds | - | the shop's and the editor's models |
| `src/shop/purchase.ts` | 169 | rule | native/client/shop/purchase | - | the shop's and the editor's models |
| `src/shop/scalingChoices.ts` | 25 | rule | native/client/shop/scalingChoices | - | the shop's and the editor's models |
| `src/shop/sellLock.ts` | 37 | rule | native/client/shop/sellLock | - | the shop's and the editor's models |
| `src/shop/sellLockControl.ts` | 28 | unreal | UI: replaced.md | dom | the sell lock's button |
| `src/shop/sheetControls.ts` | 297 | unreal | UI: replaced.md | dom,asset | controls of a row |
| `src/shop/sheetCopy.ts` | 98 | rule | native/client/shop/sheetCopy | - | the shop's and the editor's models |
| `src/shop/sheetDrawers.ts` | 287 | unreal | UI: replaced.md | dom,asset | drawers of a slot |
| `src/shop/sheetEffectRows.ts` | 221 | unreal | UI: replaced.md | dom,asset | rows of an effect |
| `src/shop/sheetEffects.ts` | 176 | rule | native/client/shop/sheetEffects | - | the shop's and the editor's models |
| `src/shop/sheetHold.ts` | 90 | unreal | UI: replaced.md | platform | press-and-hold repeat of a button |
| `src/shop/sheetIconUrls.ts` | 22 | unreal | UI: replaced.md | asset | icon files |
| `src/shop/sheetIcons.ts` | 265 | rule | native/client/shop/sheetIcons | - | the shop's and the editor's models |
| `src/shop/sheetInspector.ts` | 54 | unreal | UI: ui/shop.md, native/client/view/shop.h | dom | the inspector card |
| `src/shop/sheetModel.ts` | 168 | rule | native/client/shop/sheetModel | - | the shop's and the editor's models |
| `src/shop/sheetNav.ts` | 239 | rule | native/client/shop/sheetNav | - | the shop's and the editor's models |
| `src/shop/sheetPairs.ts` | 267 | rule | native/client/shop/sheetPairs | - | the shop's and the editor's models |
| `src/shop/sheetProgramView.ts` | 216 | rule | native/client/shop/sheetProgramView | - | the shop's and the editor's models |
| `src/shop/sheetRows.ts` | 260 | unreal | UI: replaced.md | dom,asset | rows drawn |
| `src/shop/sheetTree.ts` | 88 | rule | native/client/shop/sheetTree | - | the shop's and the editor's models |
| `src/shop/sheetTypes.ts` | 277 | rule | native/client/shop/sheetTypes | - | the shop's and the editor's models |
| `src/shop/sheetView.ts` | 319 | unreal | UI: ui/shop.md, native/client/view/intents.h; new -> frame/shop | dom,platform,asset | the sheet's three panels |
| `src/shop/shop.ts` | 301 | unreal | UI: ui/shop.md, native/client/view/intents.h; new -> frame/shop | dom,storage,net,timer,frame,platform,async,asset | the shop window |
| `src/shop/starters.ts` | 39 | rule | native/client/shop/starters | - | the shop's and the editor's models |
| `src/shop/upgrades.ts` | 46 | rule | native/client/shop/upgrades | - | the shop's and the editor's models |
| `src/style.css` | 0 | unreal | UI: ui/hud.md, ui/menus.md | - | page style |
| `src/ui/components.css` | 0 | unreal | UI: UI.md, ui/menus.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/concealment.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/graphics.css` | 0 | unreal | UI: settings/sheet.md, ui/menus.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/hud-dialogs.css` | 0 | unreal | UI: ui/hud.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/hud-programs.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/hud-scripts.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/hud-status.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/hud-transients.css` | 0 | unreal | UI: ui/hud.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/hud.css` | 0 | unreal | UI: UI.md, ui/hud.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/keys.css` | 0 | unreal | UI: ui/hud.md, ui/menus.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/loading.css` | 0 | unreal | UI: ui/menus.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/menu-room.css` | 0 | unreal | UI: ui/menus.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/menu.css` | 0 | unreal | UI: UI.md, ui/menus.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/presets.css` | 0 | unreal | UI: ui/shop.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/shop-controls.css` | 0 | unreal | UI: replaced.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/shop-drawers.css` | 0 | unreal | UI: replaced.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/shop-scaling.css` | 0 | unreal | UI: replaced.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/shop.css` | 0 | unreal | UI: replaced.md | - | style sheets become Slate styles (ui/tokens.md) |
| `src/ui/tokens.css` | 0 | unreal | UI: UI.md, ui/menus.md, ui/tokens.md | - | style sheets become Slate styles (ui/tokens.md) |
| `test/account-confirm.test.ts` | 141 | dropped |  | dom,net,platform,async | tests what is not translated: <module> uses deleteAccount of src/account/account.ts (new) |
| `test/account.test.ts` | 104 | dropped |  | dom,platform | tests what is not translated: <module> uses base64urlFromBytes of src/account/webauthn.ts (dropped) |
| `test/afkFx.test.ts` | 140 | dropped |  | three,dom,net,node | tests what the Figures module replaces (game/basicAttackSync.ts, game/figureFx/afk.ts, game/afkFx/afkKit.ts, game/afkFx/palette.ts, game/afkFx/shapes.ts, game/afkFx/attackSync.ts, game/heroFx/registry.ts); its numbers are in the module's design |
| `test/assetCache.test.ts` | 72 | dropped |  | dom,net,timer,platform,async | tests what is not translated: <module> uses fetchKept of src/game/assetCache.ts (dropped) |
| `test/assets.test.ts` | 141 | dropped |  | three,dom,net,platform,async,node | tests what the Audio module replaces (audio/bank.ts, game/figures.ts, game/units.ts); its numbers are in the module's design |
| `test/audioOverhaul.test.ts` | 313 | rule | native/tests/client/audioOverhaul.test | node | tests translated files |
| `test/autoBuy.test.ts` | 225 | rule | native/tests/client/autoBuy.test | - | tests translated files |
| `test/autoBuyMatch.test.ts` | 156 | dropped |  | async | needs the browser: async (<module> -> async) |
| `test/basicAttackSync.test.ts` | 167 | dropped |  | - | tests what the Figures module replaces (game/basicAttackSync.ts, game/figureAnim.ts); its numbers are in the module's design |
| `test/brushBeds.test.ts` | 59 | dropped |  | - | tests what the World module replaces (game/world/plates/canopyExposure.ts); its numbers are in the module's design |
| `test/buildOrderFormat.test.ts` | 181 | dropped |  | async | needs the browser: async (<module> -> async) |
| `test/buildingDetail.test.ts` | 31 | dropped |  | node | tests what is not translated: <module> uses surveyRoutes of scripts/worldSurvey/routes.ts (undecided) |
| `test/buildingPlots.test.ts` | 49 | rule | native/tests/client/buildingPlots.test | net,node | tests translated files |
| `test/buildingTiers.test.ts` | 38 | rule | native/tests/client/buildingTiers.test | net,node | tests translated files |
| `test/camera.test.ts` | 85 | dropped |  | three | tests what the Game module replaces (game/camera.ts); its numbers are in the module's design |
| `test/castPredict.test.ts` | 445 | rule | native/tests/client/castPredict.test | - | tests translated files |
| `test/castQueue.test.ts` | 100 | rule | native/tests/client/castQueue.test | - | tests translated files |
| `test/casting.test.ts` | 149 | rule | native/tests/client/casting.test | - | tests translated files |
| `test/celShadow.test.ts` | 25 | dropped |  | three | tests what is not translated: <module> uses celShadowUniforms of src/game/render/celShadow.ts (dropped) |
| `test/characterModel.test.ts` | 128 | rule | native/tests/client/characterModel.test | - | tests translated files |
| `test/chargeWait.test.ts` | 40 | rule | native/tests/client/chargeWait.test | - | tests translated files |
| `test/combatReadability.test.ts` | 180 | dropped |  | three | tests what the UI module replaces (game/plateLayout.ts, game/combatNumberLayout.ts, game/maceContact.ts, game/selfSilhouette.ts); its numbers are in the module's design |
| `test/concealment.test.ts` | 77 | dropped |  | three | tests what the Figures module replaces (game/concealLook.ts); its numbers are in the module's design |
| `test/contactBeat.test.ts` | 112 | dropped |  | - | tests what the Fx module replaces (game/contactBeat.ts, game/lineHandoff.ts, game/unitAnim.ts); its numbers are in the module's design |
| `test/downloads.test.ts` | 26 | dropped |  | dom,net,platform,async | tests what the UI module replaces (game/loading/downloads.ts); its numbers are in the module's design |
| `test/drawnSpeed.test.ts` | 52 | rule | native/tests/client/drawnSpeed.test | - | tests translated files |
| `test/editor.test.ts` | 528 | rule | native/tests/client/editor.test | node | tests translated files |
| `test/emptySlotModel.test.ts` | 11 | rule | native/tests/client/emptySlotModel.test | - | tests translated files |
| `test/enamel.test.ts` | 30 | dropped |  | - | tests what the World module replaces (game/worldLibrary.ts); its numbers are in the module's design |
| `test/escapeLatency.test.ts` | 135 | rule | native/tests/client/escapeLatency.test | - | tests translated files |
| `test/fakeDom.ts` | 149 | dropped |  | platform | a stand-in DOM for tests of views |
| `test/fieldObjects.test.ts` | 58 | dropped |  | net,node | tests what the Fx module replaces (game/world/plates/concourse.ts, game/world/programs/objects.ts); its numbers are in the module's design |
| `test/fieldProvenance.test.ts` | 201 | dropped |  | platform,node | tests what the Figures module replaces (game/structureModels.ts, game/worldLibrary.ts, game/field/objects.ts, game/world/programs/objects.ts, game/vfxOpeningData.ts); its numbers are in the module's design |
| `test/figureAnim.test.ts` | 310 | dropped |  | - | tests what the Figures module replaces (game/figureAnim.ts); its numbers are in the module's design |
| `test/figureFx.test.ts` | 221 | dropped |  | node | tests what the UI module replaces (game/colors.ts, game/figureFx/catalog.ts, game/figureFx/arcPaths.ts, game/figureFx/planner.ts, game/figureFx/types.ts); its numbers are in the module's design |
| `test/figureKits.test.ts` | 95 | dropped |  | three,dom,net,node | tests what the Figures module replaces (game/figureAnim.ts, game/figureFx/types.ts, game/heroFx/registry.ts, game/sudoFx/sudoFxManager.ts); its numbers are in the module's design |
| `test/firstCastGuideModel.test.ts` | 21 | rule | native/tests/client/firstCastGuideModel.test | - | tests translated files |
| `test/firstProgramGuideModel.test.ts` | 26 | rule | native/tests/client/firstProgramGuideModel.test | - | tests translated files |
| `test/foregroundBank.test.ts` | 18 | rule | native/tests/client/foregroundBank.test | - | tests translated files |
| `test/frontageRows.test.ts` | 92 | dropped |  | - | tests what the World module replaces (game/worldLibrary.ts, game/world/buildings/frontageSurvey.ts, game/world/buildings/windowCatalog.json, game/world/buildings/windowSockets.ts); its numbers are in the module's design |
| `test/gapCloserLatency.test.ts` | 133 | rule | native/tests/client/gapCloserLatency.test | - | tests translated files |
| `test/groundAudit.test.ts` | 47 | dropped |  | - | tests what is not translated: <module> uses findingCounts of scripts/groundAudit/audit.ts (undecided) |
| `test/haloFx.test.ts` | 369 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/fxLights.ts, game/figureFx/types.ts, game/haloFx/basicAttackFx.ts, game/haloFx/countInFx.ts, game/haloFx/draw.ts, game/haloFx/geometries.ts, game/haloFx/haloKit.ts, game/haloFx/micFx.ts, game/haloFx/programHitFx.ts, game/haloFx/uplinkFx.ts, game/sudoFx/bodyMotion.ts, game/heroFx/heroKit.ts, game/heroFx/registry.ts, game/sudoFx/fxKit.ts, game/sudoFx/ghostSnapshot.ts, game/sudoFx/sparks.ts); its numbers are in the module's design |
| `test/heroRenderConfig.test.ts` | 105 | dropped |  | three | tests what the Figures module replaces (game/figureLighting.ts, game/figureShader.ts, game/heroRenderConfig.ts); its numbers are in the module's design |
| `test/heroRenderHalo.test.ts` | 22 | dropped |  | - | tests what the Figures module replaces (game/heroRenderConfig.ts); its numbers are in the module's design |
| `test/heroRenderHush.test.ts` | 59 | dropped |  | net,node | tests what the Figures module replaces (game/heroRenderConfig.ts); its numbers are in the module's design |
| `test/hitFeedback.test.ts` | 88 | dropped |  | - | tests what the UI module replaces (game/combatNumberLayout.ts, game/programLaunch.ts); its numbers are in the module's design |
| `test/hudCache.test.ts` | 41 | rule | native/tests/client/hudCache.test | - | tests translated files |
| `test/hudModels.test.ts` | 250 | rule | native/tests/client/hudModels.test | - | tests translated files |
| `test/hushFx.test.ts` | 158 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/heroFx/registry.ts, game/hushFx/hushKit.ts, game/hushFx/layout.ts, game/hushFx/pools.ts, game/sudoFx/meshEngine.ts); its numbers are in the module's design |
| `test/instancedFxShader.test.ts` | 65 | dropped |  | three | tests what the Fx module replaces (game/hushFx/shaderCommon.ts, game/sudoFx/shaders.ts, game/sudoFx/meshEngine.ts, game/sudoFx/instancedShader.ts); its numbers are in the module's design |
| `test/keyBindings.test.ts` | 111 | dropped |  | dom,storage,platform,async | tests what is not translated: <module> uses KeyMap of src/keybindings.ts (new) |
| `test/kitVisibility.test.ts` | 26 | dropped |  | - | tests what the World module replaces (game/world/kitVisibility.ts); its numbers are in the module's design |
| `test/kitchenVents.test.ts` | 17 | rule | native/tests/client/kitchenVents.test | - | tests translated files |
| `test/lagLink.ts` | 113 | rule | native/tests/client/lagLink | - | a link with delay for the prediction tests |
| `test/laneGuide.test.ts` | 74 | rule | native/tests/client/laneGuide.test | - | tests translated files |
| `test/lightScreens.test.ts` | 26 | dropped |  | - | tests what the World module replaces (game/world/lightScreens.ts, game/worldLibrary.ts); its numbers are in the module's design |
| `test/loadingModel.test.ts` | 87 | rule | native/tests/client/loadingModel.test | - | tests translated files |
| `test/lowerCity.test.ts` | 70 | rule | native/tests/client/lowerCity.test | net,node | tests translated files |
| `test/luxFx.test.ts` | 320 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/figureFx/planner.ts, game/heroFx/registry.ts, game/luxFx/basicAttackFx.ts, game/luxFx/geometries.ts, game/luxFx/draw.ts, game/luxFx/sockets.ts, game/luxFx/trailPath.ts, game/luxFx/uplinkFx.ts, game/sudoFx/meshEngine.ts, game/sudoFx/sudoFxManager.ts); its numbers are in the module's design |
| `test/magpieFx.test.ts` | 198 | dropped |  | three,dom,net,node | tests what the Figures module replaces (game/basicAttackSync.ts, game/figureFx/types.ts, game/fxLights.ts, game/heroFx/heroKit.ts, game/heroRenderConfig.ts, game/heroFx/registry.ts, game/magpieFx/attackSync.ts, game/magpieFx/geometries.ts, game/magpieFx/magpieKit.ts, game/magpieFx/palette.ts, game/magpieFx/scrap.ts, game/sudoFx/bodyMotion.ts, game/sudoFx/fxKit.ts); its numbers are in the module's design |
| `test/mapTransfer.test.ts` | 40 | dropped |  | net,node | tests what is not translated: Entry uses Tier of scripts/worldSurvey/files.ts (undecided) |
| `test/matchEnd.test.ts` | 52 | rule | native/tests/client/matchEnd.test | - | tests translated files |
| `test/materialLayer.test.ts` | 26 | dropped |  | three | tests what the World module replaces (game/world/materialLayer.ts); its numbers are in the module's design |
| `test/menu.test.ts` | 84 | rule | native/tests/client/menu.test | - | tests translated files |
| `test/modelTier.test.ts` | 70 | rule | native/tests/client/modelTier.test | net,node | tests translated files |
| `test/moveGuide.test.ts` | 61 | rule | native/tests/client/moveGuide.test | - | tests translated files |
| `test/mvpFx.test.ts` | 184 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/fxLights.ts, game/figureFx/types.ts, game/heroFx/heroKit.ts, game/heroFx/registry.ts, game/mvpFx/geometries.ts, game/mvpFx/palette.ts, game/sudoFx/bodyMotion.ts, game/sudoFx/fxKit.ts, game/sudoFx/ghostSnapshot.ts, game/sudoFx/sparks.ts); its numbers are in the module's design |
| `test/neighbourShops.test.ts` | 22 | rule | native/tests/client/neighbourShops.test | - | tests translated files |
| `test/objectives.test.ts` | 322 | rule | native/tests/client/objectives.test | - | tests translated files |
| `test/objectivesFog.test.ts` | 152 | rule | native/tests/client/objectivesFog.test | - | tests translated files |
| `test/occlusionCull.test.ts` | 67 | dropped |  | three | tests what is not translated: <module> uses OccluderGrid of src/game/render/occlusionCull.ts (dropped) |
| `test/omaFx.test.ts` | 133 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/figureFx/types.ts, game/fxLights.ts, game/heroFx/heroKit.ts, game/heroFx/registry.ts, game/omaFx/draft.ts, game/omaFx/omaKit.ts, game/omaFx/shaders.ts, game/sudoFx/bodyMotion.ts, game/sudoFx/fxKit.ts); its numbers are in the module's design |
| `test/omaTimingSync.test.ts` | 154 | dropped |  | - | tests what the Figures module replaces (game/figureAnim.ts, game/holograms.ts, game/omaTimingSync.ts); its numbers are in the module's design |
| `test/opalFx.test.ts` | 192 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/figureFx/types.ts, game/fxLights.ts, game/heroFx/heroKit.ts, game/heroFx/registry.ts, game/opalFx/geometries.ts, game/opalFx/opalKit.ts, game/opalFx/pools.ts, game/sudoFx/bodyMotion.ts, game/sudoFx/fxKit.ts); its numbers are in the module's design |
| `test/openingScene.test.ts` | 37 | dropped |  | platform | tests what the Fx module replaces (game/vfxOpeningData.ts); its numbers are in the module's design |
| `test/overlook.test.ts` | 35 | rule | native/tests/client/overlook.test | net,node | tests translated files |
| `test/packedInstances.test.ts` | 67 | dropped |  | three | tests what the World module replaces (game/world/packedInstances.ts, game/world/kitOutlines.ts); its numbers are in the module's design |
| `test/paintedPlates.test.ts` | 78 | dropped |  | net,async,node | tests what the World module replaces (game/world/plates/layout.ts); its numbers are in the module's design |
| `test/passVisibility.test.ts` | 37 | dropped |  | three | tests what is not translated: <module> uses isVisibleInScene of src/game/render/passVisibility.ts (dropped) |
| `test/pitPavement.test.ts` | 34 | rule | native/tests/client/pitPavement.test | - | tests translated files |
| `test/plantedFurniture.test.ts` | 27 | rule | native/tests/client/plantedFurniture.test | - | tests translated files |
| `test/pointer.test.ts` | 56 | dropped |  | - | tests what the Game module replaces (game/pointer.ts); its numbers are in the module's design |
| `test/prediction.test.ts` | 227 | rule | native/tests/client/prediction.test | - | tests translated files |
| `test/presenceSelect.test.ts` | 25 | dropped |  | - | tests what is not translated: body uses Presence of src/game/render/presenceSelect.ts (dropped) |
| `test/presentationContact.test.ts` | 85 | dropped |  | three | tests what the Fx module replaces (game/bodyContact.ts, game/plateLayout.ts, game/selfSilhouette.ts); its numbers are in the module's design |
| `test/presetCatalogue.test.ts` | 139 | rule | native/tests/client/presetCatalogue.test | - | tests translated files |
| `test/presetShare.test.ts` | 86 | rule | native/tests/client/presetShare.test | - | tests translated files |
| `test/presets.test.ts` | 113 | rule | native/tests/client/presets.test | - | tests translated files |
| `test/programs.test.ts` | 695 | rule | native/tests/client/programs.test | node | tests translated files |
| `test/purchase.test.ts` | 101 | rule | native/tests/client/purchase.test | - | tests translated files |
| `test/relayContest.test.ts` | 34 | rule | native/tests/client/relayContest.test | - | tests translated files |
| `test/rendererInfo.test.ts` | 87 | dropped |  | - | tests what the Settings module replaces (game/render/quality.ts, game/render/rendererInfo.ts); its numbers are in the module's design |
| `test/residences.test.ts` | 41 | rule | native/tests/client/residences.test | - | tests translated files |
| `test/scriptOverlay.test.ts` | 48 | rule | native/tests/client/scriptOverlay.test | - | tests translated files |
| `test/scripts.test.ts` | 938 | dropped |  | net,async | tests what is not translated: Rig uses ScriptRuntime of src/scripts/runtime.ts (new) |
| `test/shaderPrecompile.test.ts` | 102 | dropped |  | three | tests what the UI module replaces (game/render/shaderPrecompile.ts, game/render/streetBloom.ts, game/render/roughReflection.ts, game/bars.ts); its numbers are in the module's design |
| `test/sharedSkeletons.test.ts` | 62 | dropped |  | three | tests what the Figures module replaces (game/sharedSkeletons.ts); its numbers are in the module's design |
| `test/sheetModel.test.ts` | 483 | dropped |  | platform,node | tests what the UI module replaces (shop/sheetHold.ts); its numbers are in the module's design |
| `test/shopCore.test.ts` | 81 | dropped |  | - | tests what is not translated: <module> uses deepShopBuild of scripts/shopFixture.ts (undecided) |
| `test/shownMatrices.test.ts` | 78 | dropped |  | three | tests what the Figures module replaces (game/shownMatrices.ts); its numbers are in the module's design |
| `test/skeletonFrameCache.test.ts` | 83 | dropped |  | three | tests what is not translated: <module> uses beginSkeletonFrame of src/game/render/skeletonFrameCache.ts (dropped) |
| `test/smokeTargets.test.ts` | 28 | dropped |  | async | tests what is not translated: <module> uses Stage of scripts/smokeObjectives.ts (undecided) |
| `test/solidFootprints.test.ts` | 54 | rule | native/tests/client/solidFootprints.test | - | tests translated files |
| `test/sound.test.ts` | 323 | rule | native/tests/client/sound.test | node | tests translated files |
| `test/speechChannel.test.ts` | 74 | rule | native/tests/client/speechChannel.test | - | tests translated files |
| `test/springColliders.test.ts` | 61 | dropped |  | net,node | tests what the Figures module replaces (game/figureAnim.ts, game/springColliders.ts); its numbers are in the module's design |
| `test/springStep.test.ts` | 50 | dropped |  | three | tests what the Figures module replaces (game/spring.ts); its numbers are in the module's design |
| `test/stageLayout.test.ts` | 65 | dropped |  | - | tests what the UI module replaces (menu/stageLayout.ts, menu/stagePoses.ts); its numbers are in the module's design |
| `test/startedAttackLatency.test.ts` | 92 | rule | native/tests/client/startedAttackLatency.test | - | tests translated files |
| `test/streetClearance.test.ts` | 43 | rule | native/tests/client/streetClearance.test | - | tests translated files |
| `test/streetFinishes.test.ts` | 144 | dropped |  | three,net,async,node | tests what the World module replaces (game/world/plates/geometry.ts, game/world/plates/layout.ts); its numbers are in the module's design |
| `test/streetLight.test.ts` | 28 | dropped |  | three | tests what the World module replaces (game/render/actorRim.ts, game/world/atmosphere/lampGlow.ts); its numbers are in the module's design |
| `test/streetScenery.test.ts` | 84 | dropped |  | - | tests what the World module replaces (game/world/spatialCells.ts, game/world/utilityPlan.ts, game/world/galleryPlan.ts, game/render/quality.ts); its numbers are in the module's design |
| `test/strideMeasure.test.ts` | 44 | dropped |  | - | tests what is not translated: run uses StrideFrame of scripts/strideMeasure.ts (undecided) |
| `test/structureDirector.test.ts` | 127 | dropped |  | - | tests what the Figures module replaces (game/structureDirector.ts); its numbers are in the module's design |
| `test/structureFootprint.test.ts` | 52 | rule | native/tests/client/structureFootprint.test | net,node | tests translated files |
| `test/sudoAttackSync.test.ts` | 179 | dropped |  | - | tests what the Figures module replaces (game/figureAnim.ts, game/sudoAttackSync.ts); its numbers are in the module's design |
| `test/sudoFx.test.ts` | 198 | dropped |  | three | tests what the Fx module replaces (game/fxLights.ts, game/camera.ts, settings.ts, game/basicAttackSync.ts, game/figureFx/sudo.ts, game/sudoFx/bodyMotion.ts, game/sudoFx/figureWindow.ts, game/sudoFx/geometries.ts); its numbers are in the module's design |
| `test/surfaceLineage.test.ts` | 9 | dropped |  | net,node | tests what is not translated: <module> uses surfaceLineage of scripts/worldSurvey/surfaceLineage.ts (undecided) |
| `test/transientLayout.test.ts` | 40 | rule | native/tests/client/transientLayout.test | - | tests translated files |
| `test/unitAnim.test.ts` | 97 | dropped |  | - | tests what the Figures module replaces (game/unitAnim.ts); its numbers are in the module's design |
| `test/unitScale.test.ts` | 127 | dropped |  | three,dom,net,platform,async,node | tests what the Figures module replaces (game/units.ts, game/bars.ts, game/bodyContact.ts, game/field/material.ts, game/world/unitShader.ts, game/objectiveBurst.ts, game/vfxParticle.ts); its numbers are in the module's design |
| `test/upgrades.test.ts` | 66 | rule | native/tests/client/upgrades.test | - | tests translated files |
| `test/uplink.test.ts` | 418 | dropped |  | dom,storage,platform,async,asset | tests what the UI module replaces (game/actionbar.ts, keybindings.ts); its numbers are in the module's design |
| `test/uplinkState.test.ts` | 102 | rule | native/tests/client/uplinkState.test | - | tests translated files |
| `test/uploadRange.test.ts` | 50 | dropped |  | three | tests what the UI module replaces (game/bars.ts, game/vfx.ts); its numbers are in the module's design |
| `test/vfx.test.ts` | 90 | dropped |  | three | tests what the Fx module replaces (game/vfx.ts); its numbers are in the module's design |
| `test/vfxAttackFlight.test.ts` | 119 | rule | native/tests/client/vfxAttackFlight.test | - | tests translated files |
| `test/vfxCoreWindow.test.ts` | 14 | dropped |  | - | tests what the Fx module replaces (game/vfxCoreWindow.ts); its numbers are in the module's design |
| `test/vfxElimination.test.ts` | 59 | dropped |  | three | tests what the Figures module replaces (game/vfxElimination.ts, game/vfxFallenBody.ts, game/vfx.ts, game/vfxParticle.ts); its numbers are in the module's design |
| `test/vfxLastHit.test.ts` | 26 | rule | native/tests/client/vfxLastHit.test | - | tests translated files |
| `test/viewport.test.ts` | 18 | dropped |  | - | tests what the Settings module replaces (game/viewportModel.ts); its numbers are in the module's design |
| `test/voltyFx.test.ts` | 153 | dropped |  | three,dom,net,node | tests what the Fx module replaces (game/figureFx/types.ts, game/fxLights.ts, game/heroFx/heroKit.ts, game/heroFx/registry.ts, game/sudoFx/bodyMotion.ts, game/sudoFx/fxKit.ts, game/voltyFx/fizz.ts, game/voltyFx/shaders.ts, game/voltyFx/voltyKit.ts); its numbers are in the module's design |
| `test/wallMarks.test.ts` | 28 | dropped |  | - | tests what the Fx module replaces (game/wallMarks.ts); its numbers are in the module's design |
| `test/wetness.test.ts` | 72 | dropped |  | - | tests what the World module replaces (game/world/wetness.ts); its numbers are in the module's design |
| `test/worldLineage.test.ts` | 10 | dropped |  | net,node | tests what is not translated: <module> uses lineageTable of scripts/worldSurvey/worldLineage.ts (undecided) |
| `test/worldPlan.test.ts` | 94 | dropped |  | - | tests what is not translated: <module> uses checkPlan of src/game/worldCheck.ts (dropped) |
| `test/worldPlanStreets.test.ts` | 91 | rule | native/tests/client/worldPlanStreets.test | - | tests translated files |
| `test/worldUnits.test.ts` | 176 | dropped |  | three,dom,net,platform,async,node | tests what the UI module replaces (game/colors.ts, game/unitModels.ts, game/units.ts, game/worldLibrary.ts, game/worldView.ts); its numbers are in the module's design |
| `test/yardSurfacePlan.test.ts` | 23 | rule | native/tests/client/yardSurfacePlan.test | - | tests translated files |
