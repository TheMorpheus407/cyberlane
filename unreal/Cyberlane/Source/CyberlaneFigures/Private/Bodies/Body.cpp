#include "Body.h"
#include "Anim/Facing.h"
#include "Anim/FigureAnimInstance.h"
#include "Anim/SudoSprings.h"
#include "Animation/AnimSequence.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInstanceDynamic.h"

static void Dress(USkeletalMeshComponent& Piece, const FCyberlaneBodyLook& Look, TArray<TWeakObjectPtr<UMaterialInstanceDynamic>>& Skins) {
  Piece.SetCollisionEnabled(ECollisionEnabled::NoCollision);
  Piece.SetCastShadow(true);
  Piece.bCastContactShadow = true;
  // Bodies are also on lighting channel 1, where a scene's figure lights reach only them.
  Piece.SetLightingChannels(true, true, false);
  Piece.bReceivesDecals = false;   // the street's stains stay on the street
  if (Look.RimStrength > 0.f) {
    for (int32 I = 0; I < Piece.GetNumMaterials(); ++I) {
      if (UMaterialInstanceDynamic* Dynamic = Piece.CreateAndSetMaterialInstanceDynamic(I)) {
        Dynamic->SetVectorParameterValue(TEXT("RimColour"), Look.Team);
        Dynamic->SetScalarParameterValue(TEXT("RimStrength"), Look.RimStrength);
        Skins.Add(Dynamic);
      }
    }
  }
}

FCyberlaneBody::FCyberlaneBody(UWorld& World, const FCyberlaneModelInfo& InModel, float InScale, const FCyberlaneBodyLook& Look, FLoad Load)
  : ModelInfo(&InModel), Scale(InScale), RingRadius(Look.RingRadius) {
  USkeletalMesh* Asset = Cast<USkeletalMesh>(Load(InModel.Mesh));
  if (!Asset) return;
  AActor* Owner = World.SpawnActor<AActor>();
  USkeletalMeshComponent* Lead = NewObject<USkeletalMeshComponent>(Owner);
  Owner->SetRootComponent(Lead);
  Lead->SetSkeletalMesh(Asset);
  Lead->SetMobility(EComponentMobility::Movable);
  Lead->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
  Lead->SetAnimationMode(EAnimationMode::AnimationBlueprint);
  Lead->SetAnimInstanceClass(UCyberlaneFigureAnimInstance::StaticClass());
  Lead->RegisterComponent();
  RimBase = Look.RimStrength;
  RimColour = Look.Team;
  Height = InModel.Height;
  Dress(*Lead, Look, Skins);
  // A figure delivered in several skinned pieces is several meshes on one skeleton: the pieces follow the lead.
  for (const FString& Path : InModel.Parts) {
    USkeletalMesh* PartAsset = Cast<USkeletalMesh>(Load(Path));
    if (!PartAsset) continue;
    USkeletalMeshComponent* Part = NewObject<USkeletalMeshComponent>(Owner);
    Part->SetSkeletalMesh(PartAsset);
    Part->SetupAttachment(Lead);
    Part->RegisterComponent();
    Part->SetLeaderPoseComponent(Lead);
    Dress(*Part, Look, Skins);
  }
  if (RingRadius > 0.f) {
    UStaticMesh* Plane = Cast<UStaticMesh>(Load(TEXT("/Engine/BasicShapes/Plane.Plane")));
    UMaterialInterface* RingLook = Cast<UMaterialInterface>(Load(TEXT("/Game/Materials/M_FxRing.M_FxRing")));
    if (Plane && RingLook) {
      UStaticMeshComponent* Disc = NewObject<UStaticMeshComponent>(Owner);
      Disc->SetStaticMesh(Plane);
      Disc->SetMobility(EComponentMobility::Movable);
      Disc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
      Disc->SetCastShadow(false);
      UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(RingLook, Disc);
      Dynamic->SetVectorParameterValue(TEXT("RingColour"), Look.Team);
      Disc->SetMaterial(0, Dynamic);
      Disc->RegisterComponent();
      Ring = Disc;
      RingSkin = Dynamic;
    }
  }
  Actor = Owner;
  Mesh = Lead;
  if (!Lead->GetAnimInstance()) Lead->InitAnim(false);
  Anim = Cast<UCyberlaneFigureAnimInstance>(Lead->GetAnimInstance());
  RestartSprings();
  Gait = CyberlaneGaitOf(InModel.Id);
  GaitMirror = Gait ? CyberlaneGaitMirror(*Gait, Asset->GetRefSkeleton(), InModel.Id) : 1.f;
  static const FName SpinnerBone(TEXT("tail_spinner"));
  bHasSpinner = Lead->GetBoneIndex(SpinnerBone) != INDEX_NONE;
}

