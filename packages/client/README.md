# @cyberlane/client

The browser client: a graybox match against and with bots. three.js scene from the map data, placeholder units,
fog, LoL-style controls with an immediate response, interpolation, HTML HUD and lobby (milestone M2), and since the
M2/M3 merge the Programs: action bar, quick cast with previews, ground holograms for everything Programs do, the
character shop with stat upgrades, Program slots and a no-code editor, public builds on the scoreboard, Uplink, damage numbers and a
death recap. Since the round after the merge: the own casts are predicted (wind-up, shots, zones and telegraphs from
the release on), targeted Programs walk into range, the bar shows open recast stages, and the editor has undo and
redo, folds away settings without effect and starts new blocks with values that fit their place. Since M6 the
Operatives are their figures (the ten GLB models on the shared skeleton with their 15 clips, chosen in the room's
figure picker), and the match has sound: effects, music, and the Operatives' lines. Since then the world is
its models: the map set from the world kit along the contour of the map data, Node, Gate and Core with their states,
Drones and camp neutrals as instanced models, pickups and camp state ("The world as models"). After
that, scripts: a player loads a Lua package into the client (one of the examples, files from disk, or written in the
browser), and it plays on the player's seat, in a Web Worker, on the server's views, through the hand's command path
("Scripts in the client"). TypeScript, Vite, three.js.

## Running it

```
npm run dev      # match server + Vite dev server; prints "Open http://127.0.0.1:5173/" and opens no browser
npm run build    # writes packages/client/dist
npm start        # match server serving the build: http://127.0.0.1:8787/
npm run smoke    # headless smoke test; screenshots and a report in its output folder (SMOKE_SHOTS)
SMOKE_MODE=4v4-human npm run smoke     # the same in the human mode (8-tick windows)
SMOKE_BROWSER=firefox npm run smoke    # headless Firefox over WebDriver BiDi (needs Firefox 129 or newer installed)
SMOKE_ONLY=assets SMOKE_GPU=1 npm run smoke   # only the picker, figures, sound, loading, close-ups, fight still and video
SMOKE_ONLY=assets SMOKE_MISSING=1 npm run smoke   # the same with a figure, an effect and the match music missing
SMOKE_ONLY=world SMOKE_GPU=1 npm run smoke    # the world: stills and videos, before/after, light, see-through, benchmark
SMOKE_ONLY=scripts SMOKE_GPU=1 npm run smoke  # scripts in the client: five passes, a video, measurements (30 to 45 minutes)
SMOKE_ONLY=scripts SMOKE_SCRIPT_PARTS=a,c,d,e,v,m SMOKE_GPU=1 npm run smoke   # the same without the whole match (10 minutes)
SMOKE_ONLY=objectives SMOKE_GPU=1 SMOKE_TAG=objectives npm run smoke   # pickups, buffs, Sensors, Relay, Wrecker, mech (M5)
SMOKE_SHOTS=tmp/smoke-1 npm run smoke  # stills, videos and the report into another directory (repeated runs)
LOOK_TAG=after node packages/client/scripts/look.ts    # the look pass's reference stills, fight video and benchmark (7 minutes)
LOOK_UI=1 LOOK_TAG=ui node packages/client/scripts/look.ts   # only the interface stills at 1280 x 720 (a minute)
LOOK_UI=1 LOOK_HUD=1 LOOK_WIDTH=1920 LOOK_HEIGHT=1080 LOOK_TAG=hud-1080 node packages/client/scripts/look.ts
LOOK_POINTER=1 node packages/client/scripts/look.ts   # quick play and Pointer Lock with real headless mouse input
LOOK_FULLSCREEN=1 LOOK_UI=1 node packages/client/scripts/look.ts   # fullscreen round trip, layout and editor shortcuts
node packages/client/scripts/renderPortraits.ts        # the picker's portraits, rendered from the models into portraits/
```

