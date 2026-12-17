# CyberlaneFx: effects

Conventions: `README.md` of this directory. Reference paths: `G/` = `packages/client/src/game/`.
This file is the module's frame: the decision how effects are built, the runtime every effect draws with, the
names of the beats, the list of files. The numbers of each file (shapes, colours, sizes, timings, counts) are in
the sheets under `fx/`: `fx/shared.md` and one sheet per figure (`fx/sudo.md` … `fx/volty.md`). A kit rests on
this file, the sheet of its figure and the headers named in its entry.

## 1. The decision: C++ with material code, no Niagara
Tried on 2026-11-24 on the build machine, on the rain and on one real effect of a figure (SUDO's basic hit).

**Niagara wholly from scripts is possible in 5.8 and was built.** The engine ships a Niagara toolset (plugin
`NiagaraToolsets`, 46 functions: create a system from a template, add emitters, modules and renderers, read and set
every stack input, read compile state and stack issues), reachable through the editor's MCP server.
A trial script built a rain system with 19 calls in 2.0 s; all 19 answered without an error, the
system compiled, was saved (386 KB) and ran in the game.

What the trial showed against it:
- **The result was wrong and nothing said so.** Setting the emitter's shape by its display name ("Box / Plane")
  returned success and left it a sphere; the value that means box is `NewEnumerator2`, which no schema lists (it
  was found by setting 1 to 7 and reading the name back). The box size was refused because the shape was still a
  sphere, also as a successful call. In the game the "rain" was a single dot. A script written without a picture
  to check would have passed every machine check.
- **A module has hundreds of inputs with names of the engine's own assets** (the `Fountain` emitter: about 170
  inputs over ten modules, enums as asset paths, values as typed JSON). An effect is dozens of such calls against
  names that belong to one engine version's template assets, which are binary files we did not write.
- **It needs a running editor to write and to check**, so a file cannot be compiled anywhere in seconds.
- **It costs more at run time where it matters.** One Niagara system per effect (the engine's `RadialBurst`
  template, 40 started per second, as a fight raises them): mean frame time 5.92 ms against 4.57 ms without, so
  +1.35 ms. The same rate of SUDO's hit as pooled instances with material code (41 instances and two lights per
  hit): 4.70 ms, +0.13 ms, inside the run-to-run spread of about 0.3 ms.
- Rain: no measurable difference in cost (without 4.57 to 4.74 ms, instanced quads with material code 5.00 ms at
  1,100 streaks and 4.66 ms at 20,000, Niagara 5.04 ms; all within the spread). The material-code rain looked like
  rain at the first run.

**So:** every effect is a C++ file that starts pooled instances, and what an instance looks like and how it moves
is HLSL in a material built by script. A file compiles with the project, its numbers are in its text, and a still
shows whether it is right. Niagara stays unused (what is left of the trial, the `"rain": "niagara"` branch of
`RainLayer.cpp`, is removed when the weather files are written).

## 2. What is fixed and what is free
Fixed (the sheets carry the numbers): the shape of every effect (what
geometry, how large in metres, where on the body or the road), its colours (kit palette, where the team colour
goes), its timing (when it starts relative to the beat, how long it lives, how fast it grows, turns and travels),
counts of pieces, which beats a kit answers and which shared effects it replaces, hit-stop and camera kick, and
the readability rules: effects thin out over bodies and team rings (5.4), enemy telegraphs are told apart by the
warning look, the middle of an area stays open where figures stand.

Free, and expected to look better than the browser did: how a piece is shaded (glow, soft edges, refraction,
depth fade against the road, real light from the runtime's lights and Lumen instead of painted streaks), the
density of secondary sparks and embers above the stated count when the quality setting allows, motion of
secondary pieces (flutter, flicker), and the look under rain and haze. Nothing of the fixed list
changes; where a sheet's number and its reference disagree, the sheet says which one holds.

The sheets record the look of the browser game in its last version. Each sheet lists what is unsettled in its
effects.

## 3. Layout
```
Source/CyberlaneFx/
  Public/   CyberlaneFxSubsystem.h   ApplyFrame, Play, Runtime
            CyberlaneFxRuntime.h     FCyberlaneFxRuntime, FCyberlaneFxBeat, FCyberlaneFxMesh
            CyberlaneFxSparks.h      the spark pool
            CyberlaneKitRegistry.h, CyberlaneAbilityRegistry.h, CyberlaneFxPoolRegistry.h
  Private/Runtime/                   one runtime, section 5
  Private/Shared/                    effects every figure gets, Programs on the ground: fx/shared.md (entry: section 7)
  Private/Kits/<Figure>/             <Figure>Kit.cpp, <Figure>Pools.cpp, one file per beat: fx/<figure>.md
  Shaders/Shared/<Pool>.ush, Shaders/<Figure>/<Pool>.ush   what a pool's instances look like (HLSL), one file per pool
unreal/Cyberlane/Build/make_fx_materials.py     builds /Game/Fx/M_<Figure><Pool> and /Game/Fx/M_Shared<Pool> from every .ush (section 5.3)
```

## 4. Beats
A kit's file registers one ability under `<figure>.<beat>`. `Runtime/BeatDispatch.cpp` turns the frame into
calls: for a beat of a figure it plays `<figure>.<beat>`; when the figure's kit registers none (or the acting unit
has no kit: Drones, structures, neutrals, summons) it plays `shared.<beat>` if a shared file registers that id,
else nothing. The shared ids and what else `BeatDispatch.cpp` plays of `Private/Shared/` are in section 7.