FCyberlaneBody::~FCyberlaneBody() {
  if (AActor* Owner = Actor.Get()) Owner->Destroy();
}

void FCyberlaneBody::Place(const FVector& Ground, const cl::view::Vec2& Facing, float DeltaSeconds, bool bUplink) {
  USkeletalMeshComponent* Lead = Mesh.Get();
  if (!Lead) return;
  // The model's front (glTF +Z) is Unreal +Y: a yaw of t turns it to (-sin t, cos t).
  const bool bHasFacing = FMath::Abs(Facing.x) + FMath::Abs(Facing.y) > 1e-4f;
  const float Target = bHasFacing ? FMath::RadiansToDegrees(FMath::Atan2(-Facing.x, Facing.y)) : Yaw;
  if (!bPlaced) Yaw = Target;
  else Yaw = CyberlaneTurnYaw(Yaw, Target, DeltaSeconds, CyberlaneTurnRate(ModelInfo->Id, bUplink));
  // A jump of more than 2 m starts the springs afresh (Figures.md 4.8).
  if (bPlaced && bShown && FVector::DistSquared(Ground, LastGround) > FMath::Square(200.0)) RestartSprings();
  bPlaced = true;
  LastGround = Ground;
  // The recoil of a hit: 0.45 to 1 over 28 ms, then (1 - t)^2 to 0.22 s; the root goes back 0.10 m at the peak.
  HitAge += DeltaSeconds;
  float Recoil = 0.f, Flash = 0.f;
  if (HitAge < 0.22f) {
    Recoil = (HitAge < 0.028f ? FMath::Lerp(0.45f, 1.f, HitAge / 0.028f) : FMath::Square(1.f - (HitAge - 0.028f) / 0.192f)) * HitScale;
    Flash = FMath::Square(FMath::Max(0.f, 1.f - HitAge / 0.155f));
  }
  FVector Push = FVector::ZeroVector;
  if (Recoil > 0.f) {
    const FVector2D Away = (FVector2D(Ground.X, Ground.Y) / 100.0 - HitFrom).GetSafeNormal();
    Push = FVector(Away.X, Away.Y, 0.0) * (10.0 * Recoil);
  }
  if (Flash > 0.f || bFlashed) {
    for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Skin : Skins) {
      if (UMaterialInstanceDynamic* Dynamic = Skin.Get()) {
        Dynamic->SetScalarParameterValue(TEXT("HitFlash"), Flash);
      }
    }
    bFlashed = Flash > 0.f;
  }
  // A fallen body goes into the ground by its height.
  const FVector Sunk(0, 0, -GoneShare * (Height * Scale * 100.f + 20.f));
  Lead->SetWorldTransform(FTransform(FRotator(0.f, Yaw, 0.f), Ground + Push + Sunk, FVector(Scale)));
  if (UStaticMeshComponent* Disc = Ring.Get()) {
    Disc->SetVisibility(GoneShare < 0.05f);
    Disc->SetWorldTransform(FTransform(FRotator::ZeroRotator, Ground + FVector(0, 0, 2.5), FVector(RingRadius * 2.f / 0.86f * RingSpan)));
  }
}

