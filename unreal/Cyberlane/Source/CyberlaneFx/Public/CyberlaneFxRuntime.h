#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFxSparks.h"
#include "client/view/types.h"

class UPointLightComponent;
class UWorld;
namespace cl::view { struct Frame; }

/** One beat an ability's effect is played for. Unreal world space (cm), seconds on the display clock. */
struct FCyberlaneFxBeat {
  double Now = 0.0;
  /** Where it happens (a hit: the contact point; a cast: the caster's muzzle) and the direction it travels in. */
  FVector At = FVector::ZeroVector;
  FVector Dir = FVector::ForwardVector;
  FVector Origin = FVector::ZeroVector;  // the body that caused it
  FVector Aim = FVector::ZeroVector;     // a cast's aim point
  cl::view::EntityId Source = cl::view::kNoEntity;
  cl::view::EntityId Target = cl::view::kNoEntity;
  int32 Id = 0;                          // a projectile's id, stable while it flies
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
  int32 Combo = 0;
  bool bMelee = false;
  bool bHeavy = false;
  bool bUltimate = false;
  bool bOwn = false;       // the viewer's own Operative acts
  bool bEnemy = false;     // the acting figure is the viewer's enemy
  float Distance = 0.f;    // takeHit: centimetres to the attacker, 0 if unseen
  bool bStepped = false;   // a melee wind-up was seen within 0.3 s before the release
  bool bShed = false;      // projectile: every 0.03 s
  bool bEmit = false;      // dash: every 0.03 s
  bool bMote = false;      // Uplink channel: the kit's own interval elapsed
  double Until = 0.0;      // wind-up: the release time
  float Progress = 0.f;    // prep and Uplink: 0..1
  float Anticipation = 0.f;
  float Since = 0.f;       // Uplink channel: seconds since it began; basicShot and projectile: seconds since the shot was first seen
  float Windup = 0.f;
  float Radius = 0.f;
  float Length = 0.f;
  float Width = 0.f;
  float AngleDegrees = 0.f;
  float DashLength = 0.f;
  FName Shape;             // programHit: the cast shape of the Program that hit
};

/**
 * A sheet's Euler angles as the Rot or the Spin of a mesh. The sheets (and the browser) turn a shape by a yaw `ry`
 * about the vertical, then a pitch `rx` about the shape's side axis, then a roll `rz` about its forward axis
 * (three.js order "YXZ"), in radians (per second for a spin). FCyberlaneFxMesh carries exactly these three, in
 * degrees: Yaw = -ry (CyberlaneCoords::YawToRotator), Pitch = rx, Roll = rz. They are not Unreal's own Euler angles:
 * the pools compose them as the sheet does (Runtime/MeshPools.cpp), so a Rot is never taken from a quaternion and
 * never added to another with the engine's order in mind.
 */
inline FRotator CyberlaneFxRot(double Ry, double Rx = 0.0, double Rz = 0.0) {
  return FRotator(FMath::RadiansToDegrees(Rx), -FMath::RadiansToDegrees(Ry), FMath::RadiansToDegrees(Rz));
}

/**
 * One pooled instance to start (docs/unreal/modules/Fx.md, section 5; sudoFx/fxKit.ts FxMeshConfig).
 * A pool's unit shape is built in Unreal's axes with its side on X, its forward on Y and its up on Z (the sheets'
 * local x, z and y): a shape "in the local XY plane" of a sheet stands upright in X/Z here, a sheet's "ground
 * plane" lies in X/Y.
 */
