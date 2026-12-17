# CyberlaneFigures: Operatives, units, structures

Conventions: `README.md` of this directory. Reference paths: `G/` = `packages/client/src/game/`. Tables:
`art/models/operatives/operatives_table.json`, `art/models/units_table.json`, `art/models/structures_table.json`.
Time is the display clock of the view (`Frame::now`, seconds); the rules tick 30 times a second.

## 1. What the module is
It draws every body of the frame from the delivered models: ten Operatives (model, skeleton, rig and clips from
Meshy 7 Ultra through Higgsfield, used as delivered), eight unit models, the structures. It owns how a body moves
on the screen: which clip plays, how clips blend, where a body faces, how it reacts to a hit, how it falls. It
raises the beats that depend on a clip's frame (a fist lands, a muzzle fires) for Fx and Audio.

It does not decide what a body does: that is `view::Entity::action` and the beats of `view::Event`. It reads no
rules. The numbers of this design are binding. Free: material response
under Unreal's light, the softness of shadows, secondary motion of cloth and hair beyond the spring numbers.

**What is not built again:** the figure shader and toon ramp (`figureShader.ts`, `toon.ts`, `heroRenderConfig.ts`,
`figureLighting.ts`), outline passes as inverted hulls, bone matrices baked into textures for instanced units
(`unitModels.ts`, `world/unitShader.ts`: Unreal's skeletal meshes with animation budget, or its own vertex animation
tools, section 6), the far meshes at 30 % of triangles (the delivered mesh with Unreal's LODs made at import),
`sharedSkeletons.ts`, `shownMatrices.ts`, the stencil tricks of `selfSilhouette.ts` (a custom depth-stencil outline
in post, same colour and width).

## 2. Import (text only): `Build/import_figures.py`
- Source: `art/models/operatives/<id>/<id>.glb` (ten), `art/models/field/units/*.glb` (eight),
  `art/world/gen/holdfast/{node,gate,core}.glb`, `art/world/gen/programs/pickup_*.glb`. Repacked by
  `Build/glb_for_unreal.py` (WebP to PNG), imported through Interchange as skeletal mesh, skeleton, physics asset
  off, one animation sequence per clip, into `/Game/Figures/<id>/`.
- **Every clip is proved** (`Build/remote.sh figures`, done 2026-11-24 for all 21 rigged models: the ten Operatives,
  eight units, node, gate and core; 266 clips). For each clip the script computes every joint's pose in the model's
  space from the GLB itself at ten times per second and compares it with what Unreal plays for the imported
  sequence, compressed as the game plays it. Tolerance 2 mm and 0.5 degrees; the worst of all clips is 0.9 mm
  (`wrecker_mech`) and 0.25 degrees (`scrap_hound`), the Operatives are within 0.2 mm. A joint a clip scales to
  nothing (VOLTY's can while it is put away) must arrive at nothing; its orientation is not compared there. A clip
  that differs is named with its worst joint and the run fails. The result per clip is in
  `Build/figures_catalogue.json` (`proof`), with the asset paths of mesh, further pieces, skeleton and sequences.
- **Two faults the proof and the import log found, both repaired in the import, the files untouched:**
  - The engine's "glTF sampler corrupt" (seven warnings) came from the Core's clip `destroyed`:
    38 of its samplers carry 194 values for 97 key times. All of them repeat one value (joints at rest), so
    `glb_for_unreal.py` gives each such sampler an accessor over the same bytes with one value per key time. No
    warning is left and the clip proves.
  - The importer bakes bone tracks at 30 per second. HUSH is keyed at 60, and two of his clips (`run`,
    `attack_ranged_3`) last 0.75 s, which is 22.5 frames at 30: they were stretched onto whole frames and ran up
    to 11 cm beside the delivered pose. The script imports through the engine's glTF pipelines with the bake rate
    set to 60 (every delivered clip is keyed at 30 or 60, so every key lands on a frame).
- A figure delivered in several skinned pieces arrives as several skeletal meshes on one skeleton (HALO 2, SUDO 16,
  HUSH and LUX 9): the body leads, the pieces follow its pose (`SetLeaderPoseComponent`). The importer's warning
  "Node [body] with a skinned mesh is not root" is glTF's own rule (a skinned mesh ignores its node's transform)
  and changes nothing here; the delivered models have no transform above their skinned nodes.
- Markers of the tables become `UCyberlaneMarkerNotify` events (`Public/CyberlaneMarkerNotify.h`, the marker's
  name in `Marker`) on the sequences (`fire`, `hit`, `cast`, `go`,
  `land`, `peak`, `down`, `snap`), so that the table stays the one source.
- Materials: the delivered maps on the project's glTF parent copies, plus the parameters `TeamColor`, `LedPower`,
  `HitFlash`, `Dim`, `Conceal` on a figure parent `M_Figure` built by `Build/make_materials.py` (the delivered
  emissive map is the LED mask: emissive = mask × `TeamColor` × `LedPower` × `LedCore`).

## 3. Files of the module
`Public/`:

| File | Purpose and declarations |
|---|---|
| `CyberlaneFiguresSubsystem.h` (exists, grows) | `UCyberlaneFiguresSubsystem::ApplyFrame(const view::Frame&)`; `bool Socket(view::EntityId, FName Socket, FTransform& Out) const` (world transform of a socket of a drawn body, for Fx); `bool Muzzle(view::EntityId, FVector& Out) const`; `FCyberlaneFigureBeats& Beats()` |
| `CyberlaneFigureBeats.h` | the clip-frame beats of this frame: `struct FCyberlaneFigureBeat { view::EntityId Entity; FName Marker; FVector Location; FVector Direction; int32 Combo; uint32 ActionSerial; }`, `TArray<FCyberlaneFigureBeat>` reset each frame; Fx and Audio read it after `ApplyFrame` |
| `CyberlaneFigureRegistry.h`, `CyberlaneUnitRegistry.h`, `CyberlaneStructureRegistry.h` (exist, grow) | entries below |
| `CyberlaneFigureTable.h` | the three tables as structs, read once from the JSON files (the import script copies them beside the imported figures; a packaged game ships them as loose files) (`FCyberlaneClipInfo { float Duration; bool bLoop; TMap<FName, float> Markers; float FadeIn; }`, `FCyberlaneFigureInfo`, `FCyberlaneUnitInfo`, `FCyberlaneStructureInfo`) |

Entries: `FCyberlaneFigureEntry { FString Mesh; float RunSpeed; float BarLift; float RecoilScale; float LedCore;
FName MuzzleSocket; FVector MuzzleOffset; FCyberlaneAttackSync Sync; TFunction<void(FCyberlaneFigureExtras&)>
Extras; }`, `FCyberlaneUnitEntry { FString Mesh; float Scale; float Lift; FLinearColor NeutralLed; }`,
`FCyberlaneStructureEntry { FString Mesh; float AuthoredRadius; float PitchMaxDegrees; float BarLift; }`.

`Private/`:

| File | Purpose | Reference |
|---|---|---|
| `Operatives/<Name>.cpp` × 10 (`Afk`, `Halo`, `Hush`, `Lux`, `Magpie`, `Mvp`, `Oma`, `Opal`, `Sudo`, `Volty`) | registers the figure with its numbers (section 4.9) | `operatives_table.json`, `G/basicAttackSync.ts`, `G/figureFx/*.ts` (muzzle) |
| `Units/<Name>.cpp` × 8 (`DroneMelee`, `DroneRanged`, `DroneSiege`, `ScrapHound`, `ScrubDisc`, `VendingMimic`, `WreckerMech`, `Relay`) | registers the unit model, its subtypes and scale (section 6) | `G/worldLibrary.ts:28-41`, `units_table.json` |
| `Structures/<Name>.cpp` × 3 (`Node`, `Gate`, `Core`) | registers the structure (section 7) | `structures_table.json` |
| `Anim/ClipDirector.{h,cpp}` (exists; the timing files are called from it) | which clip an Operative plays and at what time and weight | `G/figureAnim.ts` (ClipDirector) |
| `Anim/AttackTiming.{h,cpp}` | lines a basic attack's clip up with `Action::releaseAt` | `G/basicAttackSync.ts`, `G/sudoAttackSync.ts`, `G/figureAnim.ts` prepAttack |
| `Anim/CastTiming.{h,cpp}` | lines a cast's clip up with its release; dash coil | `G/figureAnim.ts` cast, dash; `G/omaTimingSync.ts` |
| `Anim/HitReaction.{h,cpp}` | additive flinch, procedural recoil, hit flash | `G/figureAnim.ts:617-639`, `G/figures.ts:926-943`, `G/hitFeedbackModel.ts` |
| `Anim/FallPose.{h,cpp}` | the death: clip time from the fall curve, the lying pose, LED power | `G/vfxElimination.ts`, `G/vfxFallPose.ts`, `G/vfxFallenBody.ts` |
| `Anim/Facing.{h,cpp}` | where a body faces and how fast it turns | `G/units.ts:675-687, 838-849` |
| `Anim/Gait.{h,cpp}` (exists) | how each model walks (measured from its file) and the pace that fits a body's speed (4.10) | `G/figureAnim.ts:842`, `G/unitAnim.ts:170` |
| `Anim/FootPlant.{h,cpp}`, `Anim/FootFrame.h` (exist) | standing feet hold the ground: pinned on the game thread, the legs bent in the pose (4.10) | none: the browser client let them slide |
| `Anim/SpringChains.{h,cpp}` (exists), `Anim/SudoSprings.{h,cpp}` (exists) | verlet chains for hair, tail, cloth; SUDO's chains and colliders, run after the mix (test `Cyberlane.Figures.Springs`) | `G/spring.ts`, `G/springColliders.ts` |
| `Anim/FigureAnimInstance.{h,cpp}` (exists) | the `UAnimInstance` that plays what the director chose (native, no animation blueprint asset) | `G/figures.ts` (mixer use) |
| `Bodies/Body.{h,cpp}` (exists), `Bodies/BodyLayers.cpp` (exists), `Data/FigureTable.cpp` (exists) | the spine: one drawn body of any kind, the layers that keep bodies in step with the frame, the model table ("The spine that stands", below) | `G/units.ts`, `G/figures.ts` |
| `Bodies/OperativeBody.{h,cpp}` | one Operative on the map: mesh, scale, ring, shadow, materials | `G/figures.ts`, `G/units.ts:670-716` |
| `Bodies/OperativeLayer.cpp` | creates, updates and removes Operative bodies from the frame | `G/units.ts` sync |
| `Bodies/UnitBody.{h,cpp}`, `Bodies/UnitLayer.cpp` | the same for Drones, neutrals, the Wrecker, the Relay, sensors | `G/units.ts`, `G/unitAnim.ts` |
| `Bodies/Corpses.cpp` | bodies that stay after a death, then fade and sink | `G/units.ts:575-601, 798-826` |
| `Bodies/StructureBody.{h,cpp}`, `Bodies/StructureLayer.cpp` | a structure: scale, aim and barrel pitch, state clips as layers (`Anim/StructureLayers`), lights; all of section 7 is its sheet | `G/structureModels.ts`, `G/structureDirector.ts`, `G/units.ts:946-1105` |
| `Look/TeamRing.cpp` | the ring on the ground under a body | `G/world/teamRing.ts` |
| `Look/Concealment.cpp` | how a concealed body looks | `G/concealLook.ts` |
| `Look/SelfOutline.cpp` | the own figure's outline where something covers it | `G/selfSilhouette.ts`, `G/figures.ts:803-890` |
| `Look/Decoy.cpp` | clones and decoys: hologram look and materialising | `G/units.ts:708-713` |
| `CyberlaneFiguresSubsystem.cpp` (exists) | calls the layers, owns the beats | |

**The spine that stands** and draws a real match (`Game.md`, section 8). The files of the table above are
added to it; they do not replace it.

| File | What it does now | What is added |
|---|---|---|
| `Public/CyberlaneFigureTable.h` (exists), `Private/Data/FigureTable.cpp` (exists) | every model's meshes, pieces, clips with markers and fade-ins, run speed, radius, read from `Content/Data/figures.json` (`Build/write_figure_data.py`) | the registrants' numbers (4.9) beside it |
| `Private/Anim/FigureAnimInstance.{h,cpp}` (exists) | blends up to four sequences by weight, each at its given time, natively (no blueprint, no graph); after the mix, turns and aim it runs the body's post-mix step (`SetPostMix`: SUDO's springs) | the additive flinch layer (4.5) |
| `Private/Anim/ClipDirector.{h,cpp}` (exists) | `CyberlaneOperativeClip`, `CyberlaneUnitClip`, `CyberlaneStructureClip`: the priorities of 4.2 without the own pre-coil, the dash coils, uplink depart and arrive, the fall curve; attacks and casts placed on the release as 4.3 and 4.4 say; `FCyberlaneClipDirector` blends as 4.2 says | `AttackTiming`, `CastTiming`, `FallPose`, `HitReaction` as files of their own, called from here |
| `Private/Anim/UplinkPose.{h,cpp}` (exists) | `FCyberlaneUplinkPoses`: the Uplink on the body beyond the channel's loop (4.2, rules 4 and 8): `uplink_depart` held at anticipation × its length and never backwards, `uplink_arrive` from the beat `Uplink::Arrive` until the clip ends or the body walks later than `land` + 0.08 s; asked before `CyberlaneOperativeClip`, gives way to Dead and Spawn; keeps per body what the frame does not say (when it arrived, how far its departure got). Test `Cyberlane.Figures.Uplink` | the figure beats `snap` and `land` (section 5) |
| `Private/Bodies/Body.{h,cpp}` (exists) | `FCyberlaneBody`: the model as imported (the lead and its pieces by leader pose), rim and ring in the team's colour (the own Operative's ring with the own accent, `SetOwn`: 4.8), turning at 14 per second, `Socket`; `SetLook` (a new side's rim, mark and ring on a standing body) and `Lamps` (the delivered lamps in a colour, blended from the one shown); binds the springs of a figure that has them (`Anim/SudoSprings`), afresh when shown again or moved more than 2 m | `OperativeBody`, `UnitBody`, `StructureBody` build on it (LED pulse, concealment, aim bones, lights) |
| `Private/Bodies/BodyLayers.cpp` (exists) | `ApplyFrame`: a body per Operative, Drone, neutral and structure of the frame, created, placed, played, dropped (what the viewer's team does not see is not in the frame and so not drawn); the fallen lie until `action.endsAt` and go into the ground over their last 0.8 s; a `Damage` beat pushes the body 0.10 m from the attacker and flares its rim (envelope of 4.5); the Relay shows its holder (`Objective::owner`, public) in its rim, its mark and its lamps (blend 0.38 s, section 6), and stands where the team does not see it from its objective, as the browser's stand-in did (`game.ts:2466-2472`; not picked); a structure not `Up` plays `destroyed` (a Gate `shutdown`) and holds; a structure turns its bone `aim` to `Structure::aim` at 6 per second and carries a point light in its team's colour (Node and Gate 260 cd, 12 m; Core 190 cd, 18 m; at 0.92 of its height; out over 1 s when it falls); the pick list | splits into `OperativeLayer`, `UnitLayer`, `StructureLayer`, `Corpses` when they grow |
| `Private/Staging/StagedFigures.cpp` (exists) | the staging for stills from a scene file, unchanged beside the live path | |

Declarations (fixed; each of these headers declares exactly this):

```cpp
// Anim/FigureAnimInstance.h
struct FCyberlaneClipTrack { UAnimSequence* Sequence; float Time; float Weight; };
UCLASS() class UCyberlaneFigureAnimInstance : public UAnimInstance {
  void SetTracks(const TArray<FCyberlaneClipTrack>&);            const TArray<FCyberlaneClipTrack>& GetTracks() const;
  void SetAim(FName Bone, float YawRadians);                     // a bone turned about the model's up axis on top of the clips
};
// Anim/ClipDirector.h
struct FCyberlaneClipWish { FName Clip; uint32 Serial; bool bTimed; float Time; float Rate; };
using FCyberlaneClipLength = TFunctionRef<float(FName)>;
FCyberlaneClipWish CyberlaneOperativeClip(const FCyberlaneModelInfo&, const cl::view::Entity&, double Now, FCyberlaneClipLength);
FCyberlaneClipWish CyberlaneUnitClip(const FCyberlaneModelInfo&, const cl::view::Entity&, double Now, FCyberlaneClipLength);
FCyberlaneClipWish CyberlaneStructureClip(const FCyberlaneModelInfo&, const cl::view::Structure&, double Now, double DownSince, FCyberlaneClipLength);
class FCyberlaneClipDirector { void Update(const FCyberlaneModelInfo&, const FCyberlaneClipWish&, float DeltaSeconds, TFunctionRef<UAnimSequence*(FName)> Sequence, TArray<FCyberlaneClipTrack>& Out); FName Current() const; };
// Bodies/Body.h
struct FCyberlaneBodyLook { FLinearColor Team; float RimStrength; float RingRadius; };
class FCyberlaneBody {
  FCyberlaneBody(UWorld&, const FCyberlaneModelInfo&, float Scale, const FCyberlaneBodyLook&, TFunctionRef<UObject*(const FString&)> Load);
  bool IsValid() const;  const FCyberlaneModelInfo& Model() const;
  void Place(const FVector& Ground, const cl::view::Vec2& Facing, float DeltaSeconds);
  void Play(const FCyberlaneClipWish&, float DeltaSeconds, TFunctionRef<UAnimSequence*(FName)> Sequence);
  void SetShown(bool);  void SetGone(float Share);  void Hit(const cl::view::Vec2& From, bool bHeavy);
  void Aim(FName Bone, float YawRadians);  void Light(const FLinearColor&, float Candela, float HeightMetres, float RangeMetres);
  bool Socket(FName, FTransform& Out) const;
};
// Public/CyberlaneFiguresSubsystem.h, beside ApplyFrame and Stage
bool Socket(cl::view::EntityId, FName, FTransform& Out) const;
bool Pick(const FVector2D& MapPoint, cl::view::EntityId& OutId, cl::view::Relation& OutRelation) const;
bool Nearest(int32 What, const FVector2D& MapPoint, FVector2D& OutAt, int32& OutId) const;
void Preload(int32 What, FName Name);   // 0 Operative by figure id, 1 unit by subtype, 2 structure by kind
UObject* Asset(const FString& Path);   UAnimSequence* Sequence(const FCyberlaneModelInfo&, FName Clip);

// ---- the further files; each is called from the place named
// Anim/AttackTiming.h (4.3): called by CyberlaneOperativeClip for ActionKind::Attack
// FCyberlaneAttackSync is declared once, in Public/CyberlaneFigureRegistry.h (defaults 0.2, 0.25, 0.2, 0.25, 0); AttackTiming.h includes it
struct FCyberlaneAttackPlay { FName Clip; double StartAt; float Rate; double MarkerAt; };
FCyberlaneAttackPlay CyberlanePlanAttack(const FCyberlaneModelInfo&, const FCyberlaneAttackSync&, const cl::view::Action&, double Now, const FCyberlaneAttackPlay* Prepared);
// Anim/CastTiming.h (4.4): called by CyberlaneOperativeClip for Cast and Dash
struct FCyberlaneCastPlay { FName Clip; float Time; float Rate; bool bEnded; };
FCyberlaneCastPlay CyberlanePlanCast(const FCyberlaneModelInfo&, FName Figure, const cl::view::Action&, float Speed, double Now);
// Anim/HitReaction.h (4.5): owned by FCyberlaneBody, replaces the recoil inside Body::Place
struct FCyberlaneHitPose { FVector RootPush; FRotator Spine, Chest, Head; float FlinchWeight; float FlinchTime; float Flash; };
class FCyberlaneHitReaction { void Hit(const cl::view::Damage&, FVector2D From, double Now, bool bReducedMotion); void Clear(); FCyberlaneHitPose Pose(double Now, float RecoilScale, FName PlayingClip) const; };
// From: the vector from the body to what hit it, in map metres (attacker's place, or Damage::pos of an unseen one, minus the body's place)
// Anim/FallPose.h (4.7): called by CyberlaneOperativeClip for ActionKind::Dead
float CyberlaneFallClipTime(float SecondsSinceDeath, float DownMarker, float ClipLength);
float CyberlaneFallLedPower(float SecondsSinceDeath);
struct FCyberlaneJointTurn { FName Bone; FQuat Turn; };   // Anim/JointTurn.h: a joint turned in its own space on top of clips and layers
void CyberlaneFallTurns(float SecondsSinceDeath, TArray<FCyberlaneJointTurn>& Out);   // the drawn fall, for FCyberlaneBody::Turns
// Anim/Facing.h (4.6): called by FCyberlaneBody::Place. Changed on 2026-11-24 (the first form could not carry 4.6):
// the caller chooses target and rate; a rate of 0 or less snaps; the body keeps `ReleaseFacingUntil` itself
float CyberlaneTurnRate(FName Figure, bool bUplink);   // 14; during an Uplink 5.5 for halo, 6 for oma
float CyberlaneTurnYaw(float YawDegrees, float TargetDegrees, float DeltaSeconds, float TurnRate);
// Anim/SpringChains.h (4.8): bound by FCyberlaneBody (Anim/SudoSprings.h), run through the anim instance after the mix
struct FCyberlaneSpringChain { TArray<FName> Bones; float Stiffness, Drag, Gravity, Radius, SwingLimit; bool bFollowAnimatedPath; float MaxJointBend; };
struct FCyberlaneSpringCollider { FName Bone; FVector Offset; float Radius; };
class FCyberlaneSpringChains { void Setup(const TArray<FCyberlaneSpringChain>&, const TArray<FCyberlaneSpringCollider>&); void Step(const TArray<FTransform>& BonesInComponent, float DeltaSeconds, TMap<FName, FQuat>& OutLocalTurns); void Reset(); };
// Bodies/OperativeBody.h, Bodies/UnitBody.h, Bodies/StructureBody.h: each `class FCyberlane<Kind>Body : public FCyberlaneBody`
// with one function `void Apply(const cl::view::Entity&` (or `Structure&`)`, const cl::view::Frame&, double Now, float DeltaSeconds)`
// that does for its kind what BodyLayers.cpp does inline today (4.8, 6, 7); BodyLayers.cpp then only creates, calls Apply and drops.
```

Not drawn yet by the spine: projectiles and pickups (Fx), bars (UI), `Entity::presence` as a fade (it shows or
hides), decoys, the figure beats.

## 4. Operatives: fixed behaviour

### 4.1 Clips (`operatives_table.json`, shared by all ten; 19 slots)
| Clip | Seconds | Loop | Markers (s) | Fade-in (s) |
|---|---|---|---|---|
| `idle` | 1.867 | yes | | 0.2 |
| `run` | 0.7 | yes | authored for 4.302 m/s | 0.15 |
| `attack_ranged` | 0.667 | | `fire` 0.2 | 0.05 |
| `attack_melee` | 1.0 | | `hit` 0.25 | 0.05 |
| `cast_point`, `cast_line`, `cast_cone`, `cast_target`, `cast_self` | 0.867, 0.867, 0.833, 0.8, 0.9 | | `cast` 0.34, 0.32, 0.30, 0.28, 0.5 | 0.05 (`cast_self` 0.06) |
| `channel` | 1.6 | yes | | 0.18 |
| `dash` | 0.467 | | `go` 0.06, `land` 0.3 | 0.04 |
| `hit` | 0.6 | | `peak` 0.3 | additive only |
| `stun` | 1.2 | yes | | 0.08 |
| `death` | 2.2 | | `down` 1.2 | 0.1 |
| `respawn` | 1.833 | | | 0 (hard cut) |
| `uplink` | 1.6 | yes | | 0.16 |
| `uplink_depart` | 0.467 | | `snap` 0.18 | 0.08 |
| `uplink_arrive` | 0.7 | | `land` 0.14 | 0.04 |
| `victory` | 2.1 | | | 0.25 |

Per figure: `idle` lasts 5.6 s for sudo, hush and opal, 6.0 for lux, 4.0 for volty; volty also `run` 0.5,
`attack_ranged` 0.7, `attack_melee` 0.8. The attack clips' lengths are the delivered clips' own (all ten figures);
attack variants are the delivered clips `attack_<kind>_2` … `_5` (every figure has `attack_melee_2`,
`attack_ranged_2`, `attack_ranged_3`). Fallback markers when a clip carries none: attack 0.2 s, cast 0.4 × its length.
There is no pose for rooted, no pose of its own for airborne (it uses `stun`), no defeat clip, no root motion:
clips play in place and the position is the view's.

### 4.2 `Anim/ClipDirector`: which clip plays
```cpp
struct FCyberlaneClipTrack { FName Clip; float Time; float Weight; float Rate; };
class FCyberlaneClipDirector {
public:
  explicit FCyberlaneClipDirector(const FCyberlaneFigureInfo& Info);
  /** Once per frame. Fills up to four tracks whose weights sum to 1, and the additive flinch. */
  void Update(const cl::view::Entity& Body, double Now, float DeltaSeconds, TArray<FCyberlaneClipTrack>& Out);
  /** Markers that were crossed this frame (name, action serial). */
  const TArray<TPair<FName, uint32>>& Crossed() const;
};
```
From `Entity::action` and `Entity::speed`, in this order of priority (the first that applies wins):
1. **Speed classes.** Moving: 0.35 < speed < 45 m/s. Fast: 11 < speed < 45 m/s. At 45 m/s and above the body
   jumped (no locomotion).
2. **Dead** (`ActionKind::Dead`): the `death` clip at the time the fall curve gives (4.7); a body first seen dead
   is shown at the clip's end.
3. **Spawn**: `respawn`, hard cut in; walking cuts it. A second spawn within 1 s is ignored.
4. **Uplink arrival** (beat `Uplink::Arrive`): `uplink_arrive`; ends with the clip, or when moving later than
   `land` + 0.08 s.
5. **Victory**: `victory`, held at its end.
6. **Stunned or Displaced**: `stun` looped; cancels a one-shot in progress.
7. **Dash** (`ActionKind::Dash`, or fast without one): while fast the clip's time is min(`land`, time since the dash
   began at `go`); once slow it runs on from `land`; it ends when the body moves again normally or has been slow for
   0.167 s (the clip's length minus `land`).
8. **Channel**: `channel` looped. **Uplink**: `uplink` looped at rate 1 + 0.55 × `action.progress`; when
   `action.anticipation` exceeds 0.01, `uplink_depart` is scrubbed to anticipation × its length and never runs
   backwards.
9. **Attack or Cast**: the one-shot the timing files set (4.3, 4.4), until its end; walking cuts it 0.11 s after its
   marker.
10. **Run**: rate by the measured gait (4.10; the browser's rule min(2.6, speed / max(0.5, the figure's run
    speed)) holds only for a model without measured legs), accumulated as a phase so that the pace
    never jumps.