void FCyberlaneBody::Play(const FCyberlaneClipWish& Wish, float DeltaSeconds, TFunctionRef<UAnimSequence*(FName)> Sequence) {
  UCyberlaneFigureAnimInstance* Instance = Anim.Get();
  if (!Instance) return;
  Director.Update(*ModelInfo, Wish, DeltaSeconds, Sequence, Tracks);
  Tracks.Append(Layers);
  Instance->SetTracks(Tracks);
  if (Gait && Mesh.IsValid()) {
    const USkeletalMeshComponent* Lead = Mesh.Get();
    const auto FootNow = [Lead](FName Bone, FVector2D& Out) {
      if (Lead->GetBoneIndex(Bone) == INDEX_NONE || !Lead->GetComponentSpaceTransforms().Num()) return false;
      const FVector At = Lead->GetSocketTransform(Bone, RTS_Component).GetLocation();
      Out = FVector2D(At.X, At.Y);
      return true;
    };
    Feet.Update(Gait, Sequence(Gait->Clip), Tracks, Lead->GetComponentTransform(), WalkPace, WalkTravel, GaitMirror, DeltaSeconds, FootNow, FootFrame);
    if (CyberlaneGaitProbe()) CyberlaneFootProbe(*Mesh, FootFrame, ModelInfo->Id, WalkPace);
    if (!CyberlaneGaitOff()) Instance->SetFeet(FootFrame);
  }
}

void FCyberlaneBody::RefreshPose() {
  USkeletalMeshComponent* Lead = Mesh.Get();
  if (!Lead) return;
  Lead->TickAnimation(0.f, false);
  Lead->RefreshBoneTransforms();
}

void FCyberlaneBody::StepSpinner(float DeltaSeconds, cl::view::ActionKind Action, TArray<FCyberlaneJointTurn>& OutTurns) {
  if (!bHasSpinner) return;
  static const FName SpinnerBone(TEXT("tail_spinner"));
  // figures.ts SPINNER_AXIS = (0, 0.1961, -0.9806) in Three.js (x, y up, z front) -> Unreal (x, z, y) with negated angle.
  static const FVector SpinnerAxis = FVector(0.0, -0.9806, 0.1961).GetSafeNormal();
  const float Rate = Action == cl::view::ActionKind::Uplink ? 9.5f
                   : (Action == cl::view::ActionKind::Attack || Action == cl::view::ActionKind::Cast) ? 14.0f
                   : 2.6f;
  SpinnerAngle = FMath::Fmod(SpinnerAngle + DeltaSeconds * Rate, 2.f * UE_PI);
  OutTurns.Add(FCyberlaneJointTurn{SpinnerBone, FQuat(SpinnerAxis, -SpinnerAngle)});
}

void FCyberlaneBody::Hit(const cl::view::Vec2& From, bool bHeavy) {
  // Flash and recoil follow every hit (figureAnim.ts 614-617); only a flinch clip would be throttled.
  HitAge = 0.f;
  HitScale = bHeavy ? 1.f : 0.6f;
  HitFrom = FVector2D(From.x, From.y);
}

void FCyberlaneBody::Aim(FName Bone, float YawRadians) {
  if (UCyberlaneFigureAnimInstance* Instance = Anim.Get()) Instance->SetAim(Bone, YawRadians);
}

void FCyberlaneBody::Turns(const TArray<FCyberlaneJointTurn>& InTurns) {
  if (UCyberlaneFigureAnimInstance* Instance = Anim.Get()) Instance->SetTurns(InTurns);
}

void FCyberlaneBody::Light(const FLinearColor& Colour, float Candela, float HeightMetres, float RangeMetres) {
  AActor* Owner = Actor.Get();
  USkeletalMeshComponent* Lead = Mesh.Get();
  if (!Owner || !Lead) return;
  UPointLightComponent* Point = Lamp.Get();
  if (!Point) {
    if (Candela <= 0.f) return;
    Point = NewObject<UPointLightComponent>(Owner);
    Point->SetMobility(EComponentMobility::Movable);
    Point->SetIntensityUnits(ELightUnits::Candelas);
    Point->SetSourceRadius(40.f);
    Point->SetCastShadows(true);
    Point->SetVolumetricScatteringIntensity(0.6f);
    Point->RegisterComponent();
    Lamp = Point;
  }
  Point->SetWorldLocation(LastGround + FVector(0, 0, HeightMetres * 100.f));
  Point->SetLightColor(Colour);
  Point->SetAttenuationRadius(RangeMetres * 100.f);
  Point->SetIntensity(Candela);
  Point->SetVisibility(Candela > 0.f);
}

