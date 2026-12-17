// One structure on the street, from Figures.md §§3 and 7. Browser references:
// structureModels.ts, structureDirector.ts and units.ts (946–1105).
#include "StructureBody.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFiguresSubsystem.h"
#include "Engine/World.h"

namespace {
const FName DamagedClip(TEXT("damaged"));
const FName ShutdownClip(TEXT("shutdown")), RebootClip(TEXT("reboot"));
const FName OpenClip(TEXT("open")), CloseClip(TEXT("close")), AimBone(TEXT("aim"));

// Section 7 specifies the state envelopes and turn rate. Section 3 specifies the point lights.
constexpr float LedFadeStart = 0.1f;
constexpr float ShutdownFadeEnd = 0.7f;
constexpr float DestroyedFadeEnd = 0.45f;
constexpr float RebootLedStart = 0.5f;
constexpr float DamagedIntegrityShare = 0.5f;
constexpr float RechargePulseBase = 0.55f;
constexpr float RechargePulseAmplitude = 0.45f;
constexpr float RechargePulseHz = 0.8f;
constexpr float DamageFadeSeconds = 0.22f;
constexpr float ProtectedCorePower = 0.12f;
constexpr float OpenLightStartSeconds = 0.2f;
constexpr float AimRadiansPerSecond = 5.f;
constexpr float CoreCandela = 190.f;
constexpr float TowerCandela = 260.f;
constexpr float LightHeightFraction = 0.92f;
constexpr float CoreRangeMetres = 18.f;
constexpr float TowerRangeMetres = 12.f;

struct FStructureLights {
  TOptional<float> Level;
  float LedPower = 1.f;
  float SeqPower = 1.f;
  float CorePower = 1.f;

  void Apply(USkeletalMeshComponent& Piece) const {
    if (Level.IsSet()) Piece.SetScalarParameterValueOnMaterials(TEXT("Level"), Level.GetValue());
    // The figure material has no LedPower: the delivered lamp mask is multiplied by EmissiveFactor.
    Piece.SetVectorParameterValueOnMaterials(TEXT("EmissiveFactor"), FVector(LedPower));
    Piece.SetScalarParameterValueOnMaterials(TEXT("SeqPower"), SeqPower);
    Piece.SetScalarParameterValueOnMaterials(TEXT("CorePower"), CorePower);
  }
};

FLinearColor TeamLight(cl::view::Team Team) {
  // The softened pink and lime of the existing street lights (BodyLayers.cpp).
  static const FLinearColor SideA(1.f, 0.3f, 0.5f);
  constexpr float LimeRed = 0.72f;
  static const FLinearColor SideB(LimeRed, 1.f, 0.3f);
  return Team == cl::view::Team::A ? SideA : Team == cl::view::Team::B ? SideB : FLinearColor::White;
}
}  // namespace