11. **Idle.**

Blending: when the clip changes, every other track fades out at 1 / (fade-in of the new clip) while the new one
fades in over its fade-in; a fade-in of 0 clears all tracks at once; weights are normalised to sum to 1; at most
four tracks; the frame's step is capped at 0.25 s.

### 4.3 `Anim/AttackTiming`: basic attacks
```cpp
// FCyberlaneAttackSync: Public/CyberlaneFigureRegistry.h, declared there only
struct FCyberlaneAttackPlay { FName Clip; double StartAt; float Rate; double MarkerAt; };
FCyberlaneAttackPlay CyberlanePlanAttack(const FCyberlaneFigureInfo&, const FCyberlaneAttackSync&,
                                         const cl::view::Action&, double Now, const FCyberlaneAttackPlay* Prepared);
```
- Melee or ranged: melee when `action.reach` ≤ 1.2 m (edge to edge); with no visible target, ranged.
- Variant: `action.combo` picks the delivered variant in order (0 = the base clip, wrapping at the number of
  variants).
- The clip is placed so that its marker (`hit` for melee, `fire` for ranged) falls on `action.releaseAt`.
- Others' attacks (the action starts at its beat): the clip starts 0.03 s before its marker's place, at rate 1, so
  the marker lands 30 ms after the beat.
