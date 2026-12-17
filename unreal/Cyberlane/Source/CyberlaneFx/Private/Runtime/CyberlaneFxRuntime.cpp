// The effect runtime's own part: the display clock, the state every file of the runtime keeps in it (Part), the
// lights (bursts and holds), hit-stop and body push, the spark recipes, and the calls that pass on to other modules
// (a body's socket, the camera's view). docs/unreal/modules/Fx.md, section 5; fx/shared.md, "Sparks" and "Lights,
// hit-stop and body push".
// Browser reference: sudoFx/sudoFxManager.ts:173-184, 392-395, fxLights.ts:6-265, sudoFx/bodyMotion.ts:43-121,
// sudoFx/sparks.ts (burst 252-299, embers 302-333, starFlare).
#include "CyberlaneFxRuntime.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "CyberlaneFiguresSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Runtime/FrameRead.h"
#include "Runtime/FxLog.h"
#include "Runtime/LightUnits.h"
#include "Runtime/MeshPools.h"

DEFINE_LOG_CATEGORY(LogCyberlaneFx);

namespace CyberlaneFxRuntime {
constexpr int32 LightSlots = 12;
constexpr float WeakestDrawnStrength = 0.006f;

constexpr int32 PushSlots = 32;
constexpr double LargestSlideMetres = 0.6;
constexpr double LargestTiltRadians = 0.5;

struct FTimedPush {
  cl::view::EntityId Unit = cl::view::kNoEntity;
  double Born = 0.0;
  FCyberlaneBodyPush Motion;
};

/** What the runtime does to one drawn body: holds its pose (hit-stop) and offsets it (the sum of its pushes). */
struct FMovedBody {
  TWeakObjectPtr<USkeletalMeshComponent> Mesh;
  double HoldUntil = 0.0;
  bool bPausedHere = false;
};

/** The pushes and holds of a match. */
struct FBodies {
  FTimedPush Pushes[PushSlots];
  int32 NextPush = 0;
  TMap<cl::view::EntityId, FMovedBody> Moved;

  ~FBodies() {
    for (TPair<cl::view::EntityId, FMovedBody>& Pair : Moved) Resume(Pair.Value);
  }

  static void Resume(FMovedBody& Body) {
    if (Body.bPausedHere && Body.Mesh.IsValid()) Body.Mesh->bPauseAnims = false;
    Body.bPausedHere = false;
  }
};

// Figures places every body anew each frame before the effects run (the order of a frame: World, Figures, Fx), so
// what is added here lasts one frame and never accumulates.
void StepBodies(FBodies& Bodies, const UWorld& World, double Now) {
  const UCyberlaneFiguresSubsystem* Figures = World.GetSubsystem<UCyberlaneFiguresSubsystem>();
  for (auto It = Bodies.Moved.CreateIterator(); It; ++It) {
    const cl::view::EntityId Unit = It.Key();
    FMovedBody& Body = It.Value();
    FVector2D Slide = FVector2D::ZeroVector, Tilt = FVector2D::ZeroVector;
    double Lift = 0.0;
    bool bPending = Now < Body.HoldUntil;
    for (FTimedPush& Slot : Bodies.Pushes) {
      if (Slot.Unit != Unit) continue;
      const FCyberlaneBodyPush& Push = Slot.Motion;
      const double T = (Now - Slot.Born) / Push.Life;
      if (T >= 1.0) {
        Slot.Unit = cl::view::kNoEntity;
        continue;
      }
      bPending = true;
      if (T <= 0.0) continue;  // a push may start in the future (its release)
      const double K = T < Push.Attack ? 1.0 - FMath::Square(1.0 - T / Push.Attack) : FMath::Cube(1.0 - (T - Push.Attack) / (1.0 - Push.Attack));
      Slide += Push.Dir * (Push.Slide * K);
      Lift += Push.Lift * K;
      Tilt += Push.Dir * (Push.Tilt * K);
    }
    USkeletalMeshComponent* Mesh = Figures ? Figures->BodyMesh(Unit) : nullptr;
    if (Mesh != Body.Mesh.Get()) {
      FBodies::Resume(Body);
      Body.Mesh = Mesh;
    }
    if (!bPending) {
      FBodies::Resume(Body);
      It.RemoveCurrent();
      continue;
    }
    if (!Mesh) continue;  // not drawn this frame (fog, death): the push runs on unseen
    if (Now >= Body.HoldUntil) {
      FBodies::Resume(Body);
    } else if (!Mesh->bPauseAnims) {
      Mesh->bPauseAnims = true;
      Body.bPausedHere = true;
    }
    Slide = Slide.GetClampedToMaxSize(CyberlaneFxRead::Metres(LargestSlideMetres));
    // The body's top leans towards the push: a turn about the ground axis across it.
    const FVector LeanAxis(-Tilt.Y, Tilt.X, 0.0);
    FTransform Pose = Mesh->GetComponentTransform();
    Pose.AddToTranslation(FVector(Slide, FMath::Max(0.0, Lift)));
    if (!LeanAxis.IsNearlyZero()) Pose.SetRotation(FQuat(LeanAxis.GetSafeNormal(), FMath::Min(LargestTiltRadians, LeanAxis.Size())) * Pose.GetRotation());
    Mesh->SetWorldTransform(Pose);
  }
}

// The first free slot; if none, the lowest score (priority, less 10 below the new light's), and of equals the oldest.
template <typename LightArray>
int32 ChooseLightSlot(const LightArray& Lights, double Now, int32 Priority) {
  int32 Best = 0;
  int32 BestScore = MAX_int32;
  for (int32 Index = 0; Index < Lights.Num(); ++Index) {
    const auto& Light = Lights[Index];
    if (Light.Life <= 0.f || Now - Light.Born >= Light.Life) return Index;
    const int32 Score = Light.Priority - (Light.Priority < Priority ? 10 : 0);
    if (Score < BestScore || (Score == BestScore && Light.Born < Lights[Best].Born)) {
      Best = Index;
      BestScore = Score;
    }
  }
  return Best;
}

void PlaceLight(UPointLightComponent* Light, const FVector& At, const FLinearColor& Colour, float Radius) {
  if (!Light) return;
  Light->SetWorldLocation(At);
  Light->SetLightColor(Colour);
  Light->SetAttenuationRadius(Radius * CyberlaneFxLight::AttenuationPerRadius);
}
}  // namespace CyberlaneFxRuntime

