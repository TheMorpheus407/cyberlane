// MAGPIE's Uplink channel, transitions and respawn, from docs/unreal/modules/fx/magpie.md
// and Fx.md §9. Browser reference: packages/client/src/game/magpieFx/reactionFx.ts (67-123).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "MagpieScrap.h"

namespace {
using namespace CyberlaneMagpie;

constexpr double Cm = 100.0;
constexpr float RoadHeight = 0.095f;
constexpr int32 GroundCrater = 0;
constexpr int32 GroundGearClock = 3;
constexpr int32 GroundWreck = 5;
const FName GroundPool(TEXT("magpie:ground"));
const FName MastSocket(TEXT("socket_hand_r"));

FVector2D GroundMetres(const FCyberlaneFxBeat& Beat) {
  return CyberlaneCoords::WorldToMap(Beat.At);
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  const float P = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const int32 Tag = 5000 + Beat.Source;

  FCyberlaneFxMesh Clock;
  Clock.Pool = GroundPool;
  Clock.Life = 0.12f;
  Clock.At = CyberlaneCoords::MapToWorld(At.X, At.Y, RoadHeight);
  Clock.Scale0 = CyberlaneCoords::ThreeToWorld(1.7, 1.0, 1.7);
  Clock.Team = Beat.Team;
  Clock.Accent = Rust;
  Clock.Mode = static_cast<float>(GroundGearClock);
  Clock.Intensity = 1.1f + 0.3f * Ant;
  Clock.P1 = 0.f;
  Clock.Extra = FVector4f(P, Ant, Beat.bEnemy ? 1.f : 0.f, 1.7f);
  Clock.Tag = Tag;
  Fx.Emit(Clock);

  // The mast is DOLORES's fist; until the socket answers, a point above MAGPIE.
  FVector Mast;
  if (!Fx.Socket(Beat.Source, MastSocket, Mast)) {
    Mast = CyberlaneCoords::MapToWorld(At.X, At.Y, 1.9);
  }
  Fx.LightHold(Tag, Mast, Rust, 2.4f * Cm, 0.6f + 0.8f * P + 0.6f * Ant, 0.1f, 2);

  if (!Beat.bMote) return;
  Fx.StarFlare(Mast + FVector(0.0, 0.0, 0.1 * Cm), SparkYellow, (0.3f + 0.4f * Ant) * Cm, 0.07f, 2.2f);
  const FVector2D MastMap = CyberlaneCoords::WorldToMap(Mast);
  WeldSparks(Fx, MastMap, static_cast<float>(Mast.Z / Cm), FVector(0.0, 0.6 + Ant, 0.0), 2 + FMath::RoundToInt(3.f * Ant), 4.f + 3.f * Ant, 0.9f);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  const FLinearColor Team = Beat.Team;
  for (int32 I = 0; I < 6; ++I) {
    const float Angle = (static_cast<float>(I) / 6.f) * 2.f * UE_PI;
    const FVector2D RingAt = At + FVector2D(FMath::Sin(Angle), FMath::Cos(Angle)) * 1.2;
    const auto EmitPlate = [RingAt, Team, Angle](FCyberlaneFxRuntime& Runtime) {
      Plate(Runtime, 0.5f, RingAt, Team, Angle, 0.9f, 0.45f, 0.25f);
    };
    if (I == 0) EmitPlate(Fx);
    else Fx.Schedule(Beat.Now + I * 0.01, EmitPlate);
  }
  GearFlash(Fx, 0.5f, At, 0.2f, Team, 1.6f, 0.4f, 0.f, 0.f, 12.f);
  WeldGlare(Fx, At, 1.4f, 1.2f, 0.14f);
  WeldSparks(Fx, At, 1.0f, FVector(0.0, 3.0, 0.0), 22, 12.f, 0.5f);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  Mark(Fx, 1.3f, At, Beat.Team, GroundCrater, 1.5f, 1.5f, Fx.Random().FRandRange(0.f, 2.f * UE_PI));
  GearFlash(Fx, 0.36f, At, 0.25f, Beat.Team, 0.5f, 1.8f, 0.f, 0.f, 4.f);
  WeldGlare(Fx, At, 0.4f, 1.0f, 0.13f);
  WeldSparks(Fx, At, 0.2f, FVector(0.0, 1.5, 0.0), 16, 8.f, 1.2f);
  Chips(Fx, At, 0.3f, FVector(0.0, 1.3, 0.0), 7, 5.5f, Beat.Team, 1.3f);
  Fx.LightBurst(Beat.Now, CyberlaneCoords::MapToWorld(At.X, At.Y, 0.7), Rust, 3.0f * Cm, 1.7f, 0.45f, 0.012f, 4);
}

void BreakChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundMetres(Beat);
  Mark(Fx, 0.9f, At, Beat.Team, GroundWreck, 1.7f, 1.7f, Fx.Random().FRandRange(0.f, 2.f * UE_PI));
  Chips(Fx, At, 0.4f, FVector(0.0, 1.0, 0.0), 6, 4.f, Beat.Team, 1.3f);
}
}  // namespace

CYBERLANE_REGISTER(Ability, MagpieUplink) {
  static const FName Kit(TEXT("magpie"));
  Registry.Add(TEXT("magpie.uplinkChannel"), FCyberlaneAbilityEntry{Kit, &Channel});
  // Fx.md §9: the first channel frame supplies the start picture.
  Registry.Add(TEXT("magpie.uplinkStart"), FCyberlaneAbilityEntry{Kit, [](FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}});
  Registry.Add(TEXT("magpie.uplinkDepart"), FCyberlaneAbilityEntry{Kit, &Depart});
  Registry.Add(TEXT("magpie.uplinkArrive"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("magpie.respawn"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("magpie.uplinkBreak"), FCyberlaneAbilityEntry{Kit, &BreakChannel});
}