- The own Operative (the action is known before its release): a pre-coil may start when the release is 0.03 to
  0.22 s away and never interrupts an action before its marker + 0.14 s; rate = marker / time left, clamped to
  0.5–2.2; while it runs it is retimed every frame to the release (rate clamped 0.25–3.0) once the time left is at
  most the figure's wind-up lead (table in 4.9); an attack adopts a prepared clip if its marker is within 0.08 s.
  Three rules that are easy to break here:
  (a) a clip that started at its beat keeps its place when it comes back as `Prepared` (its marker stands 0.03 s
  after the release on purpose; it is not moved onto the release a frame later);
  (b) retiming never moves the clip's time of the moment: `StartAt = Now − Position / Rate` with the new rate,
  also at the clamps, and no retiming once the marker is reached;
  (c) "this coil is running" (`Prepared` plays the same clip and `Now` is before its marker) decides the
  retime; the 0.08 s are for the adoption at the release only, so a release that moves by more than that mid
  wind-up still retimes the running coil.
- The attack clip is never scaled to the attack's cooldown.
- When the marker is crossed the director reports it; `OperativeBody` raises the figure beat `fire` or `hit` with
  the muzzle's place and the direction to the target.

### 4.4 `Anim/CastTiming`: casts and dashes
- Clip by `action.shape`: Line → `cast_line`, Cone → `cast_cone`, Circle → `cast_point`, Target → `cast_target`,
  Move → `dash`, Self and None → `cast_self`.