FCyberlaneFxRuntime::FCyberlaneFxRuntime(UWorld* InWorld) {
  using namespace CyberlaneFxRuntime;
  ACyberlaneFxSparks* Actor = InWorld->SpawnActor<ACyberlaneFxSparks>();
  SparkPool = Actor;
  Lights.Reserve(LightSlots);
  for (int32 Index = 0; Index < LightSlots; ++Index) {
    UPointLightComponent* Component = NewObject<UPointLightComponent>(Actor);
    Actor->AddInstanceComponent(Component);
    Component->SetMobility(EComponentMobility::Movable);
    Component->SetIntensityUnits(ELightUnits::Candelas);
    Component->SetIntensity(0.f);
    Component->SetCastShadows(false);
    Component->SetSourceRadius(CyberlaneFxLight::SourceRadius);
    Component->SetVisibility(false);
    Component->RegisterComponent();
    FLight Light;
    Light.Component = Component;
    Lights.Add(Light);
  }
}

FCyberlaneFxRuntime::~FCyberlaneFxRuntime() {
  DropParts(false);
}

UWorld* FCyberlaneFxRuntime::World() const {
  const ACyberlaneFxSparks* Actor = SparkPool.Get();
  return Actor ? Actor->GetWorld() : nullptr;
}

bool FCyberlaneFxRuntime::View(FVector& OutEye, FQuat& OutRotation) const {
  const UWorld* Mine = World();
  const APlayerController* Player = Mine ? Mine->GetFirstPlayerController() : nullptr;
  if (!Player) return false;
  FRotator Turn;
  Player->GetPlayerViewPoint(OutEye, Turn);
  OutRotation = Turn.Quaternion();
  return true;
}

void* FCyberlaneFxRuntime::PartFor(const FKeptPart* Key, bool bMatch, void* (*Make)()) {
  if (FKeptPart* Kept = Parts.Find(Key)) return Kept->State;
  FKeptPart Kept;
  Kept.State = Make();
  Kept.Destroy = Key->Destroy;
  Kept.bMatch = bMatch;
  return Parts.Add(Key, Kept).State;
}

const void* FCyberlaneFxRuntime::FindPartFor(const FKeptPart* Key) const {
  const FKeptPart* Kept = Parts.Find(Key);
  return Kept ? Kept->State : nullptr;
}