void FCyberlaneStructureBody::Apply(const cl::view::Structure& Structure, const cl::view::Frame& Frame, double Now, float DeltaSeconds) {
  USkeletalMeshComponent* Lead = LeadMesh();
  if (!Lead) return;
  // The layer passes this same footprint scale to the inherited body constructor.
  const float FootprintScale = FMath::Min(1.f, Structure.radius / (Model().Radius + 0.001f));
  Place(CyberlaneCoords::MapToWorld(Structure.pos.x, Structure.pos.y), {0.f, 1.f}, DeltaSeconds);

  UCyberlaneFigureAnimInstance* AnimInstance = Cast<UCyberlaneFigureAnimInstance>(Lead->GetAnimInstance());
  UWorld* World = Lead->GetWorld();
  UCyberlaneFiguresSubsystem* Figures = World ? World->GetSubsystem<UCyberlaneFiguresSubsystem>() : nullptr;
  if (!Figures || !AnimInstance) return;
  const bool bGate = Structure.kind == cl::view::Text("gate");
  const bool bCore = Structure.kind == cl::view::Text("core");
  const bool bUp = Structure.status == cl::view::StructureStatus::Up;
  // Play replaces the tracks. Keep the previous blend inline for the state transitions below.
  constexpr int32 InlineTrackCount = 4;
  const TArray<FCyberlaneClipTrack, TInlineAllocator<InlineTrackCount>> Previous(AnimInstance->GetTracks());
  const bool bFirst = Previous.IsEmpty();
  const auto Sequence = [&](FName Clip) {
    return Figures->Sequence(Model(), Clip);
  };
  const auto PreviousTime = [&](const UAnimSequence* Asset) -> TOptional<float> {
    for (const FCyberlaneClipTrack& Track : Previous)
      if (Track.Sequence == Asset) return Track.Time;
    return {};
  };
  // Advance a state clip from its displayed pose. A body first seen in that state holds the end.
  const auto StateTime = [&](const UAnimSequence* Asset) {
    if (bFirst) return Asset->GetPlayLength();
    const TOptional<float> Time = PreviousTime(Asset);
    return Time.IsSet() ? FMath::Min(Time.GetValue() + DeltaSeconds, Asset->GetPlayLength()) : 0.f;
  };

  const auto Length = [&](FName Clip) {
    const UAnimSequence* Asset = Sequence(Clip);
    return Asset ? Asset->GetPlayLength() : 0.f;
  };
  // Keep the observed start on the display clock even after the shutdown pose has stopped moving.
  struct FDownState {
    double ObservedAt;
    bool bFirstSeenDown;
  };
  static TMap<TWeakObjectPtr<USkeletalMeshComponent>, FDownState> DownStarts;
  FDownState Down{Now, bFirst};
  if (bUp) {
    DownStarts.Remove(Lead);
  } else if (const FDownState* Start = DownStarts.Find(Lead)) {
    Down = *Start;
  } else {
    for (auto It = DownStarts.CreateIterator(); It; ++It)
      if (!It.Key().IsValid()) It.RemoveCurrent();
    DownStarts.Add(Lead, Down);
  }
  const double ClipStart = !bUp && Down.bFirstSeenDown ? Down.ObservedAt - Length(bGate ? ShutdownClip : FName(TEXT("destroyed"))) : Down.ObservedAt;
  const FCyberlaneClipWish Wish = CyberlaneStructureClip(Model(), Structure, Now, ClipStart, Length);
  Play(Wish, DeltaSeconds, Sequence);
  TArray<FCyberlaneClipTrack> Mix = AnimInstance->GetTracks();
  FStructureLights Lights;
  float LampPower = 1.f;
  UAnimSequence* Damaged = Sequence(DamagedClip);
  UAnimSequence* Shutdown = bGate ? Sequence(ShutdownClip) : nullptr;
  if (!bUp) {
    if (bGate) {
      constexpr float RechargedLevel = 0.5f;
      const double Duration = Structure.backOnlineAt - Down.ObservedAt;
      Lights.Level = Duration > 0.0 ? RechargedLevel * FMath::Clamp((Now - Down.ObservedAt) / Duration, 0.0, 1.0) : 0.f;
    }
    UAnimSequence* Fall = Sequence(Wish.Clip);
    if (Fall && Fall->GetPlayLength() > 0.f) {
      const float Time = FMath::Min(Wish.Time, Fall->GetPlayLength());
      const float Progress = Time / Fall->GetPlayLength();
      Lights.LedPower = 1.f - FMath::SmoothStep(LedFadeStart, bGate ? ShutdownFadeEnd : DestroyedFadeEnd, Progress);
      Lights.SeqPower = Lights.LedPower;
      constexpr float LampFadeSeconds = 1.f;
      LampPower = 1.f - FMath::Clamp(Time / LampFadeSeconds, 0.f, 1.f);
      if (bGate) {
        if (Damaged) Mix.Add({Damaged, Damaged->GetPlayLength(), 1.f});
        if (Progress >= 1.f) Lights.SeqPower = RechargePulseBase + RechargePulseAmplitude * FMath::Sin(Now * UE_TWO_PI * RechargePulseHz);
      } else {
        Lights.Level = 0.f;
        Lights.CorePower = Lights.LedPower;
      }
    }
  } else {
    UAnimSequence* Reboot = bGate ? Sequence(RebootClip) : nullptr;
    if (Reboot && (PreviousTime(Shutdown).IsSet() || PreviousTime(Reboot).IsSet())) {
      const float Time = StateTime(Reboot);
      if (Time < Reboot->GetPlayLength()) {
        Mix.Reset();
        Mix.Add({Reboot, Time, 1.f});
        Lights.LedPower = FMath::SmoothStep(RebootLedStart, 1.f, Time / Reboot->GetPlayLength());
      }
    }
    bool bDamaged = Damaged && PreviousTime(Damaged).IsSet();
    if (Structure.visible && Structure.maxIntegrity > 0.f) {
      Lights.Level = FMath::Clamp(Structure.integrity / Structure.maxIntegrity, 0.f, 1.f);
      bDamaged = Lights.Level.GetValue() < DamagedIntegrityShare;
    }
    if (Damaged && bDamaged) {
      const float Time = StateTime(Damaged);
      Mix.Add({Damaged, Time, FMath::SmoothStep(0.f, DamageFadeSeconds, Time)});
    }
    if (bCore) {
      Lights.CorePower = ProtectedCorePower;
      UAnimSequence* Open = Sequence(OpenClip);
      UAnimSequence* Close = Sequence(CloseClip);
      UAnimSequence* Petals = Structure.vulnerable ? Open : (PreviousTime(Open).IsSet() || PreviousTime(Close).IsSet() ? Close : nullptr);
      if (Petals) {
        const float Time = StateTime(Petals);
        Mix.Add({Petals, Time, 1.f});
        const float Blend = Structure.vulnerable ? FMath::SmoothStep(OpenLightStartSeconds, Petals->GetPlayLength(), Time)
                                                 : 1.f - FMath::SmoothStep(0.f, Petals->GetPlayLength(), Time);
        Lights.CorePower = FMath::Lerp(ProtectedCorePower, 1.f, Blend);
      }
    }
  }
  AnimInstance->SetTracks(Mix);

  const float Rest = FMath::DegreesToRadians(Structure.team == cl::view::Team::A ? -90.f : 90.f);
  float Turn = bFirst ? Rest : AnimInstance->GetAimYaw();
  if (bUp) {
    const bool bTarget = Structure.targetId != cl::view::kNoEntity && Frame.find(Structure.targetId);
    const float Goal = bTarget ? FMath::Atan2(-Structure.aim.x, Structure.aim.y) : Rest;
    const float Step = AimRadiansPerSecond * DeltaSeconds;
    Turn += FMath::Clamp(FMath::FindDeltaAngleRadians(Turn, Goal), -Step, Step);
  }
  Aim(AimBone, Turn);

  Lights.Apply(*Lead);
  for (USceneComponent* Child : Lead->GetAttachChildren())
    if (USkeletalMeshComponent* Piece = Cast<USkeletalMeshComponent>(Child)) Lights.Apply(*Piece);
  Light(TeamLight(Structure.team), LampPower * (bCore ? CoreCandela : TowerCandela), Model().Height * FootprintScale * LightHeightFraction,
        bCore ? CoreRangeMetres : TowerRangeMetres);
}