struct FCyberlaneFxMesh {
  FName Pool;
  float Life = 0.3f;
  double Delay = 0.0;
  FVector At = FVector::ZeroVector;
  FVector Velocity = FVector::ZeroVector;
  /** Centimetres per axis of the unit shape (side, forward, up): a sheet's scale (x, y, z) in metres is (x, z, y) x 100. */
  FVector Scale0 = FVector(100.0);
  TOptional<FVector> Scale1;
  float Ease = 2.2f;
  /** The sheet's angles in degrees (CyberlaneFxRot); the spin in degrees per second. */
  FRotator Rot = FRotator::ZeroRotator;
  FRotator Spin = FRotator::ZeroRotator;
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
  float Intensity = 1.8f;
  float Mode = 0.f;
  float P1 = 0.f;
  FVector4f Extra = FVector4f(0, 0, 0, 0);
  int32 Tag = 0;
  cl::view::EntityId AnchorUnit = cl::view::kNoEntity;
  FName AnchorSocket;
  /** The shape's forward axis points from the instance to this point and its forward scale is multiplied by the distance in metres. */
  TOptional<FVector> Aim;
  /** The shape's upright X/Z plane faces the camera; Rot.Roll and Spin.Roll turn it in the screen plane. */
  bool bBillboard = false;
  /**
   * With bBillboard: a ribbon instead of a card. The shape's side axis (X) lies along this world direction and the
   * shape turns about it so that its X/Z plane faces the camera as far as the axis allows (a streak, a bolt in
   * flight, a blade seen from any side). Rot and Spin are not read.
   */
  TOptional<FVector> Axis;
  TOptional<FVector> AnchorStart;  // where the anchor is taken to be until its socket first answers; unset: the world's origin
};

/** A strip that follows a socket of a drawn figure (Runtime/SocketTrails.cpp). */
struct FCyberlaneFxTrail {
  FName Pool;
  float HalfWidth = 5.f;
  float Window = 0.24f;   // seconds of path kept
  float Intensity = 1.2f;
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
  float Mode = 0.f;          // the Mode the strip's material reads (a kit's ribbon variant)
  float Record = -1.f;       // seconds it keeps sampling from its start; negative: until TrailStop
  float Fade = 0.2f;         // seconds it takes to leave once a Record has run out (TrailStop gives its own)
  int32 Tag = 0;             // non-zero: a running trail of this tag is extended and takes these values instead of a new one starting
  float MinLength = 0.f;     // centimetres; a path shorter than this is not drawn
  bool bHidden = false;      // samples without being drawn: a record for another trail to take up
  int32 TakeUpTag = 0;       // non-zero: starts with the samples the running trail of this tag took at or after TakeUpSince
  double TakeUpSince = 0.0;  // effect clock, seconds
};

/**
 * A strip through given points, for one frame (FCyberlaneFxRuntime::Strip): a ribbon along a computed path (a hand's
 * sweep, an arc between bodies) whose width faces the camera at every point. Drawn with a pool's material; what an
 * instance of that pool carries as its floats, the strip's material gets from here.
 */
struct FCyberlaneFxStrip {
  FName Pool;              // drawn with this pool's material
  float HalfWidth = 5.f;   // centimetres
  /** Draw order among effects; unset: the socket trails' 8.74. */
  TOptional<float> Order;
  float T = 0.f, Mode = 0.f, P1 = 0.f, Intensity = 1.f;  // Intensity is not scaled by the budget
  FVector4f Extra = FVector4f(0, 0, 0, 0);
  FLinearColor Team = FLinearColor::White;
  FLinearColor Accent = FLinearColor::White;
};

/** A push of a drawn body (sudoFx/bodyMotion.ts): rises to its peak at the Attack share of its life, then returns. */
struct FCyberlaneBodyPush {
  FVector2D Dir = FVector2D(1, 0);
  float Slide = 0.f, Lift = 0.f, Tilt = 0.f, Life = 0.25f, Attack = 0.25f;
};

/**
 * What an ability's file draws with: the pools of the effect runtime. One runtime per world, owned by
 * UCyberlaneFxSubsystem. Everything it offers is pooled and bounded; nothing an effect starts needs a tick of its
 * own (motion is material code, lights follow a fixed envelope).
 */
class CYBERLANEFX_API FCyberlaneFxRuntime {
public:
  explicit FCyberlaneFxRuntime(UWorld* World);
  void Tick(double Now);