The Program checks of the main run (casts, the recast, the queued cast) stand on staged situations
(`scripts/smokeTargets.ts`, through the server's boundary hook like the objectives phase): each cast gets a training
target at the distance its check needs (an enemy Drone, rooted, no attack, high integrity, no reward), the own
Operative is healed at every window boundary from the first cast to the death recap, and the attack-move gets a
training target when no wave comes into view within 45 s. The report lists every staged step (`staged`,
`stageLog`). Keys, aiming, queue, bar and hits stay the client's and the server's own. Two smoke runs in the same
checkout at once share `packages/client/dist` (and, without `SMOKE_SHOTS`, the output folder): run them one after the other,
or give each its own `SMOKE_DIST` and `SMOKE_SHOTS`.

Open the address and select Play for a quick duel against a bot. For a custom match, enter a name, choose a mode and map, and create a room. Free seats are played by bots:
by default the Program bots (the builds of `packages/botclient/src/builds.ts`); the host can switch the room to the
Augment-only bots of M1 (the choice is remembered in `localStorage["cyberlane.bots.v1"]`).
A friend on the same machine joins with the room code (the address with `#CODE` joins directly). URL parameters:
`?server=ws://host:port/ws` (another match server), `?edgepan=0`, `?capture=0`, `?world=0` (the graybox of M2 instead of the world),
`?figures=0` (placeholder bodies instead of the figures),
`?mute=1`, `?missing=<id>,...` (test: ask for these figures, sounds or world files under a wrong name).

In the room, choose an Operative from ten illustrated cards with voice previews. Images come from
`art/characters/splash/<id>.png`, with the existing bust as a fallback. The Operative panel and team strip use
the same image with the face boxes in `art/characters/splash/faces.json`. The menu uses
`art/characters/keyart.png` when present. The choice is remembered in `localStorage["cyberlane.figure.v1"]`
and sent again on entering a room. Signed-in players can choose an Operative before searching in Matchmaking. Sound starts
with the first click or key press on the page (browsers allow nothing earlier); volumes and mute are in the lobby
("Sound") and in the Esc menu.

## Controls

Keys follow their position on the keyboard (`KeyboardEvent.code`), so QWERTZ and QWERTY press the same keys; help
texts show the label of the player's layout where the browser knows it (Chromium). No Ctrl or Alt combinations: the
browser takes them. The bindings live in one table, `src/keybindings.ts`, and can be overridden per player through
`localStorage["cyberlane.bindings.v1"]` (no UI for it yet).

| Input | Action |
|---|---|
| Right click on the ground | move (marker at once; hold the button to keep walking towards the cursor) |
| Right click on an enemy or neutral | attack it |
| Right click on a shielded structure | walk up to it ("Target is invulnerable") |
| A, then left click on the ground | attack-move (the core's `attackMove` command): the enemy in range nearest to the cursor, else walk there and take the nearest enemy that comes into range, units before structures |
| A, then left click on an enemy | attack-move that names this enemy first |
| A, then left click on an own Drone | deny: attack the own Drone |
| Shift + right click | the attack-move click without the key first: on the ground or on an enemy as above (switch in Settings, Keys). While A waits for its click the cursor is an orange ring sight and the own range circle shows; the ground marker is two orange rings (a plain move: a teal ring with a dot) |
| Menu and match settings, Keys | every key of this table can be rebound: click the key, press the new one (Esc leaves it). A key already in use swaps with the old one; a Program slot takes its Shift twin along. Stored in the browser (`cyberlane.bindings.v1`) |
| S | stop |
| Q W E R D F, 1-6, and the same with Shift | the 24 Program slots, filled in the order of purchase. Hold the key: preview of range and shape at the cursor; release: cast. Left click while holding casts at once, right click or Esc cancels. Targeted Programs take the unit under the cursor, ally Programs the ally under it or yourself; on a unit out of range the Operative walks into range and casts there (any order of your own, Esc, or the unit leaving sight ends that). A Program with an open recast casts its next stage. A click on a slot casts it too |
| B | Uplink: casts the Uplink every Operative holds where the match has the switch `innateUplink` on (its own slot at the right end of the bar); with the switch off, the build's Program that takes you home (any Program with `mob.teleport` to the base). A click on the Uplink's slot does the same |
| P | floating character-sheet shop over the live match: 23 Body stats grouped from the core catalogue (with Chassis size scaling on the stage), Program slots with Shape/Mode selectors and Recharge source lists, family-grouped starter/effect/passive choosers with hover descriptions and Counterplay, `+` / `−` buying and selling with hold-to-repeat, search filter (`/`), keyboard row navigation (`↑↓`, `+`/`−`), and the advanced editor. Buy in base or while offline. Browse and edit anywhere. |
| Tab (hold) | scoreboard |
| Space (hold) | camera on the own Operative |
| Y | camera lock on or off |
| Arrow keys, screen edge | move the unlocked camera. Edge panning is on by default and its speed is adjustable in Settings |
| Menu and match settings, graphics lines | what draws the picture: "Drawn by" (GPU, or "Software renderer: drawn on the CPU"), the renderer the browser reports (`WEBGL_debug_renderer_info`), the quality tier in force and whether it was chosen automatically, and the frame time (live in a match: average and the value 95 % of frames stay under; in the menu the last match's). On automatic the tier follows the renderer (`game/render/rendererInfo.ts`): software and no WebGL 2 low, integrated and mobile chips medium, graphics cards and anything else that names itself high. When a software renderer draws, the menu shows a notice once per renderer with what to enable |
| Click the field | capture the mouse. Shop, settings, Escape and focus loss release it. Capture can be turned off in Settings |
| F11 or Fullscreen in match settings | toggle fullscreen |
| Mouse wheel | zoom (narrow range) |
| Minimap | left click or drag moves the camera, right click moves the Operative |
| Esc | cancel a Program preview, a cast that walks into range, attack-move aiming; close the shop; settings menu (edge panning, last-hit mark, damage numbers, models, Operative figures, sound volumes and mute, leave) |
| X | Pause or resume the loaded script. The chip above the minimap opens its controls, including pause and the switches per domain. |
| Z, Y (while the editor has the focus) | undo, redo in the Program editor (by the key's letter, so QWERTZ and QWERTY both press the key labelled Z; text fields keep their letters). Buttons in the editor's header do the same |

The shop key and Esc close the entire shop, including while an editor field has focus; the shop's filter input keeps typed letters while Esc still closes the shop from there. In fullscreen, browsers
that grant Keyboard Lock send a short Esc press to the game and reserve a long press for leaving fullscreen.

## Layout

```
src/main.ts           connection, lobby, match view; read-only hooks for the smoke test (window.__cyber)
src/net.ts            WebSocket, reconnect with the session token, message size counters
src/lobby.ts          lobby connection, preferences and screen transitions
src/menu/             pure view models and DOM renderers for play, room, Operatives and player tools
src/assets.ts         URLs of the figures, effects, music, voice lines and world GLBs in art/ (Vite copies exactly these)
src/figureTable.ts    art/models/operatives/operatives_table.json: names, run speeds, springs, clip lengths, markers
src/keybindings.ts    the binding table and key lookup
src/settings.ts       player settings (localStorage)
src/scripts/center.ts     scripts on this page: the library, what the room is told, the script of the running match
src/scripts/library.ts    the player's packages: examples, own packages in localStorage, the choice, the lock (pure)
src/scripts/levels.ts     the four automation levels: labels, what fits a room, the refusal's sentence (pure)
src/scripts/runtime.ts    one script for one match: the host's worker, views in, commands out, windows checked (pure)
src/scripts/handOrder.ts  the hand's standing order, given again after an assist script's shot (pure)
src/scripts/session.ts    the script side of a match in the browser: runtime, hand order, panel
src/scripts/hostApi.ts    loaded on demand: the script host's checks, the worker, glue.wasm's address, the examples
src/scripts/worker.ts     the Web Worker's entry: the script host behind the worker's port
src/scripts/lobbyPanel.ts the script section of lobby and room: list, files, the editor
src/scripts/scripts.css   the styles of the script library and editor
src/game/game.ts      one match: messages, orders, casting, picking, the frame loop
src/game/timeline.ts  server clock estimate, view buffer, interpolation
src/game/predict.ts   prediction and reconciliation of the own Operative
src/game/attackPredict.ts  prediction of the own basic attack (shot at once, taken back if unconfirmed)
src/game/castPredict.ts    prediction of the own casts: wind-up, shots, zones, telegraphs from the release (pure)
src/game/actionGate.ts     keeps a quick action from replacing an own cast in the same command window (pure)
src/game/castQueue.ts      queued cast: a targeted Program out of range walks into range and casts (pure)
src/game/nav.ts       the core's grid and path search on the client, for prediction
src/game/fog.ts       the drawn fog field (the core's vision rule on the view's vision sources; Sensors, the Relay's area)
src/game/mapmesh.ts   the graybox map: ground, walls, hiding places, fog shading (before the kit arrives, and ?world=0)
src/game/worldPlan.ts  where every kit part goes: contour of the walkable field, walls, tiles, cover, camps, base, rim (pure)
src/game/worldCheck.ts the plan against the core's grid, as the shaders draw it (pure)
src/game/worldView.ts  the plan as instanced kit parts in 32 m tiles; stand-ins for missing parts
src/game/worldShaders.ts  kit, structure and baked-unit shaders: toon light, fog, field clips, see-through holes
src/game/worldLibrary.ts, glb.ts  loading the world once per page, what a map needs, failures
src/game/worldLight.ts ambient, floor and roof brightness in one place, one setting
src/game/bars.ts      health bars: one instanced draw, frame, fill, the part just lost, separators, last-hit mark
src/game/vfx.ts       short vector effects: muzzle, tracers, hits by damage type, deaths, re-entry, structures, pickup, purchase
src/game/world.css    name plates, floating numbers and the vignette; marks scale with the view (--ws)
src/game/portraitRender.ts  a figure's bust as a PNG (used by scripts/renderPortraits.ts only)
src/ui/tokens.css, components.css  the interface system: colours, type, spacing, shapes; panel, button, field, tab, chip, key cap
src/game/structureModels.ts, structureDirector.ts  Node, Gate and Core: model, aim, muzzles; state to clips and lights (pure)
src/game/unitModels.ts, unitAnim.ts  Drones and neutrals: bone matrices baked into a texture, one draw per model; clips (pure)
src/game/objectives.ts, objectiveLayer.ts  pickups, buffs, Sensors, Relay, Wrecker, mech, camps, announcements, minimap marks from the view (pure); their drawing and labels
src/game/units.ts     units and structures (models, figures or placeholders), instanced health bars
src/game/effects.ts   markers, bursts, range circles, floating numbers
src/game/camera.ts, cameraFocus.ts  the MOBA camera (52 degrees, field of view 35, 19 to 33 m; `CAMERA`) and the pure discontinuous-relocation eased focus rule (> 8 m, > 65 m/s) for Uplink, respawn, portals, swaps and rewinds
src/game/input.ts     browser input and Pointer Lock lifecycle
src/game/pointer.ts   pure cursor position, capture state and edge panning
src/game/hud.ts       connects match views and events to the HUD
src/game/hud/         view models and rendering for the team strip, Operative, Programs, minimap, feedback and dialogs
src/ui/hud.css        HUD frame, placement, viewport scale and match controls
src/game/actionbar.ts Program assignment for two layers, the innate Uplink slot and the cast callbacks
src/game/uplink.ts, uplinkState.ts  Uplink key choice, rule-derived channel duration, and pure pooled channel/break/depart/arrive tracker
src/game/castAim.ts   quick cast: preview shapes, the command a release sends, readiness checks (pure)
src/game/programFx.ts zones, telegraphs, shots, wind-ups, shields and statuses from the view, as holograms
src/game/holograms.ts, holoPatterns.ts   the hologram layer (four instanced draws, patterns in a shader)
src/game/statusMarks.ts  status glyphs and buff badges over health bars
src/game/recap.ts     death recap from the damage events
src/game/minimap.ts   minimap with the objectives' marks and announcement pings
src/game/toon.ts      toon light, outline, LED masks and smoothed normals
src/game/figures.ts   the Operative figures: loading on demand, shared templates, instances, posing, springs, cached bone lookups (M6)
src/game/figureAnim.ts  which clip a figure plays (19 clips including `cast_cone`, `cast_target`, `uplink_depart`, `uplink_arrive`) and how clips blend, with pre-coiled repeat attacks and progress-accelerated Uplink loops (pure)
src/game/figureFx/    per-Operative attack, cast, and Uplink signatures: profiles (`sudo.ts`..`mvp.ts`), pure trail/passive state (`planner.ts`, `passives.ts`, `arcPaths.ts`, `pools.ts`), pooled ribbon & split-bolt renderer (`renderer.ts`, `ribbonShader.ts`), pooled Uplink ring/beam renderer (`uplinkRenderer.ts`, `uplinkShader.ts`), and ten signature bolt silhouettes (`boltShader.ts`)
src/game/spring.ts    spring bones (ponytails, tails, stoles)
src/audio/settingsModel.ts mix presets, announcer voice selector, subtitle scale, audio settings defaults (pure)
src/audio/mixModel.ts     calibrated 6-bus gains, sidechain ducking matrix, zoom-invariant panning & mono downmix (pure)
src/audio/pool.ts         24-slot effect voice pool with 4 reserved threat slots, group caps/gaps & target merging (pure)
src/audio/soundMap.ts     1:1 SFX registry (122 sounds including 10 per-figure attack/impact pairs `op_atk_<id>`/`op_hit_<id>`, centered own/incoming/heavy hit cues, `wrecker_ground_impact`, and 4 Uplink cues), threat-ranked & hit-scaled event rules (pure)
src/audio/announcerModel.ts  MERIDIAN announcer catalog (43 events, 57 lines with rotating lane-tag takes), priority queue, expiry, streaks & tags (pure)
src/audio/voiceDirector.ts   Operative voice arbiter (yields to announcer/threats), cadence budget & subtitle text (pure)
src/audio/musicDirector.ts   bar-quantized adaptive match music state machine with 10 s exit hysteresis (pure)
src/audio/musicPlayer.ts  Web Audio menu/match music, bar-locked 3-stem crossfades, Uplink/safe-base low-pass relief & trailing end-screen bed
src/audio/cuesModel.ts, cuesView.ts, sound.css  subtitles, persistent HUD threat badges & fog-safe directional edge cues
src/audio/matchBridge.ts  match-level audio bridge (priority tier preloading, threat-ranked crowd density, Wrecker landing, safe-base/Uplink context, end choreography)
src/audio/engine.ts       Web Audio 6-bus graph + crowd/ambient spectral recession sub-buses + mono node + master + safety limiter, speech arbiter & previews
src/audio/bank.ts         sound files fetched once, decoded in priority tiers, silent if missing
src/audio/panel.ts        Sound settings panel (presets, 5 sliders, announcer selector/preview, mono, subtitles, cues)
src/programs/model.ts    Programs compiled with the core's validator; aim, cast range, shape, damage look; the innate Uplink of the match and `held` (build, then innate) (pure)
src/programs/visual.ts   the type of what the HUD shows of a Program (visuals.ts makes it)
src/programs/describe.ts descriptions generated from definitions (pure)
src/programs/focus.ts    main focus and icon of a Program; content/program-icons.json is the block-to-tile data (pure)
src/programs/iconUrls.ts the round16 tiles bundled by Vite, tinted per damage type
src/programs/visuals.ts  info, description and icon per definition, cached
src/shop/shop.ts      floating character-sheet shop window, advanced editor toggle, purchase results and slot placement
src/shop/characterModel.ts  catalogue-backed prices, refunds, shortfalls and availability for stats, Programs and Passives (pure)
src/shop/sheetModel.ts, sheetPairs.ts, sheetEffects.ts, sheetProgramView.ts, sheetTree.ts, sheetCopy.ts, sheetNav.ts, sheetHold.ts, sheetIcons.ts, sheetTypes.ts  character-sheet view model, generic step pairing, expandable effect blocks with per-value scaling, buyable.md families, plain descriptions and counterplay from the core, search filter, keyboard navigation, hold-to-repeat and icon mapping (pure)
src/shop/sheetView.ts, sheetRows.ts, sheetEffectRows.ts, sheetDrawers.ts, sheetControls.ts, sheetInspector.ts, sheetIconUrls.ts  character-sheet DOM renderer: Operative stage with Chassis scaling, Body/Programs/Passives columns, expandable effect blocks, family drawers, Shape/Mode selectors, Recharge list, in-place passive-income credit patching, nested scroll preservation, +/- controls and hover/focus inspector
src/shop/purchase.ts  quote, bound commit (protocol 6), server confirmation and row-attached error/confirmation state
src/shop/advancedEditor.ts  in-window Advanced Editor host with direct per-Program opening
src/ui/shop.css, shop-controls.css, shop-drawers.css, shop-scaling.css  floating character-sheet layout, chamfered frame, rows, pips, selectors, recharge list, family drawers, inspector, +/- buttons and refund tooltips
src/shop/editor.ts, editorModel.ts, editor.css   the no-code editor, generated from the block specs
scripts/dev.ts        npm run dev
scripts/smoke.ts      npm run smoke
scripts/portraits.ts  Vite plugin: serves and ships the picker's portraits (portraits/<id>.png; the atlas cut as fallback)
scripts/renderPortraits.ts  renders the ten portraits from the models with the match's shading (headless)
scripts/look.ts       the look pass: ten staged reference stills, a fight video, the camera comparison, a benchmark
scripts/lookShopSweep.ts, lookShopDeep.ts  live CDP shop sweep in smoke:guest (wheel and keyboard, filtered buys, catalogue step access and transaction receipts, sell locks, 1080p and 720p bounds)
scripts/recordAttacks.ts  headless 1600x900 match-size attack, cast, and passive recorder with synchronized Web Audio capture
scripts/recordUplink.ts   headless 1600x900 match-size Uplink recorder (full lane-to-base, interrupted break, enemy departure into fog)
test/vfx.test.ts      the effect layer: finite buffers for hits without a direction, one effect per unit and 70 ms, lifetimes
scripts/gzAssets.ts   compatibility for `?gz` imports: ordinary hashed GLB URLs
scripts/delivery.ts   build-time br/gzip sidecars, negotiated Vite assets and preview
scripts/measure-delivery.ts  headless first-match and warm-cache measurements; optional HTTP/offline inventory
scripts/measure-meshopt.ts  lossless in-memory character compression probe; never writes a converted asset
scripts/smokeWorld.ts the smoke run's world phase (SMOKE_ONLY=world)
scripts/smoke-scripts.ts  the smoke run's script passes (SMOKE_ONLY=scripts)
scripts/smokeObjectives.ts  the smoke run's objectives phase (SMOKE_ONLY=objectives): staged pickups, deadlines
scripts/smokeTargets.ts     staged situations of the main run's Program checks: training targets, a kept-alive Operative
test/prediction.test.ts   prediction and interpolation against the real core (part of npm test)
test/casting.test.ts      aiming, readiness, shapes of every catalogue Program, fog equal to the core's vision
test/programs.test.ts     descriptions and icons of every example and bot-build Program
test/sheetModel.test.ts   character-sheet view model: 17 body stats and chassis copy, dynamic fallback, Shape/Mode selectors, Recharge list, unique passive and block icons on disk, exhaustive catalogue label/summary/counterplay check, family grouping, search, hold-to-repeat, protocol 5 checkout and keyboard navigation
test/editor.test.ts       the editor's model: round trips, type changes, defaults, error placement, undo and redo,
                          settings without effect, starting values by place
test/castPredict.test.ts  cast prediction against the real core (timing, geometry, take-back), the action gate
test/castQueue.test.ts    queued cast: walking, casting in range, every way it ends
test/uplink.test.ts       the innate Uplink against the core: B with the switch on and off, prediction, channel and
                          interruption, another player's channel, the bar's own slot with its charge (fakeDom.ts), the
                          reserved id and purchase flow
test/fakeDom.ts           a small stand-in for the DOM: elements, classes, texts, attributes, events (no layout)
test/figureAnim.test.ts   state to clip (17 clips), markers on the shot and the end of the wind-up, blends, pre-coiled repeat attacks, the own figure from
                          the prediction (frame of the input, no second start, take-back)
test/figureFx.test.ts     all ten Operative visual profiles against real GLB bones, shape mapping, fixed-capacity pooling, split-volley and chain-arc passive hooks
test/sound.test.ts        event to sound by damage type and unit, pool priorities, caps and gaps, voice lines without
                          overlap, every file of the sound list played
test/assets.test.ts       a missing figure or sound: placeholder or silence, one console line, no retry
test/worldPlan.test.ts    the kit map against the core's grid on both maps; the contour
test/structureDirector.test.ts  structure state to clips and lights: Integrity, damaged, destroyed, Gate, Core, attacks
test/unitAnim.test.ts     Drone and neutral clips: idle and move by speed, attack with its hit, death
test/worldUnits.test.ts   unit models: batches, team lights, culling, clip rows, corpses; missing world files
test/objectives.test.ts   pickups, carriers, Relay and Wrecker, camp state from today's view and a later core's
test/scripts.test.ts      scripts without a browser: library and lock, levels, the runtime against the real script host
                          (view equal to the server's, pause, switches, the hand's priority, halts, late answers), views
                          and command windows against the real match server, hand and orbwalk assist against the core
test/objectives.test.ts   pickups, buffs, Sensors, Relay, Wrecker, mech, camps, announcements and minimap marks from
                          views of the real core; nothing derived from what the team cannot see
test/objectivesFog.test.ts  the fog with Sensors and the Relay's area against the core's vision at every cell
```

## How it handles time

- **Server clock.** A view for tick T cannot arrive before the server reached T, so the client keeps the largest
  offset between its clock and the view ticks and lets it creep back by 0.5 ticks per second (clock drift).
- **Everything except the own Operative** is drawn 1.5 command windows in the past (150 ms in the 4v4 modes,
  400 ms in `4v4-human`), interpolated between the two views around that time. Events (hits, deaths, Credits,
  kills, structures) are played when the render time reaches their tick, so a Drone dies on screen in the same
  frame its "+20" rises.
- **The own Operative is predicted.** A move or attack order moves it in the same frame, on the route the server will
  plan (the core's grid and A* search, the mirrored search for team B and the server's "bend the last leg" rule are
  reproduced). The server applies the order at the next window boundary; its acknowledgement says exactly when. Each
  view is compared with the predicted position one lead earlier; a real difference (a push in a crowd, a refused
  order, a different route) is added to the prediction at once and faded out on screen with a 60 ms half-life;
  above 4 m it is a jump (respawn).
- **Feedback** in the frame after the click: ground marker, attack ring on the target, A-aim range circle, toast for
  refused orders (the core's reason).
- **The own basic attack is predicted.** When the predicted Operative is in range of its target and the attack is
  ready (the view says when), the shot leaves at once from the drawn Operative towards the drawn target. Each
  predicted shot waits for the server's attack event on that target (two windows and 9 ticks); without it, or when
  the attack command is refused, it fades out where it is. While a predicted shot stands for it, the server's own
  projectile and muzzle flash are not drawn. Damage numbers still come only from the server.
- **Casting** is confirmed in the frame of the release: the aimed shape flashes, the slot flashes, its charge is shown
  as spent and the Operative turns to the aim. A refused cast gives the charge back on the bar and says the core's
  reason.
- **The own casts are predicted** (`castPredict.ts`), the pattern of the basic attack applied to Programs. At the
  release the wind-up starts at the drawn Operative (it stands meanwhile, and does not attack, as in the core); when
  it ends, what the core will create is drawn in the present: travelling shots (ended by walls with the core's
  step-wise test), homing shots, zones, telegraphs with their fill, traps, and a short flash for instant areas
  (cones, lines, novas, circles without delay), all from the Program's own tree with the core's timing (what the
  Program phase creates is there from the tick after; a telegraph lands after its delay; a channel's ticks come at
  their interval). The prediction runs ahead of the server by the wait for the window, like the predicted movement.
  Nothing that happens to other units is predicted: no hits, no damage numbers, no statuses. A shot that stops at
  the first unit waits where it meets a drawn unit it affects and fades there without an impact; if a view shows the
  server's shot beyond that unit, the prediction flies on. Piercing and returning shots fly through.
  Once the server's shot or zone is in a view, the prediction is moved onto it (origin, direction, timing; the
  visible jump fades with a 60 ms half-life) and the server's copy is not drawn a second time; the server's wind-up
  of an own predicted cast is not drawn either. A prediction is taken back (it fades out in the refused, grey style)
  when the server or the core refuses the cast, when a later action replaced it in its window, when the core ends
  the wind-up before anything was created (stun, target gone), when the owner goes offline, and when the cast event
  does not come within two windows and 9 ticks (the basic attack's limit; 0.5 s in the 4v4 modes, 0.83 s in
  `4v4-human`).
- **Actions keep their order on the wire** (`actionGate.ts`). The core takes one action (attack, cast, cancel) per
  player and window, the latest, and drops the others without a word. A right click on an enemy right after a cast,
  or two quick casts, used to lose the cast. Now an action given while an own cast still waits for its window
  boundary (no acknowledgement yet, or acknowledged for a boundary the server clock has not reached) is held and
  sent when the boundary has passed; its prediction starts at once. An attack that a cast replaced in the same window
  (attack first, cast within the same window) is sent again after the cast, unless that cast was an escape or a move
  order came since. A held action waits about one window at most.
- **Queued casts** (`castQueue.ts`): a targeted Program released over a unit beyond its range walks the Operative
  towards the unit (a move order every 6 ticks while the unit moves, as the core's chase) and casts once the unit,
  taken ahead along its way by the render delay plus one window, is 0.25 m inside the range; a stop goes with the
  cast. A cast the core still finds out of range is queued again, twice at most.
- **Attack-move** is the core's command since the merge: the client sends the point (and the enemy under the cursor,
  if any); the prediction walks there or attacks the named enemy and follows the targets the server takes, but only
  from views that already show the latest own order (`orderGate.ts`): under lag the views keep showing the
  attack-move a move or an escape has just ended.
- **Concealment**: the views say which own Operatives no enemy sees while they are in cover,
  smoke or stealth (`self.hidden`, `EntityView.hidden` of the own team). Such a figure is drawn as a ghost with a
  blue rim and outline (`concealLook.ts`, a patch of the figure's own materials as in `field/hologram.ts`), its team
  ring dashed and dimmed (`world/teamRing.ts`), an eye mark over its bar (`statusMarks.ts`), "Hidden" or "Revealed"
  under the own meters. `concealModel.ts` flips the own figure in the frame of its own attack or cast for the time
  the core keeps it visible (`operative.revealAfterActSeconds`).
- **Escapes**: the core ends the attack order when a dash, leap or blink takes the Operative
  away (sim `programs/move.ts`). The client says the same in the frame of the cast (`Game.escaped`): the prediction
  stops chasing, a held attack is not sent, an attack the core dropped for the cast in the same window is not sent
  again, and with a script the hand's earlier attack is not resumed (`HandOrder.escaped`). A move order likewise
  keeps a dropped attack from being sent again behind it. `test/escapeLatency.test.ts` plays this against the
  real core with 150 ms delay, up to 150 ms jitter and a client frame stalled for 400 ms.

## Fog

Since the M2/M3 merge the view carries the vision radius of every own unit and structure that is a vision source,
and the client evaluates the core's own rule (`sourceSees`, `visionCover` from `@cyberlane/sim`) at the centre of
every 1 m cell. `test/casting.test.ts` checks the field against the core's vision (`teamSees` on a probe body) at
every open cell of District for both teams: equal everywhere, up to the 0.01 m rounding of positions on the wire.
The field only shades ground and walls; units appear only if the view contains them. Structures outside sight show
their public state and their last seen Integrity, dimmed.

## Programs on screen

- **Action bar** (bottom centre): twelve slots, the Shift layer when Shift is held (a hint says when the second layer
  holds Programs). Each slot: the icon of the Program's main focus tinted for its damage type, the key, charges, the
  recharge as a sweep, the runtime cost, and a locked state with its reason (no charge: dimmed; not enough Bandwidth
  or Energy: blue with BW/EN; stunned: STUN; a targeted Program over an enemy out of reach: RANGE, a cast then walks
  into range first). Passive Programs sit in a small row above it without keys. Bandwidth and Energy bars below.
  Hovering a slot shows the Program card (summary, figures, the generated lines). An open recast outlines the slot in
  white and shows the cast that comes next and the time left ("2/3 1.4s") over a draining bar; right after an own
  cast the client counts the stage it opens until the views show it. Aiming, the readiness checks (a further stage
  needs no charge and no cost) and the prediction use the stage that comes next. Where the match gives every
  Operative the Uplink (`innateUplink`), it has a slot of its own at the right end of the row, 12 px clear of the
  second group and captioned UPLINK, with the key B, its charge and the recharge sweep, on both layers; the 24 slots
  stay the build's (section "The innate Uplink").
- **Icons**: `content/program-icons.json` maps blocks (with the delivery or hit rule that carries them, or a parameter
  value) to the 48 illustrated tiles of `art/icons/round16/tiles`; the rule in `src/programs/focus.ts` takes the most
  expensive effect of the Program's price breakdown, else its delivery. The tiles are light blue and are recoloured
  per damage type with a CSS filter computed from the colours in the JSON.
- **Holograms** (`programFx.ts`): zones, telegraphs (filling up to the moment they land) and traps as circles; Program
  shots as bolts, enemy shots with the path still ahead of them; wind-ups of visible Operatives at their aim (a line,
  cone, circle or a target mark on the unit); channels as a pulsing ring; shields as a hexagon ring; statuses as
  glyphs over the health bar. Pattern = damage type (Kinetic hatching, Tech honeycomb, Override interference, none for
  shields and buffs), colour = team; everything the enemy aims or announces uses the warning style (pulsing,
  brighter, drawn on top). The pattern of an enemy zone or shot is known only when its owner is seen (the view
  withholds the Program id otherwise); then the shape and colour show with the neutral pattern.
- **Shop** (P) opens as a floating character-sheet window over the running dimmed match while HUD edges stay visible.
  Left: the Operative on its lit stage painting (static images by default across room, shop, and result screens, with live 3D close-LOD rendering behind `settings.stage3d` / `?stage3d=1`; scaling up on the stage as `Chassis size` rises, with a live radius and bonus Integrity badge), name and gold Credits readout with live change pulse. Right: generic lists built directly from
  the core's shop catalogue (`docs/shop-catalogue.md`) and block registry without hardcoded block tables. Body groups
  every stat dynamically as the catalogue groups it (all 23 stats including `Chassis size` with its inline trade-off, and dedicated images for the six combat and resource stats), with icon, level pips, current-to-next value,
  price and `−`/`+` buttons. Programs list each slot with key cap, icon, level pips, price and `−`/`+` (`+` on an empty
  slot opens family-grouped starters; `−` on a base Program sells it); expanding a Program exposes Shape, Activation Mode
  and Hit Rule selectors with price differences or refunds, a `Recharge (N)` add/remove source list, expandable effect blocks (for both base and added effects such as `Damage over time`, `Slow`, `Shield`, `Heal`, `Reveal`) with their own mode chips, level rows, inline active scaling rows and per-value searchable `+ scaling (N)` lists grouped by Body category with currently contributing stats first, then by price, showing live core readouts (`"10 + 10% Weapon power = 18"`),
  deduplicated family-grouped `+ add effect` and `+ tuning` drawers, and a direct `Editor ›` link into the Advanced
  Editor. Passives follow the same layout with a family-grouped `+ add passive` chooser. Long choosers group entries by
  `docs/rules/buyable.md` families (`Damage`, `Control`, `Protection`, `Mobility`, `Vision & stealth`, `Summons & terrain`,
  `Signature`, `Triggers & timing`) with filter chips and a non-overlapping hover/focus inspector showing one-sentence
  description and Counterplay. Passive Credits ticks patch affordability and shortfall badges in place so nested scroll
  positions (`wheel`, `PageDown`/`PageUp`, scrollbar drag) and pointer clicks stay undisturbed. Every `+` lights up gold when affordable and dims with the missing Credits when short;
  each available `−` shows its refund on hover and focus. After use, a Program’s locked steps show the remaining seconds. The editor applies the same sale restriction. One click runs one protocol 6 server quote and commit with inline row
  confirmation and plain-word server errors; holding `+` or `−` repeats across settled commits. A live search field (`/`
  to focus) filters rows across names and descriptions while `↑↓` moves between rows, `+`/`−` act on the focused row, and
  `Esc`/`P` close the window. The innate Uplink keeps its own row and reserved id.
- **Editor**: Undo and Redo in its header, and Z and Y while it has the focus (a click anywhere in the editor gives it
  the focus). Edits of one field within 0.8 s are one step (a slider drag is undone at once); opening another Program
  starts over. Settings that do nothing in the current combination fold into "Not in effect here (n)" under the
  card, each with its reason, and come back by themselves when another edit makes them count: the share and cap of
  a percentage without its base, the cap of a share of 0, per metre outside a skillshot's hits, per stack outside a
  stack's payout, a stun's extra per metre and its cap outside a skillshot, the range of a ground circle or trap
  below another delivery, a timer's interval with one run, a pierce's falloff for one unit, a channel's interval
  without anything every interval, adding and fading of stacks that are consumed, durations directly in the
  always-on part, and the proc coefficient of a Program without direct hits. New blocks start with values that fit
  their place: damage below a zone, a channel's ticks or a repeating timer is split over the runs (60 per cast in
  all, 45 for areas), conditions and stacks read the owner at cast level and "the unit hit" inside a delivery.
- **Scoreboard** (Tab): every player's public build: build price, Augments, and every Program with icon, name and
  summary (the full description as a tooltip).
- **Numbers and recap**: own damage in the damage type's colour, what shields took in blue ("-40 shield"), heals in
  green, "denied" for an own deny, Credits from the private lastHit event at the unit. When the own Operative goes
  offline, the recap lists who hurt it with what and how much in the last 15 s, by source and in order, with the
  part shields took; the Program behind a hit is named only when its owner was seen.

## Measurements of the cast prediction (2026-11-16, headless, 1600 x 900, District, Program bots)

Same smoke script against two builds (`SMOKE_DIST`, `SMOKE_BUILD=0`): "before" is the M2/M3 merge build with only
the new measurement added, "after" the build with the cast prediction. Casts are the Needle (0.1 s wind-up, skillshot) and the
custom Program (0.15 s wind-up; a skillshot before, targeted with a homing shot after), 12 casts per run. "Visible
effect" is the first frame that draws something the cast does in the world: its wind-up, or the shot, zone or
telegraph it creates, predicted or the server's, whichever comes first. Times end at the end of that frame.
Median, range in brackets, in ms.

| 4v4 (3-tick windows) | GPU before | GPU after | SwiftShader before | SwiftShader after |
|---|---|---|---|---|
| Release to the first frame with a visible effect | 209 (176-259) | 11 (8-18) | 265 (179-371) | 14 (7-37) |
| Release to the first frame with the shot itself | 392 (376-457) | 144 (141-218) | 439 (385-477) | 150 (139-229) |
| Release to the view with the server's cast event | 148 (116-198) | 152 (112-185) | 168 (119-201) | 164 (106-199) |
| Release to the server's cast drawn at render time | 207 (175-258) | 209 (172-242) | 261 (176-363) | 221 (163-257) |
| Key down to the preview | 5 (3-11) | 5 (3-11) | 16 (7-47) | 15 (5-21) |
| Frame rate (walk to the lane) | 60 | 60 | 23.7 | 39.3 |

After the change the wind-up shows in the frame of the release, and the shot leaves when the Program's own wind-up
ends: 0.1 s plus the tick in which the core creates it, so 133 ms for the Needle and 200 ms for the custom Program,
plus the frame. That part is the Program's cast time and stays. Before, the shot showed only once the render time
reached the server's shot: window wait, the view after it, 1.5 windows of render delay, and the wind-up. The
server's side (cast event, cast drawn) is unchanged, as it should be; damage numbers and hits still come from there.
Firefox 159 (headless, WebDriver BiDi, its WebGL on the GPU), after: visible effect 15 (4-16), shot 150 (136-205),
server event 152 (102-201), server cast drawn 214 (166-264), 60 fps.

**Human mode** (`4v4-human`, 8-tick windows of 267 ms), GPU:

| | before | after |
|---|---|---|
| Release to the first frame with a visible effect | 567 (476-626) | 10 (3-18) |
| Release to the first frame with the shot itself | 834 (476-892) | 143 (142-218) |
| Release to the view with the server's cast event (how long a prediction stands unconfirmed) | 435 (369-486) | 431 (279-529) |
| Release to the server's cast drawn at render time (when hits and numbers can show) | 565 (456-624) | 540 (407-658) |
| Right click to the first view in which the server moved the Operative | 415 (305-424) | 430 (334-458) |
| Largest prediction correction in the eight spam clicks | 1.57 m | 1.18 m |

What feels different in the human mode: the own Operative, the own casts and the own basic attack respond in the
frame of the input as in the 4v4 modes, but the server's answer comes about 430 ms after a cast (up to 530 ms) instead
of 150 ms, so the prediction stands alone for about three times as long. A refused cast flies for that long before
it fades out grey; a shot that missed the unit it waited at reappears beyond it 300 to 500 ms later; the damage
number of a hit appears about half a second after the predicted shot arrived (150 to 250 ms in 4v4). The prediction
waits up to two windows and 9 ticks (0.83 s) for the confirmation before it takes a cast back, against 0.5 s in 4v4.
Everything the other side does is drawn 400 ms in the past (1.5 windows), against 150 ms. Two move clicks inside one
267 ms window are common there: the core applies only the later one, and the prediction, which walked towards the
first for up to a window, corrects by up to 1.3 m (measured 1.18 m and 1.57 m). The action gate holds an action
given within a cast's window for up to 267 ms on the wire. The first purchase in the base also costs more there
(the reference reaction time of the price is two of these windows): the Needle and the Uplink cost 521 Credits
instead of 397, so the smoke run waits for passive income before buying.

## Measurements with Programs (M2/M3 merge, 2026-11-15, headless Chromium, 1600 x 900, District 4v4, Program bots)

GPU (ANGLE/Vulkan), `SMOKE_GPU=1 npm run smoke`, four runs; ranges over the runs:

| | value |
|---|---|
| Frame rate (walk to the lane, holograms and HUD on) | 57 to 60 fps (headless cap 60) |
| Click to the end of the frame with marker and movement | median 17 to 20 ms |
| Program key down to the end of the frame that shows the preview | 12 to 14 ms |
| Key up to the end of the frame that shows the confirmation (shape flash, slot, charge) | 6 to 19 ms |
| Key up to the arrival of the view with the server's cast event | 115 to 180 ms |
| Key up to the frame that draws the server's cast (render time reached it) | 170 to 239 ms |
| Right click on an enemy in range, attack ready, to the frame with the predicted shot | 18 ms (the one click of the runs that met both conditions) |
| The same click to the frame that draws the server's attack | 200 to 250 ms |
| View messages in the run | avg 1.2 KB, last 100 avg 1.3 to 1.9 KB, first (full) 7.2 KB |

SwiftShader (CPU), `npm run smoke`: 30.9 fps (M2: 46), click to frame median 48 ms, key down to preview 50 ms, key up
to confirmation 53 ms, key up to the server's cast event 185 ms, to the cast drawn 287 ms. On the CPU renderer a frame
takes 30 to 50 ms, and every immediate reaction waits for the end of that frame. An earlier run measured 124 ms from
key to preview, because the hologram shader was compiled in the frame of the first preview; it is now compiled when
the match starts.

Whole-match message sizes with Program bots: `packages/server/README.md`.

## Measurements of M2 (2026-11-15, headless Chromium, 1600 x 900, District 4v4, local server)

| | SwiftShader (CPU) | GPU (ANGLE/Vulkan) | GPU with models |
|---|---|---|---|
| Frame rate during the run (walk to the lane) | 46 fps average | 60 fps (headless frame cap) | 60 fps |
| Click to the end of the frame that shows marker and movement | median 22 ms (max 27) | median 17 ms (max 18) | median 18 ms (max 19) |
| Command to its acknowledgement | median 20 ms | median 16 ms | median 16 ms |
| Click to the first view in which the server moved the Operative (from standstill) | 146 - 182 ms | 108 - 174 ms | 120 - 173 ms |
| Largest prediction correction in the whole run (8 spam clicks included) | 0.16 m | 0.15 m | 0.11 m |
| View messages received in the first 80 s | avg 0.77 KB, last 100 avg 1.46 KB, first (full) 5.5 KB | same | same |

The click-to-frame time is bounded by the frame time; the acknowledgement time includes waiting for the page's main
thread (both are about one frame). The server needs one to two windows to show the movement in a view (the command
waits for the window boundary, the first view after it is taken before the first moved tick): that is the delay the
prediction hides. Whole-match message sizes are in `packages/server/README.md`.

`test/prediction.test.ts` runs predictor and interpolation against the real core with simulated time (60 Hz client,
30 Hz server, 25 or 40 ms one way): the Operative moves in the frame of the click; on a free route the largest
correction is 0.08 m and the prediction leads the server by up to 0.5 m while walking (the command's wait for the
window); after six spam clicks 95 ms apart the largest correction is 0.19 m and prediction and server end within
2 cm.

## Operatives as their figures (M6)

Every Operative is drawn as the figure its seat plays (`MatchStart.roster[seat].figure`, chosen in the room): the GLB
`art/models/operatives/<id>/<id>.glb` with the 17 clips baked for that body, shaded with
toon normals from four Taubin iterations on the body and the head-normal blend for the face,
two hard shadow steps, the ink outline, the LED mask in the team colour with a 40 % white core and max-filtered mips,
spring bones (ponytail, dreads, stole cranes, tail), the half-angle helper bones at shoulders, elbows and knees, and a
soft contact shadow inside the ring. Team membership shows as before on the ground ring and the health bar, plus the
figure's one light element. Ring, bar, name tag and the hit area for clicks are unchanged (bar at 2.35 m; the tallest
figure, HUSH, reaches 2.2 m), and the bars are drawn on top of everything, so a figure never hides them.

Which clip plays (`src/game/figureAnim.ts`, pure, tested in `test/figureAnim.test.ts`):

| What the unit does | Clip |
|---|---|
| stands / walks (drawn ground speed above 0.35 m/s) | `idle` / `run`, time scale = speed / the figure's `runSpeed`, at most 2.6 |
| basic attack (the shot leaves on screen) | `attack_ranged`, its `fire` marker on the shot; `attack_melee` (`hit` marker) when the target's edge is within 1.2 m; foreseen repeat attacks pre-coil up to 140 ms ahead without delaying release |
| cast | by the Program's first shape: line `cast_line`, cone `cast_cone`, circle `cast_point`, enemy/ally target `cast_target`, nova or self `cast_self`, movement `dash`; the clip's `cast` marker lands when the wind-up ends (a long wind-up plays the lead-in slower, down to 35 %) |
| channel | `channel`; `uplink` for a Program that takes its owner home (`mob.teleport`), the innate Uplink included |
| dash, leap (11 to 45 m/s on screen, or a movement Program) | `dash`, held at its landing pose while fast |
| hit taken | `hit` as an additive flinch on the upper body (70 %), at most every 0.3 s; the legs keep running |
| stunned or knocked up | `stun` (loop) |
| goes offline | `death`, the figure lies 1.2 s after the fall, then goes |
| comes back | `respawn`; an order to walk ends it |
| the match is won | `victory` for the winning team |

Clips blend over 25 to 250 ms (basic attacks snap in 25 to 30 ms, casts in 50 to 60 ms, run and idle in 150 to 200 ms).
Each Operative also carries a signature visual and audio attack package (`src/game/figureFx/` + `op_atk_<id>` cues in
`src/audio/soundMap.ts`): a pooled motion ribbon following the weapon or limb, a muzzle burst anchored to the actual
firing bone (such as SUDO's `spring_tail_end`, AFK's `rig_arm_gun`, or LUX's `socket_hand_r` plus shoulder PIP flash),
a signature projectile silhouette and impact motif in team colour with subtle character accent, and named pooled hooks in
`FigureFxPlanner` for the upcoming split-volley (`triggerSplitVolley`) and charged jumping-arc (`setWeaponCharge` /
`triggerChainArc`) attack passives. Facing: the direction of travel,
turned to the target on an attack and to the aim on a cast. The own Operative's figure follows the prediction: it runs
in the frame of the click, its attack clip starts with the predicted shot, its cast clip at the release (the server's
later events for the same actions are not played again), its channel from the predicted channel, and a refused cast
takes the clip back at once. Other figures follow the view's events at render time.

Loading and drawing (`src/game/figures.ts`): a figure is fetched only when a seat of the match plays it, once per page
(the next match reuses it), and every instance of it shares the template's geometry, normals, textures and clips;
an instance owns its skeleton, mixer, materials (team colour, light power) and springs. On load the base atlas is
scaled to 1024 px wide on the GPU and the LED mask kept as one byte per texel (the atlases are 2048 wide; at the game
camera a figure is 60 to 120 pixels tall). A far version of every mesh with 30 % of the triangles (meshoptimizer,
which ships with three.js: a shorter index buffer over the same vertices, so skin weights, UVs and the LED mask are
the near mesh's) is drawn whenever the camera is farther than 15 m, which the game camera (20 to 29 m) always is; the
full meshes show only in the smoke run's close-ups. Figures outside the view are neither posed nor drawn. On a
software renderer (SwiftShader, llvmpipe) the figures have no ink outline. A figure that cannot be loaded stays the
placeholder body of M2 and says so once in the console; the match does not wait for figures (they replace the
placeholders as they arrive). `?figures=0` or the Esc setting "Operative figures" draws the placeholders throughout.

## Sound (M6 & Sound Overhaul)

Broadcast-grade competitive Web Audio pipeline (`src/audio/`): six dedicated buses (`protected`, `sfx`, `bed`, `music`, `announcer`, `voice`) routed through an optional Mono downmix node, master gain, and look-ahead safety limiter (`-1.2 dB` output ceiling so peaks stay `<= -1.0 dBTP` with zero clipping), calibrated to ~`-24 LUFS` integrated on representative play.

- **Mix & Spatialization (`mixModel.ts`, `pool.ts`, `engine.ts`)**: 24-slot voice pool with 4 reserved slots for critical alerts (priority `>= 8`) so wave combat can never starve structure locks, Core alarms, or private confirmations. Shared group caps (`drone_metal`, `drone_atk`, `op_atk`, `op_hit`) and per-target burst merging (85 ms) prevent drone wave clank avalanches. Threat-ranked routing sends local-player incoming damage (`incoming_damage` / `<40%` `incoming_damage_low`) and own hit confirms (`own_hit_confirm` / `>= 15%` `own_hit_heavy`) centered on `protectedBus`, while other Operatives' hits (`crowd` sub-bus: HP 190 Hz, high-shelf 3.8 kHz `-5 dB`, dynamic `-2.5..-6.0 dB` trim) and Drone combat (`ambient` sub-bus: HP 260 Hz, LP 3.4 kHz, dynamic `-4.5..-9.5 dB` trim) recede under crowd density. Sidechain ducking attenuates `sfx`, `bed`, `voice`, and `music` during threats, personal/heavy impacts, Uplink channels, safe-base relief, and announcer calls while leaving `protectedBus` untouched. World panning is zoom-invariant, capped at `±0.65`, and collapses cleanly to `0` in Mono mode.
- **SFX & Readability (`soundMap.ts`, `art/audio/sfx/`)**: 122 registered sounds including 10 material-distinct Operative release/impact pairs (`op_atk_<id>` / `op_hit_<id>`), hit-scaled heavy/light layers via `hitFeedbackModel.ts`, centered own/incoming combat feedback, grounded industrial buff pickups (`buff_*_pickup`), 2-stage Wrecker collapse + `wrecker_ground_impact` fired at the falling body's landing frame (`units.ts`), full-length `core_destroyed`, Program casts/hits with pre-cast sweeps, sub-weight, and spatial tails, private confirmations on `protectedBus`, and distinct objective/Core cues.
- **MERIDIAN Announcer (`announcerModel.ts`, `art/audio/announcer/`)**: Full 57-line / 43-event broadcast callout sets (`robot_system` default, `stadium` / Harrison, `anchor` / Nolan, `system` / Vera, plus `robot_arena` and `robot_mascot` — all six selectable with live Preview in settings). `robot_system` omits telemetry chirps on routine/secondary calls, uses a quiet single tone on major map-state events only, adds `+3.4 dB @ 3.25 kHz` explosion cut-through, separates positive vs threat/loss polarity, and rotates 3 prosody variants for `Top lane.` and `Bottom lane.`. Priority queue with explicit channel locking, 1.9 s expiry (infinite for match end, flushing stale queued calls once Victory/Defeat triggers), delayed explosion/Wrecker breaths, sponsor variant once-per-match cap, anti-chatter throttling during dense brawls, and shared speech arbitration.
- **Character Voices (`voiceDirector.ts`, `art/audio/voices/`)**: All 37 cast lines level-matched to `-20.0 LUFS` (±0.4 LU, `TP <= -1.5 dBTP`; VOLTY at `-21.5 LUFS`). Triggered on room portrait selection (via Web Audio), match start, purchases, kills, deaths, low health, victory, and character-specific fourth occasions with a global cadence budget.
- **Adaptive Music (`musicDirector.ts`, `musicPlayer.ts`, `art/audio/music/`)**: Smooth alternating menu themes (`menu_theme_a`, `menu_theme_b`), bar-locked 120.00 BPM D-minor blue-hour 3-stem match music (`match_loop` sparse calm `-28.6 LUFS` -> `match_objective` driving combat `-24.5 LUFS` -> `match_core` Core-exposed climax `-22.5 LUFS`) with half-bar/quarter-bar escalation crossfades, 10 s exit hysteresis, Uplink channel ducking/filtering (`2400 Hz`), safe-base relief filtering (`950 Hz`, disabled when own Core is exposed), dynamic bass carve under heavy impacts, and match-end choreography preserving full `core_destroyed` -> `1.35 s` breath -> cyber-noir `victory`/`defeat` -> trailing nocturnal `district_bluehour_loop` bed.
- **Accessibility & Visual Equivalents (`cuesModel.ts`, `cuesView.ts`, `panel.ts`)**: Subtitles for announcer & Operative lines (default ON, max 2 lines x 40 chars, 100%/150%/200% scale, independent of volume/mute), persistent HUD threat badges (`STRUCTURE LOCK`, `CORE UNDER FIRE`, `CORE EXPOSED`, `STUNNED`/`ROOTED`), strictly fog-safe directional edge cues (centered when attacker is unseen in fog), four mix presets (`Standard`, `Focused`, `Broadcast`, `Night / Quiet`), five separate volume sliders (`Master`, `Effects`, `Announcer`, `Voices`, `Music`), Announcer selector + Preview, and Mono downmix toggle.
- **Headless Match Recorder**: `SOUND_TAG=after node packages/client/scripts/recordSound.ts` captures lossless Web Audio PCM via an `AudioWorkletNode` on Chrome's real-time audio rendering thread alongside 1280×720 video silently across staged match scenes, measuring EBU R128 loudness (`I`, `LRA`, `M_max`, `TP`, clipping, drift) and writing a stitched reel and JSON report; `recordFigureDuels.ts` records all 10 Operatives in 1v1 duels, `recordBotTeamfight.ts` captures 30 s of an unstaged real bot match's first team fight from the local player's view, and `verifyOfflineAudio.ts` renders compound calls deterministically via `OfflineAudioContext`. URL overrides: `?preset=focused&announcer=system&mono=1&subtitles=1&subscale=1.5`.

Lines (`VOICE_LINES` in `src/audio/voiceDirector.ts`, the files of `art/audio/voices/<id>/`, occasions from the bibles):

| Figure | Match start | Kill | Death | Fourth line and its occasion |
|---|---|---|---|---|
| LUX | yes | "And that's why I get the close-ups" (the HALO line, her only kill line) | not recorded | "Clip that" when a line-shaped Program of hers hits an enemy Operative; "Not the face" below 25 % Integrity, once a life |
| HUSH | yes | yes | yes | "I am sorry about this" when he attacks or casts at an enemy Operative |
| MAGPIE | yes | yes | yes | "Son of a socket wrench, that stung" when an enemy Operative hits her |
| HALO | yes | yes | yes | "The label will bill me for that" on a purchase |
| AFK | yes | yes | yes | "Wait, show me how you did that" when a team mate takes someone down |
| OMA | yes | yes | yes | "Load-bearing weld, left side" when her team destroys an enemy Node |
| OPAL | yes | yes | yes | "New season. New me." on a purchase |
| VOLTY | (jingle not recorded) | (not recorded) | "...four seasons." | (the can and the gulp are not recorded) |
| MVP | yes | yes | yes | "Thank you to our investors" on a purchase |
| SUDO | yes | yes | yes | "That wasn't in your vision" when damage comes from an attacker her team does not see |

One line at a time: a line never overlaps another. The own Operative's lines outrank everyone else's and cut a
running line of another figure off (faded in 100 ms, then the own line starts); a line of equal or lower rank is not
said while another plays. Every figure and occasion has a cooldown (kill 6 s, buying 45 s, the fourth lines 20 to
60 s). Other figures' kill and death lines are heard only when their figure is near the camera; the own lines play in
the middle.

## Assets and loading (M6)

The assets stay in `art/`. The dev server reads them from there; the build copies exactly the files listed in
`src/assets.ts` (`import.meta.glob`: the ten figure GLBs, the 56 effect files, three music files, the 37 voice
lines; not the samples, raw takes, earlier rounds or designs) into `dist/assets/` with hashed names, and writes the
picker's portraits (`dist/portraits/<id>.png`, 168 px), which `scripts/portraits.ts` cuts from the head half of each
figure's texture atlas at build time (no copy of an image is kept in the client). Historical M6 baseline before
negotiated HTTP compression, measured on 2026-11-16:

| Kind (first match, fresh browser profile, GPU run of the smoke test) | Files | Bytes | When |
|---|---:|---:|---|
| code (script, style) | 2 | 1.24 MB | page load |
| portraits | 10 | 0.20 MB | entering a room |
| menu music (theme A, streamed) | 1 | 1.60 MB | first input in the lobby |
| figures (the eight of the match) | 8 | 18.76 MB | match start |
| effects | 56 | 1.69 MB | match start |
| voice lines (the eight figures' 29 lines) | 29 | 1.58 MB | match start |
| match music | 1 | 1.27 MB | match start |
| Program icons (as before M6) | 26 | 2.19 MB | opening the shop |
| sum | 133 | 28.5 MB | |

Before M6 the same run loaded the code and the icons, about 3.4 MB. On the local server the page is ready after
0.12 s (DOMContentLoaded); from the click on "Start match" to all eight figures ready took 1.5 to 2.0 s in the
runs (each GLB fetched and parsed in 0.5 to 1.4 s, in parallel, then prepared in 50 to 120 ms on the main thread:
smoothed normals, head blend, LED mask, far mesh), and the 86 sound files were fetched within 0.4 s of the start.
The match never waits: a seat shows the placeholder body until its figure is there. Shared between instances:
geometry, normals, textures and clips of a figure (two players with the same figure load it once). On the GPU a
figure keeps about 3.5 MB of textures (base atlas 1024 x 512 with mips, LED mask one byte per texel) instead of
22 MB for the full 2048 x 1024 RGBA atlases.

Each figure GLB holds about 1.6 MB of geometry, 0.35 MB of clips and 0.4 MB of textures. The baseline's figures
were two thirds of the download; an earlier gzip probe reduced their 18.8 MB to 12.7 MB.

### Negotiated asset delivery (2026-11-17)

The build now retains ordinary hashed asset URLs and writes useful `.br` and `.gz` sidecars through
`scripts/delivery.ts`, using Node's Brotli (quality 6) and gzip (level 9). The shared policy lives in
`packages/server/src/staticCompression.ts`. It covers code, GLB, JSON, WASM and suitable uncompressed textures;
files must be at least 1 KiB and save at least 5% and 128 bytes. Audio, PNG/JPEG/WebP/AVIF, KTX2, WOFF2 and GLBs
declaring geometry compression are skipped. `?gz` remains a source-import compatibility spelling and produces a
normal `.glb` URL. The browser handles the negotiated HTTP encoding; the loader's older `.gz` branch is unused
by these builds. Assets and their sidecars deploy together. The server README describes negotiation, MIME types,
ETags, immutable caching, revalidation, ranges and proxy/CDN operation.

Vite serves requested original images through that same handler with lazy compressed copies and revalidation.
Its transformed source modules still serve development/HMR needs. For production code-transfer measurements,
build first and use `npm run build` followed by `npm start`, Vite preview or the measurement script below.

**First-match and warm-cache HTTP measurements were not taken.** An offline inventory of 211 files gives the following encoded file sizes. This inventory contains
eight characters (LUX through VOLTY), all 54 emitted world files, all 48 emitted icon textures, 30 selected voice
files, 56 effects, two music files, ten portraits and HTML/code. It intentionally exceeds the files actually used
by one match; it must not be compared as a new match measurement against the historical 133/53-file tables.

| Offline inventory category | Before encoded bytes | After encoded bytes |
|---|---:|---:|
| Characters (8) | 18,764,692 | 12,489,904 |
| World (54, formerly explicit gzip copies) | 8,306,629 | 7,881,636 |
| JS/CSS (2) | 1,347,813 | 350,947 |
| Effects (56) | 1,686,321 | 1,686,321 |
| Voices (30) | 1,721,621 | 1,721,621 |
| Music (2) | 2,867,392 | 2,867,392 |
| Icons/textures (48) | 4,032,316 | 4,032,316 |
| Portraits (10) | 195,547 | 195,547 |
| HTML (1) | 491 | 491 |

Reproduce the actual browser measurement from the repository root (no downloads or visible window; `CHROME` can
name an installed Chromium). The script starts temporary loopback-only servers, uses a fresh profile for the
first visit, plays District 4v4 as HUSH with Program bots, opens the shop, and revisits with the same HTTP cache.
It records category bytes using CDP and Resource Timing, includes partial cancelled responses in wire counts,
and closes the browser and servers in `finally`. The two servers run inside the script's Node process; Chromium
runs in single-process mode. A loopback-only proxy prevents nonlocal browser traffic.

```
npm run build
node packages/client/scripts/measure-delivery.ts --out tmp/static/browser-after.json
node packages/client/scripts/measure-delivery.ts --http-only --out tmp/static/http-after.json
node packages/client/scripts/measure-delivery.ts --sizes-only --out tmp/static/sizes-after.json
node packages/client/scripts/measure-meshopt.ts
```

`--http-only` is a deterministic inventory with a simulated warm cache; `--sizes-only` reads the chosen sidecar
sizes without HTTP. Both are labelled separately from real browser visits. To compare a saved earlier build and
handler, pass `--dist tmp/static/before --handler tmp/static/before-static.ts`; the baseline must retain its old
handler because its explicit gzip world URLs depend on the old behaviour.

The lossless HUSH meshopt probe encoded 356 bufferViews and checked every decoded byte with three.js's bundled
decoder. It reduced the standalone GLB from 2,266,172 to 2,034,172 bytes (10.24%); the current original with HTTP
Brotli is smaller at 1,428,910 bytes. Even gzip/Brotli over the experimental layout gave 1,514,789/1,522,389 bytes,
so this conservative lossless layout brings no extra transfer saving. No converted asset was written. Future asset-pipeline work could optimize layout/quantization with reviewed close-ups
and animations, then enable `GLTFLoader.setMeshoptDecoder` with the decoder already shipped by three.js before
adopting compressed figures. The current delivery policy skips already geometry-compressed GLBs.

## Measurements of M6 (2026-11-16, headless Chromium, 1600 x 900, District 4v4, Program bots)

Same smoke script; "before" is the build before M6 (placeholder bodies, no sound), "after" the M6 build.
The machine ran league jobs at the same time (load average 20 to 50 on 32 cores), which moves the
SwiftShader figures by several frames per second between runs; the GPU is not affected.

| Frame rate while walking to the lane (fps) | before | after |
|---|---|---|
| GPU (ANGLE/Vulkan, RTX 5090) | 60 | 60 (three runs) |
| SwiftShader | 28.8, 34.7 (two runs) | 29.1 (final build); 13.1 with the first build (full meshes and ink outline) |

The benchmark puts ten more figures (one of each) into the game camera next to the lane fight, cycling through run,
attack, cast and idle, and measures 6 s; then the same row as placeholder bodies, in the same session. JS time per
frame is the whole frame function, of which posing the figures and the render call are shown:

| Ten figures in view | fps | JS per frame | posing | render call |
|---|---|---|---|---|
| GPU, figures (final build) | 60 | 4.4 ms | 1.2 ms | 1.6 ms |
| GPU, placeholder bodies | 60 | 2.3 ms | 0.3 ms | 0.8 ms |
| SwiftShader, full meshes with outline (first build) | 3.3 | 7.0 ms | 1.9 ms | 2.4 ms |
| SwiftShader, placeholder bodies (same run) | 16.2 | 4.2 ms | 0.3 ms | 1.5 ms |
| SwiftShader, far meshes with outline | 10.2 | 5.8 ms | 1.6 ms | 2.0 ms |
| SwiftShader, placeholder bodies (same run) | 33.8 | 2.7 ms | 0.1 ms | 1.1 ms |
| SwiftShader, far meshes without outline (final build; three seat figures in view too) | 15.8 | 5.3 ms | 1.6 ms | 1.6 ms |
| SwiftShader, placeholder bodies (same run) | 25.0 | 3.9 ms | 0.6 ms | 1.3 ms |

Where the time goes: on the GPU nowhere in particular; the frame takes about 4 ms of the 16.7 ms a 60 Hz frame
allows, so the figures leave more than 12 ms of headroom. On SwiftShader the page's own work stays at 5 to 7 ms per
frame while a frame takes 60 to 300 ms: the bottleneck is the CPU rasteriser (SwiftShader's process), which skins and
shades every triangle of every figure, twice with the outline hull. Fewer triangles (the far meshes, 30 % of
28k to 45k per figure) tripled the rate, leaving out the outline added half again; ten figures still cost about a
third of the frame rate of placeholder bodies there.

Latency (GPU, final build; before in brackets): click to the frame with marker and movement median 13 to 18 ms
(17.5), key down to the cast preview 5.1 ms (4.3), release to the first visible effect 12.3 ms (10.7). The own figure
starts its run, attack and cast clips in those same frames (`test/figureAnim.test.ts` checks the frame of the input).


## The world as models

The whole world is drawn from the images: the map is set from the world kit (`art/world/kit`, 42 parts), Node, Gate
and Core are the models of `art/models/structures` with their states, Drones and camp neutrals are unit models, and
pickups are the kit's three tokens. The setting "World models" (Esc menu, `?world=0` off) switches all of it back to
the graybox of M2; the Operatives stay their figures either way.

### The map from the kit (`worldPlan.ts`, `worldView.ts`)

The map data stay the truth for movement and sight; the drawing follows them.

The current street frontages follow the map contour in fitted plots. The solid-footprint survey includes
the whole building, its canopy and the street furniture. A cold match first shows its deck, markings and kit.
Two frustum-prioritised requests at a time bring in the visible buildings. Low uses their smallest mesh,
simpler planting and the smaller service-yard atlas. Medium streams a second mesh nearer the camera.
High opens on the medium facades and refines the large shops and yard machines within 20 m at close zoom.
Installed windows and lamps light the paving on all three tiers. High also mirrors the visible scene into
a filtered 384 × 216 render target.

- **Walls: modules along the contour, not on a raster.** The kit offers two ways: straight modules on a 2 m
  grid or the contour of the walkable field. Both maps are almost entirely slanted
  capsules and discs (District's lanes run at 2, 9 and 62 degrees, the plazas and pockets are circles), so a 2 m
  raster would put the visible edge up to a metre off the real one and draw stairs along every lane. The client
  therefore traces the zero line of the signed distance to the walkable shapes (the capsules and discs the core
  builds its grid from) by marching squares on a 0.25 m field, simplifies it to straight runs (3 cm tolerance), and
  fits generated castings to each run. Lane and plaza frontages alternate heavier concrete and open rails.
  Service passages carry perforated fences or retaining walls. The kit uses `wall_corner_out`
  where a block's corner juts into the walkable area and `wall_corner_in` where it turns the other way. A module
  pokes into the walkable side only on the inside of very sharp corners; the kit shader cuts every wall pixel that
  lies more than 8 cm on the walkable side, so the visible wall ends at the edge.
- **Floors and roofs** are the kit's 4 m tiles on a 4 m grid, clipped per pixel: a floor tile shows only where the
  field says walkable and where its own floor kind lies (a second field per kind: lane, alley with links and pockets,
  trench with the pits, base; the paint order of the graybox decides overlaps), a roof tile (`roof_4m` at 0.895 m)
  only on blocked ground. Alley tiles are turned along the nearest alley in steps of 90 degrees, trench tiles along
  the trench. `curb_2m` runs along the foot of every lane wall, `trench_edge_2m` along the trench's.
- **Cover**: `cover_grass_1m` on every square metre of a hiding place (stretched to fit the rectangle, turned in
  steps of 90 degrees, cut at walls), `cover_frame_1m` along its walkable rim, `cover_corner` on its corners.
- **Camps**: `camp_pad` under every camp; the camp's tell (`camp_dock` for Strays, `camp_disc_rack`, `camp_scrap_heap`,
  `camp_vendor_niche`) on the block just behind the pocket's north rim, on the roof, facing the pad. The kit says
  "at the rim of the pad"; on the pad it would stand on walkable ground and look like an obstacle the units walk
  through.
- **Relay and Wrecker**: `relay_plinth` sunk to a 16 cm step under the Relay (at full height units would stand
  0.66 m inside it), the Relay model on it; six `wrecker_rubble_arc` scaled into the Wrecker's body radius (the core
  makes the body solid), `wrecker_barrier_2m` on the roofs east and west of the pit.
- **Bases**: `ground_base_4m`, twelve `base_ring_30deg` around the Core, `shop_mark` on the back half of the plaza
  away from the lanes, `shop_terminal` on the block behind it, `respawn_cradle` on the block behind the spawn points.
  Terminal and cradle stand on the roof at the rim for the same reason as the camp tells (see "What the kit and the
  models would need").
- **Rim**: facades only beyond the map (north, west and east; never south, the camera's side; the west and east
  rows only the fronts up to 7 m), signs on deep block with 2 m of roof behind them, roof clutter 1 m and more from
  every edge, nothing anywhere that hides walkable floor at the game camera (a part of height h hides 0.67 h behind
  it; checked for every placement against the field).
- **Drawing**: one instanced draw per part, mesh and 32 m tile (tiles outside the view are not drawn), plus the ink
  outline where the table asks for it (not on a software renderer). District: 5,923 instances, 162,160 triangles,
  697 instanced meshes of which about a hundred are in view; planning 120 to 230 ms and building 140 to 250 ms at the
  match start (GPU runs, the machine under load).
- **Fog**: every kit material takes the client's fog field per pixel (`applyFog` of `mapmesh.ts`, now in
  `worldShaders.ts`), as do the structure models.

**Check against the navigation data** (`test/worldPlan.test.ts`, `src/game/worldCheck.ts`, part of `npm test`): at
every 0.5 m cell centre of the core's grid, with the fields as the 8-bit textures the shaders sample and the shader's
clips. A cell whose centre is within 0.1 m of the walkable edge is counted apart (open or blocked by a hair, the
8-bit field cannot decide); every other cell must be right.

| | District | Backstreet |
|---|---:|---:|
| cells (open / blocked) | 144,000 (51,576 / 92,424) | 78,720 (24,912 / 53,808) |
| open cells without visible floor | 0 | 0 |
| open cells under a visible roof | 0 | 0 |
| open cells under a visible wall body | 0 | 0 |
| blocked cells showing floor | 0 | 0 |
| in the 0.1 m edge band: open cells under a wall body (the modules' 5 cm overhang) | 381 | 876 |
| solid parts (tells, terminal, cradle, facades, signs, clutter, rubble) / on an open cell | 301 / 0 | 192 / 0 |
| contour points (every 0.25 m) with a wall front | 99.97 % of 10,722 | 100 % of 3,866 |
| cover cells / without grass / grass on open cells outside cover | 1,156 / 0 / 0 | 864 / 0 / 0 |
| largest difference drawn field to exact distance near the edge | 0.12 m (sharp block corners) | 0.06 m |
| segment midpoints of the simplified contour off the exact edge | 0.095 m at most | |

The 0.03 % of District's contour without a front are the points right at the tips of sharp block corners, where
the corner post stands instead.

### Structures (`structureModels.ts`, `structureDirector.ts`)

The structure models are drawn with the toon shader with the
three-channel light mask (team light, core light, sequenced light with `level`) and its max-filtered mips,
double-sided, the ink hull; `aim` and `pitch` set every frame; clips by layer with weight 1, `destroyed` alone;
shots from the `muzzle*` bones; +Z towards the camera. What shows when (`structureDirector.ts`, pure, tested in
`test/structureDirector.test.ts`):

| state from the view | clips | lights |
|---|---|---|
| up | `idle` | `level` = the Integrity last seen (the Node's mast segments, the Gate's dial, the Core's plinth bands) |
| below the table's threshold (parsed from `states.damaged.enter`: 50 %) | + `damaged` once, held | as above |
| Node, Core destroyed | `destroyed` alone, once | off between 10 % and 45 % of the clip |
| Gate down | `shutdown` once + `damaged` held | team lights off over 70 % of the clip; the dial shows recharge x the Integrity it returns with (balance: 50 %) and pulses 0.55 +- 0.45 at 0.8 Hz |
| Gate back up | `reboot` once (plates back), then `idle` | on over the clip's second half |
| Core protected (`vulnerable` false) | petals closed | data core 12 % |
| Core vulnerable | + `open` once, held | data core up to full over the clip; `close` and back to 12 % when protected again |
| attack event | `attack` with its `hit` at the event | |

Recharge progress = 1 - (`backOnlineTick` - render tick) / (`downSeconds` x tick rate). A structure first seen in a
state shows that state's end pose (no replayed fall). Aim: the structure turns its `aim` bone to the target the
view names (at 5 rad/s, held without a target; at rest it looks down its lane), `pitch` from the muzzle height to
the target, clamped to `pitchMax`. Shots: a basic projectile whose source is a structure is drawn as a bolt in the
team colour leaving the current muzzle (two-barrel structures alternate) and closing on its target; while a
structure keeps its target, the next attack is expected one attack period later (0.9 per second; the Core half as
fast with both Gates down) and its clip starts early enough for its `hit` to meet that shot. Range ring and aim line
follow the client's existing rule: drawn for an enemy structure that targets the own Operative (bright) or that the
Operative is within 4 m of reaching (faint); the aim line is a dashed red ribbon from the muzzle to the target.

**Nothing tall hides what the player may see** (`updateHoles` in `game.ts`, `holeDiscard` in `worldShaders.ts`): every
frame up to 16 units and shots that stand behind a structure (or just north of a wall, whose top hides feet and
ring) get a circle on screen; a structure's or wall's pixel in front of such a unit (nearer to the camera than the
unit by 0.35 m) inside the circle is dropped in a 4 x 4 screen-door pattern (up to 82 % of the pixels, fewer
towards the rim), so the unit shows through and the structure's outline stays. The Core (8.4 m) hides about 5.6 m of
floor behind it at the game camera; two figures standing 5 m behind it are gone
without the holes and visible with them. The camera's range (20 to 29 m) and the health bars drawn on
top are unchanged.

### Drones and camp neutrals (`unitModels.ts`, `unitAnim.ts`)

One instanced draw per model (and one for its ink outline): every vertex of these models follows one bone, so the
clips are baked at load into a float texture of bone matrices (30 frames per second, three texels per bone, e.g.
drone_melee 14 bones x 144 frames); an instance carries its place and yaw, two frame rows (the clip and the one it
blends out of), the blend and its light power, and the vertex shader skins from the texture. No skeleton, mixer or
draw per unit; a unit outside the view is not written into the batch (neither animated nor drawn); a far mesh with
35 % of the triangles (meshoptimizer, same vertices) is drawn beyond 15 m, which the game camera always is. Clips
(`unitAnim.ts`, tested in `test/unitAnim.test.ts`): `idle` below 0.3 m/s drawn speed, `move` at speed / the table's
authored speed (the lane Drones' 3.5 m/s against the clips' 1.6 m/s: 2.2 times), `attack` standing at its `hit` on
the attack event and anticipated one attack period later while the unit stands, `death` once where it fell with the
lights going off between 30 % and 80 %. Team lights in the team colour, neutrals cool white `#dcefff`; Strays are the
melee Drone in neutral white. Sizes: lane Drones 1.1 to 1.2 times authored, neutrals as authored (discs 1.25,
vendor 0.9). Ranged and siege Drones' shots leave from the table's muzzle point. Health bars, rings and the click
areas are unchanged.

### Objectives (M5): pickups, buffs, Sensors, the Relay, the Wrecker (`objectives.ts`, `objectiveLayer.ts`)

Since M5 the core gives the objectives their rules (`packages/sim/README.md`, "M5", rules 63 to 83) and the view
carries them. The client reads the core's fields, and nothing else:

| What the player sees | From the view | Drawn |
|---|---|---|
| A pickup, its buff, when it is gone, what it gives | entity `pickup`: `subtype`, `expiresIn`, `buffs[0].ticksLeft` | the kit's token (silhouette per buff, cool white); a ring on the ground that empties clockwise from 12 o'clock over the 30 s a pickup lies; a label "BITE 2:00 28s" (buff, time it would give, seconds left). A buff a holder dropped gives less than its full length (rule 68): dashed ring, dashed label, tag DROPPED, and its time runs down with the clock |
| Buffs on Operatives | `buffs` of every seen Operative, `self.buffs` | a cool-white badge per buff in the row over the health bar (own, allied, seen enemies), its ring the share of the buff's length left, blinking in the last 12 %; the name tag moves up over the row. In the HUD a chip per own buff left of the bottom panel: glyph, name, m:ss, a bar; blinking in the last 10 s |
| BITE works | the holder's buff, its basic shots (`sourceId`) | the basic shots of every seen holder and the own predicted shot carry an ember-orange glow and a short flame; on the victim the slow and the burn show as before (status glyphs) |
| OVERCLOCK works | `self.buffs` | on the action bar the Bandwidth and Energy fills run with a cool-white shimmer, a tag "OVERCLOCK regen x2 · recharge +30% 87s" (the numbers read from the buff's definition in the balance) |
| Sensors of ESCORT | entities `sensor` (`team`, `sourceId`, `detects`, `vision`) | the swarm's disc (`scrub_disc`) at shoulder height with its LED in the team's colour and a health bar; a right click on one attacks it (pick radius at least 0.55 m) |
| The fog with Sensors | own sources with `detects` | the fog field passes the target cell's cover patch as the source's (the core's rule), so own Sensors open cover patches |
| The Relay's holder, lock, a capture | `objectives[relay]`: `owner`, `lockedUntilTick`, `up`, `capturingTeam`, `captureProgress` | the mast (`relay` model) in the holder's colour, also where the team does not see it (map and holder are public); the capture circle (`captureRadius`) cool white or in the holder's colour, dashed while locked; a ring filling in the capturing team's colour only while the view reports a capture; a label "RELAY opens 0:42", "RELAY open / yours / enemy", "RELAY locked 0:17", "CAPTURING 36%" |
| The Relay's sight | `objectives[relay].owner` = own team | the fog of the holder is open over the map's shapes with the Relay's `visionTags` (trench and pits), except inside cover patches, as in the core |
| The Relay's income | the holder (public), `incomePerSecond` of the balance | "RELAY +0.5 CR/s" in the own colour above the bottom panel while the own team holds it, "Enemy Relay +0.5 CR/s" while the enemy does |
| The Wrecker | `objectives[wrecker]`: `up`, `respawnTick`, `owner` (last taker), `lane`; its entity (`neutral`/`wrecker`) while seen | the machine (`wrecker_mech`, 1.3 times its model) with a cool-white bar; its leash (`leashRange` around the pit) dashed, red while the team sees it fight; a line on the ground to what it attacks (red when that is the own Operative). The empty pit: a ring filling towards its return and "WRECKER 1:29" (and who took it last). The machine is not drawn while unseen (where it stands is not public) |
| The mech | a Drone of subtype `wrecker` | the same model at 1.0 in its team's colour, a ring of its team under it and a wider bar |
| Announcements | events `objective` (`captured`, `spawned`, `taken` with team and lane) | a banner (team colour or cool white), a ping on the minimap at the Relay, the pit or the middle of the mech's lane, and a sound |
| The minimap | the world state above | the Relay (a mast on a disc in the holder's colour, dashed ring while locked, an arc of the capturing team when seen, a countdown before it opens), the pit (a diamond, filled while the Wrecker stands, red while the team sees it fight, a countdown while it is gone), seen pickups (small diamonds, hollow when dropped), the mech (a large square of its team in a white frame), the pings |
| Camps | the neutrals the team sees, and seen fresh pickups | as before (a thin ring on the pad); a fresh pickup at a camp's post now marks the camp cleared, back its type's `respawnSeconds` after the drop |

What the team may not know is not drawn: an enemy's buffs only while the Operative is seen, enemy Sensors like units,
a capture only while the view says so (the holder always sees its mast), the Wrecker's fight only while seen, and
only the public events are announced (`test/objectives.test.ts` compares what the client derives from two worlds
that differ only in what team A cannot see). Sounds: the announcements play the map ping `ui_ping` (the list has no
Relay, Wrecker-up or mech sound of its own); the Wrecker standing up also `wrecker_step` at the pit; the mech swings,
hits and falls like the machine (`wrecker_swing`, `wrecker_impact`, `wrecker_collapse`), and the nearest walking
Wrecker or mech steps (`wrecker_step` every 0.6 s); a Sensor shot down is `swarm_death`, a hit on it metal.

### What the client would still need from the core

1. **Camps**: a public `camps` list in the view, `{ id, alive, respawnTick }` per camp (or per camp the team has seen),
   so the pad's ring no longer has to infer (a camp cleared out of sight stays "up" in the team's memory).
2. **Who dropped a buff**: a dropped pickup does not say whose it was (`originTeam` is in the core's authoritative
   events only); "your buff lies there" against "the enemy's" would need it in the pickup's view (it is public to
   whoever sees the death).
3. **The Relay's income in the view**: `Player.relayCredits` is in the summaries only; the HUD shows the rate, not
   what the Relay paid so far.
4. **Structures**: the tick a Gate went down (the client takes it from `backOnlineTick` and `downSeconds`), and the
   Integrity a Gate will return with (today `returnIntegrityFraction` from the balance).

### Light (`worldLight.ts`)

Three named values in one place: `ambient` (multiplies the toon light's two shadow tints, all toon materials
including the figures), `floor` (floor tiles, pads, marks, curbs) and `roof` (roof tiles). There is one setting,
`WORLD_LIGHT` (1.18, 1.3, 1.75; decision 82).

### Loading (`assets.ts`, `glb.ts`, `worldLibrary.ts`, `scripts/gzAssets.ts`)

The world's GLBs use ordinary hashed URLs, with the same negotiated HTTP br/gzip sidecars as the figures and code
(`scripts/gzAssets.ts` preserves the existing `?gz` imports). The browser unpacks the HTTP representation. The
previous explicit-gzip measurement counted 53 files (42 kit parts, 3 structures, 8 unit models), 15.7 MB unpacked
and 7.9 MB on the wire; those historical numbers below predate the unified delivery path. A map asks
only for what it uses (Backstreet: no camps, no Relay, no Wrecker, no trench). Loading starts when the player enters
a room (the parts every map shares) and at the match start (the rest); every file is fetched once per page and kept
for the next match. The match never waits: the graybox shows until the kit's parts are all there or failed, then
the kit map replaces it in one frame; a structure or unit stays its placeholder until its model arrives.

**A file that cannot be had** is said once in the console (`World kit part "wall_4m" unavailable (...)`) and never
asked for again. A missing kit part takes its nearest relative (`wall_4m` -> `wall_2m` stretched, a missing floor ->
the lane floor, a camp tell -> another tell, a facade -> another facade); without a block edge and a lane floor the
graybox map stays. A missing structure or unit model leaves the graybox placeholder. Tested in
`test/worldUnits.test.ts`; `SMOKE_MISSING=1` asks for `wall_4m`, `camp_dock`, `gate` and `drone_ranged` under wrong
names (with the figure, the sound and the music of M6).

### Measurements of the world (2026-11-17, headless Chromium, 1600 x 900, District 4v4)

The machine ran league jobs throughout (load average 35 to 78 on 32 cores); the SwiftShader numbers move by several
frames per second with that, the GPU's frame times move by a millisecond or two.

**Frame rate, the benchmark of the world phase**: the camera on a lane fight at a Node (the Drones of both waves, the
structure, walls, cover, roofs and their clutter in view) with the ten figures of M6 cycling through their clips next
to it, 6 s. "Before" is the build before the world (graybox map, placeholder Drones and structures, the figures of M6),
run with the same smoke script (`SMOKE_DIST`, `SMOKE_BUILD=0`); "graybox" is the same session as "after" with
`debugWorld(false)`. JS per frame is the whole frame function, the render call is part of it; GPU time per frame from
`EXT_disjoint_timer_query_webgl2` (on SwiftShader the extension reports the CPU rasteriser's time).

| | fps | JS per frame | render call | GPU per frame | draws | triangles |
|---|---:|---:|---:|---:|---:|---:|
| GPU (RTX 5090), after, first full run (load ~35; kit not yet in tiles) | 59.9 | 6.1 ms | 3.0 ms | 0.18 ms | 186 | 822,409 |
| GPU, graybox, same session | 60.1 | 4.5 ms | 2.1 ms | 0.07 ms | 80 | 215,377 |
| GPU, after, final build (load ~50, kit in 32 m tiles, structures culled) | 55.5 | 7.8 ms | 4.3 ms | 0.11 ms | 142 | 323,875 |
| GPU, graybox, same session | 57.0 | 6.9 ms | 3.6 ms | 0.07 ms | 79 | 215,039 |
| GPU, before (the build before the world, right after) | 58.8 | 6.4 ms | 2.9 ms | | | |
| SwiftShader, after, final build (no multisampling, 3/4 resolution, decision 57; load ~70) | 12.8 | 10.2 ms | 4.4 ms | 65 ms | 94 | 163,145 |
| SwiftShader, graybox, same session | 15.6 | 9.3 ms | 5.2 ms | 53 ms | 58 | 114,637 |
| SwiftShader, before (the build before the world: multisampling, full resolution; load ~50) | 8.8 | 10.3 ms | 3.4 ms | | | |
| SwiftShader, after, with multisampling and full resolution (load ~50) | 5.0 | 12.1 ms | 4.7 ms | 177 ms | 94 | 168,326 |
| SwiftShader, graybox, same session | 8.2 | 11.5 ms | 5.2 ms | 107 ms | 47 | 101,276 |
| SwiftShader, after, kit not yet in tiles and every structure drawn | 3.5 | 16.4 ms | 6.8 ms | 252 ms | 113 | 450,572 |

Where the time goes: on the GPU the world costs about 0.1 ms of GPU time and 1 to 1.5 ms of JS per frame (the render
call submits 60 more draws); the frame takes 6 to 8 ms of the 16.7 ms a 60 Hz frame allows. Below 60 fps on a GPU it
is the page's main thread under the machine's load, the graybox in the same session loses as much; at load ~35 the
full world held 59.9 fps. On SwiftShader the bottleneck is the CPU rasteriser (its own process, 107 to 177 ms per
frame against 11 to 12 ms of page work): the world adds two thirds more triangles in view and the kit's pixels (floor
and roof tiles cut by two fields, walls), so SwiftShader ran at about 60 % of the graybox's rate. Putting the kit's
instances into 32 m tiles and skipping structures outside the view cut its triangles from 450k to 168k and raised it
from 3.5 to 5.0 fps; a software renderer also gets the structures' reduced meshes (40 %), no ink outlines and the
see-through test only inside the box around the holes. The largest step was drawing without multisampling and at
three quarters of the resolution on a software renderer (decision 57): the world then runs at 82 % of the graybox's
rate in the same session, and faster than the build before it did. The full smoke run on SwiftShader (walking to
the lane, the fights, the casts): 7.6 fps with the world before decision 57 (its timed checks failed: the recast
stage expired before the key reached it, the custom Program missed), 18.9 fps with the world switched off,
30.1 fps with the world after decision 57 (passed).

**Loading** (first match, fresh browser profile, GPU run): the world adds 53 files and 7.89 MB on the wire (15.71 MB
unpacked, the size of the GLBs in `art/`) to the 28.5 MB of M6. They are asked for when the room is entered; on the local
server they were fetched 0.3 to 1.3 s after the page loaded and parsed by 3.4 s (baking the unit clips and smoothing
normals included), before the match started; the world phase found the kit map built at its first look, 5.1 s after
the start click. Planning the map takes 120 to 230 ms and building its draws 140 to 250 ms at the match start (one
frame), the bone texture of a unit model a few milliseconds. Backstreet asks for 29 kit parts, the three structures and the three
lane Drones (no camps, Relay, Wrecker or trench), which is also what entering a room fetches before the map is known.

### What the kit and the models would need

- **Kit**: a re-entry marker that can lie on walkable floor (a floor decal, or a frame that reads as open from every
  side) so it can stand where Operatives appear; a shop terminal and camp tells made as pieces of a block edge (a
  niche set into the wall) instead of free-standing props; curved block edges for the plazas and pockets (radius 2.5
  to 20 m; today arcs are many stretched straight modules, 120 to 250 per base); a corner post for acute block tips
  (under 45 degrees the post is narrower than the meeting walls); roof tiles a step lighter or a roof edge band;
  an alley floor without directional courses (alleys run at any
  angle).
- **Structures**: a Node that shows a direction at rest; the Gate's dial
  readable from the south at every yaw; muzzle flash parts; damage that dims the big lights; a destroyed structure
  that keeps a trace of its owner's colour.
- **Units**: a Strays model of its own (today the melee Drone in white); melee and siege Drones told apart from above
  (asset); the Relay and the Wrecker reworked like the structures were (states: held by whom, captured, walking).
- **Objectives (M5)**: a Relay mast whose holder reads from above (large lights or panels in the owner's colour, a
  neutral state, something that moves while it is captured); a mech whose side reads from the body (team-coloured
  plates, not only lights); a Sensor of its own (smaller than the swarm's disc, a shell in the team's colour); pickup
  tokens without their own ground ring, or a ring part that can show a countdown, so that one ring says both.
- **Sounds (M5)**: a Relay capture (one for the own team, one for the enemy's), the Wrecker standing up (a horn
  heard everywhere), the mech setting off, a buff running out on the own Operative.

## Scripts in the client

A player loads a Lua script package into the client and it plays on the player's seat. Runtime, API and the
example scripts are `packages/script-host` and `content/scripts`, which also run in the league.
For script authors: `docs/scripting/tutorial.md`, section 8.

### How it is wired

```
server ── view of window W ──> net.ts ──> game.ts onView
                                            │  1. scripts.onView(view): the decoded view, as it came,
                                            │     posted to the script's Web Worker (src/scripts/worker.ts)
                                            │  2. the page's own work on the view (timeline, prediction, fog, events)
                                            │  3. scripts.afterView(view): the hand's order given again, the panel
            Web Worker: script host (Lua 5.4 as WebAssembly), on_event / on_window
                                            │  answer: commands that passed level, switches, pause, hand priority
                                            v
          game.ts foreignCommand(cmd) ── the hand's path: prediction, action gate's books, net.command ──> server
                                            ^
          ack {n, w} ──> scripts.onAck: was the command stamped with window W?
```

- **One worker, one script.** The worker is a module of the build (`assets/worker-*.js`); the Lua runtime's
  `glue.wasm` is an asset of the build too, fetched from the match server by the worker. Nothing is loaded from
  another address: the smoke run records every request of the page and of its workers and fails on one that
  leaves the server.
- **Loaded on demand.** The script host, the examples and the editor's trial content are one chunk
  (`assets/hostApi-*.js`) that the page fetches when the script section is opened, or at page load if a package
  was chosen in an earlier visit. A player who never touches scripts loads 54 KB more than before (below).
- **The view the script gets** is the object `ViewDecoder.apply` returns for the server's message, posted to
  the worker before the page does anything with it. It is never the predicted state. `test/scripts.test.ts`
  plays 30 s against the real match server and compares every view the worker received with the core's own
  view of that seat at that boundary: equal, field for field.
- **Its commands take the hand's path** (`Game.foreignCommand`): the same connection and command numbers, the
  same prediction. A script's move walks the own figure in the frame it goes out, its attack shoots the predicted
  shot, its cast starts the wind-up, the figure's clip and the slot's flash, exactly as a key press would
  (`sendCast` is shared). Left out is what belongs to a hand: ground markers, toasts for refusals (the script
  gets the `rejected` event itself), the snap of a click to the nearest reachable point (a script's move is sent
  as written, as in the league), and the action gate's wait. A cast the client knows cannot work (no charge,
  stunned, already casting) is sent without a prediction.
- **A halted script changes nothing for the hand.** A script that errors, runs out of its 2,000,000 instructions
  or does not answer for 2 s is halted (the worker is terminated); the panel says why, with file and line where
  the error names them. Keys and mouse never pass through the script side.

### Time: view to command, and the window a command is meant for

The script decides on the view of one window boundary; its commands belong into the window that is open then
(`ack.w === view.window`). Three things make that hold:

1. The view goes to the worker first, before the page's own work on it.
2. The commands are sent in the task in which the answer comes back: no frame, no timer, and no wait in the
   action gate (a script answers once per window, so its actions fall into different windows by themselves, and
   the script host keeps it quiet for three windows after a hand's cast, so it cannot replace a hand's cast that
   still waits).
3. Every script command's acknowledgement is compared with the window of its view. The panel shows "in their
   window n/m"; the runtime counts `onTime`, `missed`, and answers that came after the next view.

An answer that comes back after the next view arrived is one window late. It is still sent (a script counts on
its commands going out: it remembers the cast it sent) and counted; two or more windows late it is dropped. At
most four script commands go out per window (the server takes six from a seat, hand and script together).

### Levels

A room has an automation level: `RoomInfo.automation`, one of `human`, `base`, `noMovement`, `full`. A queue room
has the level of its mode (`automation` in `content/modes.json`, the server's configuration). A free room starts
with the level of its mode and its host sets any of the four (the select at the top of the room). The match start
fixes it (`MatchStart.automation`).

The client loads and starts only a package whose manifest stays within the room's level
(`levels.ts levelRefusal`, checked before any worker exists); the script host is then started with that level as
its limit and drops every command outside the package's own level. A package that asks for more is refused with
a sentence that names both levels, in the script section of the room and in the match panel, and the match is
played by hand.

**What that is worth**, said in the room next to the level and in the script section: the official client keeps
to the level. The server cannot tell a hand from a script, so against a modified client only "Fully scripted"
can be enforced; the other levels are an agreement between the players in the room.

### Before the match: the script section

In the lobby and in every room (`lobbyPanel.ts`): the packages that ship with the game (the fifteen of
`content/scripts`, bundled with their shared modules as the league's loader puts them together) with description,
level, what they take over and hash; **Load files** and **Load a folder** (manifest and Lua files from disk; a
single Lua file gets a manifest); **New script** and **Edit** open an editor without any dependency: a text
area with a line-number gutter, tabs for the main file and the modules, the manifest's fields, **Check** (loads
the package in a script host of its own and runs `on_start`; an error comes back with file and line, the line
is marked and the cursor put on it), **Save** and **Save and use**. Own packages and the choice are kept in
`localStorage["cyberlane.scripts.v1"]`. The chosen package is shown with manifest, level and the full hash (the
script host's SHA-256: manifest, files, parameters, API version, helper library).

**The lock.** When the match starts (`ScriptCenter.beginMatch`, called with the server's start message), the
chosen package is copied and hashed and the library is closed: `select`, `save`, `remove` and `duplicate` refuse
with "A match is running: the script package is locked until it ends" until the player is back in the lobby.
The section shows what was locked, with the hash; the match panel shows it too. The runtime compares the hash
the host reports for what it loaded with the locked one and does not start on a difference.

**What the room shows.** The client tells the server the chosen package's name, level and hash (`{t: "script"}`),
the server shows it on the player's seat to everybody, and fixes it in the roster at the match start. It is a
statement of the client and is labelled so on every seat: "as stated by the client, unverified". The server
checks its form and refuses a claim above the room's level; it cannot check that the client runs it.

### In the match: the panel, the hand and the script

The loaded script appears as a chip above the minimap with its name and state. Clicking it opens the panel
(`game/hud/scriptChip.ts`) with **Pause (X)**, the domain switches, the last window's instruction budget,
command timing and the last five log lines. A halt sends its reason to the message line above the Programs
and keeps the details available in the panel. The space above the minimap is clear in matches played by hand.

The rules of hand against script are the script host's (`packages/script-host/src/control.ts`): a command of the
hand holds the script back for one second in its domain (movement and attack together, since both replace the
one standing order); a hand's cast is protected until it is over. Every command the hand gives passes
`Game.noteOrigin`, which tells the host.

**The hand's standing order** (`handOrder.ts`) exists for assists. An Operative has one
standing order, so an assist's attack replaces the player's walk, and the Operative would stand at the Drone
until the next click: hand and script would fight over the figure. The client remembers the hand's last order
(move, attack-move or attack) and gives it again when the script's shot has left: when the view shows the
script's attack in force, ready and in reach (the core then fires within the open window), on the attack event,
when the target is gone, or after 0.7 s. So the player clicks once, the orbwalk assist takes its last hits on
the way, and the Operative arrives where it was sent. At the level "No movement" the client also ends a script's
attack with a stop when the hand has no order, so that the core's chase of a target that walks away never moves
the Operative. A script that moves by itself (level "Fully scripted") takes the standing order over; nothing is
given again. `test/scripts.test.ts` plays three minutes of a lane with the real core, the real orbwalk assist
and a hand that orders a walk every three seconds: with the order given again the walks are finished and the
Operative stands short of its goal for half as many ticks as without.

### What the script costs (2026-11-17, headless Chromium, 1600 x 900, GPU, 1v1 on Backstreet, local server)

All from `SMOKE_ONLY=scripts SMOKE_GPU=1` (the full run with every pass, the repository's test suite running
next to it; and passes a, d and m again with the final build, the "second run"). The machine ran other jobs throughout (load average 16 to 39 on 32 cores), which moves the
page's times by a few milliseconds from run to run; an earlier run of pass m at load 16 to 26 is given in the
text where it differs.

**Frame rate and page work with and without the script** (pass m: `bot-needle` fighting in the lane, camera on
the own Operative; in turns ten seconds with the script running and ten paused, three rounds, then two rounds
with the worker ended and no view handed over any more; the headless frame cap is 60):

| | running | paused (X) | no script |
|---|---:|---:|---:|
| frames per second, full run | 59.4 | 59.4 | 59.5 |
| page work per frame (the whole frame function), full run | 5.04 ms | 4.73 ms | 4.84 ms |
| frames per second, second run | 59.0 | 59.7 | 57.6 |
| page work per frame, second run | 4.27 ms | 4.10 ms | 4.59 ms |

The single rounds differ by up to 0.9 ms among themselves (4.03 to 5.40 ms in the full run), more than the
three columns do: on this machine the script costs the page nothing that shows against that noise. The earlier
run measured 2.64 ms running and 2.67 ms paused at 60 frames per second. That is what the design is for: the
script runs in its worker; the page posts one view and handles one answer per window.

**Time per window and the windows the commands met:**

| | `bot-needle`, whole match (22:45, 13,637 windows) | `bot-needle`, pass m (97 s) | orbwalk assist, pass a |
|---|---:|---:|---:|
| arrival of a view to its commands handed to the connection, median (max) | 2.3 ms (43.8) | 3.7 ms (36.5); second run 2.5 (26.4); earlier run 1.0 (9.9) | 1.8 ms (8.2); second run 20.3 (23.5) |
| in the worker per window (packing the view, the script), median (max) | 0.7 ms (14.1) | under 0.1 ms (8.7) | 0.4 ms (2.1) |
| VM instructions per window: typical, most, of 2,000,000 | 9,000, 158,000 (7.9 %) | 24,000, 151,000 | 2,000, 5,000 |
| memory of the Lua state | 2.5 MB | 1.1 MB | 0.9 MB |
| commands sent | 2,670 | 149 | 9 |
| stamped with the window of their view | 2,669 (99.96 %) | 149 (second run 138 of 139) | 9 |
| answers that came after the next view | 4 (1 command sent one window on, 4 commands dropped) | 0 | 0 |

A window is 100 ms. With a median of 1 to 4 ms from view to command (20 ms for the assist in the run at load 39,
where the page's main thread was the one waiting) the answer has a wide margin, and the count says so: one
command of 2,670 landed a window late in the whole match. The late answers sit in the first second of a match,
when the page builds the world in one long frame (pass e, a script that sends a move every window from the start:
86 of 89 in their window, the first answers 357 ms late). The worker's own time is under a millisecond.

**Prediction with a script steering** (pass m, full run): 127 corrections of the own Operative in 97 s, the
largest 0.55 m, each faded out with the 60 ms half-life (the hand's eight spam clicks give 0.1 to 0.2 m). In the
second run the bot used its Uplink during the measurement, which the counter records as a jump of 85 m; the
prediction does not predict teleports (known weakness above), for a script as for a hand.

**Download:**

| | files | raw | gzip -9 |
|---|---|---:|---:|
| added to the first load of every player (the page's own script modules and styles) | `index-*.js` 1,347 to 1,393 KB, `index-*.css` 31.5 to 39.2 KB | 53.5 KB | 16.0 KB |
| loaded when the script section is opened or a package is chosen | `hostApi-*.js` (script host for check and hash, the fifteen example packages, trial content) | 413.9 KB | 120.0 KB |
| loaded when a script starts (per worker; the browser caches it) | `worker-*.js` (script host) | 477.3 KB | 141.5 KB |
| | `glue-*.wasm` (Lua 5.4) | 271.6 KB | 111.1 KB |
| sum on demand | | 1,162.8 KB | 372.6 KB |

The match server sends files as they are, so the raw column is what travels today. (The "before" of the first
row is the same build with the two script modules of `main.ts` replaced by empty stand-ins.)

### What other packages would need

- **Rules core: an attack that does not walk** ("hold position"). The level "No movement" rests on the host's
  range check and on the client's stop after the shot; with a hold order in the core both would go.
- **Server: `ping` and `say`.** A script's pings and team messages end in its own log; the server has no message
  that carries them to team mates' clients (`packages/script-host/README.md`, "What the rules core lacks", 1).
- **Server: the level in the command check.** Levels below "Fully scripted" are kept by the official client
  only. A server-side rule would need the core to know which commands came from a script, which it cannot.
- **Match server: compression of static files.** The script host's three files are 1.16 MB as sent and 0.37 MB
  gzipped.
- **Script host: a slimmer page side.** The page needs only the package check, the hash and the worker's handle,
  but imports the whole host for them (the hash covers the helper library); `hostApi-*.js` could lose about
  200 KB with a separate entry in `packages/script-host` for those three.

## The look pass

A pass over how the whole looks in the running client. Decisions 81 to 93 say what was changed and why.
`scripts/look.ts` stages the reference stills (the overview, lobby, room with the figure picker, base, lane fight,
team fight, camp, Relay capture, shop and editor, HUD and scoreboard; world stills at 1600 x 900, interface stills
at 1280 x 720), a fight video, the camera comparison and a benchmark.

**Camera** (the same fight in five poses at 1600 x 900):

| pose | ground across the screen at the focus | height of the tallest figure (HUSH, 2.2 m) |
|---|---:|---:|
| A: 56 degrees, field of view 40, 25 m (before) | 32 m | about 95 px |
| B: 56 degrees, 40, 20 m (the old camera zoomed in fully) | 26 m | about 120 px |
| C: 52 degrees, 35, 23.5 m | 26 m | about 120 px |
| D: 50 degrees, 30, 26 m | 25 m | about 125 px |
| E: 48 degrees, 38, 20 m | 24 m | about 150 px |

Taken: C's angle and lens at 24 m (27 m across). B gives the same size but keeps the view on the tops of the heads;
E shows the figures best but leaves 12 m to either side, less than a Node's reach plus a reaction, and tall
structures hide more behind them. At 52 degrees a figure shows its front and its arms, the narrower lens flattens the
perspective towards the drawings' look, and the zoom range (19 to 33 m) still reaches the 37 m the old camera showed
at its widest.

**Frame rate** (the benchmark of `look.ts`: the lane fight at the Node with both waves and the ten figures cycling
their clips beside it, 6 s, GPU (ANGLE/Vulkan), 1600 x 900; the machine ran other jobs throughout, so each row is a
pair taken back to back):

| load average | before: fps, JS per frame | after: fps, JS per frame | GPU per frame, both |
|---|---|---|---|
| 21 to 29 | 60, 4.1 ms | 60.1, 5.3 ms | 0.10 to 0.11 ms |
| 34 to 66 | 56.4 and 58.9, 8.2 and 7.1 ms | 60 and 58.7, 5.9 and 6.6 ms | 0.10 to 0.11 ms |
| 36 to 40 | 42.9 and 48.1, 10.1 and 8.9 ms | 42.8, 52.2 and 54.7, 10.6, 8.8 and 8.7 ms | 0.11 ms |

The look pass costs no frame rate: where the rate falls under 60 it is the page's main thread under the machine's
load, and the build before falls as far in the same minutes. Effects, bars and rings are three draws; the fog reads
the field nine times per pixel instead of once, which the GPU time does not show.

**What is still not at the level of the design images**, judged strictly:

- The jungle camp still looks like a graybox with models set into it: three white discs on a grey pad between
  bare walls. The kit has no ground drawing for pockets beyond the pad, the camp's tell stands on the roof behind it,
  and the discs carry little light (assets and kit, see "What the kit and the models would need").
- Roofs are large empty slate areas. The design scene has signs and clutter on them near the lane; the client places
  them only beyond the map's rim so that nothing hides walkable floor (decision in "The map from the kit").
- No glow. The design images have none either, but lit elements there are larger in the frame. A bloom pass was left
  out on purpose (decision 89); LEDs are flat colour.
- Basic shots are a ball with a tracer; Operatives have no weapon-specific shot (one projectile look for all ten).
- Structure effects last under a second and the Gate's own shutdown clip carries most of the change; a destroyed
  Node has no lasting wreck effect beyond the model's clip.
- Faces: at 52 degrees the game camera still looks down on the figures; expressions and most team lights on faces
  stay a few pixels. The portraits show what the models' faces are (HALO's is half covered by hair, HUSH looks down).
- Interface: the lobby home is ordered but sparse (a wordmark, a panel, a strip of busts; no key image). The account
  panel's signed-in state was restyled without being rendered (it needs a passkey). The credit gain text lies over
  the left end of the Integrity bar for a moment.
- There are no cast shadows, only contact shadows under units and structures.

## The innate Uplink (balance round 2, 2026-11-19)

Since balance round 2 every Operative may hold the Uplink from the start: the switch `innateUplink.enabled` in
`content/balance.json`, its definition `innateUplink.definition` (id `uplink`). It is in nobody's build, costs
nothing, cannot be sold and starts without a charge; its state is in the own view's `self.programs`, after the
purchased Programs (`packages/sim/README.md`, "Balance round 2"). The client
reads all of it from the balance of the match (`MatchStart.balance`), so nothing in it is tied to the id `uplink`.

- **The key B** (`game.ts uplink`, the choice in `uplink.ts`): with the switch on it casts the innate Uplink, also
  when the build bought another Program that takes its owner home (that one keeps its slot and key). The cast is
  the one every Program takes: `aimCast` with the charge as the view and the unanswered casts count it, the
  prediction of the channel (`castPredict.ts`: five seconds that hold the Operative, ended by an own order, taken
  back when the core reports `castEnded`), the figure's `uplink` clip, the slot's flash and spent charge, and the
  refusals in the same words ("No charge", "Already casting", "Stunned", "Offline", the core's reasons). With the
  switch off the key does what it did: the build's Program with `mob.teleport`, or the toast "No Uplink in your
  build: the shop sells one".
- **The bar** (`actionbar.ts`): a slot of its own at the right end of the row (`ActionBar.UPLINK_SLOT`, after the
  24 of the build): icon, key B, charge, recharge sweep, locks, flash, the Program's card on hover with the note
  that every Operative has it; a click casts it. Its definition comes from the balance, its state from the view.
  The console grows by the slot (`.hud.with-uplink`); with the switch off the slot is hidden and the console keeps
  its width.
- **Other players' channels** (`uplink.ts channelLook`, `Game.infoOf`, `programFx.ts`): every lookup of a Program
  by a seat and an id goes through `ProgramBook.held`, the seat's public build first, then the innate Uplink. So the
  enemy's or a team mate's channel of the innate Uplink plays the Uplink clip, its cast sounds with the Uplink's
  look, and its wind-up and holograms find the definition, as they did for a bought Uplink.
- **Shop and editor** (`shop.ts`): the catalogue drops the Uplink and every Program under its
  id (the bot builds' Uplink steps, as `packages/botclient/src/brain.ts` drops them from the bots' orders); its page
  says that the Uplink comes with every Operative. A Program that asks for the reserved id (no button does; it
  needs a definition with that id) gets the next free one, `uplink-2`, and the shop says so; the Uplink itself is
  refused with "Every Operative has the Uplink from the start, on its own slot: it is not part of a build and not
  for sale." Should a draft hold another Program under the id anyway, the local check shows the core's own
  refusal in the transaction column and at the Program in the editor ("this id is reserved for the Uplink every
  Operative has; a Program of your own needs another id"). The transaction, its price and breakdown and the
  scoreboard show builds as the core keeps them, and the core keeps the innate Uplink out of every build and price.
- **Scripts** (checked in `test/scripts.test.ts`, "runtime and the innate Uplink"): the client hands a script the
  match's balance (`session.ts`), so `retreat.innate_uplink()`, `retreat.uplink(view)`, `retreat.go_home` and
  `resources.ready` find the Uplink, and `cl.cast("uplink")` goes out as written. A script's cast of it is
  predicted: `Game.foreignCast` finds the innate Uplink like the hand's key does. The shipped bot packages go home
  with it (`common/home.lua`) and leave the Uplink step out of their orders (`common/pilot.lua`).

The rules core, the protocol and the server needed nothing for it; the start message carries the balance in effect.

## Smoke test

`npm run smoke` builds the client, starts a match server on 127.0.0.1 that serves the build, launches headless
Chromium (SwiftShader; `SMOKE_GPU=1` for the GPU) and drives it over the DevTools protocol through `ws`
(`SMOKE_BROWSER=firefox`: headless Firefox over WebDriver BiDi, same run): lobby,
create a room (Program bots), pick an Operative in the figure picker with a real click (`SMOKE_FIGURE`, default HUSH;
checks the own seat shows it), start, wait until every seat's figure is loaded; in the base: open the shop, add the Needle and the Uplink from the catalogue,
wait for the server's quote and buy both with one click (checks both are in the build; with the innate Uplink:
checks that the catalogue has no Uplink card, buys the Needle alone and checks that the build lists the Needle and
not the Uplink, which stays among the own Programs), open the editor with New
Program, rename it and shorten its range, undo and redo with the buttons and with Z and Y (checks every step), turn
its delivery into a targeted one with 6 m range and add a recast stage that hastes the caster through the add menu,
buy it once the Credits suffice (checks it is in the build); then a real
right click (checks that the server moved the Operative by more than 3 m), eight spam clicks (checks the prediction
gap), Tab, P, Y, a right click on the minimap to the lane middle, A + left click onto an enemy Drone (checks that an
attack started), a few attack-move clicks in the fight; holds Q over an enemy Drone (screenshot of the preview),
releases (screenshot of the confirmation and of the predicted shot in flight) and checks that the server reports
damage by the Needle, the same for the Program built in the editor; waits for its recast stage on the bar (screenshot),
casts it and checks the haste; releases it over an enemy Drone or Operative 8 to 16 m away (stepping back first if all are nearer) and presses S (checks the queued cast
ends without a cast), then again without S (checks it walked into range and hit); right clicks on enemy Drones in
range (predicted shot); casts the Needle and the custom Program up to ten more times for the release-to-effect
measurements; with the innate Uplink, presses B (staged by `stageUplink`: the Uplink's charge if it has none, the
own Operative set down 30 m or more from its base where no enemy is near) and checks the predicted Uplink channel, the spent charge on its slot, the server's
channel, the figure's Uplink clip and the Operative in its base 20 m or more away, three tries at most
(`uplinkKey` in the report); then the M6 part (`SMOKE_ONLY=assets` runs only this after the start): reads what the first match
loaded from the resource timing list, waits for figures of both teams close together and takes a still in the game
camera and a 15 s video following that fight (Chromium's screencast, written with ffmpeg), takes a close-up of every
figure (a pair, team A and team B, in the own base at 7.5 m), measures ten figures cycling through their clips next to
the fight against the same row as placeholder bodies, records the clips of five figures at 12 m, and checks that sound
started and effects played; finally walks into the enemy base until the Operative goes offline and checks the death
recap. It fails on any console error. `SMOKE_MISSING=1` asks for the picked figure, `kinetic_hit` and the match music
under wrong names: the match must start with a placeholder body, without those sounds, and with one console line each. `SMOKE_MODE=4v4-human` runs the same in the human mode (the first purchase waits for the
Credits there, prices are higher with the longer reaction time). `SMOKE_TAG=name` prefixes screenshots and names the
report `smoke-report-name.json`; `SMOKE_DIST=dir` builds into another directory and `SMOKE_BUILD=0` serves an earlier
build again (how the before/after measurements ran one smoke script against two builds).
`SMOKE_END=1 SMOKE_MODE=1v1 SMOKE_MAP=backstreet SMOKE_SPEED=30` plays a fast match to the end screen and back to the
lobby; `SMOKE_MODELS=1` repeats the main run with the unit models. Everything it starts, it stops (Chromium runs in
its own process group, which is stopped as a whole, also when the script is interrupted); nothing opens a window.
Screenshots, videos and `smoke-report*.json` go to the run's output folder (`shots/` in this package, or
`SMOKE_SHOTS`).

**The world phase** (`SMOKE_ONLY=world`, `scripts/smokeWorld.ts`): plays on a copy of the content with smaller
structure numbers (decision 56) against the Augment bots (they have a jungler), waits for the kit map, then takes the
overview, the base with the shop in both light settings, the own Core protected with figures in front of and behind
it (with and without the see-through), a Gate intact, a lane fight at a Node (still, before/after, the benchmark with
ten figures, a 15 s video), a camp with a jungler, a Gate that falls (down, then halfway through its recharge) and
the open Core of its team, and a 16 s walk through the alleys; every still also in the graybox, joined side by side
with ffmpeg (`*-before-after.png`). `SMOKE_WORLD_PARTS=overview,base,core,gate,lane,camp,gatefall,alleys` picks parts
(the lane part holds the benchmark), `SMOKE_WORLD_QUICK=1` the stills of the first minute, `SMOKE_FAST=0` the real
balance, `SMOKE_BOTS=programs` the Program bots. Against a build without the world (`SMOKE_BUILD=0`) it takes the
same camera spots and the benchmark only. `SMOKE_WORLD=0` runs with the graybox.

**The script passes** (`SMOKE_ONLY=scripts`, `scripts/smoke-scripts.ts`, also `npm run smoke:scripts -w
@cyberlane/client`): a 1v1 on Backstreet against the Program bot, real time, the published balance, every
click and key a real input event. `SMOKE_SCRIPT_PARTS=a,c,d,e,v,m,b` picks passes (default: all, in this order).

- **a** Room "No movement" with the orbwalk assist chosen in the lobby: checks the claim on the seat (labelled
  unverified) and the level's note in the room, starts, checks the package is locked; then the hand walks to and
  fro behind the own wave with a right click every three seconds while the script shoots; checks last hits, the
  metres walked and that the hand's priority showed; X: checks that no script command goes out for six seconds
  while the hand still walks, and that the panel says paused; X again.
- **b** Room "Fully scripted" with a bot script (`SMOKE_SCRIPT_BOT`, default `bot-needle`): the click on Start
  is the last input; the script plays the whole match. Checks a destroyed Core, that no pointer or key event
  reached the page, and that at least 97 % of the script's commands were stamped with the window of their view.
- **c** A package written in the editor that loops for ever from its 40th window on: checks the halt, its
  reason and line in the panel and what the script printed before; then right clicks: the Operative walks.
- **d** `bot-needle` chosen, room "No movement": checks the refusal's sentence in the room, that the seat shows
  no claim, and that the match does not load the package and says so; then a room "Fully scripted" shows the claim.
- **e** Ten lines typed into the editor with a missing bracket: Check reports the line; corrected: Check passes;
  Save and use; a reload still has the package and the choice; in a match the Operative walks to the middle of
  the lane and the script's line shows in the panel.
- **v** The video: the bot script fights in the lane for eight seconds, X, then the hand walks home and out again.
- **m** The measurements above: frame rate and page work per frame with the script running and paused, three
  rounds of ten seconds each in the same scene; the script's own numbers; what the page fetched.

The run records every request of the page and of its workers and fails on one that does not go to the match
server; it fails on any console error.

**The objectives phase** (`SMOKE_ONLY=objectives`, `scripts/smokeObjectives.ts`; run with `SMOKE_TAG=objectives` so
that the lobby and match-start stills of the main run are not overwritten): plays District 4v4 against the Augment
bots on a copy of the content with a fast test balance (the Relay opens at 1:10 with a capture of 6 s and a lock of
25 s; the Wrecker stands at 2:20 with 1100 Integrity and 15 damage and returns after 90 s; the mech walks at 4.5 m/s;
the rest is the real balance). The own Operative moves by right clicks on the minimap and attacks by right clicks
on the unit, as a player does. Staged through the server's test hook (`hooks.boundary`, the core's own functions at
a window boundary): the pickups (a camp's fresh BITE and a dropped OVERCLOCK in the base once the allied bots have
left it, ESCORT at the Operative's feet, BITE again before the Wrecker fight, ESCORT for the minimap), and the
Wrecker's killing blow by the own Operative if it still stands after 40 s of fighting. In order, each with a
deadline: pickups on the ground; a figure with two buffs; the ESCORT holder with its Sensors in a cover patch; the
Relay neutral, being captured (with a 15 s video of the capture), held and locked, held; the Wrecker in a fight with
the own Operative (still and 14 s video); the Wrecker taken and the empty pit; the mech at an enemy Node; the minimap
with every mark. A situation that does not come is reported as "Situation nicht eingetreten" with what was there
instead; failures are what the client got wrong while it was there (a pickup without its label, a held Relay without
the HUD line or with the wrong fog, a take without its announcement, the mech drawn as something else, a console
error). Report: `smoke-report-objectives.json` (with `SMOKE_TAG=objectives`).

## Decisions taken here

1. Camera (numbers replaced by decision 81): 56 degrees, field of view 40, distance 20 to 29 m (default 25, about 32 m of ground across a 16:9 screen),
   camera free by default, edge panning 36 m/s.
2. Attack-move takes enemy units and neutrals before structures; on the ground click the enemy in range nearest to
   the cursor, while walking the enemy nearest to the Operative. It keeps going until the point is reached. Since the
   M2/M3 merge this rule runs in the core (`attackMove`), so the acquisition no longer lags a window.
3. A right click on an own Drone moves (deny only with A + left click). A right click on a shielded structure walks
   to it.
4. The tower range circle is drawn at attack range plus the Operative's radius (the core measures range to the
   target's edge): red while that tower targets you, faint when you are within 4 m of its reach.
5. Last-hit mark on enemy Drone bars at one own basic attack after Plating (setting, on by default).
6. Own damage numbers (setting, on).
7. Health bars in team colour for everyone (spec: ring, bar and LED carry the team colour), the own bar slightly
   larger.
8. Clicks into walls walk to the nearest reachable point, as in LoL.
9. HUD Credits follow the render time (so the counter rises with the visible last hit); own Integrity and the shop use
   the newest view.

Added in the M2/M3 merge:

10. Quick cast is the only cast mode: hold to preview, release to cast. Left click while holding casts at once, right
    click cancels without moving. Keys of an empty slot or a passive say so in a toast.
11. A targeted Program with no fitting unit under the cursor is not cast (toast "No target under the cursor"). An out
    of range target is walked to and cast on in range (decision 25; this replaces "not cast, Out of range").
12. Ally-targeted Programs land on the ally under the cursor, else on the caster if the Program allows it.
13. Point casts send the cursor; ground circles are pulled in to their cast range in the preview exactly as the core
    pulls them in. Unaimed casts (cones, dashes, novas) also send the cursor as their direction.
14. Programs take the first free slot when bought and keep it while they stay in the build; a sold Program frees its
    slot. Passives take no slot. The order is client state (not saved between matches).
15. The icon is chosen with the Program priced alone on the regulation Operative, so one definition shows one icon
    whatever the rest of the build.
16. Rooms are created with Program bots unless the player picked the Augment-only bots before.
17. The shop asks the server for a quote 220 ms after the last change and buys with a commit bound to it; the local
    P(E) is shown at once, the server's figure as "Server quote" when it arrives.
18. Damage numbers: own damage, shield hits on own targets and on the own Operative, heals on the own team. Damage
    taken is not shown as numbers (the health bar and the recap show it).
19. The death recap covers the last 15 s before going offline.
20. The predicted basic attack waits two command windows and 9 ticks for the server's confirmation before it is taken
    back.

Added in the round after the merge (prediction of casts, queued casts, recast bar, editor, Firefox):

21. Own casts are predicted from the release in the present, ahead of the server by the window wait, and not at the
    estimated window boundary: the movement and the basic attack do the same, and waiting for the boundary would
    add 0 to 100 ms (0 to 267 ms in the human mode) for nothing the player can use.
22. Predicted: the own wind-up, travelling and homing shots, zones, telegraphs, traps, and a 260 ms flash for instant
    areas (the server draws nothing for those). Not predicted: hits, damage, statuses, displacement (dashes, leaps,
    blinks show as a correction of the own Operative, as before), anything below a hit, and the branches of
    conditions (they depend on state the client cannot know for sure).
23. A predicted shot that stops at the first unit waits at the first drawn unit it affects, without an impact, and
    flies on only when a view shows the server's shot past that unit. The alternative, flying through, would show a
    miss for every hit; stopping for good would hide every miss.
24. Predicted casts are taken back after two windows and 9 ticks without the cast event, like the basic attack
    (decision 20), and in the refused style (grey, 220 ms fade) so that the take-back reads as a refusal.
25. Queued casts: a targeted Program on a unit out of range walks there and casts at 0.25 m inside the range, against
    the unit's position taken ahead by the render delay plus one window; a stop goes out with the cast. It ends on
    any order of the player's own (move, stop, attack, attack-move, another cast, Esc, a right click), on the unit
    leaving sight ("target out of sight") or dying ("target gone"), on going offline, and on reasons walking does not
    cure (no charge, not enough Bandwidth or Energy); a wind-up or a stun only makes it wait. A refusal for range is
    queued again twice at most. Scripts get nothing of this: the core is unchanged.
26. Action gate: an attack or cast given while an own cast waits for its window boundary is held until the boundary
    has passed (a held cast replaces an earlier held cast, a held attack an earlier held attack; a move, stop or
    attack-move drops a held attack). An attack the core dropped for a cast in the same window is sent again if it
    is still the order in force. A cast acknowledgement that does not come within 30 ticks no longer holds anything.
27. The recast stage on the bar is "next cast / casts in all" plus seconds left; a stage that would close within half
    a window counts as closed (the cast would reach the core too late and start over with a charge).
28. Editor undo and redo: snapshots of the whole definition, 100 steps, edits of one field within 0.8 s merged; keys
    Z and Y by the letter (`KeyboardEvent.key`), not the position, because a letter shortcut follows the label; never
    with Ctrl, Alt or Meta; not in text fields (name, stack name), where they type.
29. Settings without effect are folded, not hidden or disabled: they stay editable (a value set now takes effect
    with a later change), and the reason says when they would count. The rules follow the block resolvers and
    leave out cases that depend on the rest of the build (proc of other Programs, chains).
30. Starting values by place: 60 damage per cast for a single target and 45 for an area, split over the runs of a
    zone, a channel's ticks or a repeating timer; `who` of an Integrity condition and `on` of stacks start on the
    owner where there is no unit.
31. A further cast during an own wind-up or channel is refused by the client ("Already casting") until it would
    reach the core after the server's wind-up (the acknowledged tick plus the wind-up; the core applies commands
    before the wind-up ends in the same tick and refuses them as busy). It is not buffered and cast later.


Added in M6 (figures, sound, loading):

32. Figures stand at their authored size (1.56 m OMA to 2.2 m HUSH); ring, bar, name tag and the click area stay
    those of the placeholder, which all figures fit under.
33. Free seats take the figures in the order of the cast (`FIGURES`), leaving out what the seated humans chose while
    enough are left; humans may choose the same figure; the choice follows the player from seat to seat and is
    remembered by the browser and sent again on entering a room. A player without a choice gets the rotation's figure.
34. The attack clip starts 30 ms before its `fire` marker when the shot leaves (the coil before it is not played:
    nothing announces a basic attack earlier than the shot); the melee strike plays when the target's edge is within
    1.2 m.
35. The cast clip follows the Program's first shape (line, cone: `cast_line`; circle, unit: `cast_point`; nova, self:
    `cast_self`; movement: `dash`); its `cast` marker lands when the wind-up ends, a longer wind-up slows the lead-in
    down to 35 %. Channels play `channel`, Programs with `mob.teleport` `uplink`.
36. The run clip runs at most 2.6 times as fast as authored: OMA and VOLTY plant their feet at 1.6 m/s, so at 5 m/s
    their feet slide by about 0.9 m/s rather than cycle three times as fast.
37. A hit is an additive flinch of the upper body at 70 %, at most every 0.3 s; dashes are recognised by on-screen
    speed (11 to 45 m/s; faster is a jump); a fallen figure lies 1.2 s after its fall; victory only for the winners.
38. Far meshes with 30 % of the triangles beyond a camera distance of 15 m (always at the game camera); the base atlas
    at 1024 px on the GPU, the LED mask one byte per texel; no ink outline on a software renderer.
39. Sounds without a file of their own: the Operatives' basic attack uses `kinetic_cast` at 60 % (their attack is
    Kinetic), their death the slim Drone's power-down at 70 %. Ticks of damage over time make no hit sound.
40. Lines: LUX's HALO line is her kill line for every kill; the occasions of the fourth lines are in the table above.
    Other figures are heard only near the camera; one line at a time, the own figure's first.
41. Placement: full volume within 12 m of the camera's focus, silent beyond 34 m; 24 effects at once.
42. Defaults: master 80 %, effects 80 %, music 45 %, voices 90 %; music ducks to 55 % under a line.
43. (Replaced by decision 90.) The picker's portraits are the redrawn faces of the texture atlases, cut at build time (168 px).

Added with the world (kit map, structures, Drones and neutrals as models):

44. Walls follow the contour of the walkable field with the kit's block edge modules, stretched to each straight run,
    not on a 2 m raster: the maps are slanted capsules and discs, a raster would put walls up to a
    metre off the edge the core uses. Floors and roofs are cut per pixel by the same field.
45. Everything that looks solid and is not a map wall stands on blocked ground: camp tells, the shop terminal, the
    re-entry cradle and the Wrecker's barriers on the roof just behind the walkable rim (the kit's "at the rim of the
    pad" would put them on walkable ground, where units walk through them). The Relay's plinth is sunk to a 16 cm step;
    the Wrecker's rubble is scaled into its body radius.
46. Block height stays the kit's 1.0 m (the graybox had 0.8 m). Its top hides 0.67 m of floor north of a wall; units
    standing there get the see-through of decision 47.
47. See-through: up to 16 units and shots behind a structure or just north of a wall make a screen-door hole in
    whatever stands in front of them (own Operative first, then Operatives, Drones and neutrals, shots). Chosen over
    fading the whole structure (it would lose its state display) and over a fixed camera margin (the Core would still
    cover 5.6 m behind it).
48. A structure at rest looks down its lane towards the enemy, turns to its target at 5 rad/s and keeps its aim
    without one. Its shot is the core's one projectile per attack, drawn as a bolt from the current muzzle (two-barrel
    structures alternate barrels from shot to shot); a second barrel's shot 0.12 s later is not
    drawn, because the core fires one projectile.
49. The aim line follows the range ring's rule (decision 4): drawn when an enemy structure targets the own Operative
    or the Operative comes within 4 m of its reach, red and dashed like the ring is red.
50. A Gate that is down shows recharge x the Integrity it returns with on its dial (the table's rule), so the dial
    fills to half (the balance's 50 %), pulsing.
51. The damaged threshold is read from the table's state text (50 %); a structure seen first in a state shows that
    state's end pose.
52. Lane Drones are drawn at 1.1 to 1.2 times their authored size, neutrals at theirs (discs 1.25, vendor 0.9); Strays
    are the melee Drone; neutral lights are cool white `#dcefff`.
53. Camp state is a thin cool-white ring on the pad (bright while the camp stands, dim while cleared or not there
    yet, filling towards its return), inferred from what the team sees until the core sends it; pickups are the kit's
    tokens. (A carried buff was a small token over its carrier until M5; decision 72 replaced it.)
54. (Replaced by decision 82.) Light: two settings named in `worldLight.ts`; the default was `proof` (1, 1, 1), `?light=bright` the
    other.
55. The world's GLBs use negotiated HTTP compression (unified with other assets on 2026-11-17), fetched from the
    room on; the match never waits (graybox until the kit's
    parts are there or failed). The setting "World models" replaces the old "Unit models" (the stretch goal of M2
    and its loader are gone; `art/models/{defense_node,gate,core}` are no longer loaded).
56. The smoke run's world phase plays on a copy of the content with smaller structure numbers (outer 500, middle 600,
    Gate 700, Core 20000 Integrity, the Gate back after 40 s) and with the Augment bots of M1 (they have a jungler);
    the rules are the core's.
57. A software renderer (SwiftShader, llvmpipe) draws without multisampling and at three quarters of the page's
    resolution, besides leaving out the ink outlines (decision 38) and using the structures' reduced meshes: with the
    world on, the full smoke run on SwiftShader had dropped to 7.6 fps and its timed checks failed; with these it ran
    at 30.1 fps and passed.

Added with the scripts in the client:

58. A free room starts with the automation level of its mode: "Fully scripted" in every scripted mode, so scripts
    are allowed in free rooms unless the host says otherwise, and "Human" in `4v4-human`, whose long window exists
    for hands. The host may set any of the four levels in any mode; a change of mode brings the new mode's level
    unless the host names one. Why allowed by default: scripting is the game's point, a free room is not rated,
    and "Fully scripted" is the one level that means the same against every client.
59. A package above the room's level is refused as a whole. It is not run "cut down" to the room's level: a bot
    without its movement is not an assist, and the manifest is the author's statement of what the package needs.
60. The package's claim (name, level, hash) is told to the server like the figure: it follows the player into
    rooms and queue matches, the room shows it only while it fits the level, the match start fixes it. Rooms and
    the roster label it as the client's statement.
61. The lock holds from the server's start message until the player is back in the lobby (also over the end
    screen). A page reload during a match starts the stored choice again from `on_start`.
62. A script's commands are sent as the script wrote them: no snap of a move to the nearest reachable point, no
    walking into range for a targeted cast (decision 25 already says so), no hold in the action gate.
63. Late answers: one window late is sent and counted, two or more are dropped. Dropping the first kind too would
    make every command land in its window by construction, but a script that sent a cast counts on it; a command
    one window on is what scripts are written to cope with ("two windows", tutorial section 7).
64. At most four script commands per window (the server's limit for a seat is six, hand included); the script
    host's own cap is sixteen.
65. The hand's standing order is given again after a script's shot (`handOrder.ts`), and at "No movement" a
    script's attack is ended with a stop when the hand has no order. Both are commands the client sends without
    a new input; neither counts as a manual command (no fresh second of priority). The alternative, leaving the
    core's one standing order as it is, makes every assist that attacks take the walk away from the player.
66. The hand's priority shown in the panel counts only domains the package's level permits ("attack" for an
    orbwalk assist, not "movement").
67. Refusals of a script's commands are not toasts; the script reads them as `rejected` events. A purchase by
    the script shows the shop's usual "Build installed" toast.
68. A script's pings and team messages are not sent anywhere (no server message exists); `say` goes to the
    script's own log in the panel.
69. The script host is loaded on demand: when the script section is opened, or at page load if a package is
    chosen. The editor's Check starts the package with the content this build was made with (a 1v1 on
    Backstreet); the match itself uses the server's content.
70. The script's random seed is drawn by the client for every match (the match seed is the server's).
71. Protocol version 3: `RoomInfo.automation`, `MatchStart.automation`, the `script` message and claim, the
    `automation` field of `create` and `config`, the error `scriptLevel`.

Added with the objectives of M5 (the core's rules 63 to 83; section "Objectives (M5)" above):

72. A carried buff is a badge in the row over the health bar, no longer a 3D token over the carrier (decision 53):
    the token at 2.55 m sat in the bar, and two or three tokens covered each other. One cool-white badge per buff
    (neutral, never a team colour: the bar under it says whose figure it is), its ring the share of the buff's full
    length left, blinking in the last 12 %; seconds only for the own buffs, in the HUD. The name tag moves up by the
    row's height while a row is there.
73. A pickup's countdown is a ring on the ground around its token, emptying clockwise from 12 o'clock over the 30 s
    a camp's pickup lies (a dropped one starts lower: it is gone when its buff would have ended); the label gives the
    buff, the time it would give and the seconds left. A pickup that gives less than the buff's full length is a
    dropped one (the core's rule 68 is the only way to that): dashed ring and label, tag DROPPED. Whose buff it was
    is not shown, the view does not say.
74. BITE shows on the attack as an ember-orange glow with a short flame on every basic shot of a seen holder and on
    the own predicted shot; orange is neither team's colour nor the neutral white, and it is the colour of the burn.
    OVERCLOCK shows on the action bar as a cool-white shimmer through the Bandwidth and Energy fills and a tag with
    its numbers and seconds; both are read from the buff's definition in the balance (`st.boost` amounts).
75. Sensors are the swarm's disc (`scrub_disc`) at 0.85 of its size, at shoulder height, LED in the team's colour,
    with a health bar; a right click on one attacks it, picked within at least 0.55 m (they are small).
76. The Relay's mast stands in its holder's colour also where the team does not see it, because the map and its
    holder are public; the mast is the only unit drawn outside the view. The capture circle is dashed while the lock
    runs; the progress ring appears only while the view reports a capture (`capturingTeam`).
77. The Wrecker's leash is drawn as the ring of `leashRange` around the pit while it stands (red while the team sees
    it fight), with a line on the ground to its target (red when that is the own Operative). The neutral machine is
    drawn at 1.3 times its model (its body radius in the core is 2 m), the mech at 1.0 in its team's colour with a
    ring of its team under it. Where the machine stands while unseen is not public: it is not drawn then.
78. Announcements of the public objective events: a banner in the colour of the team it concerns (cool white for the
    Wrecker standing up), a ping on the minimap at the Relay, at the pit, or at the middle of the lane the mech joins,
    and the map ping `ui_ping` (the sound list has no Relay, Wrecker-up or mech sound; `wrecker_step` at the pit when
    the Wrecker stands up). Texts: "Your team holds the Relay" / "The enemy took the Relay", "The Wrecker stands in
    its pit", "Your team took the Wrecker: its mech joins the bottom lane" / "The enemy took the Wrecker: its mech
    comes down the bottom lane".
79. The Relay's income in the HUD: "RELAY +0.5 CR/s" in the own colour while the own team holds it, "Enemy Relay
    +0.5 CR/s" while the enemy does, nothing while nobody does; above the bottom panel's left edge, so that the row of
    numbers keeps its width. The rate is the balance's; what the Relay paid so far is not in the view.
80. The objectives smoke phase stages only pickups (the core's own `dropPickup` through the server's test hook at a
    window boundary) and, if the Wrecker still stands after its deadline, the killing blow (the core's `applyDamage`
    by the own Operative); moving and attacking are real input; the bots are the Augment bots. A situation that does
    not come within its deadline is reported as "Situation nicht eingetreten", not as a failure.

Added with the look pass (camera, light, fog, effects, marks in the world, interface, portraits; "The look pass" above):

81. Camera: 52 degrees, field of view 35, distance 19 to 33 m, default 24 m (27 m of ground across a 16:9 screen at
    the focus; before: 56 degrees, 40, 20 to 29 m, default 25, 32 m). It replaces decision 1's numbers. A figure is
    about a quarter taller on screen and is seen more from the front than from above, so its gestures read; fully
    zoomed out the view is 37 m wide, what the old camera showed at its widest. Chosen from five poses of the same
    fight. Hit areas, pick radii and rules are untouched. `worldPlan.ts` places the rim's parts
    for 52 degrees (a part hides 0.78 of its height behind it, before 0.67).
82. Light: one setting, `WORLD_LIGHT` in `worldLight.ts` (ambient 1.18, floor 1.3, roof 1.75 against the earlier
    1, 1, 1). It replaces decision 54's two; `?light=bright` is gone, the smoke hook `debugLight` stays and
    sets the one setting. Reason: three steps that stay apart at a glance, floor in the middle, roofs clearly under
    it but above black (their tile lines and the parapet's edge still draw), figures above both.
83. The fog is a boundary, not a shadow: unseen ground keeps its drawing but loses its colour and half its contrast
    under one flat cool veil with a fine diagonal hatch, and the border between seen and unseen carries a thin
    cool-white line (about a pixel and a half at every zoom). The field, its rule and its test against the core are
    unchanged; only `applyFog` in `worldShaders.ts` changed (the graybox map uses the same function).
84. Effects (`vfx.ts`): flat vector shapes in one instanced draw, none longer than 0.9 s. A hit's shape is its damage
    type, as the holograms' patterns are (Kinetic chevrons and dashes in warm white, Tech a hexagon in cyan, Override
    broken counter-turning arcs in violet); a Program's hit is the large one with a ring on the ground. Muzzle flash
    at the barrel or at chest height a step towards the target, none for a melee blow; a tapered tracer behind every
    basic shot. A Drone or neutral that goes down: a ring and dashes in its colour; an Operative: a scan column that
    collapses, two rings, dashes; a re-entry: the column rising. Node or Core destroyed: three staggered rings; Gate
    down: a ring closing and a column sinking; Gate back: the reverse. A buff picked up: three cool-white rings
    rising; a purchase: a gold ring and four gold diamonds; Credits of a last hit: one gold diamond. Effects are
    started only for events the view contains (a structure's change only where the team sees the structure).
85. Health bars (`bars.ts`) are one instanced draw sized in metres: ink frame, a dark track in the team's shade, the
    fill in the team colour with a lighter upper band, the part just lost in white for 0.22 s before it drains,
    separators every 100 Integrity on Operatives, the own bar in a cool-white frame. Operative bars are 0.2 m high
    (own 0.24), structure bars 0.3 m.
86. Marks in the world scale with the view (`--ws` on the overlay = default distance / distance, times the view's
    height / 900, between 0.7 and 1.5): name plates (a plate with the team's colour as a bar on its left edge, the own
    name white), floating numbers (ink outline; own basic damage 15 px, a Program's 20 px in its damage type's
    colour, Credits 19 px gold), status glyphs, buff badges and the objectives' labels. Glyph rows and name plates
    are placed in metres above the bar (0.22 m, the name 0.44 m higher when a row is under it) instead of pixels.
87. The ring under an Operative is a thin line in the team colour around a faint wash of it, the own Operative's with
    a second white hairline (before: a thick flat ring that covered the feet).
88. Ink outlines of figures and models are 1.9 px wide (before 1.5): the figures are larger on screen.
89. One finishing layer over the picture: a vignette (the corners 30 % darker), an HTML layer the compositor blends.
    No blur, no bloom, no colour grading pass: nothing that could soften what the game tells.
90. The picker's portraits are renderings of the figures (`scripts/renderPortraits.ts`, `src/game/portraitRender.ts`):
    a bust in the idle pose with the match's toon shading and outline, the light element in cool white (a portrait
    belongs to no team), 256 px with a transparent ground, kept in `packages/client/portraits/`. It replaces
    decision 43; the cut from the atlas stays as the fallback for a figure without a rendering.
91. The interface system (`src/ui/tokens.css`, `src/ui/components.css`): blue-hour surfaces, cool-white ink in three
    steps, one neutral accent (the holograms' cool white-blue `#a8dcff`), gold only for Credits and prices, the two
    team colours only on what belongs to a team; type in six sizes (10, 12, 14, 17, 22, 40 px) and two weights,
    labels as 10 px tracked capitals; a 4 px spacing step; no rounded corners, one cut corner on panels and primary
    buttons; glow only on Create room, Start match, Buy when a purchase is possible and the Shop button when
    something is affordable. System fonts only (the stack names Inter and Noto Sans, nothing is shipped or fetched).
92. The lobby's line under the title is the spec's own sentence ("A browser MOBA without champions") and the server
    status; the placeholder "graybox build · milestone 2" is gone.
93. The look pass's stills (`scripts/look.ts`) are staged through the server's test hook: Operatives and waves are put
    in place (`createDrone`), every seat gets 2,500 Credits at the start so the bots cast, the Relay opens at 0:40;
    the own Operative's Integrity is topped up during the stills and the video. Listed per run in `report.json`.

Added with the innate Uplink (balance round 2; section "The innate Uplink" above):

94. B casts the innate Uplink whenever the match has the switch on, also when the build bought another Program
    that takes its owner home: the key stands for the Uplink every Operative has, and the bought Program keeps its
    own slot and key. Without the switch B keeps its rule from before (the build's first Program with
    `mob.teleport`).
95. The Uplink's slot is a slot like the build's (44 px, same states), at the right end of the row, 12 px clear of
    the second group, with the key B and the caption UPLINK, the same on both layers. The console grows by it to
    652 px; on screens up to 1340 px wide all slots are 42 px and the console 626 px, so that it keeps clear of
    the script panel at 1280 px. Chosen over a slot above the console (it would stand in the scene) and over a
    button by the Shop button (no room for charge and sweep there).
96. B checks "Offline" on the client like a Program key, and a press of B ends a preview being aimed (another
    Program key replaces it the same way). Before, B sent the cast while offline and the server refused it with
    the same word.
97. A click on the Uplink's slot casts it, as a click on a slot of the build does. Its card carries one more line:
    "Every Operative has it from the start: not part of the build, not for sale, no price."
98. With the switch on the catalogue offers no Uplink and nothing under its id, the bot builds' Uplink steps
    included (the bots leave the same step out of their orders). A Program asking for the reserved id gets the next
    free one with a note that names both; adding the Uplink itself is refused with a reason; the core's message
    stands where a draft holds another Program under the id anyway.
99. Everything about the innate Uplink comes from the balance of the match: the switch, the id, the definition
    (`innateUplinkDef`, `ProgramBook.uplink`); its charge from the view. A balance that changes the Uplink's
    numbers or id changes the client with it.
100. Every lookup of another seat's Program by id (figure clips, holograms, sounds) falls back to the innate Uplink
     after the seat's public build (`ProgramBook.held`); the recap is left alone (the Uplink deals no damage).
101. The smoke run's B check is staged (`stageUplink`): the Uplink's charge if it has none, and a place 30 m or more
     from the base with no enemy Operative or Drone within 16 m, no neutral within 10 m and no enemy structure
     within its reach plus 6 m, the nearest such place. What used to be luck there is that nothing hits the
     Operative during the five seconds; key, prediction, bar, channel, clip and teleport are real. Three tries.

## Known weaknesses

- The figures are usable, not finished: body parts pass
  through each other in single clips, VOLTY's short arms and AFK's rig attack read badly, and the three reworked
  clips (`attack_ranged`, `cast_point`, `cast_line`) read weakly from the game camera, which looks down on the top of
  the head; the team light on the face (OMA's glasses, OPAL's opal, HUSH's lens bar) is a few pixels at 25 m.
- At the game camera a figure was 60 to 120 pixels tall (at 1600 x 900; 80 to 150 since the look pass's camera,
  decision 81): who is who still reads from the ring, the bar and the name first; what a figure does reads from the
  shot, the hologram, the effect and the flinch, and now also from the body, which the lower camera shows from the
  front.
- Basic attacks show the clip from 30 ms before its `fire` marker: the coil before it is never seen (nothing
  announces an attack earlier than the shot). Attacks of other units come at render time with the shot, so they are
  in step with it, not ahead of it.
- OMA and VOLTY plant their feet at 1.6 m/s; at the Operatives' 5 m/s the run clip is capped at 2.6 times its speed and
  their feet slide by about 0.9 m/s.
- Dashes of other units are recognised by their speed on screen (11 to 45 m/s), so a slow dash plays as a run and a
  very fast one as a jump; a blink shows no clip.
- A fallen figure disappears 1.2 s after its fall; the respawn clip of another Operative starts with the respawn
  event at render time, the own one when the view brings it back.
- Sound: the Operatives have no death sound of their own (the slim Drone's power-down stands in) and no basic attack
  sound of their own (the Kinetic launch at 60 %); `ui_ping` stands in for the objective announcements (there is no
  map ping by players yet, and no Relay, Wrecker-up or mech sound); the open `drone_ranged_move_loop` (a limping placeholder) and the usable
  `drone_siege_move_loop`, `drone_melee_death`, `wrecker_collapse` and `buff_bite_pickup` are played as they are.
  VOLTY says only his death line; LUX has no death line and uses her HALO line for every kill. SUDO's "Please hold"
  (channelling) is in her bible but not recorded.
- Sounds are placed by the distance to the camera's focus and panned left and right; there is no reverb, no
  occlusion by walls, and the fog does not hide a sound of a unit the view contains.
- Figures cost a software renderer a lot: on SwiftShader ten figures in view run at about a third of the frame rate of
  the same scene with placeholder bodies, and walking to the lane loses up to a fifth (measurements above), although
  the far meshes and the missing outline already halve the work. A GPU stays at 60 frames per second.
- Preparing a figure (smoothed normals, head blend, LED mask, far mesh) takes 50 to 120 ms on the main thread per
  figure, at the start of the match.
- Figures still require their full decoded geometry and animation data. HTTP compression reduces their transfer
  size; the negotiated first-match and warm-cache browser measurements have not been taken (above).
- No body animation for the placeholder bodies (`?figures=0`): they slide, and attacks show as a muzzle flash and a
  projectile with a short squash on the target.
- The prediction shows the cast, not its result: the hit (damage number, flash on the unit, a stun) still comes at
  render time, 150 to 250 ms after the predicted shot arrived in the 4v4 modes and about half a second after it in
  the human mode. A shot that stops at the first unit waits at the unit as drawn, which is 1.5 windows old: a unit
  that walks is met a little early or late, and a miss shows as a gap (the shot disappears at the unit and reappears
  beyond it once a view shows the server's shot there, about a window and the lead later).
- A refused or dropped cast is visible for as long as the refusal takes to arrive: 110 to 200 ms in the 4v4 modes,
  300 to 500 ms in the human mode (the core refuses when it applies the command), up to the 0.5 or 0.83 s limit
  when nothing comes.
- Dashes, leaps and blinks of the own Operative are not predicted: they show as a correction (smoothed below 4 m, a
  jump above) when the server's position arrives.
- The action gate delays an attack or cast given within one window after an own cast by up to that window (100 ms,
  267 ms in the human mode) on the wire; its prediction starts at once, but a quick double cast reaches the core a
  window later than it used to (it used to be dropped).
- No input buffering: a second cast pressed during the own wind-up, or within the lead after it, is refused with a
  toast instead of going out when it can (decision 31). Fast combos of Programs with a wind-up need a second press.
- The predicted basic attack leads the server by the command delay; its damage number appears 150 to 250 ms after
  the predicted shot arrived. Repeated attacks are predicted at the cooldown cadence and confirmed one by one.
- Enemy wind-ups on units are shown as a target mark, aimed ones at the aim.
- The editor's list of settings without effect is a hand-written set of rules that follows the block resolvers; a
  new block or a changed resolver needs the list checked. Long Programs still make a long form.
- The death recap was seen only in the fast end-of-match smoke run; the main smoke run does not die.
- The prediction ignores the soft push between bodies; in a crowd the server pushes and the client corrects (small,
  smoothed).
- Two move clicks inside one command window: the core applies only the later one, while the prediction already
  walked a few frames towards the first. That shows as a small, smoothed correction (largest 0.19 m in the spam test).
- Hit areas for clicks are cylinders around the placeholder shapes, generous by 0.35 m; overlapping units prefer
  Operatives slightly.
- The world: roofs are large dark areas that can be read as rooftops, void space or separate lower paths. The one
  light setting holds them at a dark slate under the floor (decision 82); the parapet's light top edge carries the
  reading.
- The current fog draws a soft blue veil from the visibility field. The transition follows the metre grid around
  walls. The discrete visibility field continues to decide which enemies and effects the client can show.
- The Node does not read as a weapon at rest (asset): a symmetrical ring with no barrel, not visibly aiming.
  The aim line shows only under the range ring's rule (decision 49).
- A Gate that is down fills its dial only to the Integrity it returns with (50 %) and pulses, so in a still halfway
  through the recharge two or three dim segments are lit; the turret hides part of the dial from the south (asset).
- The see-through works but the screen door is noisy: figures behind the Core blend into the tower's busy plating.
- Drones are small at the game camera (a melee Drone about 35 pixels); the wave reads by its light colour; melee and
  siege Drones look alike (asset). Strays are the melee Drone in white and look like a lane Drone.
- Camp tells, the shop terminal and the re-entry cradle stand on the roof at the rim (decision 45): the cradle is
  about 10 m from the spawn points it stands for, the terminal a few metres behind the shop mark.
- One bolt per structure attack; a second barrel shot is not drawn, and the models have no muzzle flash
  (the client's flat flash at the structure stands in).
- Blocks are 1.0 m: a unit within a metre north of a wall loses its feet and ring behind it; the see-through covers
  it, the screen door then shows in the parapet.
- Alley floor tiles are turned in steps of 90 degrees only: on slanted alleys the paving courses run across the
  alley; floor tiles keep their 4 m joints on the map's grid, not along the lane.
- Camp state is inferred from what the team sees (until the core sends it): a camp cleared out of sight stays "up"
  in the team's memory until someone looks.
- The graybox's team-coloured wash of the base plazas is gone; whose base it is reads from the Core, the structures
  and the units.
- Objectives (M5), what reads badly in the game camera:
  - Buff badges are 20 pixels: that a figure holds buffs, and how many, reads at once; which buff it is needs a close
    look (the glyphs are 13 pixels). On the own figure the HUD chips name them; on others only the badge says it.
  - BITE's ember on a basic shot is a 15-pixel ball with an orange halo that flies for a fifth of a second at close
    range; that BITE works reads more from the slow and burn glyphs over the victim's bar and its blue tick numbers.
  - The mech is the neutral machine's model with its few lights in the team's colour: whose it is reads from the
    ring under it and its bar, not from the body. The Relay's mast also has few lights: its holder reads from the
    circle, the label and the minimap more than from the mast.
  - Sensors are the swarm's disc, white with small lights; their side reads from their bars.
  - A pickup's countdown ring lies just outside the token's own glowing ring (kit): two rings on top of each other.
  - Labels (pickups, the Relay, the empty pit) are HTML. Since the look pass they scale with the view (decision 86);
    they are still drawn over everything. Over the fog stand only the Relay's and the pit's labels, whose state is
    public; a pickup's label exists only while the team sees the pickup.
  - The Wrecker's leash (10.5 m) is the pit's own rim (radius 10.5 m), so its ring traces the wall.
  - A banner replaces the one before it (last wins): a Node falling and a take at the same moment show only one.
  - The announcements all sound `ui_ping`; a Relay, a Wrecker-up and a mech sound are missing from the sound list.
  - A camp cleared by the enemy out of sight stays "up" in the team's memory (no camps list in the view).
- The objectives phase of the smoke run plays a test balance (Relay at 1:10, Wrecker at 2:20 with 1100 Integrity
  and 15 damage, mech at 4.5 m/s) and stages its pickups; it shows what the client draws, not how the objectives
  play at the real numbers.
- The Relay and the Wrecker are early unit models; the Relay's attack clip and the Wrecker's attack and death
  clips are weak.
- On a software renderer the world costs about a fifth of the frame rate, and the 3D view is drawn without
  multisampling at three quarters of the resolution there (decision 57), so it is softer than on a GPU.
- The fog field is the client's own computation from the view; it may differ from the server's vision at the edges
  by a cell. It never shows a unit the view does not contain.
- Tested headless in Chromium (GPU and SwiftShader) and Firefox; Safari has not run it.
- Scripts: the levels below "Fully scripted" hold only in the official client; a modified client can
  run anything anywhere, and the claim on a seat is unverified text.
- With an assist that attacks, the Operative stands for one to two command windows per shot while the hand's
  walk is interrupted and given again (the command pipeline's price, the same a script that walks by itself
  pays); the prediction starts the walk again at once, the server a window later, which shows as a small
  smoothed correction. If the script's attack does not fire (the target stepped out of reach), the walk goes on
  after 0.7 s at the latest.
- The hand's standing order is the client's memory, not the core's: it ends on arrival within 0.6 m, when its
  target leaves the view, on a stop, or when a script moves by itself. A walk the core ended for another reason
  (a stun, a dash) is given again after the next shot of the script.
- A click of the hand silences an assist's attacks for a second, so a player who clicks more than once a second
  (or holds the right button) gets no help from the orbwalk assist while doing so. That is the rule of the spec
  (1.0 s), kept as it is.
- Commands of the script in the first second of a match can miss their window: the page builds the world then
  (140 to 250 ms in one frame) and the answers wait behind it.
- A script's cast is predicted only if the client sees nothing against it; the shapes a hand's aim flashes on
  the ground are not drawn for a script's cast (wind-up, shot and zone are).
- The editor is a text area: no syntax colouring, no completion, no undo beyond the browser's own. Check runs
  `on_start` on a 1v1 on Backstreet; an error that only shows in `on_window` shows in the match (panel, with
  file and line), not in the editor.
- Packages live in one `localStorage` entry of the browser profile; there is no export button (the files a
  package was loaded from are the copy to keep) and no sync between browsers.
- The page side loads the whole script host for the hash and the checks (414 KB), next to the worker's own copy.
- The smoke run's passes were run on the GPU only; SwiftShader has not run them.
- The innate Uplink: the end of its channel says the id, as for every Program ("uplink: interrupted"); the shop's
  DOM (catalogue page, its line about the Uplink, the note on a renamed id) is checked by the smoke run and by hand,
  its rules in Node; the B check of the smoke run ran on SwiftShader, not on the GPU.
- Two checks of the main smoke run's queued cast ("did not walk into range and hit" after three casts; "queued
  cast and S" with no target 8 to 16 m away) depend on where the enemy units stand at that moment and can fail on a
  loaded machine (GPU run at load 29 to 39: passed once in three runs).