void FCyberlaneFxRuntime::DropParts(bool bMatchOnly) {
  for (auto It = Parts.CreateIterator(); It; ++It) {
    if (bMatchOnly && !It.Value().bMatch) continue;
    It.Value().Destroy(It.Value().State);
    It.RemoveCurrent();
  }
}

void FCyberlaneFxRuntime::EndMatch() {
  DropParts(true);
  for (FLight& Light : Lights) Light.Life = 0.f;
}

int32 FCyberlaneFxRuntime::KitTag(int32 Tag) const {
  if (Tag == 0) return 0;
  const int32 Mixed = static_cast<int32>(HashCombineFast(GetTypeHash(Kit), GetTypeHash(Tag)));
  return Mixed != 0 ? Mixed : 1;
}

void FCyberlaneFxRuntime::SetClock(double Now) {
  ClockNow = Now;
}

double FCyberlaneFxRuntime::Clock() const {
  return ClockNow;
}

void FCyberlaneFxRuntime::Emit(const FCyberlaneFxMesh& Mesh) {
  CyberlaneFxMeshPools(*this).Emit(Clock(), Mesh, KitTag(Mesh.Tag));
}

void FCyberlaneFxRuntime::LightBurst(double Now, const FVector& At, const FLinearColor& Colour, float Radius, float Peak, float Life, float Attack,
                                     int32 Priority) {
  using namespace CyberlaneFxRuntime;
  // A light with a delay does not exist until its time (Fx.md 5.2): it takes its slot when it is born.
  if (Now > Clock()) {
    Schedule(Now, [=](FCyberlaneFxRuntime& Fx) { Fx.LightBurst(Fx.Clock(), At, Colour, Radius, Peak, Life, Attack, Priority); });
    return;
  }
  FLight& Light = Lights[ChooseLightSlot(Lights, Clock(), Priority)];
  Light.Born = Now;
  Light.Peak = Peak;
  Light.Life = FMath::Max(0.04f, Life);
  Light.Attack = FMath::Max(0.008f, Attack);
  Light.Priority = Priority;
  Light.HoldTag = 0;
  PlaceLight(Light.Component.Get(), At, Colour, Radius);
}

void FCyberlaneFxRuntime::LightHold(int32 Tag, const FVector& At, const FLinearColor& Colour, float Radius, float Intensity, float Ttl, int32 Priority) {
  using namespace CyberlaneFxRuntime;
  const int32 Mine = KitTag(Tag);
  int32 Slot = INDEX_NONE;
  for (int32 Index = 0; Index < Lights.Num() && Mine != 0; ++Index) {
    const FLight& Light = Lights[Index];
    if (Light.HoldTag == Mine && Light.Life > 0.f && Clock() - Light.Born < Light.Life) {
      Slot = Index;
      break;
    }
  }
  if (Slot == INDEX_NONE) Slot = ChooseLightSlot(Lights, Clock(), Priority);
  FLight& Light = Lights[Slot];
  Light.Born = Clock();
  Light.Peak = Intensity;
  Light.Life = FMath::Max(0.001f, Ttl);
  Light.Attack = 0.f;
  Light.Priority = Priority;
  // An untagged hold is still a hold: it lapses linearly and nobody refreshes it.
  Light.HoldTag = Mine != 0 ? Mine : -1;
  PlaceLight(Light.Component.Get(), At, Colour, Radius);
}