  // Declared here and frozen; written by the files of Private/Runtime named in docs/unreal/modules/Fx.md, section 5.
  void Emit(const FCyberlaneFxMesh& Mesh);
  void Schedule(double DueAt, TFunction<void(FCyberlaneFxRuntime&)> Then);
  float Budget() const;
  int32 ScaledCount(int32 Count) const;
  void LightHold(int32 Tag, const FVector& At, const FLinearColor& Colour, float Radius, float Intensity, float Ttl = 0.08f, int32 Priority = 2);
  void Ghost(cl::view::EntityId Unit, const FLinearColor& Team, const FLinearColor& Accent, float Life = 0.42f, float Hdr = 1.85f, FName Look = NAME_None);
  int32 TrailStart(cl::view::EntityId Unit, FName Socket, const FCyberlaneFxTrail& Trail);
  void TrailStop(int32 Trail, float Fade);
  /**
   * Draws a strip through Path (2 to 40 points, oldest or first point at UV.x 0, the last at UV.x 1, UV.y 0..1
   * across) in this frame; it is gone unless it is asked for again in the next frame. Across a point the strip runs
   * along tangent x the camera's forward direction, as a socket trail's does. Runtime/Strips.cpp.
   */
  void Strip(const FCyberlaneFxStrip& Strip, TConstArrayView<FVector> Path);
  /** Where a drawn body's shots leave (Figures: an Operative's muzzle socket with its offset, else the body's middle); false when it is not drawn. */
  bool Muzzle(cl::view::EntityId Unit, FVector& Out) const;
  void Push(cl::view::EntityId Unit, double At, const FCyberlaneBodyPush& Push);
  void HitStop(cl::view::EntityId Unit, double Now, float Seconds);
  void Kick(cl::view::EntityId Unit, FVector2D Dir, float Pixels, float Milliseconds);
  bool Socket(cl::view::EntityId Unit, FName Socket, FVector& Out) const;

  // The steps of a frame, called by UCyberlaneFxSubsystem::ApplyFrame in the order of Fx.md, section 5 ("A frame").
  /** The effect clock: the frame's display clock (cl::view::Frame::now, seconds). Runtime/CyberlaneFxRuntime.cpp. */
  void SetClock(double Now);
  double Clock() const;
  /** Projects the frame's drawn Operatives and writes /Game/Fx/MPC_FxFigures (Fx.md 5.4). Runtime/FigureWindows.cpp. */
  void UpdateFigureWindows(const cl::view::Frame& Frame);
  /** Runs every scheduled call whose time is at or before Clock(), once. Runtime/Scheduler.cpp. */
  void RunScheduled();
  /** Eases the budget towards its target for this load (Fx.md 5.5). Runtime/Budget.cpp. */
  void StepBudget(int32 LiveMeshes, int32 LiveSparks, float DeltaSeconds);
  /** Samples, ends and redraws the socket trails at Clock(); returns how many run and are drawn. Runtime/SocketTrails.cpp. */
  int32 StepTrails();
  /** The result of the last StepTrails. */
  int32 LiveTrails() const;
  /** Ages and ends the afterimages at Clock(). Runtime/Ghosts.cpp. */
  void StepGhosts();

  ACyberlaneFxSparks& Sparks() { return *SparkPool; }
  /** sparks.ts burst(): a spray of team streaks, accent diamonds (every third) and white sparks (every ninth). */
  void SparkBurst(const FVector& At, const FLinearColor& Team, const FLinearColor& Accent, int32 Count, float Speed,
                  const FVector* Dir = nullptr, float ConeSpread = 0.65f, float SizeScale = 1.f, float Hdr = 2.3f);
  /** sparks.ts embers(): slow rising motes on a disc. */
  void Embers(const FVector& Centre, float Radius, const FLinearColor& Team, const FLinearColor& Accent, int32 Count,
              float Life = 1.05f, float BaseHeight = 18.f);
  /** A four-point flare that pops and shrinks. */
  void StarFlare(const FVector& At, const FLinearColor& Colour, float Size, float Life = 0.16f, float Hdr = 3.2f);
  /** fxLights.ts burst(): rises linearly over Attack, then falls as (1-u)^1.45. Radius in cm, Peak relative. */
  void LightBurst(double Now, const FVector& At, const FLinearColor& Colour, float Radius, float Peak, float Life,
                  float Attack = 0.025f, int32 Priority = 1);

  static constexpr int32 MaxLights = 6;

  /** The runtime's random numbers: every "rand" of a sheet is drawn here (FRand, FRandRange), never from FMath. */
  FRandomStream& Random() { return RandomStream; }
  /** The game's camera of this frame: where it stands and how it is turned (X forward, Y right, Z up). False while the world has no view. */
  bool View(FVector& OutEye, FQuat& OutRotation) const;
  UWorld* World() const;

