# native/client: the game client's logic without pictures

`native/client` is everything between the connection to the match server and the seam `native/client/view/`: the
Unreal modules read a match only through the seam's frame and beats and send what the player does as intents;
nothing here knows the engine. Where every file of the browser client goes is `port/client/sorting.md`.

**As built.** Sections 3 to 5 were written before the translation; three things came out otherwise and
this paragraph wins where they differ:
- The new part is not written in C++ from a design. It is written once in TypeScript as a client without a browser
  (`port/client/headless/`: connection, match, frame, interface, audio, orders, editor, session, client), which is the
  browser client's logic with the drawing taken out, and that reference is translated by rule like any source
  (`native/client/session/`, `match/`, `frame/`). The reference is the oracle: its frames are recorded on tapes
  (`port/client/record.ts`) and the C++ client must give the same frames (`native/tests/client/tape*.test.cpp`).
- The connection is translated too (`session/connection`), so it knows the protocol's typed messages (decision 3 said
  it would know only the envelope). What arrives stays `base::Json` until `session/client.cpp` casts it; a message that
  cannot be read is passed over.
- The frame leaves the logic as one JSON value per frame with the seam's field names. `native/client/seam/` (by hand)
  lays it into the typed `cl::view::Frame` (`seamFrame`), turns typed intents into the records the logic takes
  (`seamIntent`), is the door `cl::view::Client::create` (`seamClient`) and the socket on `native/net` with the file
  store (`netTransport`).

## 1. Where the browser client goes

`packages/client/src` is 642 files (609 TypeScript, 32 style sheets, one JSON), `packages/client/test` 138. Sorted by
`port/client/sort.ts` from `port/client/decisions.tsv`, each decision checked against what the file imports and uses:

| | files of src | lines | tests |
|---|---|---|---|
| translated by rule | 163 | 18,600 | 54 |
| written anew in `native/client` (18 target files, section 4) | 20 | 8,700 | |
| replaced by an Unreal module | 419 | 51,800 | |
| dropped (only the browser needed it; tests of what is replaced) | 40 | 3,700 | 84 |

Nine of the files that draw hold declarations that are plain logic; these are lifted into files of their own and
translated by rule (`packages/client/lifted/`): the key bindings and their defaults, the settings and their defaults, the
shapes a cast's prediction produces, the quality tiers, and five smaller ones. Four exported names collide in the one
namespace `cl::client` and are written with their directory in front (`sorting.md`).

**Finding:** 65 files that a module replaces are named by no design (`sorting.md`, "Finding"; 56 of them
lie in a directory a design refers to as a whole). A module is written from its design and nothing else, so what these
files do is lost unless the designs take them up: the picking of a unit under the pointer and the pointer's capture
(CyberlaneGame has no design yet), the hero texture maps, the Uplink's own renderer, the opening effect, 25 files of
the world's drawing. 84 tests go with what they test; where a module's design carries the numbers that is no loss,
but six test files of logic are dropped only because they also touch a view (`uplink.test.ts`, `keyBindings.test.ts`,
`hitFeedback.test.ts`, `brushBeds.test.ts`, `scripts.test.ts`, `sheetModel.test.ts` through `sheetHold.ts`); their
logic is covered by the tape or by the layout's oracle, not by their own assertions any more.

## 2. Layout

```
native/client/
  view/        the seam: Frame, Event, Intent, Client
  session/     the client's life: connection, session (home, room, loading, reconnect), the client core, the seam's
               door, the user directory's store, the account                               NEW (section 4)
  match/       one match without pictures: game.ts without drawing; the match's script     NEW
  frame/       the seam's Frame filled from the session and the match, one file per part   NEW
  game/        translated by rule <- packages/client/src/game (prediction, timeline, fog, objectives, hud/, guide/,
               loading/loadingModel)
  world/       the layout of the map, translated by rule <- game/worldPlan.ts and game/world (World.md, section 2),
               plus marks and lamps (NEW, from World.md 5.4 and 5.5)
  shop/ presets/ programs/ audio/ menu/ scripts/ account/   translated by rule, same names as in TypeScript
  keybindings, settings                                     lifted, translated by rule
native/tests/client/   the translated tests; connection.test and tape.test (NEW); tapes/ (the socket's traffic)
port/client/           the sorting, the client without a browser in TypeScript (headless/), the recorder, the tape
```
Dependencies: `base <- sim <- protocol <- client`; the match's script also needs `script`. Inside the client:
translated files know nothing of `session`, `match` or `frame`; `match` uses the translated files; `frame` uses
`match`, `session` and the seam; `session/seamClient.cpp` is the only file that speaks the standard library's types.