void FCyberlaneFxRuntime::Tick(double Now) {
  using namespace CyberlaneFxRuntime;
  if (UWorld* Mine = World()) {
    if (FBodies* Bodies = FindPart<FBodies>()) StepBodies(*Bodies, *Mine, Now);
  }

  struct FDrawn {
    int32 Slot;
    float Rank;
    float Strength;
  };
  TArray<FDrawn, TInlineAllocator<LightSlots>> Drawn;
  const float Scale = Budget();
  for (int32 Index = 0; Index < Lights.Num(); ++Index) {
    FLight& Light = Lights[Index];
    if (Light.Life <= 0.f) continue;
    const double Age = Now - Light.Born;
    if (Age >= Light.Life || Age < 0.0) {
      // Ended; or born ahead of a clock that stepped back, which a burst never is (LightBurst schedules those).
      Light.Life = 0.f;
      continue;
    }
    const float Envelope = Light.HoldTag != 0 ? 1.f - static_cast<float>(Age) / Light.Life
                           : Age < Light.Attack ? static_cast<float>(Age) / Light.Attack
                                                : FMath::Pow(1.f - (static_cast<float>(Age) - Light.Attack) / FMath::Max(0.01f, Light.Life - Light.Attack), 1.45f);
    const float Strength = Light.Peak * Envelope * Scale;
    if (Strength >= WeakestDrawnStrength) Drawn.Add({Index, Light.Priority * 4.f + Strength, Strength});
  }
  Drawn.Sort([](const FDrawn& A, const FDrawn& B) { return A.Rank == B.Rank ? A.Slot < B.Slot : A.Rank > B.Rank; });
  float Candelas[LightSlots] = {};
  for (int32 Index = 0; Index < FMath::Min(MaxLights, Drawn.Num()); ++Index) Candelas[Drawn[Index].Slot] = CyberlaneFxLight::CandelasPerStrength * Drawn[Index].Strength;
  for (int32 Index = 0; Index < Lights.Num(); ++Index) {
    UPointLightComponent* Component = Lights[Index].Component.Get();
    if (!Component) continue;
    // A light that is off is hidden, so that it costs nothing in the renderer's light list.
    const bool bLit = Candelas[Index] > 0.f;
    if (bLit) Component->SetIntensity(Candelas[Index]);
    if (Component->IsVisible() != bLit) Component->SetVisibility(bLit);
  }
}

void FCyberlaneFxRuntime::Push(cl::view::EntityId Unit, double At, const FCyberlaneBodyPush& Motion) {
  using namespace CyberlaneFxRuntime;
  if (Unit == cl::view::kNoEntity) return;
  FBodies& Bodies = MatchPart<FBodies>();
  FTimedPush& Slot = Bodies.Pushes[Bodies.NextPush];
  Bodies.NextPush = (Bodies.NextPush + 1) % PushSlots;
  Slot = {Unit, At, Motion};
  Slot.Motion.Dir = Motion.Dir.GetSafeNormal();  // a zero direction gives no slide and no tilt
  Slot.Motion.Life = FMath::Max(0.03f, Motion.Life);
  Slot.Motion.Attack = FMath::Clamp(Motion.Attack, 0.05f, 0.9f);
  Bodies.Moved.FindOrAdd(Unit);
}

void FCyberlaneFxRuntime::HitStop(cl::view::EntityId Unit, double Now, float Seconds) {
  using namespace CyberlaneFxRuntime;
  if (Unit == cl::view::kNoEntity || Seconds <= 0.f) return;
  FMovedBody& Body = MatchPart<FBodies>().Moved.FindOrAdd(Unit);
  Body.HoldUntil = FMath::Max(Body.HoldUntil, Now + Seconds);
}

bool FCyberlaneFxRuntime::Socket(cl::view::EntityId Unit, FName Socket, FVector& Out) const {
  const UWorld* Mine = World();
  const UCyberlaneFiguresSubsystem* Figures = Mine ? Mine->GetSubsystem<UCyberlaneFiguresSubsystem>() : nullptr;
  FTransform At;
  if (!Figures || !Figures->Socket(Unit, Socket, At)) return false;
  Out = At.GetLocation();
  return true;
}

bool FCyberlaneFxRuntime::Muzzle(cl::view::EntityId Unit, FVector& Out) const {
  const UWorld* Mine = World();
  const UCyberlaneFiguresSubsystem* Figures = Mine ? Mine->GetSubsystem<UCyberlaneFiguresSubsystem>() : nullptr;
  return Figures && Figures->Muzzle(Unit, Out);
}

void FCyberlaneFxRuntime::Kick(cl::view::EntityId, FVector2D, float, float) {
  // Camera kicks have one owner, the game's camera driver (CyberlaneGame/Private/Camera/CameraDriver.cpp):
  // it kicks from the view's events itself. This module does not see CyberlaneGame, so nothing is carried from
  // here; a kit's kick that the driver lacks is the driver's to add.
}