  /**
   * State of one file, owned by this runtime: one object of the type per runtime, made on the first call and
   * destroyed with the runtime (so with its world). A file of the runtime or of a kit that must remember something
   * across frames keeps it here and nowhere at file level; a second world starts with nothing.
   * The type is the key: declare it in the file's own namespace. Engine objects in it are weak pointers to
   * components of Sparks() (the actor owns what the runtime draws with).
   */
  template <typename State>
  State& Part() { return *static_cast<State*>(PartFor(PartKey<State>(), false, &MakePart<State>)); }
  /** As Part, for what belongs to one match (a unit's last beat, a projectile's first place): dropped by EndMatch. */
  template <typename State>
  State& MatchPart() { return *static_cast<State*>(PartFor(PartKey<State>(), true, &MakePart<State>)); }
  /** The part if it was ever made (and not dropped since), else nullptr. */
  template <typename State>
  const State* FindPart() const { return static_cast<const State*>(FindPartFor(PartKey<State>())); }
  template <typename State>
  State* FindPart() { return const_cast<State*>(static_cast<const State*>(FindPartFor(PartKey<State>()))); }
  /** Forgets every MatchPart and every scheduled call. Runtime/BeatDispatch.cpp calls it when a match ends or its clock jumps back. */
  void EndMatch();

  /**
   * The kit whose effect is being played ("shared" for the files of Private/Shared, none outside a Play call).
   * The Tag of a mesh, a light hold and a trail is the caller's own small number: the runtime keeps the tags of
   * two kits apart by this name (KitTag), so a kit numbers its tags without knowing the others'. Two units of one
   * kit share its numbers: a tag that belongs to a unit carries the unit's id.
   */
  FName PlayingKit() const { return Kit; }
  /** Makes Name the playing kit while it lives. UCyberlaneFxSubsystem::Play opens one; a scheduled call runs under the kit that scheduled it. */
  class FKitScope {
  public:
    FKitScope(FCyberlaneFxRuntime& Runtime, FName Name) : Slot(Runtime.Kit), Before(Runtime.Kit) { Slot = Name; }
    ~FKitScope() { Slot = Before; }
    FKitScope(const FKitScope&) = delete;
    FKitScope& operator=(const FKitScope&) = delete;

  private:
    FName& Slot;
    FName Before;
  };
  /** A caller's tag as the pools, lights and trails store it: 0 stays 0 (no tag), anything else is made the playing kit's own. */
  int32 KitTag(int32 Tag) const;

private:
  struct FLight {
    TWeakObjectPtr<UPointLightComponent> Component;
    double Born = -1e9;
    float Peak = 0, Life = 0, Attack = 0;
    int32 Priority = 0;
    int32 HoldTag = 0;  // non-zero: a hold (KitTag), lapsing linearly; zero: a burst
  };
  FName Kit;
  /** What Part and MatchPart keep: the object, typed again by the caller, and how to destroy it. */
  struct FKeptPart {
    void* State = nullptr;
    void (*Destroy)(void*) = nullptr;
    bool bMatch = false;
  };
  template <typename State>
  static void* MakePart() { return new State(); }
  template <typename State>
  static void DestroyPart(void* Object) { delete static_cast<State*>(Object); }
  template <typename State>
  static const FKeptPart* PartKey() {
    // One address per type: the key. It also carries the type's destroyer to the runtime.
    static const FKeptPart Key{nullptr, &DestroyPart<State>, false};
    return &Key;
  }
  void* PartFor(const FKeptPart* Key, bool bMatch, void* (*Make)());
  const void* FindPartFor(const FKeptPart* Key) const;
  void DropParts(bool bMatchOnly);

  TMap<const FKeptPart*, FKeptPart> Parts;
  TWeakObjectPtr<ACyberlaneFxSparks> SparkPool;
  TArray<FLight> Lights;
  FRandomStream RandomStream{1};
  double ClockNow = 0.0;

public:
  ~FCyberlaneFxRuntime();
  FCyberlaneFxRuntime(const FCyberlaneFxRuntime&) = delete;
  FCyberlaneFxRuntime& operator=(const FCyberlaneFxRuntime&) = delete;
};
