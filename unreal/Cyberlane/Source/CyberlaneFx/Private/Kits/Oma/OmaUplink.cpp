// OMA's Uplink channel, transitions and respawn, from docs/unreal/modules/fx/oma.md
// and Fx.md §9. Browser reference: packages/client/src/game/omaFx/stateFx.ts (10-48) and omaKit.ts (10).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"
#include "OmaDraft.h"

namespace {
using namespace CyberlaneOma;

constexpr double Cm = 100.0;
constexpr float UplinkRadius = 1.45f;
constexpr float LevelSide = 1.25f;
constexpr float LevelHeight = 1.4f;

constexpr float SheetStamp = 0.f;
constexpr float SheetCountdown = 4.f;
constexpr float SheetSeal = 5.f;
constexpr float LineSight = 2.f;
constexpr float MarkDial = 3.f;
constexpr float MarkLevel = 4.f;

FVector2D GroundCm(const FCyberlaneFxBeat& Beat) {
  return FVector2D(Beat.At.X, Beat.At.Y);
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  const float P = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const int32 Tag = UplinkTagBase + Beat.Source;

  FCyberlaneOmaSheetOptions SheetOpts;
  SheetOpts.Ex0 = P;
  SheetOpts.Ex2 = Ant;
  SheetOpts.Intensity = 0.95f + 0.35f * Ant;
  SheetOpts.Tag = Tag;
  Sheet(Fx, Beat.Team, 0.09f, At, UplinkRadius, SheetCountdown, SheetOpts);

  HeldMark(Fx, Beat.Team, At + FVector2D(LevelSide * Cm, 0.0), LevelHeight, 0.6f, MarkLevel, Tag, P, 1.0f + 0.4f * Ant);
  Fx.LightHold(Tag, FVector(At, 0.8 * Cm), Sky, 2.6f * Cm, 0.5f + 0.7f * P + 0.6f * Ant, 0.09f, 2);

  if (!Beat.bMote) return;
  FRandomStream& Random = Fx.Random();
  const float Angle = Random.FRandRange(0.f, 2.f * UE_PI);
  const float Radius = UplinkRadius * (0.55f + 0.4f * Random.FRand());
  FCyberlaneSparkSpec Mote;
  Mote.Kind = ECyberlaneSpark::Ember;
  Mote.Origin = FVector(At.X + FMath::Cos(Angle) * Radius * Cm, At.Y + FMath::Sin(Angle) * Radius * Cm, 0.15 * Cm);
  Mote.Velocity = FVector(0.0, 0.0, (1.2 + 1.6 * P) * Cm);
  Mote.Colour = Random.FRand() < 0.5f ? Sky : Cream;
  Mote.Size = 0.08f * Cm;
  Mote.Life = 0.7f;
  Mote.Hdr = 1.6f;
  Fx.Sparks().Emit(Mote);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  StandingLine(Fx, Beat.Team, 0.5f, At, 0.05f, 7.5f, 0.7f, LineSight, 1.5f);

  FCyberlaneOmaSheetOptions StampOpts;
  StampOpts.Flag = 1.f;
  StampOpts.Intensity = 1.3f;
  Sheet(Fx, Beat.Team, 0.7f, At, UplinkRadius, SheetStamp, StampOpts);

  Fx.StarFlare(FVector(At, 1.4 * Cm), Cream, 1.0f * Cm, 0.14f, 2.4f);
  Fx.Schedule(Beat.Now + 0.05, [At](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(FVector(At, 0.0), UplinkRadius * Cm, Sky, Cream, Runtime.ScaledCount(8), 0.9f, 0.3f * Cm);
  });
  Fx.LightBurst(Beat.Now, FVector(At, 1.4 * Cm), Beat.Team, 3.4f * Cm, 2.0f, 0.45f, 0.015f, 4);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  FCyberlaneOmaSheetOptions SealOpts;
  SealOpts.Ex0 = 2.f;
  SealOpts.Intensity = 1.25f;
  Sheet(Fx, Beat.Team, 1.1f, At, UplinkRadius, SheetSeal, SealOpts);

  StandingLine(Fx, Beat.Team, 0.42f, At, 0.05f, 6.f, 0.6f, LineSight, 1.3f);
  Mark(Fx, Beat.Team, 0.3f, At, 0.4f, 1.0f, MarkDial, 1.2f, 0.08);
  Fx.Schedule(Beat.Now + 0.1, [At](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(FVector(At, 0.0), UplinkRadius * Cm, Sky, Cream, Runtime.ScaledCount(8), 1.0f, 0.3f * Cm);
  });
  Fx.LightBurst(Beat.Now, FVector(At, 1.2 * Cm), Beat.Team, 3.2f * Cm, 1.8f, 0.5f, 0.02f, 4);
}

void BreakChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  FCyberlaneOmaSheetOptions SealOpts;
  SealOpts.Ex0 = 1.f;
  SealOpts.Intensity = 1.0f;
  Sheet(Fx, Beat.Team, 0.5f, At, UplinkRadius, SheetSeal, SealOpts);
  Fx.LightBurst(Beat.Now, FVector(At, 1.0 * Cm), Beat.Team, 2.4f * Cm, 1.0f, 0.3f, 0.015f, 2);
}
}  // namespace

CYBERLANE_REGISTER(Ability, OmaUplink) {
  static const FName Kit(TEXT("oma"));
  Registry.Add(TEXT("oma.uplinkChannel"), FCyberlaneAbilityEntry{Kit, &Channel});
  // Fx.md §9: the first channel frame supplies the start picture.
  Registry.Add(TEXT("oma.uplinkStart"), FCyberlaneAbilityEntry{Kit, [](FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}});
  Registry.Add(TEXT("oma.uplinkDepart"), FCyberlaneAbilityEntry{Kit, &Depart});
  Registry.Add(TEXT("oma.uplinkArrive"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("oma.respawn"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("oma.uplinkBreak"), FCyberlaneAbilityEntry{Kit, &BreakChannel});
}