void FCyberlaneFxRuntime::SparkBurst(const FVector& At, const FLinearColor& Team, const FLinearColor& Accent, int32 Count, float Speed, const FVector* Dir,
                                     float ConeSpread, float SizeScale, float Hdr) {
  using CyberlaneFxRead::Metres;
  static const FLinearColor CoreWhite = CyberlaneFxRead::Hex(TEXT("fff3e2"));
  ACyberlaneFxSparks* Pool = SparkPool.Get();
  if (!Pool) return;
  FRandomStream& R = RandomStream;
  TArray<FCyberlaneSparkSpec, TInlineAllocator<64>> Specs;
  for (int32 I = 0; I < Count; ++I) {
    FCyberlaneSparkSpec S;
    FVector D;
    if (Dir) {
      const float Side = R.FRandRange(-1.f, 1.f), Up = (R.FRand() - 0.3f) * 1.4f, Along = R.FRandRange(-1.f, 1.f);
      D = *Dir + FVector(Side, Along, Up) * ConeSpread;
    } else {
      const float Compass = R.FRandRange(0.f, 2.f * UE_PI);
      D = FVector(FMath::Cos(Compass), FMath::Sin(Compass), R.FRandRange(0.15f, 1.f));
    }
    S.Origin = At + FVector(R.FRandRange(-0.09f, 0.09f), R.FRandRange(-0.09f, 0.09f), R.FRandRange(-0.07f, 0.07f)) * Metres(1.0);
    S.Velocity = D.GetSafeNormal() * Speed * R.FRandRange(0.48f, 1.26f);
    S.Hdr = Hdr;
    const bool bDiamond = I % 3 == 0;
    if (bDiamond) {
      S.Kind = ECyberlaneSpark::Diamond;
      S.Size = R.FRandRange(0.13f, 0.23f) * Metres(1.0) * SizeScale;
      S.Life = R.FRandRange(0.34f, 0.58f);
    } else {
      S.Kind = ECyberlaneSpark::Streak;
      S.Size = R.FRandRange(0.08f, 0.14f) * Metres(1.0) * SizeScale;
      S.Life = R.FRandRange(0.20f, 0.38f);
      S.Stretch = R.FRandRange(3.2f, 5.6f);
    }
    S.Colour = I % 9 == 0 ? CoreWhite : bDiamond ? Accent : Team;
    Specs.Add(S);
  }
  Pool->Emit(Specs);
}

void FCyberlaneFxRuntime::Embers(const FVector& Centre, float Radius, const FLinearColor& Team, const FLinearColor& Accent, int32 Count, float Life,
                                 float BaseHeight) {
  using CyberlaneFxRead::Metres;
  static const FLinearColor EmberWhite = CyberlaneFxRead::Hex(TEXT("fff2dd"));
  ACyberlaneFxSparks* Pool = SparkPool.Get();
  if (!Pool) return;
  FRandomStream& R = RandomStream;
  TArray<FCyberlaneSparkSpec, TInlineAllocator<32>> Specs;
  for (int32 I = 0; I < Count; ++I) {
    FCyberlaneSparkSpec S;
    const float Compass = R.FRandRange(0.f, 2.f * UE_PI);
    const float Out = Radius * FMath::Sqrt(R.FRand());
    S.Kind = ECyberlaneSpark::Ember;
    S.Origin = Centre + FVector(FMath::Cos(Compass) * Out, FMath::Sin(Compass) * Out, BaseHeight + R.FRandRange(0.f, 0.55f) * Metres(1.0));
    S.Velocity = FVector(R.FRandRange(-0.325f, 0.325f), R.FRandRange(-0.325f, 0.325f), R.FRandRange(0.55f, 1.5f)) * Metres(1.0);
    S.Colour = I % 3 == 0 ? Accent : I % 5 == 0 ? EmberWhite : Team;
    S.Size = R.FRandRange(0.08f, 0.17f) * Metres(1.0);
    S.Life = Life * R.FRandRange(0.7f, 1.25f);
    S.Gravity = -0.65f * Metres(1.0);
    S.Drag = 1.5f;
    S.Hdr = 2.f;
    Specs.Add(S);
  }
  Pool->Emit(Specs);
}

void FCyberlaneFxRuntime::StarFlare(const FVector& At, const FLinearColor& Colour, float Size, float Life, float Hdr) {
  ACyberlaneFxSparks* Pool = SparkPool.Get();
  if (!Pool) return;
  FCyberlaneSparkSpec S;
  S.Kind = ECyberlaneSpark::StarFlare;
  S.Origin = At;
  S.Colour = Colour;
  S.Size = Size;
  S.Life = Life;
  S.Hdr = Hdr;
  S.Gravity = 0.f;
  S.Drag = 0.f;
  S.Spin = 1.4f;
  Pool->Emit(S);
}
