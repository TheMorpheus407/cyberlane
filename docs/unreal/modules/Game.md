# CyberlaneGame: the flow, the frame, the camera, the player's hands

Conventions: `README.md` of this directory. Reference: `C/` = `packages/client/src/`, `G/` = `C/game/`.
This module is the one place that owns the client object, decides the order of a frame, moves the camera and turns
what the player does into intents. It draws nothing itself: World, Figures, Fx, Audio and UI draw; the logic is
`native/client`, reached through `native/client/view/` (namespace `cl::view`) and nothing else.

## 1. What the module is, and where the line runs
The browser's `game.ts` (4,300 lines) was all of this at once: network, timeline, prediction, what a click means,
the camera, the loop. In the port the **decisions** are `native/client` (what a right click on a shielded Gate
does, when a held move is sent again, aim then release, the queue of a cast out of range, prediction, the shop's
logic, auto-buy). This module keeps what needs the engine:

- **Flow:** which screen the frame says is on, and what the engine must have ready for it (the world of a map
  loaded, bodies warm) before it reports ready.
- **The frame:** intents in, `Client::advance`, the frame out to the five drawing modules, in a fixed order.
- **Camera:** the rig with the numbers of `G/camera.ts`, driven by pointer and keys and by beats of the frame.
- **Input:** keys, buttons, wheel and pointer become `cl::view::Intent`s; the bindings come from the frame's
  settings, never from a table here.
- **Ownership:** one client object per game instance, alive across maps and screens.

**Fixed**: every number of section 5, the order of section 4, the meaning of every input
of section 6. **Free:** how the engine loads a map behind the loading screen, the pointer's capture on Linux.

## 2. Files
All of these exist unless marked. `Private/` headers are the module's
own; another module reaches the game through `UCyberlaneMatchSubsystem` only.

`Public/`:

| File | Declarations |
|---|---|
| `CyberlaneClientSubsystem.h` | `UCyberlaneClientSubsystem : UGameInstanceSubsystem`: `bool HasClient() const`, `cl::view::Client* Get() const`, `const cl::view::Frame& Frame() const`, `void Send(const cl::view::Intent&)` (logs with `-CyberlaneLogIntents`), `void UseClient(std::unique_ptr<cl::view::Client>)`, `int32 NumSent() const`, `FCyberlaneStreamClient* Recorded() const` |
| `CyberlaneMatchSubsystem.h` | `UCyberlaneMatchSubsystem : UTickableWorldSubsystem`: `bool HasClient() const`, `const cl::view::Frame& Frame() const`, `void Send(const cl::view::Intent&)`, `ACyberlaneCameraRig* Rig()`, `FCyberlaneMatchInput& Input()`, `bool IsScripted() const`, `bool IsWorldBuilt() const`, `const TCHAR* CameraModeName() const`, `void ResetCamera()`; its `Tick` is the frame of section 4 |
| `CyberlaneCameraRig.h` | `ACyberlaneCameraRig`, `FCyberlaneFocusGlide`, `namespace CyberlaneCamera` (the constants of section 5): `SetMapSize`, `SetAspect`, `JumpTo`, `FocusOnRelocation`, `IsGliding`, `Zoom`, `Update(Seconds, const FVector2D* Follow, PanX, PanY, Speed)`, `Kick`, `Impact`, `UltPulse`, `DrawImpact`, `GroundAt`, `Ray`, `ToScreen`, `Footprint`, `FocusX`, `FocusY`, `Distance` |
| `CyberlanePlayerController.h` | `ACyberlanePlayerController : APlayerController` (`InputKey`, `PlayerTick`: raw input to `Input()`), `ACyberlaneStandInHUD : AHUD` (`DrawHUD`: the stand-in screens) |
| `CyberlaneGameMode.h` | `ACyberlaneGameMode`: sets controller and HUD; with a client only the stills of fixed moments, without one the still of a staged scene |

`Private/`:

| File | Purpose and declarations | Reference |
|---|---|---|
| `CyberlaneMatchSubsystem.cpp` | the frame (section 4); `struct FCyberlaneMatchParts { FCyberlaneMatchInput Input; FCyberlaneCameraDriver Camera; FCyberlaneScreenFlow Flow; FCyberlaneInputScript Script; }` | `G/game.ts:2278-3110` |
| `Client/ClientSubsystem.cpp` | which client: `cl::view::Client::create(ClientConfig)` when `CYBERLANE_NATIVE_CLIENT` is 1 (set by `CyberlaneNative.Build.cs` when the libraries of `native/` are there), else `FCyberlaneFlowClient`; none for a still | `C/main.ts:25-57`, `C/net.ts` |
| `Client/IntentText.{h,cpp}` | `FString CyberlaneIntentText(const cl::view::Intent&)` ("MoveTo 120.1/124.5 -> cmd move{x,y}"), `bool CyberlaneIntentIsQuiet(const cl::view::Intent&)` | `packages/sim/src/systems/commands.ts:34-42` |
| `Flow/ScreenFlow.{h,cpp}` | `class FCyberlaneScreenFlow { void Update(UWorld&, const cl::view::Frame&, double DeltaSeconds, const FVector2D& Focus, TFunctionRef<void(const cl::view::Intent&)> Send); bool IsBuilt() const; bool IsReady() const; static FString SceneFile(const FString& MapId); struct FSteady { void Add(double DeltaSeconds); bool IsSteady() const; }; enum class EStep; struct FParts; static float Share(const FParts&); static constexpr double StallSeconds = 15.0, QuietSeconds = 0.5; }`: sections 3 and 3.1; the warm-up is part of it. `Flow/LoadWatch.{h,cpp}`: `struct FCyberlaneLoadPending`, `class FCyberlaneLoadWatch { FCyberlaneLoadPending Measure(const UWorld&); static int32 StreamIn(float Seconds); static void Hurry(bool); }`, `class FCyberlaneMatchAssets` (what of the engine is still coming in; the pictures and effect materials kept for a match). `Proof/FrameLog.{h,cpp}`: `CyberlaneFrameLog::Note(const cl::view::Frame&)` | `C/main.ts:73-123`, `packages/server/src/loading.ts` |
| `Flow/StandInScreens.cpp` | the player controller's two functions and `ACyberlaneStandInHUD::DrawHUD`: white text for Boot, Home, Loading (seats, progress, countdown), a line of state in the match, the menu over the match, Result. Each block goes when CyberlaneUI draws that screen | |
| `Camera/CameraDriver.{h,cpp}` | `class FCyberlaneCameraDriver { enum class EMode : uint8 { Free, Locked, Centre, Gliding, Suspended }; void Update(ACyberlaneCameraRig&, const cl::view::Frame&, FCyberlaneMatchInput&, double DeltaSeconds, double ViewportHeight); void Reset(); EMode Mode() const; static const TCHAR* ModeName(EMode); }` | `G/game.ts:2712-2721`, section 5 |
| `Input/Bindings.{h,cpp}` | `class FCyberlaneBindings { void Read(const cl::view::Settings&); FName ActionFor(const FKey&, bool bShiftHeld) const; const FKey* KeyOf(FName Action, bool* bOutShift = nullptr) const; int32 Num() const; bool Toggle(FName Id, bool bDefault) const; float Value(FName Id, float Default) const; static FKey KeyOfCode(cl::view::Text Code); static int32 ProgramSlot(FName Action); static bool IsHeldAction(FName Action); }` | `C/keybindings.ts` |
| `Input/MatchInput.{h,cpp}` | `struct FCyberlanePicked { cl::view::EntityId Id; cl::view::Relation Relation; }`; `class FCyberlaneMatchInput { void Key(const FKey&, bool bDown); void Wheel(float Notches); void Pointer(const FVector2D& Pixel, const FVector2D& ViewSize, bool bInside); void Flush(const cl::view::Frame& Last, TFunctionRef<bool(const FVector2D&, FVector2D&)> Ground, FPick Pick /* FCyberlanePicked(Pixel, MapPoint, FCounts Counts) */, TFunctionRef<void(const cl::view::Intent&)> Send); bool Counts(const cl::view::Frame& Last, cl::view::EntityId Id) const; FVector2D Pan; bool bCentreHeld; float TakeWheel(); bool bSuspended; bool bMenuOpen, bQuitAsked, bQuit; int32 AimingSlot; bool bAttackMoveArmed; FCyberlanePicked Hovered; FVector2D GroundPoint; bool bOnMap; const FCyberlaneBindings& GetBindings() const; }`: section 6, the edge pan and Escape's cascade included | `G/input.ts`, `G/game.ts:1836-1936`, `C/game/pointer.ts` |
| `Input/PointerHold.{h,cpp}` | `namespace CyberlanePointerHold { void Apply(UGameViewportClient&, bool bHeld); }`: once per frame, the pointer held in the whole game window or freed (6.4) | |
| `Input/PointerTrace.{h,cpp}` | `namespace CyberlanePointerTrace { bool IsOn(); void Install(); void NoteOrder(const cl::view::Frame&, APlayerController*, const FVector2D& Pixel); }`: `-CyberlanePointerLog` (section 8) | |
| `Input/InputScript.{h,cpp}` | `class FCyberlaneInputScript { bool Load(const FString& File); bool IsActive() const; bool Run(double DeltaSeconds, const cl::view::Frame&, FCyberlaneMatchInput&, ACyberlaneCameraRig&, const UCyberlaneFiguresSubsystem&, const FVector2D& ViewSize, const FString& ShotFile); }`: the checks' hands (section 9) | |
| `Replay/CyberlaneStreamClient.{h,cpp}` | `class FCyberlaneStreamClient final : public cl::view::Client`: `static Load(File, OutError)`, `static Parse(Lines, OutError)`, `Seek(double)`, `Now()`, `Duration()`, `SelfPosition(FVector2D&)` (section 8) | `port/oracle/README.md` |
| `Replay/StreamUplinks.{h,cpp}` | `class FCyberlaneStreamUplinks`: `Reset()`, `bool Sample(Now, Entity&, bChannels, Remaining, Total, Events&)`, `Finish(Now, Died, Events&)`, `static AnticipationWindow(Total)`: every Uplink's channel in the recording (the action's progress, anticipation and times) and the beats `view::Uplink` (start, break, depart, arrive) | `G/uplinkState.ts` |
| `Replay/CyberlaneFlowClient.{h,cpp}` | `class FCyberlaneFlowClient final : public cl::view::Client`: the screens of section 3 around a recorded match or none; the settings and bindings of `C/keybindings.ts`; `static constexpr double CountdownSeconds = 3.0` | `packages/server/src/loading.ts` |
| `GpuLead.cpp` | the CPU's lead over the graphics card, at most `Cyberlane.GpuLead` render frames (4.2) | |
| `Tests/CameraRigTest.cpp`, `Tests/GameSpineTest.cpp` | section 9 | |

The screens themselves (home, room, loading, HUD, shop, editor, result) are `CyberlaneUI`'s files; they read the
frame's models and send their own intents through the hook the game binds (4.1; UI sits below Game). This module sends
only what comes from the map and the keys, and `LoadingProgress`.