- With wind-up w = `releaseAt − startedAt` and marker m: if w ≤ m the clip starts at time m − w; otherwise its rate
  is max(0.35, m / w) and it holds its first frame until it must start. It ends at release + (length − m).
- A dash by a Program: frame 0 is held until the release, then `go` to `land`. HALO and OMA coil instead: the clip
  runs 0 → `go` across the wind-up; HALO creeps on to `go` + 0.06 at 0.22 × speed (gives up after 0.45 s, or 0.15 s
  once moving); OMA holds at `go` and always plays the whole `go` → `land` leap (gives up after 0.22 s).
- OMA's casts are retimed every frame to the release (rate clamped 0.25–2.6 at the start, 0.25–3.0 after).
- A `PredictionRetracted` beat for the action's serial ends the one-shot at once (fade to what applies).

### 4.5 `Anim/HitReaction`
On a `Damage` beat on a drawn Operative (not while reduced motion is set: then nothing of this):
- Flash and recoil follow every hit. Only the flinch is throttled, to one per 0.22 s, which a `heavy` hit passes
  unless the last flinch was from a heavy hit too (`figureAnim.ts:614-622`). A `lethal` hit and a hit on a dead
  body give no reaction: the fall is the reaction (`FCyberlaneHitReaction::Clear` at the death).