void FCyberlaneBody::SetLook(const FCyberlaneBodyLook& Look) {
  if (Look.Team == RimColour && Look.RimStrength == RimBase) return;
  RimColour = Look.Team;
  RimBase = Look.RimStrength;
  for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Skin : Skins) {
    if (UMaterialInstanceDynamic* Dynamic = Skin.Get()) {
      Dynamic->SetVectorParameterValue(TEXT("RimColour"), RimColour);
      Dynamic->SetScalarParameterValue(TEXT("RimStrength"), RimBase);
    }
  }
  if (UStaticMeshComponent* Disc = Ring.Get()) {
    if (UMaterialInstanceDynamic* Dynamic = Cast<UMaterialInstanceDynamic>(Disc->GetMaterial(0))) Dynamic->SetVectorParameterValue(TEXT("RingColour"), RimColour);
  }
}

void FCyberlaneBody::Lamps(const FLinearColor& Colour, float DeltaSeconds, float BlendSeconds) {
  const bool bFirst = !bLampsSet;
  if (bFirst) {
    LampFrom = LampTo = Colour;
    LampAge = BlendSeconds;
  } else if (Colour != LampTo) {
    // A capture during a blend starts from the colour on the screen (units.ts:735-744).
    LampFrom = LampShown;
    LampTo = Colour;
    LampAge = 0.f;
  } else {
    LampAge = FMath::Min(LampAge + DeltaSeconds, BlendSeconds);
  }
  const FLinearColor Shown = LampAge < BlendSeconds ? FMath::Lerp(LampFrom, LampTo, FMath::SmoothStep(0.f, BlendSeconds, LampAge)) : LampTo;
  if (!bFirst && Shown == LampShown) return;
  bLampsSet = true;
  LampShown = Shown;
  // The glTF parent multiplies its emissive texture (the delivered lamps, white where they burn) by this factor.
  for (const TWeakObjectPtr<UMaterialInstanceDynamic>& Skin : Skins) {
    if (UMaterialInstanceDynamic* Dynamic = Skin.Get()) Dynamic->SetVectorParameterValue(TEXT("EmissiveFactor"), LampShown);
  }
}

void FCyberlaneBody::SetShown(bool bInShown) {
  if (bShown == bInShown) return;
  bShown = bInShown;
  RestartSprings();
  if (AActor* Owner = Actor.Get()) Owner->SetActorHiddenInGame(!bShown);
}

void FCyberlaneBody::RestartSprings() {
  UCyberlaneFigureAnimInstance* Instance = Anim.Get();
  const USkeletalMeshComponent* Lead = Mesh.Get();
  if (Instance && Lead) Instance->SetPostMix(bShown ? CyberlaneSpringsOf(ModelInfo->Id, *Lead) : FCyberlanePostMix());
}

void FCyberlaneBody::SetOwn(bool bOwn) {
  if (bOwnRing == bOwn) return;
  bOwnRing = bOwn;
  UMaterialInstanceDynamic* Dynamic = RingSkin.Get();
  if (!Dynamic) return;
  // A copy whose M_FxRing was built before the own accent (make_figure_materials.py) has no Span: its quad keeps its
  // size, or the plain ring would grow by a quarter.
  float Unused = 0.f;
  if (!Dynamic->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("Span")), Unused)) return;
  // The arcs lie at 0.98 / 0.80 of the line's radius and reach 0.054 / 0.80 past it (teamRing.ts): with the line at
  // 0.915 of the quad's half, a quad 1.25 times as wide holds them.
  RingSpan = bOwn ? 1.25f : 1.f;
  Dynamic->SetScalarParameterValue(TEXT("Own"), bOwn ? 1.f : 0.f);
  Dynamic->SetScalarParameterValue(TEXT("Span"), RingSpan);
}

bool FCyberlaneBody::Socket(FName Name, FTransform& Out) const {
  const USkeletalMeshComponent* Lead = Mesh.Get();
  if (!Lead || !Lead->DoesSocketExist(Name)) return false;
  Out = Lead->GetSocketTransform(Name);
  return true;
}
