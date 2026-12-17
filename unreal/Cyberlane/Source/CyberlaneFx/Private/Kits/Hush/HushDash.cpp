// HUSH's dash gate, arrival stamp and stepped wake. Design: docs/unreal/modules/fx/hush.md, HushDash.cpp.
// Browser reference: packages/client/src/game/hushFx/dashFx.ts, lines 10-52.
#include "HushLayout.h"
#include "HushSelfCast.h"
#include "HushShapes.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
constexpr double Cm = 100.0;
constexpr float FrameMode = 1.f;
constexpr float LaneMode = 4.f;
constexpr float CrackMode = 1.f;
const FLinearColor Bone(FColor::FromHex(TEXT("ede6d8")));
const FLinearColor Candle(FColor::FromHex(TEXT("ffb85c")));

struct FWakeRun {
  int32 Count = 0;
  double LastSlab = 0.0;
};

FVector2D MapPoint(const FVector& World) {
  return FVector2D(World.X, World.Y) / Cm;
}

CyberlaneHushLayout::FCyberlaneHushAim DashAim(const FCyberlaneFxBeat& Beat) {
  return CyberlaneHushLayout::AimOf(Beat.Dir.X, Beat.Dir.Y);
}

void EmitPlate(FCyberlaneFxRuntime& Fx, const FVector2D& Point, double Height, double Width, double Length, double Yaw, float Life,
               const FLinearColor& Team, float Style, float Intensity, FVector4f Extra) {
  static const FName Plates(TEXT("hush:plates"));
  FCyberlaneFxMesh Plate;
  Plate.Pool = Plates;
  Plate.At = FVector(Point.X, Point.Y, Height) * Cm;
  Plate.Scale0 = FVector(Width, Length, 1.0) * Cm;
  Plate.Rot.Yaw = -FMath::RadiansToDegrees(Yaw);
  Plate.Life = Life;
  Plate.Team = Team;
  Plate.Accent = Bone;
  Plate.P1 = Style;
  Plate.Intensity = Intensity;
  Plate.Extra = Extra;
  Fx.Emit(Plate);
}

void CastMoveAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastAnticipation(Fx, Beat);
    return;
  }
  const auto Aim = DashAim(Beat);
  const FVector2D Origin = MapPoint(Beat.Origin);
  const double Length = Beat.DashLength / Cm;
  EmitPlate(Fx, Origin + Aim.U * (0.5 * Length), 0.088, 1.3, Length, Aim.Yaw, Beat.Windup + 0.45f, Beat.Team, LaneMode, 1.05f,
            FVector4f(7.f, 0.f, 0.f, 0.f));
  HushShapes::Standing(Fx, Beat.Windup + 0.4f, Origin + Aim.U * 0.7, 0.02f, 1.5f, 2.4f, Aim.Yaw, Beat.Team, 1.06f, [](FCyberlaneFxMesh& Gate) {
    Gate.P1 = FrameMode;
    Gate.Extra.X = 0.12f;
    Gate.Extra.W = HushShapes::FlashShare(Gate.Life);
  });

  FCyberlaneBodyPush Push;
  Push.Dir = Aim.U;
  Push.Tilt = 0.1f;
  Push.Life = 0.42f;
  Push.Attack = 0.25f;
  Fx.Push(Beat.Source, Beat.Now + Beat.Windup, Push);
  Fx.Kick(Beat.Source, Aim.U, 3.2f, 110.f);
  HushShapes::CandleLight(Fx, Origin, 1.1f, 2.6f, 1.4f, Beat.Windup + 0.3f, 0.02f, 3);
}

void CastMoveRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) {
    CyberlaneHushSelfCastRelease(Fx, Beat);
    return;
  }
  const auto Aim = DashAim(Beat);
  const FVector2D Origin = MapPoint(Beat.Origin);
  const FVector2D End = Origin + Aim.U * (Beat.DashLength / Cm);
  HushShapes::Chips(Fx, Origin + Aim.U * 0.7, 1.1f, Aim.U, 10, Beat.Team, 5.5f, 1.2f);
  HushShapes::Dust(Fx, Origin, 1.2f, 8);
  Fx.Schedule(Beat.Now + 0.1, [End, Yaw = Aim.Yaw, Team = Beat.Team](FCyberlaneFxRuntime& Runtime) {
    constexpr float LatticePitch = 0.3f;
    constexpr float CrackDensity = 0.6f;
    EmitPlate(Runtime, End, 0.09, 2.0, 2.0, Yaw, 0.9f, Team, CrackMode, 1.2f, FVector4f(LatticePitch, CrackDensity, 0.f, 0.f));
    HushShapes::Dust(Runtime, End, 1.3f, 10);
    HushShapes::Embers(Runtime, End, 1.0f, 5, Team, 1.0f, 0.3f);
    HushShapes::CandleLight(Runtime, End, 0.9f, 2.8f, 1.5f, 0.4f, 0.015f, 3);
  });
}

void Dash(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector LightAt(Beat.At.X, Beat.At.Y, 1.1 * Cm);
  Fx.LightHold(2000 + Beat.Source, LightAt, Candle, 2.6 * Cm, 1.2f, 0.1f, 3);
  if (!Beat.bEmit) {
    return;
  }

  static TMap<cl::view::EntityId, FWakeRun> Wake;
  FWakeRun& Run = Wake.FindOrAdd(Beat.Source);
  if (Beat.Now - Run.LastSlab > 0.25) {
    Run.Count = 0;
  }
  const auto Aim = DashAim(Beat);
  const float Height = CyberlaneHushLayout::WakeSlabHeight(Run.Count);
  HushShapes::Slab(Fx, 0.62f, MapPoint(Beat.At) - Aim.U * 0.9, 0.02f, 1.5f, Height, 0.5f, Aim.Yaw, Beat.Team, [Height](FCyberlaneFxMesh& Slab) {
    Slab.Scale1 = Slab.Scale0;
    Slab.Scale0.Z = 0.5 * Height * Cm;
    Slab.Ease = 4.f;
    Slab.Extra.W = HushShapes::FlashShare(Slab.Life);
    Slab.Intensity = 1.2f;
  });
  ++Run.Count;
  Run.LastSlab = Beat.Now;
}
}  // namespace

CYBERLANE_REGISTER(Ability, HushDash) {
  Registry.Add(TEXT("hush.castMoveAnticipation"), FCyberlaneAbilityEntry{TEXT("hush"), &CastMoveAnticipation});
  Registry.Add(TEXT("hush.castMoveRelease"), FCyberlaneAbilityEntry{TEXT("hush"), &CastMoveRelease});
  Registry.Add(TEXT("hush.dash"), FCyberlaneAbilityEntry{TEXT("hush"), &Dash});
}