- The hit's direction: the caller hands `Hit` the vector from the body to what hit it (map metres); the push goes
  the other way.
- **Additive flinch**: the `hit` clip on the upper body (spine, chest, upper chest, neck, head, shoulders, arms,
  hands), additive against its first frame; weight 0.96 × min(1, since / 0.04) × (1 − smoothstep(0.36, 0.6, time));
  a heavy hit of priority Personal or Danger holds at the peak (0.3 s) for 0.05 s; not while `stun`, `dash` or
  `respawn` plays.
- **Recoil**: envelope 0.45 → 1 over 28 ms, then (1 − t)² to 0.22 s; root pushed back 0.10 m × r along the hit's
  direction; spine rotated (−0.26, 0.14, −0.08) rad × r, chest (−0.20, 0.08, 0) × r, head (−0.22, −0.10, 0.06) × r,
  with r = envelope × the figure's recoil scale (4.9).
- **Flash**: material parameter `HitFlash` = (1 − since / 0.155)².

### 4.6 `Anim/Facing`
Yaw follows the travel direction (`Entity::travel`) by `yaw += difference × min(1, dt × 14)` (an exponential
approach, not a fixed turn speed); during an Uplink the factor is 5.5 for HALO and 6 for OMA. An attack or cast
snaps the body to its target (`action.aim`) at once and blocks travel-based turning for 0.14 s. The own Operative
faces `Entity::facing` as given.
`CyberlaneTurnYaw` only closes a share of the difference at the rate it is given; the body chooses: the travel
direction at `CyberlaneTurnRate(figure, uplink)`, or the aim with a snap (rate 0) from the release of an attack or
cast until `ReleaseFacingUntil` = release + 0.14 s, a member of the body.

### 4.7 `Anim/FallPose` and `Bodies/Corpses`
- Death clip time = `down` × fall + (length − `down`) × settle, where over the seconds since the death:
  swing = progress across 0.070–0.165 s, landing = progress across 0.19–0.28 s, fall = 0.27 + 0.43 × swing +
  0.30 × landing², settle = progress across 0.28–0.46 s. The whole clip is therefore over after 0.46 s and holds.
  A clip without a `down` marker (0 or less, or beyond its length) takes the delivered share, 1.2 of 2.2 s.
- LED power while dead: 1 → 0.38 across 0.045–0.125 s, then → 0 across 0.19–0.32 s; while respawning 0 → 1 as a
  smoothstep over 0.6 s; otherwise 1.
- On the death the body loses its ring and outline, lies with the procedural fall pose on top of the clip
  (`CyberlaneFallTurns`, written in `Anim/FallPose.cpp` with the numbers of `G/vfxFallPose.ts:6-14`: seven joints,
  each turned in its own space by its recoil × contact, then its swing × sweep, contact = 1 − progress across
  0.070–0.15 s, sweep = progress across 0.070–0.165 s × (1 − progress across 0.22–0.36 s); the turns go to the
  anim instance through `FCyberlaneBody::Turns`), and is removed 3.4 s after the death (2.2 + 1.2).