| Beat | Raised from | `FCyberlaneFxBeat` carries |
|---|---|---|
| `basicPrep` | every frame of the own Operative's attack wind-up, melee and ranged (`Action::Attack`, predicted) | `At` muzzle, `Progress` 0..1, `bMelee`, `Until` |
| `basicWindup` | `view::AttackWindup` | `Origin`, `Dir`, `bMelee`, `Combo`, `Until` = release |
| `basicRangedRelease`, `basicMeleeRelease` | `view::AttackRelease` | `Origin`, `At` muzzle, `Dir`, `Combo`, `bStepped` (a wind-up was seen within 0.3 s) |
| `basicShot` | every frame per basic projectile | `Id`, `At` head, `Dir`, `Combo` |
| `shotEnd` | a basic or Program projectile has not been seen for 0.06 s | `Id`, `At` where it was last |
| `basicHit` | `view::Damage` with source `BasicAttack` | `Target`, `At` contact (`th`: structure 2.4 m, Operative 1.15 m, else max(0.55, 0.9 radius)), `Dir`, `Origin` shooter, `Combo`, `bMelee`, `bHeavy` |
| `cast<Shape>Anticipation`, `cast<Shape>Release` with Shape = `Line`, `Cone`, `Circle`, `Target`, `Move`, `Self` | `view::CastStart`; the release is scheduled at `releaseAt` (wind-up clamped to 0.02–0.45 s) | `Origin`, `At` muzzle, `Aim`, `Dir`, `Radius`, `Length`, `Width`, `AngleDegrees`, `Windup`, `bUltimate`, `DashLength` = clamp(length > 0.2 ? length : max(3.2, distance), 2.8, 8) |
| `projectile` | every frame per Program projectile | `Id`, `Origin` first seen, `At`, `Dir`, `bShed` (every 0.03 s) |
| `dash` | every frame while an Operative dashes (8.5–42 m/s) | `At`, `Dir`, `bEmit` (every 0.03 s) |
| `programHit` | `view::Damage` with source `Program` | `Target`, `At`, `Dir`, `Shape`, `bUltimate` |
| `takeHit` | `view::Damage` on a kit's own figure | `At`, `Dir`, `Distance` to the attacker (0 if unseen), `Team` = attacker's colour, `bHeavy` (≥ 8 % of maximum integrity) |
| `kill`, `death`, `respawn` | `view::Kill`, `Death`, `Respawn` | `At` |
| `uplinkChannel` | every frame of `Action::Uplink` | `At`, `Progress`, `Anticipation`, `Since` (seconds since the channel began), `bMote` (the kit's own interval), `bEnemy` (the channelling figure is the viewer's enemy) |
| `uplinkStart`, `uplinkBreak`, `uplinkDepart`, `uplinkArrive` | `view::Uplink` | `At` |
| `figure` | every drawn frame of a kit's figure | `Target` = the figure |