## 3. What was decided, and why

1. **The client is a function of its inputs.** `Client::advance(seconds)` is the only place time enters; the clock
   is the sum of the seconds. The socket is polled, never called back; timers are times compared with the clock.
   The browser client reads `performance.now()` in 100 places and is driven by callbacks of the socket, of timers and
   of the frame; none of that is carried along. Consequence: a session can be replayed from a tape, bit for bit,
   which is the whole check (section 5), and a message is handled in the frame it arrived in, at that frame's time.
2. **The reference of the new part is the client without a browser in TypeScript** (`port/client/headless/`):
   `game.ts`, `lobby.ts`, `main.ts`, `net.ts` and `matchLoader.ts` rewritten around the same translated modules with
   everything that draws taken out, each function naming the one it came from, statements in the same order. It runs
   against the real server. The C++ files of `session`, `match` and `frame` are its translation by the guide's
   rules; the tape holds them to it.
3. **The connection knows the envelope, not the game.** Messages pass through it as JSON values; it acts on `t` and
   the six fields it needs (`token`, `name`, `account`, `key`, `c`, `code`). So it needs neither `native/protocol`
   nor `native/sim`.
4. **What the browser decided inside its drawing code and the seam wants decided by the logic** is decided in
   `frame/`, each rule with the place its numbers come from: what a body is doing (`Action`: from the prediction for
   the own Operative, from `casting`, statuses and the attack beat for everybody else), where it faces (along its
   travel, towards its attack's target and its cast's aim), its drawn speed (`drawnSpeed.ts`), the white band of its
   bar (held 0.22 s, drained at 0.9 of the bar per second: bars.ts), the combo of its attacks (reset after 1.85 s),
   the Uplink's anticipation (min(0.45 s, 22 % of the channel)), concealment shown (8 per second).
5. **Clip timing of single figures is not here.** `basicAttackSync.ts`, `sudoAttackSync.ts`, `omaTimingSync.ts` and
   the `omaCasts` of game.ts line clips up with the rules' release; the seam gives the release times and the Figures
   module does the lining up (view/README.md, rule 5). The predicted attack and cast themselves are unchanged.
6. **Loading without downloads.** The drawing side reports models and sounds in memory, the world built, frames
   warmed and settled; the bar is `loadProgress` with the download's share following the models. The words to the
   server are unchanged (progress at most every 250 ms, `ready` until acknowledged, the clock anchored on the
   countdown's end).
7. **Storage is a `Store`** (get and set of small texts by key): session token, settings, key bindings, build
   orders, script choice, guides done. The browser's `localStorage` and `sessionStorage` keys keep their names, so
   that the translated files that parse the stored texts stay as they are. In the game it is one JSON file in
   `ClientConfig::userDir`, written when a value changes.
8. **The account signs in through the system browser** (UI.md, section 4); `webauthn.ts` is dropped. The hello's
   one-time ticket and the profile come over HTTPS from the accounts service (`session/account`); until `native/net`
   has HTTP the client is a guest's, which is what the tape plays.

## 4. The new files

First the files that are the translation of the reference (`headless/`), then the parts designed entry by entry.
Every file is in namespace `cl::client` and in the guide's style (JavaScript's semantics through `native/base`),
except `seamClient.cpp`.