- Units: the corpse holds for the death clip's length (Wrecker × 0.72), then fades over 0.35 s (Drones), 0.65 s
  (Wrecker) or 0.25 s (others) while sinking 0.42 m (Wrecker 2.4 m); Drones shrink with the fade, the Wrecker to
  0.35, others to 0.65. The Wrecker falls away from the nearest Operative, turning over 0.58 s, and its ground
  impact is a figure beat `down` at 0.68 × the clip, 1.45 m ahead.

### 4.8 `Bodies/OperativeBody`, `Look/*`
- **Scale**: the delivered model is in metres and is not scaled by the table's height. The Chassis Augment scales
  it: scale = max(1, `Entity::radius` / 0.5), so 1.0 to 2.5; uniformly for body, ring and outline.
- **Team colour**: `TeamColor` = A 0xff4f9a, B 0xd8f53a, neutral 0xe9edf4 by the entity's team (the figures show
  their side, not the relation); `LedCore` per figure (default 0.68). All figures except volty and oma pulse their
  LEDs: × 1.48 while in an Uplink, cast or attack, else × (1 + 0.10 · sin(2.6 t)), approached at 12 per second.
- **Ring** (`Look/TeamRing.cpp`): a 2.2 m quad at 0.03 m; line at radius 0.8, width 0.045 (the own: 0.06), a soft
  wash inside and a halo; team colour, the line × 1.75 so that it glows; the own figure also carries a segmented
  ring at radius 0.98 in (0.25, 1.0, 0.91). While concealed: 16 dashes and the wash × (1 − 0.7 c). `Ring::hovered`
  adds a ring at radius + 0.35: white for allies, 0xff4040 when attackable, grey otherwise.
- **Contact shadow** under the body: Unreal's own (the hand-made 1.16 m blob is not built).
- **Concealment** (`Look/Concealment.cpp`), c = `Entity::concealed`: body alpha = mix(1, clamp(0.38 + 0.42 F +
  0.08 S), c) with F = Fresnel² and S = 0.5 + 0.5 · sin(7 · height − 2.6 t); tint towards 0xa9bcff.
- **Own outline** (`Look/SelfOutline.cpp`): only where something stands between the camera and the own figure,
  1.65 px wide, colour (0.17, 0.78, 0.69) at 0.78.
- **Decoy** (`Look/Decoy.cpp`, `Entity::decoy`): the source's figure as a hologram; materialises over 0.24 s:
  height scale = max(0.1, 1 − (1 − u)³), width scale = 0.84 + 0.16 × height scale.
- **Sockets**: the delivered sockets by name (`socket_ground`, `socket_head_top`, `socket_back`, `socket_tail`,
  `socket_shoulder_l`, `socket_hand_l`, `socket_hand_r`; oma only ground, head top and hands; lux
  `socket_applicator_tip`, `socket_pip_lens`; hush `socket_emitter`; afk `socket_muzzle`, `socket_screen`); a
  missing socket falls back to `socket_hand_r`.
- **Springs** (`Anim/SpringChains`): only SUDO has chains (20, with 13 colliders); numbers in 4.9. Per substep of
  1/60 s (frame step capped at 0.1 s): k = min(1, stiffness × dt × 60) (keyed bones use the keyed stiffness, default
  0.8), velocity = (tail − previous) × (1 − drag), gravity term g × 9.81 × dt², swing limit 1.0 rad by default,
  three passes of collider push-out testing the points at 0.35 and 0.70 along a segment and its tip, floor clamp at
  the bone's radius; reset after the body was not drawn or jumped more than 2 m.
- **Lifetime**: a body exists while its entity is in the frame (`Entity::presence` fades it at the edges of sight);
  bodies are pooled per figure.

### 4.9 The ten registrants (`Operatives/<Name>.cpp`)
| Figure | Run speed m/s | Bar lift | Recoil scale | Fire / hit marker s | Wind-up lead ranged / melee s | Trail lead s | Muzzle |
|---|---|---|---|---|---|---|---|
| afk | 2.92 | 0.3 | 0.42 | 0.2 / 0.25 | 0.17 / 0.21 | | `socket_muzzle` |
| halo | 4.2 | | 0.5 | 0.2 / 0.25 | 0.2 / 0.25 | 0.085 | `socket_hand_r` |
| hush | 5.0 | 0.54 | 0.45 | 0.20 / 0.25 | 0.20 / 0.25 | 0.10 | `socket_emitter` + (0, 0, 0.04) |
| lux | 4.3 | | 0.34 | 0.2 / 0.22 | 0.200 / 0.220 | 0.105 (melee only) | `socket_hand_r` |
| magpie | 4.05 | 0 | 0.42 | 0.2 / 0.25 | 0.2 / 0.25 | 0.1 | `socket_hand_r` |
| mvp | 4.2 | | 1 | 0.2 / 0.25 | 0.175 / 0.25 | | `socket_hand_r` |
| oma | 1.66 | | 0.12 | 0.20 / 0.22 | 0.175 / 0.22 | | `cane_tip` |
| opal | 4.36 | 0.42 | 0.34 | 0.2 / 0.25 | 0.195 / 0.215 | | `socket_hand_r` + (0, 0, 0.16) |
| sudo | 4.4 | 1.24 | 0.5 | 0.2 / 0.20 | 0.175 / 0.200 | 0.085 | `spring_tail_end` |
| volty | 4.79 | 0.46 | 1 | 0.24 / 0.26 | 0.22 / 0.22 | | `socket_hand_r` + (0, 0, 0.30) |

Muzzle offsets are in the model's axes (x, up, front). SUDO's extras: ten helper bones at half their parent
joint's rotation; a tail spinner turning about the axis (0, 0.1961, −0.9806) at 9.5 rad/s during an Uplink, 14
during a cast or attack, 2.6 otherwise; spring chains: tail 17 bones (stiffness 0.36, drag 0.36, gravity 0.10,
keyed stiffness 5.4, follows the animated path, joint bend at most 1.15 rad), hair left and right 4 bones (0.20,
0.30, 0.30), three bangs 2 bones (stiffness 0.55), locks 2 bones (0.42), ears 2 bones (0.70), hood 2 bones (0.35),
lanyard (0.20, gravity 0.45, collides with the chest), eight skirt panels (0.4, 0.45, 0.12, keyed 0.5, collide with
the thighs). Chains named `hair…` use no colliders unless they name some.