Common to all: `Now`, `Team` (the acting side's colour), `Accent` (the kit's), `Source` and `Target` entity ids,
`bOwn` (the viewer's own Operative acts: some kits draw a wind-up only then). `Shape` is one of `line`, `cone`,
`circle`, `nova`, `target`, `move`, `self`. `bHeavy` on `basicHit` is the contact's rule (critical, or at least 15 %
of the target's maximum integrity); a kit that weighs its hits by combo step and melee does so from `Combo` and
`bMelee`, as its sheet says. `bUltimate` comes from the view (`Damage::ultimate`, `CastStart::ultimate`). The kit's
own Uplink mote interval is `FCyberlaneKitEntry::MoteInterval(progress, anticipation)`.
Positions are Unreal world space; sheets give metres and the files convert (`CyberlaneCoords`). The sheets write
the browser's ground axes: `u` the aim's unit vector, `n` = (u.y, −u.x) the side, heights above the road.

**Ultimates.** A cast is raised under its shape's beat with `bUltimate` set; what a kit does with an ultimate of
another shape than `Self` is the kit's (most play their self recipe instead, MAGPIE plays both) and stands at the
head of each cast file's section in its sheet.

**Game-side reactions for every kit figure, own Operative only** (they belong to `BeatDispatch.cpp`, not to a
kit): camera kick on a basic hit 2.4 px (third hit of a row 4.2, melee 4.6) for 95 ms; on a Program hit 4.2 px /
110 ms (ultimate 6.0 / 145); on a heavy hit taken 3.0 / 95; own kill 5.4 / 150 along (0.25, 0.96); own death
5.8 / 180; Uplink depart and arrive 3.8 / 120; an own ultimate pulses the zoom (1.8 m in over 115 ms, out over
385 ms) and shows the cut-in (the interface's). Kicks need the setting `screenShake` on and `reducedMotion` off.

## 5. The runtime (`Private/Runtime/`, frozen declarations)
```cpp
struct FCyberlaneFxMesh {                 // one pooled instance to start (sudoFx/fxKit.ts, FxMeshConfig)
  FName Pool; float Life = 0.3f; double Delay = 0;        // seconds; a life below 0.04 is 0.04
  FVector At; FVector Velocity = FVector::ZeroVector;      // cm, cm/s
  FVector Scale0 = FVector(100); TOptional<FVector> Scale1; float Ease = 2.2f;   // e = 1-(1-t)^Ease
  FRotator Rot = FRotator::ZeroRotator; FRotator Spin = FRotator::ZeroRotator;   // degrees, degrees/s
  FLinearColor Team, Accent; float Intensity = 1.8f; float Mode = 0, P1 = 0; FVector4f Extra = FVector4f(0);
  int32 Tag = 0;                           // same tag: the live instance is refreshed instead of a new one ("held")
  cl::view::EntityId AnchorUnit = cl::view::kNoEntity; FName AnchorSocket;  // rides a socket
  TOptional<FVector> Aim;                  // the instance's long axis points here and stretches to it
  bool bBillboard = false;
  TOptional<FVector> AnchorStart;         // where the anchor is taken to be until its socket first answers
};
class FCyberlaneFxRuntime {
public:
  void Emit(const FCyberlaneFxMesh& Mesh);
  void Schedule(double DueAt, TFunction<void(FCyberlaneFxRuntime&)> Then);
  float Budget() const;                    // 0.45..1, falls in crowded fights (5.5)
  int32 ScaledCount(int32 Count) const;    // max(2, round(Count * Budget()))
  ACyberlaneFxSparks& Sparks();  void SparkBurst(...);  void Embers(...);  void StarFlare(...);   // exist
  void LightBurst(double Now, const FVector& At, const FLinearColor&, float Radius, float Peak, float Life, float Attack = 0.025f, int32 Priority = 1);  // exists
  void LightHold(int32 Tag, const FVector& At, const FLinearColor&, float Radius, float Intensity, float Ttl = 0.08f, int32 Priority = 2);  // tags of meshes and lights are kept apart per kit by the runtime
  void Ghost(cl::view::EntityId Unit, const FLinearColor& Team, const FLinearColor& Accent, float Life = 0.42f, float Hdr = 1.85f, FName Look = NAME_None);  // Look: a kit's own afterimage shader
  int32 TrailStart(cl::view::EntityId Unit, FName Socket, const FCyberlaneFxTrail& Trail);  // a strip that follows a socket
  void TrailStop(int32 Trail, float Fade);
  void Push(cl::view::EntityId Unit, double At, const FCyberlaneBodyPush& Push);   // Figures moves the body
  void HitStop(cl::view::EntityId Unit, double Now, float Seconds);                // Figures holds the pose
  void Kick(cl::view::EntityId Unit, FVector2D Dir, float Pixels, float Milliseconds);  // Game's camera, own Operative only
  bool Socket(cl::view::EntityId Unit, FName Socket, FVector& Out) const;          // from Figures
  // the steps of a frame ("A frame" below), each defined by the file of its row
  void SetClock(double Now);  double Clock() const;
  void UpdateFigureWindows(const cl::view::Frame& Frame);
  void RunScheduled();
  void StepBudget(int32 LiveMeshes, int32 LiveSparks, float DeltaSeconds);
  int32 StepTrails();  int32 LiveTrails() const;
  void StepGhosts();
};
struct FCyberlaneFxTrail {                // a strip that follows a socket (TrailStart)
  FName Pool; float HalfWidth = 5.f;       // the strip is drawn with this pool's material; cm
  float Window = 0.24f;                    // seconds of path kept while it samples
  float Intensity = 1.2f; FLinearColor Team, Accent;
  float Mode = 0.f;                        // the Mode the strip's material reads (a kit's ribbon variant)
  float Record = -1.f;                     // seconds it keeps sampling from its start; negative: until TrailStop
  float Fade = 0.2f;                       // seconds it takes to leave once a Record has run out
  int32 Tag = 0;                           // non-zero: a running trail of this tag is extended and takes these values
  float MinLength = 0.f;                   // cm; a path shorter than this is not drawn
  bool bHidden = false;                    // samples without being drawn: a record for another trail to take up
  int32 TakeUpTag = 0;                     // non-zero: starts with the samples the running trail of this tag took ...
  double TakeUpSince = 0.0;                // ... at or after this time on the effect clock
};
struct FCyberlaneBodyPush { FVector2D Dir; float Slide = 0, Lift = 0, Tilt = 0, Life = 0.25f, Attack = 0.25f; };
struct FCyberlaneFxPoolEntry { int32 Count; float Order; bool bGroundFade; FString Shader; TFunction<void(FCyberlaneFxShape&)> Shape; };
struct FCyberlaneKitEntry { FLinearColor Accent; FName PrepSocket; TArray<FName> Replaces; FCyberlaneCutIn CutIn; };
```

**The effect clock** is the frame's display clock, `cl::view::Frame::now` in seconds.
`UCyberlaneFxSubsystem::ApplyFrame(Frame)` sets it (`SetClock`), every beat carries it as `Now`, and everything
the runtime ages (instances, trails, afterimages, lights, scheduled calls, the shaders' `Time`) ages on it. A
call without a time of its own (`Emit`, `Schedule`'s callback, `TrailStart`, `Ghost`) happens at `Clock()`. The
subsystem's `Tick` with the world's seconds serves only a world without a client (the trial
`-CyberlaneFxTrial`): it steps the runtime as below, with the world's seconds as the clock, as long as no frame
has ever been applied, and does nothing once one has.

**A frame.** `UCyberlaneFxSubsystem::ApplyFrame(const cl::view::Frame& Frame)` does this and nothing else, in
this order, with `R` = `Runtime()`:
1. `R.SetClock(Frame.now)`.
2. `R.UpdateFigureWindows(Frame)` (`FigureWindows.cpp`): where figures stand on the screen this frame (5.4).
3. `CyberlaneFxDispatchFrame(*this, Frame)` (`BeatDispatch.h`): the kits' beats and the shared ids; they emit,
   schedule and draw holograms.
4. `R.RunScheduled()` (`Scheduler.cpp`): every scheduled call that is due at `R.Clock()`.
5. `R.StepBudget(CyberlaneFxMeshPools(R).Live() + R.LiveTrails(), 0, float(Frame.delta))` (`Budget.cpp`): the
   live counts are those of the previous frame's steps; the spark count is 0 until the spark pool reports one
   (section 9).
6. `CyberlaneFxMeshPools(R).Step(R.Clock(), R.Budget(), R)` (`MeshPools.h`).
7. `R.StepTrails()` (`SocketTrails.cpp`).
8. `R.StepGhosts()` (`Ghosts.cpp`).
9. `R.Tick(R.Clock())` (`CyberlaneFxRuntime.cpp`): the lights' envelopes.
10. `CyberlaneFxHolograms(R).Step(R.Clock())` (`Holograms.h`): the flat shapes asked for in step 3.
The sparks need no step (their motion is material code). Where the browser's order differs (`fx/shared.md`,
"Scheduler.cpp"), this list holds.

| File | Purpose | Reference |
|---|---|---|
| `CyberlaneFxSubsystem.cpp` (exists, grows) | `ApplyFrame` becomes exactly the ten steps of "A frame" above; `Tick` steps 4 to 10 with the world's seconds as the clock while no frame has ever been applied (the trial) and nothing afterwards; `Play` and `Runtime` stay | `G/sudoFx/sudoFxManager.ts:376-410` |
| `Runtime/CyberlaneFxRuntime.cpp` (exists, grows) | owns the pools; light bursts and holds; budget; defines `SetClock(double Now)` and `Clock()` (the member `ClockNow`), and `Emit` as `CyberlaneFxMeshPools(*this).Emit(Clock(), Mesh)` | `G/sudoFx/sudoFxManager.ts`, `G/fxLights.ts` |
| `Runtime/CyberlaneFxSparks.cpp` (exists) | the spark pool: 2,048 instanced quads moved by `M_FxSpark` | `G/sudoFx/sparks.ts` |
| `Runtime/MeshPools.{h,cpp}` | one instanced component per registered pool; slot choice (same tag, else free, else oldest); per-frame transform from the mesh's numbers; age, colours and parameters as per-instance data. The header declares `FCyberlaneFxMeshPools` with `Build(UWorld* World, TConstArrayView<FName> Figures)`, `Emit(double Now, const FCyberlaneFxMesh& Mesh)`, `Step(double Now, float Budget, const FCyberlaneFxRuntime& Runtime)` returning the live instances, `Live()`, `Material(FName Pool)`, and the accessor `CyberlaneFxMeshPools(FCyberlaneFxRuntime& Runtime)`; the full declarations with what each does are in `fx/shared.md`, "MeshPools.{h,cpp}", "Declarations" | `G/sudoFx/meshEngine.ts:83-92, 183-325` |
| `Runtime/Shapes.{h,cpp}` | `FCyberlaneFxShape`: vertices, UVs and triangles of a pool's unit shape, and builders the kits share (plane, quad, strip, annulus, crescent, cylinder) | `G/sudoFx/geometries.ts` |
| `Runtime/Scheduler.cpp` | `Schedule`: runs on the first frame at or after its time, never dropped. Defines `FCyberlaneFxRuntime::Schedule` and `RunScheduled()`, which runs what is due at `Clock()`. (The 0.25 s of the browser is another rule, in `MeshPools`: an instance asked for more than 0.25 s ahead of the clock is not started.) | `G/sudoFx/sudoFxManager.ts` |
| `Runtime/Budget.cpp` | the density budget (5.5). Defines `FCyberlaneFxRuntime::Budget()`, `ScaledCount(int32 Count)` and `StepBudget(int32 LiveMeshes, int32 LiveSparks, float DeltaSeconds)` | `G/sudoFx/sudoFxManager.ts:401-405` |
| `Runtime/Ghosts.cpp` | frozen-pose afterimages of a figure (3 at once): the pose is copied from Figures, drawn with a hologram material or, with a `Look`, the material that name gives (`lux:afterimage` is `/Game/Fx/M_LuxAfterimage`). Defines `FCyberlaneFxRuntime::Ghost` (born at `Clock()`) and `StepGhosts()` | `G/sudoFx/ghostSnapshot.ts` |
| `Runtime/SocketTrails.cpp` | strips that follow a socket of a drawn figure (a pool of 14 trails of 40 samples, minimum step 0.03 m, facing the camera, dissolving over their fade once stopped). Defines `FCyberlaneFxRuntime::TrailStart(cl::view::EntityId Unit, FName Socket, const FCyberlaneFxTrail& Trail)`, `TrailStop(int32 Trail, float Fade)`, `StepTrails()` and `LiveTrails()`; the fields of `FCyberlaneFxTrail` (`Mode`, `Record`, `Fade`, `Tag`, `MinLength`, `bHidden`, `TakeUpTag`, `TakeUpSince` beside pool, half width, window, intensity and colours) and every number are in `fx/shared.md`, "SocketTrails.cpp" | `G/luxFx/socketTrail.ts:11-166`, `G/luxFx/trailPath.ts:17-146` |
| `Runtime/FigureWindows.cpp` | where figures stand on the screen, for effects to thin out over them (5.4). Defines `FCyberlaneFxRuntime::UpdateFigureWindows(const cl::view::Frame& Frame)`, which writes `/Game/Fx/MPC_FxFigures` | `G/sudoFx/figureWindow.ts` |
| `Runtime/BeatDispatch.{h,cpp}` | the frame's beats and actions into `Play` calls (section 4), cast releases scheduled, the shared effects of section 7 by their ids, the game-side reactions. The header declares the dispatch `CyberlaneFxDispatchFrame(UCyberlaneFxSubsystem& Subsystem, const cl::view::Frame& Frame)` that `ApplyFrame` calls, and what a file of `Private/Shared/` reads while it is played: `CyberlaneFxFrame()` (the frame being applied, as `const cl::view::Frame&`) and `CyberlaneFxEvent(const FCyberlaneFxBeat& Beat)` (the event a shared id was raised for, or null); full declarations in `fx/shared.md`, "BeatDispatch.{h,cpp}", "Declarations" | `G/game.ts` (the hooks' call sites), `G/heroFx/registry.ts`, `G/heroFx/heroKit.ts` |
| `Runtime/Holograms.{h,cpp}` | flat shapes on the ground for Programs and aim: line, cone, circle, ring, target, range, bolt, shield. The header declares `ECyberlaneHoloKind`, `ECyberlaneHoloLook`, `FCyberlaneHoloShape`, `FCyberlaneHoloStyle`, `FCyberlaneFxHolograms` with `Draw(const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style)`, `Flash(double Now, const FCyberlaneHoloShape& Shape, const FCyberlaneHoloStyle& Style)` and `Step(double Now)`, and the accessor `CyberlaneFxHolograms(FCyberlaneFxRuntime& Runtime)`; full declarations in `fx/shared.md`, "Holograms.{h,cpp}", "Declarations" | `G/holograms.ts`, `G/holoPatterns.ts` |
| `Runtime/SharedPools.cpp` | registers the pools that exist in every match: `shared:cornerBrackets` (HALO draws with it) and `shared:arcLines` (OMA), and the eleven particle pools of the shared effects; each with its shader file `Shaders/Shared/<Pool>.ush` as the tables of `fx/shared.md` name them. The manager's other fourteen pools are not registered here: only SUDO draws with them, as her own `sudo:<pool>` (`fx/sudo.md`) | `G/sudoFx/sudoFxManager.ts:98-135`, `G/vfxShaders.ts` |

### 5.1 Pools
A pool is a fixed number of instances of one unit shape with one material. Registered per file
(`CYBERLANE_REGISTER(FxPool, <Name>)`) with its count, draw order, shape and shader file. `Emit` on a pool that is
not registered draws nothing and logs once. Kit pools are built only in a match where the kit's figure plays.
Materials are translucent with premultiplied alpha, no depth write, two-sided, unless a sheet says additive.

**A pool's names.** The registry id and `FCyberlaneFxMesh::Pool` are one name: `<figure>:<pool>` for a kit's pool,
`shared:<pool>` for a pool of `Runtime/SharedPools.cpp`, the pool part in lower camel case (`halo:barRow`,
`shared:cornerBrackets`). A sheet that writes a kit's pool as one word means the same pool: `HushSlabs` and
`hushSlabs` are `hush:slabs`, `afkPlates` is `afk:plates`, `MagpieSaw` is `magpie:saw`, `OpalFrame` is
`opal:frame`, `MvpSeals` is `mvp:seals`. HALO's recipes write `cornerBrackets` and OMA's `arcLines` for
`shared:cornerBrackets` and `shared:arcLines`. From the id follow the shader file `Shaders/<Figure>/<Pool>.ush`
(`Shaders/Shared/<Pool>.ush`) with the pool part capitalised, the entry's `Shader` (`"Halo/BarRow"`,
`"Shared/CornerBrackets"`), the shader's function and the material (5.3). Each sheet's "Files" table names the
files of its pools in the row of its `<Figure>Pools.cpp`; `fx/shared.md` names those of the shared pools.

### 5.2 Per-instance data and motion
**Delay, as meant:** an instance or a light with a delay does not exist until its delay has passed; then it is
born and ages from 0. Nothing is refused for being asked for ahead of time. (The browser drew a delayed instance at
once, frozen in its first state, and silently dropped instances asked for more than 0.25 s ahead and lights more
than 0.05 s ahead. Both were faults, and the port does not copy them: section 9.)

Position `At + Velocity·age`, scale from `Scale0` to `Scale1` with `e = 1 − (1 − t)^Ease`, rotation
`Rot + Spin·age` (order yaw, pitch, roll), `t = age / Life`. A missing `Scale1` component equals `Scale0`'s
(so a mesh that gives only a width change keeps its height: some sheets depend on it and say so). The material
receives: age `t`, `Team`, `Accent`, `Intensity × (0.72 + 0.28 × Budget)`, `Mode`, `P1`, `Extra`. Ground-fade pools
fade by `min(1, (1 − t) × 2.4)`.

**The instance layout** the material glue reads (fixed by `Build/make_fx_materials.py`; `MeshPools.cpp` writes
exactly this as per-instance custom floats, 17 per instance): 0 `T`; 1 `P1`; 2 `Intensity`, already times
(0.72 + 0.28 × Budget); 3 `Mode` (for a ground-fade pool: its fade instead); 4 to 7 `Extra` x, y, z, w; 8 to 10
`Team` r, g, b (linear); 11 to 13 `Accent` r, g, b (linear); 14 to 16 the instance's size per axis in metres
(`Size` of 5.3). A socket trail's strip sets the same values as material parameters of its own.

### 5.3 Shader files and `Build/make_fx_materials.py`
One `.ush` per pool, `Shaders/<Figure>/<Pool>.ush` for a kit's pool and `Shaders/Shared/<Pool>.ush` for a shared
one, each defining one function with the pool's name in it: `float4 Fx<Figure><Pool>(FCyberlaneFxPixel P)` for a
kit (`FxAfkPlates`, `FxHaloBarRow`), `float4 FxShared<Pool>(FCyberlaneFxPixel P)` for a shared pool
(`FxSharedCornerBrackets`). It returns premultiplied colour (rgb already times alpha, and alpha). The file's
material is `/Game/Fx/M_<Figure><Pool>` (`/Game/Fx/M_Shared<Pool>`): `M_` + the directory's name + the file's
name, so that two kits may each have a `Marks.ush`. (The comment in `CyberlaneFxPoolRegistry.h` still says
"M_<file name>"; this section holds.)

**The pixel record.** The glue `Build/make_fx_materials.py` writes around every `.ush` declares the record and
the noise; a `.ush` uses these names and nothing else of the material:
```hlsl
Texture2D CyberlaneNoiseTexture;
SamplerState CyberlaneNoiseSampler;
struct FCyberlaneFxPixel {
  float2 UV;         // the unit shape's texture coordinates
  float3 Local;      // the shape's own coordinates
  float3 World;      // world position, centimetres
  float T;           // age / life, 0..1
  float3 Team;       // linear colour
  float3 Accent;     // linear colour
  float Intensity;   // Intensity x (0.72 + 0.28 x Budget)
  float Mode;        // the instance's Mode
  float P1;          // the instance's P1
  float4 Extra;      // the instance's Extra
  float3 Size;       // the instance's size per axis in metres
  float Time;        // seconds of the effect clock
  float OverBody;    // 0..1: inside a figure's screen capsule (5.4)
  float OverRing;    // 0..1: inside a figure's team ring
  float Facing;      // |N.V|, 1 facing the camera, 0 edge-on
  float4 Noise(float2 uv) { return CyberlaneNoiseTexture.Sample(CyberlaneNoiseSampler, uv); }
};
```
`Size` is for shaders that draw edges of a fixed width; `Noise(uv)` is the shared flow noise
(`art/vfx/gen/sudo/fx_noise_flow.webp`), repeating. The sheets' factors over figures are written from the other
side: their `open` (also `figure`) is `1 − max(P.OverBody, P.OverRing)` and their `openB` (also `body`) is
`1 − P.OverBody`; a pool that thins out over bodies only reads `OverBody` alone. `Facing` is computed by the
glue from the pixel's normal and the direction to the camera; where a sheet writes `|N·V|` (a rim, a fresnel) it
is `P.Facing`.

**`Mode` and `P1`** are two free numbers per instance: each pool's section in its sheet says what its shader
reads from each (the sheets differ in which of the browser's `p1` and `p3` they call which; inside one sheet it
is consistent, and a kit's shader and its emits are written from the same sheet). `shared:cornerBrackets` and
`shared:arcLines` are written from `fx/shared.md`; HALO's and OMA's sheets describe the one of them each draws with in
the naming of `fx/shared.md`. SUDO's sixteen `sudo:<pool>` are written from `fx/sudo.md`, in her sheet's naming.

**Several pools with one shader text.** Where the browser gave several pools one fragment shader, the text is
written once, in the file of the pool the sheet's "Files" row names first for it; the file of every other such
pool consists of two lines: `#include "<First>.ush"` and its own function returning the first one's, for
example `Shaders/Halo/BarRow.ush`: `#include "Bars.ush"` and
`float4 FxHaloBarRow(FCyberlaneFxPixel P) { return FxHaloBars(P); }`. What differs between such pools (shape,
count, order, the parameters the kit passes) is in their registrations and emits. A `.ush` includes no file
outside its own directory.

The script writes one material per file with a custom node that includes it, usage flags for instanced meshes,
and the parameter wiring; it fails on a shader that does not compile and prints the file and line.

### 5.4 Readability: effects thin out over figures
Inside the screen capsule of a figure (feet at 0.1 m to 1.75 m, radius 0.34 × its length) and inside its team
ring's ellipse (radius + 0.25 m, smoothstep 1.2–1.55), effects lose opacity; each sheet gives the factor per pool
(typical: 0.08 to 0.3). Up to 12 figures. Fixed.

`FigureWindows.cpp` writes the material parameter collection `/Game/Fx/MPC_FxFigures` each frame, and the glue
of every effect material reads it into `OverBody` and `OverRing`: scalars `Count` (figures written, 0 to 12) and
`Aspect` (viewport width / height); vectors `Seg0` to `Seg11` = (foot x, foot y, head x, head y) in clip space
−1..1 with y up; vectors `Ring0` to `Ring11` = (foot x, foot y, half width, half height). Computed as
`G/sudoFx/figureWindow.ts:33-49` does: per figure, in the frame's order, the points (x, 0.1 m, y), (x, 1.75 m,
y), (x + ring, 0.1 m, y) and (x, 0.1 m, y + ring) projected with the game's camera; a figure whose foot is behind
the far plane or beyond ±1.3 in x or y is left out; half width = max(0.0001, |side.x − foot.x|), half height =
max(0.0001, |front.y − foot.y|); the first 12 that remain are written.

### 5.5 Budget, lights, sparks
- Budget: load = max(live meshes / 26, live sparks / 320); above a load of 0.7 the target is
  max(0.45, 1 − (load − 0.7) × 0.65), else 1; eased at 8 per second. It scales intensity, counts and light strength.
- Lights: 12 slots, the 6 strongest drawn; a burst rises linearly over its attack and falls as (1 − u)^1.45; a
  hold lapses linearly over its time-to-live unless refreshed; rank = priority × 4 + strength. One unit of the
  sheets' strength is 260 cd here (free). The sheets write `L(colour, radius m, peak, life s, attack s, priority)`
  and `HL(colour, radius, intensity, ttl)`.
- Sparks: Streak (gravity 7.5 m/s², drag 2.6 /s, stretch 3.8), Diamond (spins ± 4.5 rad/s), StarFlare (no
  gravity, spin 1.4 rad/s, grows 0.45 + 0.95·sin(min(1, 2.2t)·π/2), shrinks × (1 − 0.35t)), Ember (gravity −1.4,
  drag 1.8, fades with sin(πt)); others shrink × (1 − 0.45t) and fade over t 0.42–1; they bounce on the road at
  0.06 m (vertical × 0.28, horizontal × 0.65). `SparkBurst`: every third an accent Diamond (0.13–0.23 m,
  0.34–0.58 s), every ninth white #fff3e2, the rest team Streaks (0.08–0.14 m, 0.20–0.38 s, stretch 3.2–5.6),
  speed × 0.48–1.26. `Embers`: every third accent, every fifth #fff2dd, rise 0.55–1.5 m/s, 0.08–0.17 m, life ×
  0.7–1.25, gravity −0.65, drag 1.5.
- Body push: rises as 1 − (1 − u)² to its peak at the `Attack` share of its life, returns as (1 − u)³; pushes sum
  and are capped at 0.6 m slide and 0.5 rad tilt.
- Hit-stop is visual only: the struck figure's pose holds.

## 6. Files of the kits
Each kit: `<Figure>Kit.cpp` (registers the kit: accent, prep socket, what it replaces, cut-in), `<Figure>Pools.cpp`
(its pools and shapes), its `.ush` files, and one file per beat it answers. A sheet's sections are these files.

| Figure | Sheet | Beat files (besides Kit and Pools) | Replaces |
|---|---|---|---|
| SUDO | `fx/sudo.md` | BasicAttack (prep, ranged, melee wind-up, melee, hit), Line, Cone, Circle, Target, Dash, Ultimate (self and ultimate), ProgramHit, Uplink, Reactions (take hit, kill, death) | nothing |
| LUX | `fx/lux.md` | BasicAttack, Marks (shared pieces), Line, Cone, Circle, Target, Crown (self and ultimate), Dash, ProgramHit, Uplink, Reactions, Figure (PIP's ring, ponytail) | nothing |
| HALO | `fx/halo.md` | BasicAttack, Mic (cable and ribbon each frame), CountIn, Line, Cone, Drop (circle), Lock (target), Encore (self and ultimate), Slide (dash), ProgramHit, Uplink, Reactions | shot bolt, hand trails, respawn column |
| HUSH | `fx/hush.md` | BasicAttack, Line, Cone, Area, Target, Dash, SelfCast, Reactions, Uplink, Layout (shared helpers) | all five |
| OPAL | `fx/opal.md` | BasicAttack, Line, Area (cone and circle), Present (target, dash, self and ultimate), Reactions, Uplink | nothing |
| MVP | `fx/mvp.md` | BasicAttack, Cast (line, cone, circle, target, shot, hit), Stage (self, ultimate, dash), Reactions, Uplink | nothing |
| MAGPIE | `fx/magpie.md` | BasicAttack, Cast (line, shot, cone, slam, trap), Move (dash, roar), Reactions (also Uplink) | nothing |
| VOLTY | `fx/volty.md` | BasicAttack, Cast, Self, State (shot, hits, kill, death, Uplink) | nothing |
| AFK | `fx/afk.md` | BasicAttack, Casts, SelfDash, Reactions (also Uplink, emote) | nothing |
| OMA | `fx/oma.md` | BasicAttack, Cast, Self (dash, self, ultimate), State | nothing |

Where a browser file answered several beats, the sheet splits it into one C++ file per beat group as listed in
the sheet; a file never answers beats of two groups. `SudoBasicHit.cpp` exists (the trial) and is re-cut to the
sheet's numbers when SUDO's basic attack is written.

## 7. Shared effects and Programs (`Private/Shared/`, numbers in `fx/shared.md`)
| File | Purpose | Reference | Registers (Ability ids, 7.1) |
|---|---|---|---|
| `ShotBolt.cpp` | the basic shot of each figure (ten silhouettes) and the default bolt of Drones and structures | `G/figureFx/boltShader.ts`, `G/vfxBolt.ts`, `G/units.ts:369-374, 777-789` | `shared.basicShot` |
| `HandTrails.cpp` | ribbons behind hands and casts (six styles, seven sweeps) | `G/figureFx/renderer.ts`, `arcPaths.ts`, `ribbonShader.ts`, `planner.ts` | `shared.handTrails` |
| `Passives.cpp` | chain arcs, split volleys, weapon charge | `G/figureFx/passives.ts` | `shared.passives` |
| `Contact.cpp` | every damage contact: glow and splinters, the struck body's rim light | `G/vfx.ts:94-100`, `G/bodyContact.ts`, `G/combatFeedback.ts` | `shared.contact`, `shared.strike` |
| `Muzzle.cpp`, `ChargePulse.cpp` | muzzle flash of Drones and structures; the charge glow | `G/vfx.ts:81-126` | `shared.muzzle` (`Muzzle.cpp`); `shared.chargePulse` (`ChargePulse.cpp`) |
| `Deaths.cpp` | unit death smoke and shards; an Operative's gear flakes | `G/vfx.ts:155-160`, `G/vfxGearSeams.ts` | `shared.unitDeath`, `shared.operativeDeath` |
| `RespawnColumn.cpp` | the respawn column and rings | `G/vfx.ts:163-168` | `shared.respawnColumn` |
| `StructureFx.cpp` | structure online, structure hit, destroyed, Wrecker landing and mace | `G/vfx.ts:193-199`, `G/objectiveBurst.ts` | `shared.structureOnline`, `shared.structureFracture`, `shared.objectiveBurst`, `shared.wreckerLanding` |
| `Pickups.cpp` | pickup taken, purchase, credits | `G/vfx.ts`, `G/effects.ts` | `shared.pickup`, `shared.purchase`, `shared.credits` |
| `ProgramFx.cpp` | what Programs put in the world as holograms: wind-ups, zones by kind, shots and their warning lines, shields, protection rings, channel rings | `G/programFx.ts`, `G/programLaunch.ts`, `G/castPredict.ts:231-261` | `shared.programFx` |
| `AimIndicator.cpp` | the aim of a cast being placed, range circles, click markers, the tower's aim line | `G/castAim.ts` (look only), `G/effects.ts` | `shared.aimIndicator` |
| `WallMarks.cpp` | rings under walls and enclosures | `G/wallMarks.ts` | `shared.wallMarks` |
| `FieldObjects.cpp` | summons and terrain made by Programs: turret, pet, ward, trap, brush, pickup, smoke, wall pillars, portals | `G/field/fieldKit.ts`, `G/world/programs/*` | `shared.fieldObjects` |
| `OccludedFigures.cpp` | Operatives behind structures shown as silhouettes | `G/vfxCoreOcclusion.ts`, `vfxCoreShader.ts`, `vfxCoreWindow.ts` | `shared.occludedFigures` |
| `CombatLights.cpp` | up to eight lights on the road from zones, projectiles and casting Operatives | `G/render/combatLights.ts` | `shared.combatLights` |
| `ObjectiveRings.cpp` | the Relay's capture circle in its holder's colour and its progress ring (World.md 5.8's numbers) | `G/objectiveLayer.ts:46-67, 478-486` | `shared.objectiveRings` |

### 7.1 The entry point of a shared file
A file of `Private/Shared/` has no header and no registry kind of its own. It registers each of its effects in
the Ability registry (`Public/CyberlaneAbilityRegistry.h`), exactly as a kit's file does, under the ids of the
table above, with the kit name `shared`. The registered function has the registry's signature:
```cpp
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"   // only if the file reads the frame or its event

static void SharedRespawnColumn(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) { ... }

CYBERLANE_REGISTER(Ability, SharedRespawnColumn) {
  Registry.Add(TEXT("shared.respawnColumn"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedRespawnColumn});
}
```
One `CYBERLANE_REGISTER(Ability, Shared<Name>)` block per file, adding all of the file's ids; functions are
`static`, named `Shared<Id's name in Pascal case>`. `Runtime/BeatDispatch.cpp` is the only caller: it plays an id
with `UCyberlaneFxSubsystem::Play(FName, const FCyberlaneFxBeat&)`, never by including a shared file. A shared
file that needs another shared effect plays it the same way through the registry
(`CyberlaneAbilityRegistry().Find(TEXT("shared.chargePulse"))->Play(Fx, Beat)`): `Passives.cpp` does so for the
weapon charge.

What a beat cannot carry, the file reads from the frame: `Runtime/BeatDispatch.h` declares
`const cl::view::Frame& CyberlaneFxFrame()` (the frame being applied; valid only inside a `Play` call that
`BeatDispatch.cpp` makes, never kept) and `const cl::view::Event* CyberlaneFxEvent(const FCyberlaneFxBeat& Beat)`
(for an id of kind "event" below: the event it was raised for, which is `CyberlaneFxFrame().events[Beat.Id]`;
null for every other id).

Three kinds of ids. `Now`, `Team` (the acting side's colour) and `bOwn` are set on every beat.

| Id | Kind | Played by `BeatDispatch.cpp` | The beat carries |
|---|---|---|---|
| `shared.basicShot` | beat | the fallback of the beat `basicShot` (section 4): every frame per basic projectile whose shooter has no kit (Drone, structure, neutral, summon: the default bolt, and a structure bolt's tracer) or is an Operative whose kit registers no `<figure>.basicShot` (for the ten kits the same as: its `Replaces` does not name `shotBolt`); never for a Wrecker's shot | `Id` the projectile's entity id (the file reads its entity, target and the shooter's buffs from the frame), `At` the drawn head, `Dir`, `Source` the shooter, `Combo` |
| `shared.contact` | event | every `view::Damage` with amount + absorbed > 0, after the kits' `basicHit`, `programHit`, `takeHit` of that event | `Id` the event's index, `Source` attacker, `Target`, `At` the target's ground point at height `th` of `basicHit`, `Dir` as `basicHit` (the own predicted shot's flight direction if it lands on this tick, else target − attacker), `Shape` the Program's shape (none: basic attack and others), `bHeavy` |
| `shared.strike` | event | a `view::Damage` of a Program whose only effect is direct damage on a targeted enemy, when it arrives (the streak flies during the delay `fx/shared.md` gives) | `Id` the event's index, `Source`, `Target`, `Origin` the caster's muzzle, `At` the target |
| `shared.muzzle` | event | `view::AttackRelease` of a structure, or of a Drone, neutral or summon that is not melee; never a Wrecker | `Id` the event's index, `Source`, `Target`, `At` the muzzle point and `Dir` the direction as `fx/shared.md`, "Muzzle.cpp" gives them, `Radius` = 28 cm × the scale (1.7, 0.72 or 0.40) |
| `shared.chargePulse` | beat | every frame per caller of `fx/shared.md`, "ChargePulse.cpp" (the own heavy basic wind-up, every active Uplink channel; `Passives.cpp` plays it for a weapon charge) | `At` the point, `Team` the colour to draw (MVP's Uplink `#ffd34d`), `Width` = the scale (a plain number), `Progress` = the level 0..1, `Source` the unit |
| `shared.unitDeath` | event | `view::Death` of a Drone or neutral that is no Wrecker | `Id` the event's index, `Source` the unit, `At` where it stood, `Radius` its radius |
| `shared.operativeDeath` | event | the `death` of an Operative (section 4), beside the kit's `death` | `Id` the event's index or −1 for the own Operative's frame-derived death, `Source` the Operative, `At` |
| `shared.respawnColumn` | event | the `respawn` of an Operative (section 4) whose kit's `Replaces` does not name `respawnColumn`, beside the kit's `respawn` | `Source`, `At` |
| `shared.structureOnline` | event | `view::StructureChanged` with `Restored`, the structure visible or the fog at it above 0.5 | `Id` the event's index, `Source` the structure, `At`, `Radius` |
| `shared.structureFracture` | state | the frame an outer or middle structure's drawn state turns from intact to damaged while visible | `Source` the structure, `At`, `Radius` |
| `shared.objectiveBurst` | event | `StructureChanged` `Destroyed` (`Shape` `core` for the Core, else `node`) or `Down` (`gate`), `view::Death` of a Wrecker (`wrecker`), `view::ObjectiveChanged` `Captured` with a team (`relay`, `Team` the capturing side) | `Id` the event's index, `Shape` the kind, `Source` the structure or unit, `At`, `Radius` |
| `shared.wreckerLanding` | state | the frame a Wrecker's landing clip touches down (Figures reports it) | `Source` the Wrecker, `At` its position + 1.45 m along its facing, `Dir` its facing |
| `shared.pickup` | event | `view::PickupTaken` | `Id` the event's index, `Source` the unit, `At` |
| `shared.purchase` | event | `view::Purchase` while the own Operative lives | `Id` the event's index, `Source` the own Operative, `At` its drawn position |
| `shared.credits` | event | `view::LastHit` not denied | `Id` the event's index, `Target`, `At` the target's position (unknown: the own Operative's) |
| `shared.programFx`, `shared.wallMarks`, `shared.aimIndicator`, `shared.fieldObjects`, `shared.handTrails`, `shared.passives`, `shared.combatLights`, `shared.occludedFigures`, `shared.objectiveRings` | frame | once per frame, in this order, after every beat of the frame | `Now` only. The file reads `CyberlaneFxFrame()`: its lists and, for `shared.handTrails` (`AttackWindup`, `AttackRelease`, `CastStart`, `PredictionRetracted`) and `shared.passives` (`AttackArc`, `AttackRelease::extraTargets`), its events; it keeps what outlives a frame in file-static state per unit or projectile |

`shared.handTrails` and `shared.passives` leave out an Operative whose kit's `Replaces` names `handTrails` or
`basicImpact` (`CyberlaneKitRegistry().Find(<figure id>)`), as their sections in `fx/shared.md` say. The fifth
name of `Replaces`, `telegraphFill`, is read by `shared.programFx` and `shared.aimIndicator` (when the own
figure's kit names it, which only HUSH's does, the own wind-ups and the aim preview are drawn with look none, as
`fx/shared.md` says under "Wind-ups"). Section 4's rule holds for every other beat: no shared id exists under
another beat's name, so a figure without a file for a beat draws nothing there.

### 7.2 Browser files this module answers to that no row above names
| Browser file (`G/` = `packages/client/src/game/`) | What it did | Where it went |
|---|---|---|
| `G/figureFx/uplinkRenderer.ts`, `G/figureFx/uplinkShader.ts` | the Uplink's channel ring (radius 1.40 m, enemy 1.48 m), its 5.2 m column and the break, depart and arrive bursts of a figure without a kit, and their shaders | nothing: it skips every figure that has a kit and all ten have one (the "shared Uplink rings" of "Not built" below); each kit's `uplink*` beats draw the Uplink |
| `G/heroFx/heroKit.ts` | the interface of a kit: its hooks per beat, its pools, what it replaces of the shared effects, the stage it keeps per match | `Public/CyberlaneKitRegistry.h` (`Replaces`, cut-in, prep socket, mote interval), `Public/CyberlaneAbilityRegistry.h` (one entry per hook, the beats of section 4), `Public/CyberlaneFxPoolRegistry.h` (`HeroPoolSpec`), `Runtime/BeatDispatch.cpp` (the calls). A kit's stage (objects of its own, stepped every frame) has no type here: the beat `figure` and the kit's own files stand for it |
| `G/haloFx/heroRender.ts`, `G/hushFx/heroRender.ts`, `G/luxFx/heroRender.ts`, `G/magpieFx/heroRender.ts`, `G/mvpFx/heroRender.ts`, `G/opalFx/heroRender.ts` (and `G/afkFx/heroRender.ts`) | a figure's styles on the browser's figure shader: ramp row, highlight, rim, outline and team-light scale per part | nothing in this module: it is the figure's shading, which is CyberlaneFigures' (`Figures.md` 1 and 4.8 do not build that shader again; the files stay the reference of the intent) |
| `G/hushFx/attackSync.ts`, `G/mvpFx/attackSync.ts`, `G/opalFx/attackSync.ts` (and those of AFK, MAGPIE, VOLTY) | a figure's clip markers and wind-up leads of its basic attacks | CyberlaneFigures owns attack timing: `Anim/AttackTiming` (`Figures.md` 4.3) with the per-figure values in `Operatives/Hush.cpp`, `Operatives/Mvp.cpp`, `Operatives/Opal.cpp` (`Figures.md` 4.9). This module only receives the result as the beats `basicWindup` (`Until`) and the releases; the kits' sheets quote the markers for the record |
| `G/vfxOpeningActor.ts`, `G/vfxOpeningData.ts`, `G/vfxOpeningKit.ts`, `G/vfxOpeningMesh.ts` | a figure, the Core and flat kit pieces of the world in a low-poly idle pose packed into the client, shown before the first model has arrived (actor, unpacking of the packed meshes and palette pictures, the kit pieces, geometry and textures from the data) | nothing: Unreal has the models when the loading screen ends ("Not built" below) |

Not built: the kit-less muzzle and cast bursts and the shared Uplink rings (never reached: all ten figures have
kits), the unused particle shapes of `G/vfxShaders.ts` (Burst, Hex, Arcs, Chevron, Disc, Flash, FigureBurst),
`SummonSkins`, the low-poly placeholders shown before models load (`G/vfxOpening*`: Unreal has the models when
the loading screen ends), shader warm-up.

## 8. Checks
- Build with warnings as errors; `make_registries.py --check`; `make_fx_materials.py` compiles every `.ush`.
- Automation tests (`Cyberlane.Fx`): the runtime's motion, easing, slot choice, budget and light envelope against
  the numbers of section 5; for each kit, every beat of its sheet is registered.
- Stills per file: the beat played at a fixed place and time (`-CyberlaneFxTrial=<figure>.<beat>,<per second>`
  exists for this) at four moments of its life, beside the browser client's still of the same beat.
- Frame time: 40 beats per second of the kit's heaviest effect must stay within 0.5 ms of the empty scene.

## 9. Open
**Deliberate differences from the browser game.** The port improves what can look better while it
is carried over, and what was played as built but not as meant is built as meant. Where a sheet's `Unsettled`
section records one of these as "the code holds", this list holds instead.
- **Every piece of an effect appears.** Delays work as meant (5.2), so the pieces the browser dropped are drawn:
  VOLTY's bubbles on his death (0.3 s after it), the team light of SUDO's circle release, the pearl light of LUX's
  kill, the dash wakes and second dash lights of every kit at any wind-up. A delayed piece is not visible before
  its time.
- **An Uplink's start does not play the abort effect.** `uplinkStart` draws nothing unless a sheet gives it a
  recipe of its own; `uplinkBreak` is raised only when a channel is interrupted or its figure dies. No kit flashes
  red when a channel begins.
- **VOLTY's marks stand the right way up**: the lobbed can falls with its neck up, bubbles rise inside a rising
  mark, the bolt sticker reads upright. His effects thin out over bodies and team rings like every other kit's
  (24 % for sheets and 58 % for bolts over a figure, full on the open road), and the emblem's "refilled" state
  fills from empty to full over its pop-in instead of drawing as "full".
- **SUDO's spinner rings stay round**: where only a width was given to grow to, the height grows with it.
- **OPAL's ovals and mirror discs grow in both directions**, keeping their proportion, as her notes describe.
- **MAGPIE's cone shows its warning teeth** on the far edge during the wind-up (the warn mark of her slam, clipped
  to the sector), and her slam's warning ring closes onto the exact radius.
- **Kept as played, because it reads as a choice:** HUSH's door swing of 0.15 s; MAGPIE's ultimate playing the
  roar and its shape's beat; MVP's key standing beside her.
- The ultimate cut-in is the interface's (`UI.md`); its per-figure look is in each sheet.
- The protection rings of `ProgramFx.cpp` read about thirty kinds of status the view's `StatusKind` does not name;
  `view::Status::rules` carries the rules' own kind string for them.
- Camera kicks have cooldowns, and two more exist than section 4 lists (6.2 px / 175 ms with an own ultimate cast,
  5.5 px / 115 ms on a heavy personal contact): the full table is in `fx/shared.md`, which holds.
- Sound per beat is Audio's and comes from the view, not from here.
- `P.Facing` (5.3) is |N·V| of the pixel. Two looks of SUDO's volume shader want more than it gives: the column's
  `hEdge` (normal and view direction flattened to the ground plane) and its `front` (which side of the shell a
  pixel is on). Her sheet says what stands in for them.
- The spark pool (`CyberlaneFxSparks.h`) reports no count of live sparks, so step 5 of "A frame" passes 0 and
  the budget follows the meshes alone until it does.
- What the sheets mark as "code and its own comment disagree" (OPAL's ovals that only widen, HUSH's 0.15 s swing,
  MAGPIE's ultimate drawing two beats) is kept as the code does it, since that is what was played.