## 3. The flow (protocol 9)
`Frame::screen` is the truth; nothing here keeps a state of its own beside "the map's world is built".

| Screen | What the client waits for | What this module does |
|---|---|---|
| `Boot` | settings and account read, the socket opened (`hello`, `welcome`) | nothing; the stand-in shows the name |
| `Home` | the player: `QuickPlay` (1v1 against bots: `create`, then `start` by itself), `CreateRoom`, `JoinRoom`, `QueueSearch` | nothing; the UI's home screen sends the intents (stand-in: Enter is `QuickPlay`, Escape asks to close the game) |
| `Room` | seats, figure, mode, map, bots; the host's `RoomStart`. A queue match skips it, and so does `QuickPlay` (its room is started at once; the menu stays at `Home` until the server's `start`, and shows the room only if that start fails) | nothing yet (the room's map could be built ahead; not done) |
| `Loading` | the server's `start` arrived; every human's client reports `loading{progress}` and then `ready`, bots are ready at once. When all are in, a countdown of 3 s of match time, then the clock starts for everybody at once: **the common start** (`packages/server/src/loading.ts`). A player who makes no progress for 60 s, or needs more than 10 minutes, is not waited for and joins late | `FCyberlaneScreenFlow` goes through the steps of section 3.1 behind the loading card and says `ready` only when everything a match draws is in memory and has been drawn once. It sends `LoadingProgress{modelsDone, modelsTotal, soundsDone, soundsTotal, built, warm, settled, ready, share, detail}` every 0.1 s and once more when ready; ready stays ready. The loading screen draws `Frame::loading` (seats with progress and label, `phase`, `countdownEndsAt` on the frame's clock `now`, `status`) |
| `Match` | views; the player | the frame of section 4, the camera, the input of section 6 |
| `Result` | `LeaveMatch` (back to `Home`) or the room's next start | input suspended except Enter or Escape (`LeaveMatch`) and the scoreboard; the world stays |

A match against bots is the same path: `QuickPlay`, or a room with bots, served by a match server (in the
packaged game a local one started beside the game, `-CyberlaneServer=ws://127.0.0.1:<port>/ws`). There is no second
way into a match. A reconnect or a late join lands in `Match` with `Frame::loading.joiningLate`: the flow builds
the map on the first frame if it does not stand (the match already runs; the loading stand-in stays up until
ready).

### 3.1 What the loading waits for (`Flow/ScreenFlow.cpp`, `Flow/LoadWatch.cpp`)
A loading screen may wait until everything is there. The client says `ready` when the countdown's first frame can be
drawn complete and nothing of the match's first seconds is loaded, compiled or streamed for the first time. The steps,
in order (`FCyberlaneScreenFlow::EStep`); each is logged with its duration (`CYBERLANE flow:`):

| Step | What happens | Ends when |
|---|---|---|
| `Wait` | the loading card is drawn and the match's music rises (the stems and beds rise per game frame over 0.35 s and 0.45 s); from the first frame the match's sounds load in the background (Audio's preload) and so do the interface's pictures (`/Game/UI` without the menus' own, `/Game/Icons`) and every effect material (`/Game/Fx`), kept in memory by `FCyberlaneMatchAssets` until the next menu | three frames and 0.6 s (a match that already runs is not kept waiting) |
| `Build` | the world of `Frame::map`, in one frame (it holds the game for one to two seconds) | built |
| `Models` | one model per frame, with its pieces and every clip: the roster's figures and every Drone, neutral and structure the figure table knows (a camp seen for the first time five minutes in brings nothing with it) | all are in memory |
| `Stand` | everything a match draws stands behind the card: the frame's bodies at their places, one more body of every other model in two rows at the camera's focus (`UCyberlaneFiguresSubsystem::WarmStand`: enemy figures, Drones, neutrals), every effect pool with one instance of a centimetre (`UCyberlaneFxSubsystem::WarmPools`), the HUD (its elements show from the loading on, `Hud/HudElement.cpp`). The pipeline cache compiles at its highest priority from here (`PipelineStateCache::PrecachePSOsBoostToHighestPriority`) | at once |
| `Settle` | waits: no component or decal is precaching its pipeline states and no request is left in the pipeline cache (the engine draws a component only once its pipelines exist, `r.PSOPrecache.ProxyCreationStrategy` 1: this is why the floor plates at the spawn came a second or two late), no shader job runs (the editor's game), no package loads, every sound and picture is in; then, a slice of 0.1 s per frame, the engine's own `IStreamingManager::StreamAllResources` until no streaming request of the drawn view is under way | all of it at 0 for 0.5 s, the rows at least four frames old |
| `Warm` | the rows and the pools' instances are gone and the loading's garbage is collected behind the card (`UEngine::ForceGarbageCollection`: the engine's periodic collection otherwise fell a few seconds into the match as one frame of about half a second; after a full purge the next is a minute away): twelve frames of the match's own view, counted anew if a pipeline, a shader job or a package still arrives | twelve frames and a frame time steady for 0.3 s (every frame within a quarter of the running mean) |
| `Ready` | for 12 s more the flow measures once a second and says in the log what still came (`CYBERLANE flow: in the 12 s after ready 0 of the measures found ...`) | |

**The time limit.** Whatever arrives (a model, a sound, a picture, a warm frame, a pending count below its least)
keeps the loading waiting. After 15 s in which nothing arrived the loading goes on with what is there and says so in
the log with what was pending (`FCyberlaneScreenFlow::StallSeconds`; the browser's `matchLoader.ts` had `STALL_MS`
15,000). The server's own limits stay above it: it stops waiting for a seat whose progress has not moved for 60 s,
and for any seat after 10 minutes (`native/server/loading.cpp`, `DEFAULT_LOADING`; the countdown is 3 s).

**The bar.** `LoadingProgress::share` is the whole, 0..1 (`FCyberlaneScreenFlow::Share`: sounds 5 %, the world 15 %,
models 15 %, pictures 5 %, pipelines 30 %, streaming 10 %, warm frames 10 %, settled 10 %), and
`LoadingProgress::detail` the step in words ("Building the city", "Loading models · 3 of 23", "Preparing shaders ·
118 left", "Loading sounds · 143 of 241", "Loading textures · 12 left", "Drawing the match"). The session takes them
as the own seat's progress and status when `share` is 0 or more (`native/client/session/session.cpp`); a record
without them is weighed from its parts as the browser's loader did, so the recorded tapes are unchanged. The bar is
full only with `ready`.

**Proof and switch.** `-CyberlaneFrameLog=<file>` writes every frame's duration from the loading's first frame to ten
seconds into the match and logs a summary per stretch (`Proof/FrameLog.cpp`). `-CyberlaneLoadingBefore` runs the
loading as it was before these steps (the build in the third frame, the roster and three Drones, twelve frames and a
steady frame time; no bodies and no HUD before the countdown and the match), so that one build measures both.

## 4. The order of a frame (`CyberlaneMatchSubsystem::Tick`)
The frame runs before the world's actors and components tick (`FWorldDelegates::OnWorldPreActorTick`), so every
skeletal mesh evaluates its animation in the same drawn frame with the tracks and the transform of this frame: a
pose is never a frame behind its body (it was, by 8.3 cm at 5 m/s, while the frame ran as a tickable object after
the tick groups). Raw input reaches `FCyberlaneMatchInput` from the viewport before the world ticks, so step 1 still
sees everything since the last frame.

1. **Input** collected since the last frame becomes intents (section 6): `Client::send` for each, in the order
   they happened. `Pointer` last, with this frame's ground point.
2. **`Client::advance(delta)`**: the client takes what arrived from the network, steps its clocks, predicts, and
   builds the frame. Nothing after this point talks to the client until the next frame.
3. **Flow:** `ScreenFlow` looks at `Frame::screen` and `Frame::map` (a new map: build; a screen left: tear down).
4. **World** `ApplyFrame` (structures' ground state, fog, marks, objectives, pickups).
5. **Figures** `ApplyFrame` (bodies placed, turned, playing; it fills the figure beats: muzzles, markers).
6. **Fx** `ApplyFrame` (reads the frame's events and the figure beats).
7. **Camera:** follow or pan, the relocation glide, kicks from this frame's events, then the rig is applied. After
   Figures, because it follows the own body as drawn. It drives the rig on Loading, Match and Result
   (`FCyberlaneCameraDriver::IsMatchCamera`): behind the loading card it stands on the own Operative's spawn, as the
   browser's rig did from the match's creation, so the countdown stands over the match camera and the match begins
   without a jump. The bodies and the HUD stand behind the card from the loading's step `Stand` on (section 3.1), so
   the countdown's first frame draws nothing for the first time; they are seen from the countdown on (the card gone:
   the own client ready, the server counting down), the HUD under the countdown as the browser's was.
8. **Audio** `ApplyFrame` (the listener is the camera's focus of step 7).
9. **UI** `ApplyFrame` (bars and plates are placed with the camera of step 7).

The stand-in screens are drawn by the HUD after all of this. `delta` is capped at 0.1 s as in the browser (`G/game.ts:2287`). The frame and everything it points to are valid
from step 2 to the end of step 9. The browser's order differed in one place: it updated the camera before the
bars and after the units, which is the order here; its audio ran before the HUD, as here.

### 4.1 What the game hands to the modules below it
World, Figures, Fx, Audio, UI and Settings do not depend on CyberlaneGame, so the game gives them what they need
of it. `CyberlaneMatchSubsystem.cpp` makes these calls (each is written the day the module's header declares the
function; until then the stand-ins of section 8 cover it):

| When | Call | With |
|---|---|---|
| once per world, before the first frame | `UCyberlaneUISubsystem::Bind(FCyberlaneUiHooks)` (`UI.md`, section 3) | `Send` = `UCyberlaneMatchSubsystem::Send`; `ScreenOf` = `Rig->ToScreen` for the viewport in Slate units; `CameraDistance` = `Rig->Distance`; `CameraFootprint` = `Rig->Footprint`; `LookAt` = `Rig->JumpTo` (it cancels a glide; the camera unlocks through `SettingSet{cameraLocked, false}`); `MouseHeld` = `WantsPointerHeld` |
| once per world | `UCyberlaneAudioSubsystem::SetSend(Send)` (`Audio.md`, section 3) | the same `Send` |
| every frame, step 7 | `UCyberlaneAudioSubsystem::SetListener(focus in map metres, Rig->Distance / 24, max(1, aspect / (16/9)))`; while the match camera is up, the same three to the logic as `CameraFocus` when the camera moved (1 cm, a zoom or width change of 0.001) or 0.5 s after the last | before Audio's `ApplyFrame`; the logic takes `CameraFocus` with the next `advance` |
| every frame of `Loading` | `UCyberlaneAudioSubsystem::PreloadProgress(Done, Total)` | into `LoadingProgress::soundsDone`, `soundsTotal`; ready waits for it |
| when a match's loading starts, and once per drawn frame | `UCyberlaneSettingsSubsystem::BeginMatch()`, `NoteFrame(DeltaSeconds)` (`Settings.md`) | |
| on Escape with nothing else to close | `UCyberlaneUISubsystem::CloseOnEscape()`, else `SetMenuOpen(true)`; `IsMenuOpen()` suspends the input | replaces the stand-in menu of `FCyberlaneMatchInput` |

### 4.2 The CPU's lead over the card (`GpuLead.cpp`)
Engine 5.8's Vulkan RHI gives a replaced or released uniform buffer's memory back two render frames later
(`r.Vulkan.NumFramesToWaitForResourceDelete`), counted on the render thread, not on the card. A window's swap chain
holds the render thread within a few frames of the card; a start with `-RenderOffscreen` has none, and where the card
is the slower side (3840 x 2560 at the highest levels on the bottom lane's streets) it fell behind by more frames each
second until a draw read freed memory: an MMU fault in the shader (NVIDIA Xid 13, then 109 and 31) and
`VK_ERROR_DEVICE_LOST`, in the fog's pass, which was drawing when the card stopped.

At the end of every render frame (`FCoreDelegates::OnEndFrameRT`) a GPU fence goes into the frame's commands, and the
render thread waits until the card has passed the fence of the frame `Cyberlane.GpuLead` frames back (default 2,
0 switches the bound off). The card always has that many frames queued, so it never idles for it. The log says every
3600 frames how often the render thread waited and for how long.

## 5. The camera (`G/camera.ts`, `G/cameraFocus.ts`; all fixed)
| What | Value |
|---|---|
| Pitch | 52° above the ground, never rotated |
| Field of view | 35° vertical; near 1 m, far 400 m |
| Distance | 19 to 33 m, 24 at the start |
| Wheel | 1.2 m per notch, towards the goal at min(1, 12 dt) per frame |
| Placement | position (fx, sin(pitch) · d, fy + cos(pitch) · d), looking at (fx, 0, fy) |
| Bounds | focus x in [0, map width], y in [4, map height + 2] |
| Follow | while the camera is locked or the centre key is held, and the own Operative lives: towards its drawn (predicted) position at min(1, 30 dt) |
| Pan | focus += direction · pan speed · dt · (distance / 24); only while not following and not gliding |
| Pan speed | the setting `panSpeed`: 36 m/s, 12 to 72 |
| Edge | 10 px (a quarter of the viewport's side if that is smaller); per axis edge (−1, 0, 1) plus arrow keys, clamped to ±1; the edge counts only with the setting `edgePan`, not locked, no menu, shop closed |
| Start | the own team's spawn of the own seat, from the loading screen on (the input suspended until the screen is Match) |
| Minimap | a click or drag jumps the focus there, cancels a glide and unlocks |
| Relocation glide | when the own Operative's place jumps more than 8 m faster than 65 m/s, or it respawns: the focus glides there in clamp(0.18 + 0.0022 · distance, 0.20, 0.34) s, smoothstep; under 0.25 m it snaps; while following it re-aims at the live place; pan is ignored until it lands |
| Kick | `Kick(dx, dz, px = 4.5, ms = 115, cooldown = 120)`: ignored inside the cooldown unless stronger; strength 1.5 to 8.5 px, at least 60 ms; pixels become metres with 2 · d · tan(fov / 2) / viewport height; envelope (1 − t)² · (0.65 + 0.35 · cos(1.5 π t)); the depth offset is divided by max(0.5, sin(pitch)) |
| Ultimate pulse | a dip of 1.35 m (0.4 to 2.0) along the view axis, in over 115 ms (square), out over 385 ms (power 2.6), with a kick of 6.2 px for 175 ms |

All shake is off with the setting `screenShake` off or reduced motion on. Who kicks (`Camera/CameraDriver.cpp`
reads these from `Frame::events`; px, ms, cooldown ms):

| Beat | Kick |
|---|---|
| a kit's own kick (the Fx sheets) | as the sheet says |
| own basic attack lands | melee 4.6, third hit of a combo 4.2, else 2.4; 95; 60 |
| own Program hits | an ultimate 6.0 for 145, else 4.2 for 110; 90 |
| a heavy hit taken (at least 8 % of the own integrity) | 3.0; 95; 160 |
| heavy personal or danger hit on screen (`Impact`) | 5.5; 115; 300 |
| own kill | 5.4; 150 |
| own Uplink leaves or arrives | 3.8; 120 |
| own death | 5.8; 180 |
| own ultimate cast | the ultimate pulse with a dip of 1.8 m |

Others read the camera: the audio listener (focus, distance / 24, width), the bars and plates (`ToScreen`), the
minimap's frame (`Footprint`), the world marks' scale clamp(0.7, 1.5, (24 / d) · clamp(0.8, 1.5, viewport height /
900)).

## 6. Input to intents
Keys are matched by physical position (the browser used `KeyboardEvent.code`); Ctrl, Alt and Meta presses are not
the game's. The **bindings are the client's**: `Frame::settings` lists every key setting (`SettingKind::Key`: id,
key, Shift), `Input/Bindings` rebuilds its table when that list changes, and a rebind is the intent `KeyBind` sent
by the settings screen. Defaults (`C/keybindings.ts:38-66`): Programs Q W E R D F (slots 1 to 6), 1 to 6 (slots 7
to 12), the same with Shift (13 to 24); attack-move A, stop S, Uplink B, shop P, scoreboard Tab (held), centre
Space (held), camera lock Y, scripts pause X, menu Escape. Mouse buttons are fixed. F11 is the window's.

What a figure does without an order is the rules core's (standing guard, `native/sim/systems/orders.cpp`): it attacks
enemies in attack range and answers whoever damages it, and the stop key makes it hold until the next move or attack
order. The client only follows: `followAttackMove` (`native/client/game/orderGate.cpp`) hands the prediction the target
the server's figure took by itself and ends the predicted attack when the server let it go.

### 6.1 In a match (`Input/MatchInput.cpp`)
| The player | Intent | Notes |
|---|---|---|
| right click on the ground | `MoveTo{pos}` | while the button stays down: `MoveTo{pos, held}` each frame the ground point moved; the client sends at most every 110 ms and only past 0.4 m |
| right click on a body of another team under the pointer (6.4): enemies and the neutrals of the camps, the Vending Mimic, the Wrecker | `AttackUnit{target, pos}` | the client decides attack, deny, or walking up to an invulnerable structure (`G/game.ts` pointerDown: `h.team !== match.team && h.attackable`); the order ends an armed attack-move |
| the attack-move key | `AttackMoveMode{on}` | the next left click is `AttackMoveTo{pos, hovered}`; Shift + right click does the same when the setting `attackMoveClick` is on |
| the stop key | `Stop` | there is no hold order |
| a Program key down / up | `ProgramDown{slot}` / `ProgramUp{slot}` | aim on down, cast on up; a left click while aiming is `ProgramUp`, a right click `CancelAim` |
| Shift down / up | `ShiftLayer{held}` | the action bar's second layer |
| the Uplink key | `UplinkKey` | |
| the pointer moves | `Pointer{ground, hovered, onMap}` | once per frame when it changed; `hovered` is the body or structure whose ring the ground point is in, nearest first (`Figures` answers the pick) |
| the shop key | `ShopToggle` | everything inside the shop, the editor and the build orders is the UI's (`ShopStep`, `Editor*`, `Order*`) |
| the scoreboard key down / up | `ScoreboardHeld{held}` | |
| scripts pause | `ScriptsPause` | |
| right click on the minimap | `MinimapMove{pos}` | a left click there is the camera's and sends nothing |
| the wheel | none | `Rig->Zoom` |
| centre (held), camera lock, arrows, the screen's edge | none | the camera's (section 5); the lock's state is the setting `cameraLocked`, changed with `SettingSet` |
| Escape | section 6.3 | |

The game has no pings and no chat: the rules reserve `ping` and `say` for later (`packages/sim/src/systems/
commands.ts:32`), the minimap pings by itself for objectives. When they come, they are two intents and two rows
here.

### 6.2 Outside a match
Everything is the UI's screens sending their intents (`SetName`, `QuickPlay`, `CreateRoom`, `JoinRoom`,
`QueueSearch`, `Room*`, `Order*`, `Account*`, `SettingSet`, `KeyBind`). This module sends `LoadingProgress`.

### 6.3 Escape and suspension (`Input/MatchInput.cpp`)
Escape closes one thing, the first that applies: the shop (`ShopToggle{false}`), an aim or a queued cast
(`CancelAim`), the attack-move mode (`AttackMoveMode{false}`), the help, a script panel or the death recap
(`RecapClose`), else it opens or closes the menu (the UI's). While the menu or the shop is open or the match has
ended, only the menu key and the shop key pass, and the camera neither pans nor follows.

### 6.4 Picking and the pointer
- **What is under the pointer** (`UCyberlaneFiguresSubsystem::PickRay`, as `G/game.ts:2299-2331` picked): the
  pointer's ray through the drawn view (`APlayerController::DeprojectScreenPositionToWorld`, the projection the bars
  and the minimap's frame use too; `ACyberlaneCameraRig::Ray` only without a player) is sampled at five heights
  from the ground to the body's height
  (Operative 1.8 m, melee Drone 0.75, ranged 0.95, siege 1.2, other neutrals 1.2, the Wrecker 3.6, a Sensor 1.75;
  Node 5.2, middle Node 5.8, Gate 5.6, Core 6); a body is hit when a sample lies within its radius + 0.35 m (a
  structure's + 0.2 m; a Sensor's radius counts as at least 0.55 m); the smallest distance / (radius + tolerance)
  wins, an Operative's score is lowered by 0.15. Candidates (`FCyberlaneMatchInput::Counts`, game.ts pick's): every
  listed body that is not the own Operative, not dead and not inert, and enemy structures that are up; units of the
  own team only while a Program is aimed and an own Drone in attack-move mode (the deny); nothing while the own
  Operative is down. An own body in front of an enemy or a monster therefore never takes the click. Whether the
  picked thing counts for an aimed Program (an ally only under an ally Program) is the client's, which answers with
  `Ring::hovered` and the cursor.
- **The pointer stays in the window** while a match is played, nothing is open over it and the setting
  `mouseCapture` is on (default): `Input/PointerHold` holds it in the whole window, the viewport captures it only
  while a button is down and never hides it; it is released for the menu, the shop, the result and every other
  screen. The browser's drawn cursor of its pointer lock is not rebuilt: the system's cursor is shown. On Linux the
  engine's lock (`EMouseLockMode`) stays off: Unreal 5.8 hands SDL the window's rectangle in desktop pixels where
  SDL takes window pixels, which on a screen away from the desktop's origin held the pointer in the window's lower
  right corner. `PointerHold` takes SDL's mouse grab of the window instead (`SDL_SetWindowMouseGrab`): under X11 a
  pointer grab confined to the window, which Xwayland hands to the compositor as a Wayland pointer confinement of
  the window's surface, so the pointer the player sees stays on the game's screen at every edge and the edge pan
  has a pointer to work with. A mouse rectangle (XFixes barriers) held only Xwayland's own pointer: KWin's went on
  to the next screen while the game saw it at its edge and kept panning. SDL drops the grab when the
  window loses the focus (Alt+Tab) and takes it again when the focus is back; the grab outlives the engine's
  capture while a button is down. While another program is in front, the pointer counts as outside (no edge pan).
  `Config/DefaultInput.ini` keeps the engine from capturing the mouse at launch (it froze the menu's pointer until
  the first click).
- **Ground point and marker** (`Pointer`, `MoveTo`, the click marker at `Self::orderPoint`): the ground plane under
  the same ray. The rig's own projection (`GroundAt`, `ToScreen`) equals the drawn one at every aspect: the camera's
  aspect ratio is the viewport's (`SetAspect`), and `Cyberlane.Game.CameraPicture` checks it at 3840 x 2560,
  3440 x 1440 and three more sizes.

## 7. Who owns the client and its connection
`UCyberlaneClientSubsystem` (game instance) makes one client at start and keeps it until the game closes: across
the menu, the map of a match and back. `cl::view::Client` owns the socket, the session token, the reconnect
(400 ms doubling to 5 s; not after it was displaced or the version differs), the timeline, prediction and every
model of the interface; the engine never sees the network. `ClientConfig`: `contentDir` = the staged `content/`
(`Content/Data/content`), `userDir` = `Saved/User`, `serverUrl` from `-CyberlaneServer=`, `replayFile` a tape.
`UCyberlaneMatchSubsystem` (per world) borrows the client and runs the frame; the menu is a frame too, so the
client advances on every screen. A still of a staged scene (`-CyberlaneShot=` without a replay or an input script,
or `-CyberlaneStill`) has no client: the game mode builds the scene and drives the rig as before.

### 7.1 A game in the local network
Without accounts: one player hosts, the others join by the host's address or from the list of hosts their game hears.
The logic is the client's (`native/client/session/lan.h`, `session.cpp` "A game in the local network"); the engine
hands it three more values of `ClientConfig` and draws `Frame::lan`.

| What | Where | How |
|---|---|---|
| the host's server | `native/server` `--lan --exit-with-parent` | the delivered `cyberlane-server`, started by the client as a program of its own (`native/net/process.h`: fork and exec, no inherited file), bound to `0.0.0.0:8777`; one room; whoever connects is put into it; it ends with the game that started it |
| hosting | intent `LanHost` | start the program, wait for its line "Cyberlane match server on" (15 s at most; "cannot listen" is worded as "port in use"), connect to `ws://127.0.0.1:8777/ws` with a token of its own (`cyberlane.token.lan`), open the room |
| joining | `LanAddress`, `LanJoin{address}` | the typed text is read (`parseLanAddress`: address or name, port optional), the connection leaves the own server and goes to the host's; the room arrives by itself; 6 s without it is a failure |
| the list | `native/net/lan.h` | the host's server sends one line of JSON to every interface's broadcast address on UDP 8777 once a second; a game at home listens there and forgets a host after 3.5 s of silence |
| the end | `LanLeave`, "End game", "Leave" | the host's game ends its server; a guest whose room is closed, or whose reconnect is refused, is back at its own server with `Lan::notice` "The host ended the game."; 12 s without the host: "The connection to the host was lost." |
| the words | `lanFailureText` | not an address; no game at the address (refused); no answer (wrong address or the host's firewall, with the port to open); not reachable; a server without a hosted game; full; another version |

`ClientConfig::lanServer` is `-CyberlaneLanServer=<program>` (the launcher names `Server/cyberlane-server`; without
it the game joins and cannot host), `lanLogDir` is `-CyberlaneLanLog=` (the hosted server's `lan-server.log` and
`lan-matches/`), `lanPort` is `-CyberlaneLanPort=` (the launcher's `CYBERLANE_LAN_PORT`; default 8777). "Play"
against bots is untouched: its server stays the launcher's, on 127.0.0.1, and a game in the network always ends
back there. The firewall is the player's: TCP 8777 in for a host, UDP 8777 in for the list (`LIESMICH.txt`).
Checks: `native/tests/live/lanGame.test.cpp` (both sides over sockets with the server's program), the scripts of
`Build/checks/lan/` on two machines.

## 8. What stands in for what is not there yet
- **`FCyberlaneFlowClient`** stands in for `native/client` until the game links it (and always for a recorded
  match): the screens of section 3 with the countdown of protocol 9, the settings the engine reads (the bindings of
  `keybindings.ts`, `edgePan`, `cameraLocked`, `screenShake`, `reducedMotion`, `attackMoveClick`, `panSpeed`),
  `KeyBind` with its swap and `SettingSet`. It sends nothing anywhere.
- **`FCyberlaneStreamClient`** is the match inside it: one seat of a recorded match. `Build/stream_to_replay.py`
  makes its file from an oracle stream. It interpolates positions between windows on a display clock, derives
  facing and drawn speed, turns the beats `attack`, `cast`, `death`, `respawn` into actions (taken 0.4 s ahead, so
  that a wind-up is seen before its release), hands out `Damage` and `Relocation` beats, follows every Uplink's
  channel from the view's `casting.ticksLeft` (`StreamUplinks`: progress, anticipation, the `Uplink` beats), lists the dead until
  their action ends (Operatives 4.0 s, units 1.6 s), and gives seats their figures by the server's rule (the order
  of `FIGURES`). It fills no interface model, no fog, no zones, no sound, and it takes no orders.
- **The world** comes from a scene file (`FCyberlaneScreenFlow::SceneFile`: `-CyberlaneScene=<file>`, else
  `Scenes/<map>.json` beside the project or the game) until `native/client/world` lays it out. The file is made
  from this tree alone: `node Build/dump_scene.ts <dir> 120 75 24 400`, then `Build/stage_scene.py` with
  `Build/scenes/live.json`.
- **Switches of the game:** `-CyberlaneScene=`, `-CyberlaneServer=<ws url>`, `-CyberlaneReplay=<file.replay.jsonl>`,
  `-CyberlaneReplayAt=<seconds>` or `-CyberlaneInMatch` (no menu, no loading), `-CyberlaneMoments=<s1,s2,...>` with
  `-CyberlaneShot=<file.png>` (one still per moment, `<file>-<seconds>.png`, then exit), `-CyberlaneInput=<script>`
  (section 9; the texts are English then, whatever language is chosen, because a script presses buttons by their words),
  `-CyberlaneLanguage=<code>` (this language for this start; `pseudo` marks and lengthens every text, so that one
  that is not translated or has no room shows), `-CyberlaneLogIntents`, `-CyberlaneStill`, `-CyberlanePointerLog` (every button press with the desktop
  pixel, the window, the scales and the control under it; every order with the pixel its marker is drawn at).
- **Commands:** `Build/remote.sh live <scene> <replay> <out dir> <s1,s2,...>` (stills of moments) and
  `Build/remote.sh play <scene> <replay> <out dir> <script.input> [-- arguments]` (the game from its menu on,
  driven by a script); `<replay>` is a replay file here or an oracle stream on the build machine.

## 9. Checks
- Automation tests (`Build/remote.sh test`, all pass): `Cyberlane.Game.CameraRig`; `Cyberlane.Game.Bindings` (37
  keys from the frame's settings, Shift layer, held actions, a rebind's swap, `SettingSet`); `Cyberlane.Game.
  StreamClient` (a replay of four windows written in the test: interpolated place, figure by seat, an attack beat
  as an action with its release and reach, one `Damage` beat when the clock reaches it, the dead listed until
  their time, the Node destroyed, a seek giving the same frame); `Cyberlane.Game.Flow` (Boot, Home, `QuickPlay`,
  Loading that waits, ready, the countdown of 3 s, Match from its beginning, Result, Home; the warm-up's
  steadiness); `Cyberlane.Game.MatchInput` (every order of section 6.1 from raw keys and buttons, Escape's
  cascade, suspension, edge and key pan).
- `Build/checks/flow.input` through `remote.sh play`: the log shows `screen Boot -> Home -> Loading -> Match ->
  Result -> Home`, the world built in 1.3 s, 14 models, ready after 295 frames, and the stills of each stand-in.
- `Build/checks/hands.input` through `remote.sh play -- -CyberlaneReplayAt=50` on the recorded District match: the
  camera locked follows the own Operative; three notches away 24 to 27.6 m, six back to 20.4 m; one second at the
  right edge moves the focus 27.7 m east (36 m/s x 20.4 / 24), one second of the left key the same west; the
  pointer over an enemy Drone gives `Pointer ... hovered 138` and a right click `AttackUnit 138`; every intent
  of 6.1 appears in the log with what it would send (44 lines).
- `Build/checks/twice.input`: two matches in a row with the world taken down between them (`unload`): 398 actors
  destroyed, the 4,916 placements built again in 0.3 s, the second match plays. `UCyberlaneWorldSubsystem::
  LoadScene` takes a standing scene down first, and the flow builds anew when the frame names another map than the
  one that stands (`-CyberlaneScene=` may carry `{map}` in its path).
- Another map: `node Build/dump_scene.ts <dir> 60 40 24 400 2.3889 Build/scenes/night.json backstreet` (the dump takes
  a map id; other maps' ground meshes carry it: `ground_floor_backstreet`), staged with `Build/scenes/
  live-backstreet.json`, and the oracle's quick recording of a Backstreet 2v2 played through `remote.sh live`: 2,195
  placements, 4 bodies, 8 structures, 133 frames per second. Its ground is the delivered paving as imported: the
  street material is assigned to District's ground only (`Build/make_ground.py`).
- `hands.input` again with the ray: `Pointer ... hovered 138`, `AttackUnit 138 at 122.0/122.3`; the log shows
  `pointer held in the window` on entering the match and `pointer free` under the menu.
- **For the real client** (ready to run the moment the library links): `remote.sh server
  start 8787` starts the C++ match server of this tree (`cyberlane_server`) on the build machine; `remote.sh play <scene>
  none <dir> Build/checks/first-move.input -- -CyberlaneServer=ws://127.0.0.1:8787/ws` goes from the menu through
  loading and the common start and clicks once beside the own Operative; its `say` lines print the Operative's place
  before and three seconds after. Run today with the stand-in, it ends with "the own Operative is not in the frame".
- With the real client: the same match recorded in the browser and here, stills at the same ticks side by side.

## 10. Open
- The game links `native/client` when its libraries are built with the engine's toolchain (`CyberlaneNative.
  Build.cs` looks in `<copy>/native-ue/lib`); until then every start runs the stand-in. Nothing else of this
  module changes on that day.
- Kicks the stand-in cannot raise are written from the table of section 5 but unseen: own kill, own death, own
  Uplink, the ultimate pulse (`Rig->UltPulse` is not called yet: no beat says "own ultimate cast"; the view
  needs it as `CastStart::ultimate`).
- The room's map is not built ahead of `start`.
- The day's light: the rules' views carry none, so the world's light is the scene's.