### 4.10 Walking fits the movement (`Anim/Gait`, `Anim/FootPlant`; Operatives and units)
A walk clip plays in place; the position is the view's. The feet hold the ground when the standing foot travels
back under the body exactly as fast as the body moves on. The tables' speeds do not say that of the delivered
clips (the clips plant at 0.26 to 1.07 times the `runSpeed` of `operatives_table.json`), and one rate cannot serve a body that the rules move at 2.5, 5 and
10 m/s. So the walk is fitted in three steps, none of which changes a clip:

- **Measured gait** (`Build/measure_stride.py --all` writes `Build/figures_gait.json`, carried into
  `figures.json` as `gait`): from each delivered GLB the legs (upper, lower, foot below the joint that carries
  them), every stretch of the walk clip in which a foot stands (within 1.4 % of the model's height + 4 mm of its
  floor, travelling backwards), where the foot joint is as it comes down and lifts, the planted speed (ground
  covered by standing feet over their standing time) and the reach (how far the stride can be scaled before a leg
  is bent to 0.97 of its length with the body let down by 0.10 leg lengths, so that a knee never locks).
- **Pace** (`CyberlanePace`): wanted = speed / (planted speed × the body's scale). Stride = wanted^0.65 clamped
  to 0.12 … reach; rate = wanted / stride clamped to 0.45 … 3.0; the stride takes what a bound leaves. What both
  at their bounds cannot carry is flown: the foot stands for the share rate × stride / wanted (at least 0.3) of
  each stance, in its middle, and is carried up to 0.14 leg lengths × (1 − share) above the ground before and
  after. So rate × stride × planted × scale / share is the body's speed at every moment.
- **Planted feet** (`FCyberlaneFootPlant` per body on the game thread, `CyberlanePlantFeet` in the pose's
  evaluation): a foot that comes down is pinned to its spot of the street (Unreal world) at the front end of the
  scaled stance and stays there until the clip's time lifts it; the stance runs on a straight line, so the foot
  travels evenly. The stride lies along the body's travel direction seen from the body (it follows at 6 per
  second, at most 5 rad/s, so that through a quick turn of the body the stride stays under it), so a body that faces its target and walks elsewhere steps where it goes. A pinned foot keeps its
  spot wherever the leg reaches it, also when the clip is not where the body is (a start, a turn); further than
  1.05 halves of the longest stride from its stance's middle it lifts early and is carried for the rest of that
  stance (the body sped up in mid-step, or jumped): a foot in the air does not slide. A lifted foot swings as the
  clip swings it, the stride scaled about the stance's centre; what it was off the clip's place fades at 16 per
  second × rate. As the walk comes into the blend (a start), a foot the clip has standing is pinned where the
  pose before had it (the idle's place) and held in full, not by the clip's weight; as the walk leaves the blend
  (a stop) the feet go to the idle's places by the weight.
  **The frame it is drawn in:** the match's frame is applied before the meshes evaluate (Game.md 4), so the pose
  made from a frame's feet is drawn in that frame with that frame's transform; the feet are placed for it. (Until
  2026-11-24 the meshes evaluated first and the feet were placed one step ahead; that lead is gone.) The pose
  read back from the mesh is the frame before's, drawn with the transform of then.
  In the pose: the carrying joint is let down as far as the furthest foot needs (at most 0.10 leg lengths), then
  each leg is bent by a two-bone solve that keeps the knee's side; the foot joint keeps the clip's height and
  rotation. All of it by the walk clip's weight in the blend, so idle, attacks and casts are untouched.

Checks: `Cyberlane.Figures.Gait.*` (the equation of the pace; a standing foot is drawn on its spot through
speeding up, a slow, a turn and a sprint, off it only in the frames in which the body changes its speed or its
way; every model's gait is there). The probe
`-CyberlaneGaitProbe` logs every walking body's feet, from which the slide of standing feet in a run of the game
is measured; `-CyberlaneGaitOff` walks as before for a comparison.

## 5. The figure beats (`CyberlaneFigureBeats.h`)
Raised when a playing clip crosses a marker: `fire` (ranged attack: muzzle place, direction to the target), `hit`
(melee), `cast` (the cast's release as the body shows it), `go` and `land` (dash), `down` (a body reaches the
ground), `snap` and `land` of the Uplink clips. They carry the action's serial, so that Fx can pair them with the
view's beats. The view's beats say when the rules act; the figure beats say when the body shows it. For the own
Operative the two are lined up by 4.3 and 4.4; for others the body trails the beat by 30 ms.

## 6. Units (`Units/*.cpp`, `Bodies/UnitBody`, `Bodies/UnitLayer.cpp`)
| Subtype | Model | Scale | Lift |
|---|---|---|---|
| melee | `drone_melee` | 1.15 | |
| ranged | `drone_ranged` | 1.32 | |
| siege | `drone_siege` | 1.0 | |
| strays | `drone_melee` | 1.18 | |
| discs | `scrub_disc` | 1.28 | |
| hounds | `scrap_hound` | 1.35 | |
| vendor | `vending_mimic` | 0.95 | |
| wrecker (neutral) | `wrecker_mech` | 1.3 | |
| wrecker (a team's mech) | `wrecker_mech` | 1.02 | |
| sensor | `scrub_disc` | 0.85 | 0.95 m |
| relay | `relay` | min(1, radius / 1.5063) | 0.16 m |

- LEDs: team units in their team's colour; neutrals 0xdcefff; the neutral Wrecker 0xffa812; on a Relay capture the
  colour blends over 0.38 s.
- Clip lengths (idle / move / attack with its `hit` marker / death, seconds; the speed the move clip was authored
  for): drone_melee 2.0 / 0.6 / 0.9 at 0.32 / 1.3, 1.6 m/s; drone_ranged 3.0 / 0.45 / 1.0 at 0.2 / 1.5, 1.6;
  drone_siege 3.0 / 0.55 / 1.6 at 0.3 / 1.5, 1.6; scrap_hound 3.0 / 0.383 / 1.0 at 0.42 / 1.5, 2.4; vending_mimic
  2.2 / 0.72 / 0.95 at 0.4 / 1.3, 1.5; wrecker_mech 4.0 / 0.667 / 1.8 at 0.8 / 2.0, 1.4; scrub_disc 2.0 / 1.0 /
  0.9 at 0.45 / 1.4, 2.2; the Relay has no death clip and leaves no corpse.
- Choice: move above 0.3 m/s at the rate of the measured gait with the model's scale (4.10; the disc and the
  vendor, which have no measured legs, at speed / authored speed clamped to 0.5–2.6); blends 0.12 s, into an attack
  0.08 s, into death 0.1 s; an attack's `hit` marker lands on the release (it adopts a clip started in anticipation
  within 0.12 s; while a unit stands and attacks, the next attack is pre-started one attack period later within a
  0.4 s window); idle starts at a phase of (id × 0.37) mod 3 s so that a wave does not move as one; Drones sway
  sideways by 0.075 m × sin while moving; LEDs go off between 30 % and 80 % of the death clip.
- The Wrecker's slam: prepared 0.25 s ahead (at least 0.14), slam time = clamp(hit − 1.35 × lead, 0.14, 0.48), rate
  clamped 0.6–3.5, held up to 0.55 s; it lands on the `Damage` beat; while its attack clip is within 0.8 ± 0.25 s it
  strides towards its victim.
- **How many are drawn**: the browser client baked bone matrices into a texture to instance its waves. Decided
  here: plain skeletal mesh components with Unreal's animation budget allocator and update-rate optimisation first,
  and a measurement before anything cleverer is built (the proof scene's frame takes 4.6 ms without any body in
  it; what the waves of a full match cost is not measured yet). If a staged eight-player fight with four waves
  does not hold the frame time, the units move to Unreal's vertex animation textures, built by script; nothing
  above changes.

## 7. Structures (`Structures/*.cpp`, `Bodies/StructureBody`, `Bodies/StructureLayer.cpp`)
- Scale = min(1, rules radius / (authored radius + 0.001)): Node 1.5 / 1.36 → 1.0, Gate 2 / 3.303 → 0.605, Core
  3 / 4.205 → 0.713. Placed at the structure's position on the floor, yaw 0.
- Clips: Node idle 4.0 (loop), attack 1.2 (marker 0.45), damaged 1.4, destroyed 2.6; Gate idle 5.0, attack 1.4
  (0.3), damaged 1.4, shutdown 1.8, reboot 1.7 (no destroyed clip); Core idle 6.0, attack 1.2 (0.3), open 1.7,
  close 1.4, damaged 1.4, destroyed 3.2.
- States from `view::Structure`: below 50 % integrity the `damaged` clip plays once and holds (its weight comes in
  over 0.22 s). Destroyed (Node, Core): `destroyed` alone, LEDs fading between 10 % and 45 % of it. Gate down:
  `shutdown` on the damaged end pose, LEDs off across 10–70 %, the sequenced lights pulsing 0.55 ± 0.45 at 0.8 Hz,
  the level light showing half the recharge progress; back online: `reboot`, LEDs on over its second half. Core
  protected: core light 0.12; vulnerable: `open`, core light 0.12 → 1 from 0.2 s to the clip's end; protected again:
  `close`. A state already under way when the structure is first seen is shown at its end.
- Aim: the aim bone turns at a constant 5 rad/s towards `Structure::aim`; at rest it looks down its lane (± 90
  degrees); the barrel's pitch eases at 8 per second to atan2(muzzle height × scale − 0.6, distance), at most 20
  (Node), 32 (Gate), 30 (Core) degrees, and decays at 2 per second when the structure is not up. Structures with
  two barrels alternate. The attack clip's marker lands on the release; anticipation only while it has a target
  (tolerance 0.15 s, window 0.5 s); the Core attacks at half rate while both Gates are not up (the view says when).
- Light masks of the delivered maps: red channel = team light (128 = core light), green = sequenced light, lit
  while blue ≤ level; parameters `Level`, `LedPower`, `SeqPower`, `CorePower`.
- Integrity is unknown in fog (`Structure::visible` false): the last shown state stays.

## 8. Checks
- `Build/import_figures.py` fails on any clip that differs from the delivered file (section 2).
- Automation tests (`Build/remote.sh test Cyberlane.Figures`): `ClipDirector` against a table of cases written from
  section 4.2 (one per priority rule and per blend rule); `AttackTiming` and `CastTiming` against the numbers of
  4.3 and 4.4 (marker lands on the release within one frame for every figure and both kinds); `FallPose` curve
  values at 0.07, 0.165, 0.28, 0.46 s; structure scale for the three kinds.
- Stills (`Build/remote.sh shot` with a recorded match, or a staged frame): the
  ten figures side by side at the match camera, each in idle, run, mid-attack and fallen; a wave of Drones; the
  three structures in every state. Compared by eye with the browser client's stills of the same staging.
- Frame time: a staged fight of eight Operatives and four waves at the match camera, mean and 99th percentile, per
  quality setting.

## 9. Open in this design
- The seven rejected animation samplers of the import: which clips they belong to is the first thing
  `import_figures.py` reports.
- Whether animation clips must come from Higgsfield too is open;
  this design uses the clips that are in the delivered GLBs today.
- The figures have open hands (Meshy's rig has no finger joints) and one material each; AFK's machine arms swing as
  rigid pieces. Unreal does not change that; it is a question of the delivered models.

### 9.0 Browser files the sections above do not name yet
- `G/world/structureShader.ts` (sorted under World) is the material of Nodes, Gates and Cores and belongs to
  section 7: drawn two-sided (`:117`), an inner shell from the back (`:171`), and the LED mask read as status
  (red channel, smoothstep 0.62 to 0.8), core (0.2 to 0.4 without status), sequence (green, 0.25 to 0.6) and hot
  LED (0.85 to 1.0 of the larger channel) (`:64-67`), fading above 1.4 to 2.8 m (`:76`). The material itself is
  built by the look's scripts; `StructureBody` sets its parameters.
- `G/hushFx/attackSync.ts`, `G/mvpFx/attackSync.ts`, `G/opalFx/attackSync.ts` hold the numbers of the 4.9 table for
  their figures and one more: a release tolerance of 0.008 s (`HUSH_RELEASE_EPS`, `MVP_RELEASE_EPS`), so that a
  frame's quantisation lands the marker on the release and not a frame late. `Anim/AttackTiming` applies it to
  every figure: a marker counts as reached 0.008 s before its time.
- `C/menu/stagePoses.ts` posed bones of the earlier rigs on the menu's stage: nothing replaces it; the stage shows
  the delivered clips (`idle`, `victory`).

### 9.1 The hero shader's maps (`G/heroMaps.ts`): nothing replaces it
`G/heroMaps.ts` (102 lines) loaded, once per figure, the data maps of the browser's figure shader from
`art/models/operatives/<id>/maps/`: `ramp` (the toon ramp, colour, clamped, no mip levels, `:90`), `face_data` and
`hair_shift` (data, `:91-92`; the hair map repeats and is filtered at anisotropy 4, `:72`). Where a map was missing
it supplied neutral ones: a ramp of two texels (150, 155, 195) and (255, 255, 255) (`:16`), face data
(128, 0, 0, 128) (`:32`), hair shift (128, 128, 180, 255) (`:39`). Eight figures have a `ramp.png`, two of them also
the other two maps. Section 1 does not build the figure shader and its ramp again, so no file of this module
answers to `heroMaps.ts`, `import_figures.py` does not import `maps/`, and the per-part styles that picked a ramp
row (`G/<figure>Fx/heroRender.ts`, `G/heroRenderConfig.ts`) fall with it. They stay the reference for one thing: if
a still shows that a figure does not read at the match camera, their notes say which part carried the lift, the
rim and the team light (`replaced.md` lists them).