### The translation of the reference
| File | What it is | Reference | Check |
|---|---|---|---|
| `session/connection.{h,cpp}` | hello and token, retry 400 ms doubling to 5 s, ping every 2 s, command numbers, messages before the hello queued | `headless/connection.ts` <- `net.ts` | `tests/client/connection.test.cpp`: the tape's socket traffic, 5400 frames, message for message; retry, token and 4001 by hand |
| `match/match.h` | `Match`, `MatchFrame`, `MatchBeat`, `MatchLink` | `headless/match.ts` | compiles alone |
| `match/match.cpp` | game.ts without drawing: messages, clock, orders, casts, queued cast, action gate, beats | `headless/match.ts` (1400 lines, runs) | the tape |
| `session/session.h` | `Session`, `SessionFrame`, the screens | `headless/session.ts` | compiles alone |
| `session/session.cpp` | home, room, start, loading, reconnect, intents to the match | `headless/session.ts` <- `lobby.ts`, `main.ts`, `matchLoader.ts` | the tape |
| `frame/frame.h` | `FrameBuilder`, `FramePart` | `headless/frame.ts` | compiles alone |
| `frame/frame.cpp` | clock, map, players, self, entities, structures, zones, objectives, fog, events; owns the frame's storage (texts and lists live until the next build) | `headless/frame.ts` | the tape, part by part |
| `session/client.{h,cpp}` | the order of an advance; the clock for `base::nowMs()` | `headless/client.ts` | the tape |
| `seam/netTransport.cpp` | `client::Transport` over `net::connect`: the socket's callbacks append to a list, `poll()` runs `net::runOnce(0)` and hands the list out; a dropped socket's events are ignored | none (glue) | connects to the TypeScript server and plays the tape's hand live |
| `seam/seamClient.cpp` | `cyberlane::view::Client::create`: the seam's `Intent` variant to JSON, every exception caught, `ClientConfig` to `ClientParts` (native/net's socket, the file store, a tape when `replayFile` is set) | none (the seam's door) | compiles in the Unreal build; the proof scene plays the tape |
| `tests/client/tape.test.cpp` | replays `native/tests/client/tapes/*.tape.jsonl`: per frame the intents and socket events in, the messages sent and one value hash per part of the frame out; the first difference names frame and part | `port/client/record.ts` | |

### Designed part by part
The entries below are the design each part was written from. As built (see the top), each part was written first in
`port/client/headless/` and translated from there, so the files are named otherwise than the entries say: the HUD and
the shop are `frame/interface`, the build orders `frame/orders`, the editor `frame/editor`, the sound `frame/audio`, the
guides `match/guides`, settings and key bindings `session/desk`, the socket and the file store `seam/netTransport`.

Each entry: purpose; what it declares; behaviour; reference (the browser's file that shows how the models are
called: where numbers come from, not a text to translate); check. All of them read the match through `Match` and
`MatchFrame` (match.h) and write into the seam's structs; texts are worded by the translated models, never here.

**`frame/bars.cpp`** (in `frame.h`: nothing new; called by frame.cpp for every entity and structure).
Purpose: the bar's size and place. `void fillBar(view::Bar& bar, std::string kind, std::string subtype, double radius,
double modelHeight)`. Behaviour: `width`, `thickness`, `above` from the table per kind of `packages/client/src/game/bars.ts`
(BarOptions per kind) and `units.ts` (`barLift`, the bars of Drones, Operatives, the Wrecker and the mech), structures by
their model's height (ui/hud.md, "Bars", has the numbers). Shown: units that are not inert, Sensors,
structures that are up and seen. Reference: `bars.ts`, `units.ts` `bars()`, `structureModels.ts` heights. Check: the tape's
`entities` and `structures` parts once the recorder's frame.ts fills the same three fields from the same table (add them
there first, record, then write the C++).

**`frame/hud.cpp`**: `void fillHud(view::Hud& hud, FrameStore& store, base::Ref<Match> match, base::Ref<MatchFrame> frame, base::Ref<HudState> state)`
and `class HudState` (what lasts between frames: kill feed, banner queue, toast, combat numbers, recap, guides).
Behaviour, each from a translated model: clock `formatClock`; panel `operativeModel`, `buffModels`, `relayModel`
(hud/operativeModel.ts); strips `teamStripModel`; scoreboard and result `scoreboardModel`, `resultModel`; kill feed
`killFeedModel` fed by `Kill` beats; banner `advanceAnnouncements` with `structureBanner`, `coreBanners`,
`objectiveBanners` and `announcementsOf` (objectives.ts), one at a time, 2.85 s; toast `showMessage`/`visibleMessage`
fed by the match's toast beats (the last one of a frame wins); minimap `minimapModel` and `minimapMarks`, every 100 ms;
recap `recentHits`/`recapModel` fed with every view at contact (ContactViews) and the killer's name from the `Kill`
beat; numbers `CombatNumbers` (combatNumbersModel.ts) fed by damage, heal, credits and last-hit beats, with
`hitPriority` and `hitScale`, off when the setting is off; guides `firstCastGuideModel`, `firstProgramGuideState`,
`LaneGuideModel` (Backstreet only), `MoveGuideModel`, `chargeWaitModel`; controls `controlsModel`; passives and layer
line `actionBarModel`; overclock `overclockModel`; script chip `scriptChipModel`; cursor (AttackMove while the mode is
on, Attack over an attackable enemy, Aim while aiming). The action bar's texts on `Self::programs` (`key`, `tint`,
`chargeTime`, `cost`, `tip` through `describeProgram`) are filled here too, from `actionBarModel`'s slots.
Reference: `game/hud.ts` and the views of `game/hud/` (which model with which arguments, in which order per frame),
`game/combatFeedback.ts`, `game/recap.ts`, `game/game.ts` (the guides, `announceObjective`, `updateObjectives`).
Check: the translated tests of every model (`hudModels.test`, `hudCache.test`, `objectives.test`, `laneGuide.test`,
`moveGuide.test`, `chargeWait.test`, ...) hold the models; the glue is held by the tape once `headless/frame.ts` has
the same part (write the TypeScript part first, by the same entry; it is the smaller half and runs at once).

**`frame/shop.cpp`**: `void fillShop(view::Shop&, view::BuildOrders&, view::OrderEditor&, FrameStore&, base::Ref<Match>, base::Ref<ShopState>)`,
`class ShopState` (open, view, query, the sheet's ui state of `createSheetUiState`, the `Checkout`, the `AutoBuy`),
`void shopIntent(base::Ref<ShopState>, base::Json intent, double now)`.
Behaviour: the three panels are `buildSheetViewModel` (sheetModel.ts) flattened to `ShopRow`s in display order, one
`RowKind` per row type of `sheetTypes.ts`; steps from `characterPlan`, `purchaseLock`, `missingCredits`
(characterModel.ts), sell locks from `sellLock.ts`, texts from `sheetCopy.ts`, icons from `sheetIcons.ts`, the
keyboard cursor from `sheetNav.ts` (`collectNavRows`, `findSheetStep`, `toggleSheetRow`). A `ShopStep` intent becomes
the purchase `Checkout` (purchase.ts) would make: quote, then commit bound to the quote; `onAck`, `onRefused`, the
`purchase`, `quote` and `rejected` events reach it from the match's beats. A step with `repeat` set is dropped while a
purchase is pending or the step cannot fire (sheetHold.ts: the repeat waits for the transaction; the timing of the
hold, 380 ms then every 140 ms, is the interface's). Access text, hero, wallet delta (1.5 s), row notices (1.4 s, 1.7 s),
auto-buy button from `AutoBuy` (presets/autoBuy.ts, started with the match from the stored library as
`presets/matchAutoBuy.ts` does); build orders tile from `presetMenuModel`; the order editor from `orderModel.ts` and
`entries.ts`, with the reference shop of `referencePreview.ts`.
Reference: `shop/shop.ts`, `shop/sheetView.ts`, `sheetRows.ts`, `sheetDrawers.ts`, `sheetEffectRows.ts`,
`sheetControls.ts`, `sheetInspector.ts`; `presets/menuPanel.ts`, `editorView.ts`; ui/shop.md has every row's fields.
Check: `sheetModel`-side tests translated (`characterModel.test`, `purchase.test`, `upgrades.test`, `presets*.test`,
`autoBuy.test`); the rows by a tape whose hand shops (a second scenario, to be recorded when the part exists in
`headless/`); wording and order by the eye against the browser's shop.

**`frame/editor.cpp`**: `void fillEditor(view::Editor&, FrameStore&, base::Ref<EditorState>)`, `class EditorState`
(the draft as `PlainNode`, history, notice, flash, focus), `void editorIntent(base::Ref<EditorState>, base::Json, double now)`.
Behaviour: cards are the draft's tree walked in display order, each block's settings and slots from the block
specifications (`BLOCKS` of the core) through `editorNodes.ts` (`acceptedBlocks`, `blocksOfCategory`, `createNode`,
`changeType`), `editorLabels.ts`, `editorNumbers.ts` (ranges, steps, scales), `editorAmounts.ts`, `editorErrors.ts`
(compile errors by path), `editorDefaults.ts`, `editorEdits.ts`, `editorPaths.ts`, `editorHistory.ts` (undo and
redo), `editorContext.ts` (what is inert where); the price of each part from the core's preview. Install is a commit
through the shop's `Checkout`.
Reference: `shop/editor.ts` (which control a setting gets, the order of cards, the texts of the head) and
`shop/advancedEditor.ts`. Check: `editor.test` is dropped with the form (it needs the DOM stand-in); the modules it
exercises keep no test of their own, so this part is the weakest by machine: a tape with editor intents, and the eye.

**`frame/screens.cpp`**: `void fillScreens(view::Frame& frame, FrameStore&, base::Ref<Session>, base::Ref<ScreensState>)`.
Behaviour: home from `playModel`/`homeModel`, room from `roomModel`, figure picker from `menu/operativeModel.ts`,
queue from `Matchmaking` (account/matchmaking.ts) and `resultText`, loading from `SessionFrame::loading`
(`loadingScreen`), result from `resultModel`, settings from `settings.h`, `audio/settingsModel.ts`, `keybindings.h`
and `keyRows`/`bindingOf`/`titleOf` (menu/keyPanelModel.ts), account from `session/account`, scripts tile from
`scripts/library.ts` and `levels.ts`. `SettingSet`, `KeyBind`, `KeysReset` intents change the settings and bindings
(`rebound`) and store them.
Reference: `lobby.ts` `render()`, `menu/home.ts`, `room.ts`, `shell.ts`, `settingsPanel.ts`, `keyPanel.ts`,
`account/panel.ts`; ui/menus.md. Check: `menu.test`, `loadingModel.test` translated; the tape holds `loading`,
and the rest once `headless/` has the part.

**`frame/audio.cpp`**: `void fillAudio(view::Audio&, view::Hud& hud, FrameStore&, base::Ref<Match>, base::Ref<MatchFrame>, base::Ref<AudioState>)`,
`class AudioState`, `void audioIntent(...)` for `SpeechStarted`, `SpeechEnded`, `VoiceDropped`.
Behaviour: the match's sound decisions of `audio/matchBridge.ts` without the engine: per beat the sounds of
`eventSounds`, `castSoundOf`, `operativeAttackSounds`, `figureAttackCue`, `figureHitCue` (soundMap.ts), admitted by
`VoicePool` (24 voices, gaps, merges of 85 ms per target, steals); loops per unit and channel; announcer through
`AnnouncerQueue` and `KillStreakTracker`, figure lines through `VoiceDirector` and `SpeechChannel` (one line at a
time; the audio module reports start and end); music through `MusicDirector`; bus gains, ducks and the limiter through
`computeBusGains`, `duckMultipliers`, `incomingDuckGain`, `crowdTrimGains` (mixModel.ts) with the settings of
`settingsModel.ts`; subtitles, threat badges and edge cues through `AudioCuesModel` into `Hud`.
Reference: `audio/matchBridge.ts` (`onEvent`, `onFrame`, `onView`, `onOwnCast`, `onOwnAttack`, `syncUplink`,
`onKill`, `onShopEvent`), `audio/engine.ts` only for which bus a sound goes to; audio/sheet.md has every number.
Check: `sound.test`, `audioOverhaul.test`, `speechChannel.test`, `relayContest.test`, `matchEnd.test` translated; the
tape's `audio` part once `headless/` has it; how it sounds by the ear.

**`match/scripts.{h,cpp}`**: `class MatchScripts` with `onView`, `afterView`, `manual(cmd)`, `escaped()`, `onAck`,
`onRefused`, `keyDown`, `keyUp`, `togglePause`, `frame(tick)`, and the `RuntimeView` the chip shows.
Behaviour: the locked package runs on `native/script`'s host in the client's process and thread, once per view, with
the limits of `scripts/runtime.ts` (instruction limit, the three windows of quiet after a hand's cast, the hand's
standing order given again through `HandOrder`); its commands go through `Match::foreignCommand`. No worker, no
message passing, no WebAssembly: what `runtime.ts` does to survive a slow worker (timeouts, restarts) is dropped.
Reference: `scripts/runtime.ts`, `scripts/session.ts`. Check: with the script host's port (`scripts.test` is dropped:
it needs the server and a worker); a tape with a script seat.

**`session/store.{h,cpp}`**: `class FileStore : public Store` (one JSON file `client.json` in the user directory,
read once, written when a value changed, at most once per advance) and `loadSettings`/`saveSettings`,
`loadOverrides`/`saveOverrides` (keybindings.ts), the build-order library's `load`/`save` (presets/storage.ts with
its `SyncState`), `guideProgress` (two flags). Behaviour: the keys and the texts stored under them are the browser's
(`cyberlane.settings.v1` and the like, as each source names it), parsed and checked by the same translated code;
a file that cannot be read is an empty store, never an error. Reference: `settings.ts` (`loadSettings`,
`saveSettings`), `keybindings.ts` (`KeyMap`), `presets/storage.ts`, `game/guide/guideProgress.ts`.
Check: a test that writes, reads back, and reads a damaged file.

**`session/account.{h,cpp}`**: `class AccountSession` with `signedIn()`, `ticket()` (the one-time ticket for the next
hello, asked for when a connection is about to open and kept at most a minute), `view()` (the profile as JSON for
`frame/screens`), `intent(...)` for `AccountSignIn`, `AccountSignOut`, `AccountRename` and the four that open the
service's page. Behaviour: `account/api.ts`'s requests over native/net's HTTP, polled; sign-in opens the system
browser and waits for the service's answer on the endpoint UI.md, section 4, asks for. Until that endpoint and
`cl::net::Http` exist: a guest (`ticket()` none, `Account::available` false). Reference: `account/api.ts`,
`account/account.ts` (`helloFields`), `account/panel.ts`. Check: by hand against the accounts service.

**`figureTable.{h,cpp}`**: `std::string figureLabel(std::string id)`: the display name of a figure from
`art/models/operatives/operatives_table.json` read as JSON (its shape belongs to the Figures module), or the id in
capitals. Reference: `figureTable.ts`.

**`world/marks.{h,cpp}`, `world/lamps.{h,cpp}`**: the markings and lamps of `view::World` whose numbers sit in the
browser's shaders: designed in `docs/unreal/modules/World.md`, sections 2, 5.4 and 5.5 (the World module's design; the
files are this module's). Check: the layout's oracle (`unreal/Cyberlane/Build/dump_scene.ts`).

## 5. The check

**The tape.** `port/client/record.ts` plays the client without a browser against the real match server (a quick
match against bots: hello, room, start, loading, countdown, 85 s of play by a seeded hand that walks, attacks,
attack-moves, stops, holds the button, uses the Uplink and presses an empty slot) and writes, per frame, what went
in (the seconds, the intents, the socket's events) and what came out (the messages sent; one value hash per part of
the seam's frame: clock, map, players, self, entities, structures, zones, objectives, fog, events, loading). The
server runs on a clock the recorder moves, and the recorder waits for the server's answer to a ping of its own
before each step, so two recordings are identical byte for byte (`--check`). `skirmish`: 5400 frames, 6 s to record;
in it 490 attacks of which the 13 own are predicted, 509 hits, 22 deaths, 27 casts (the own one predicted),
117 commands of five kinds. The C++ client replays the "in" half and must give the "out" half; a
difference names the frame and the part, and `--dump 1` writes the TypeScript frame to read beside the C++ one. The
value hash is the oracle's (`port/oracle/lib/hash.ts`, `native/oracle/json.cpp`).

**What the tapes hold:** the connection, the session, the match and the frame part by part, in two scenarios
(`skirmish` and `victory`: `native/tests/client/tape.test.cpp`, `tapeVictory.test.cpp`). **What no tape reaches:** a
reconnect in the middle of a match, a second player, a script seat. Those are further scenarios of the same recorder.

**Per translated file:** its translated tests (54 files), by `port/check.sh` as for the core. The world's layout
has its own oracle (World.md, section 2).

**What only the eye and the ear can check:** that an `Action`'s times fit the clips (Figures); the bars' sizes; the
wording and order of the shop's rows and the editor's cards against the browser's; how the mix sounds; the feel of
prediction under real lag (the tape's lag is 45 to 90 ms each way; the browser client's latency tests are translated
with their numbers: `escapeLatency`, `gapCloserLatency`, `startedAttackLatency`).

## 6. Different from the TypeScript game on purpose

- Messages and input take effect at frame times, not at the moment they arrive (decision 1): at 60 frames a second
  that is at most 17 ms later than the browser, and it is what makes the client replayable.
- No figure-specific clip sync in the logic (decision 5).
- Loading counts no bytes (decision 6); the browser's stall rule (15 s without a byte) becomes the drawing side's
  `ready` flag.
- One hello per connection attempt, the ticket asked for before the socket opens (the browser fetched it after).
- The pointer's unit is named by the drawing side; whether it counts is decided here (`Ring::hovered`).
- Rules, numbers and the wire format: unchanged. The tape's server is the TypeScript server.
- A message of the server that the typed protocol cannot read (an unknown `t`, a missing or mistyped field) is passed
  over whole; the browser went on with `undefined` for a missing field.
- A `welcome` whose token is no text leaves the stored token as it was.
- The fallen are listed in the frame for a fixed time (Operatives 4 s or until the respawn, other units 1.6 s); the
  browser kept a corpse as long as its fade ran.
