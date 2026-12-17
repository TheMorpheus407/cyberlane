// OPAL's Uplink channel, transitions and respawn, from docs/unreal/modules/fx/opal.md
// and Fx.md §9. Browser reference: packages/client/src/game/opalFx/uplinkFx.ts (1-116).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneCoords.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"
#include "OpalParts.h"

namespace {
using namespace CyberlaneOpal;

constexpr double Cm = 100.0;
constexpr float CaseRadius = 1.05f;
constexpr float RimRadius = 1.7f;
constexpr float Hold = 0.1f;

constexpr float GroundSeal = 1.f;
constexpr float GroundUplink = 2.f;
constexpr float LineWhole = 0.f;
constexpr float LineClosing = 2.f;

const FLinearColor Pearl(FColor::FromHex(TEXT("f3eeff")));
const FLinearColor Lilac(FColor::FromHex(TEXT("c7b2ff")));
const FLinearColor Ice(FColor::FromHex(TEXT("bfe4ff")));
const FLinearColor BreakRed(FColor::FromHex(TEXT("ff3b5c")));
const FLinearColor FlareWhite(FColor::FromHex(TEXT("ffffff")));

const FName GroundPool(TEXT("opal:ground"));
const FName CasePool(TEXT("opal:case"));
const FName FramePool(TEXT("opal:frame"));
const FName MirrorPool(TEXT("opal:mirror"));
const FName SeamPool(TEXT("opal:seam"));
const FName SpearPool(TEXT("opal:spear"));

FVector2D GroundCm(const FCyberlaneFxBeat& Beat) {
  return FVector2D(Beat.At.X, Beat.At.Y);
}

void VerticalLance(FCyberlaneFxRuntime& Fx, const FVector2D& At, bool bUp, const FLinearColor& Team, double Delay = 0.0) {
  FCyberlaneFxMesh Lance;
  Lance.Pool = SpearPool;
  Lance.Delay = Delay;
  Lance.Life = 0.34f;
  Lance.At = FVector(At, (bUp ? 0.6 : 7.0) * Cm);
  Lance.Scale0 = CyberlaneCoords::ThreeToWorld(0.5, 0.5, 2.2);
  Lance.Scale1 = CyberlaneCoords::ThreeToWorld(0.2, 0.2, 6.4);
  Lance.Velocity.Z = (bUp ? 9.0 : -4.0) * Cm;
  Lance.Rot = CyberlaneFxRot(0.0, bUp ? -UE_DOUBLE_HALF_PI : UE_DOUBLE_HALF_PI);
  Lance.Team = Team;
  Lance.Accent = Lilac;
  Lance.Mode = 0.1f;
  Lance.Intensity = 1.4f;
  Lance.Extra.X = 0.3f;
  Lance.Ease = 3.f;
  Fx.Emit(Lance);
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  const float P = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const int32 Tag = Beat.Source;

  FCyberlaneFxMesh Ground;
  Ground.Pool = GroundPool;
  Ground.Life = Hold;
  Ground.At = FVector(At, 0.092 * Cm);
  Ground.Scale0 = FVector(RimRadius, RimRadius, 1.0) * Cm;
  Ground.Team = Beat.Team;
  Ground.Accent = Lilac;
  Ground.P1 = GroundUplink;
  Ground.Intensity = 0.95f + 0.3f * Ant;
  Ground.Extra = FVector4f(P, 0.25f + 0.4f * P, Beat.bEnemy ? 1.f : 0.f, 0.f);
  Ground.Tag = 4000 + Tag;
  Fx.Emit(Ground);

  const float Radius = CaseRadius - 0.2f * Ant;
  FCyberlaneFxMesh Case;
  Case.Pool = CasePool;
  Case.Life = Hold;
  Case.At = FVector(At, 0.05 * Cm);
  Case.Scale0 = FVector(Radius, Radius, 2.2) * Cm;
  Case.Team = Beat.Team;
  Case.Accent = Lilac;
  Case.Intensity = 0.7f + 0.4f * P + 0.5f * Ant;
  Case.Extra = FVector4f(FMath::Max(P, Ant), Beat.bEnemy ? 1.f : 0.f, 0.f, 0.f);
  Case.Tag = 4100 + Tag;
  Fx.Emit(Case);

  const double StartedAt = Beat.Now - Beat.Since;
  const double Turn = StartedAt + Beat.Since * 0.9 + Ant * Ant * 5.0;
  FCyberlaneFxMesh Oval;
  Oval.Pool = FramePool;
  Oval.Life = Hold;
  Oval.At = FVector(At, 1.32 * Cm);
  Oval.Scale0 = CyberlaneCoords::ThreeToWorld(1.5 * (1.0 - 0.35 * Ant), 1.5, 1.5);
  Oval.Rot = CyberlaneFxRot(Turn);
  Oval.Team = Beat.Team;
  Oval.Accent = Lilac;
  Oval.Mode = 0.15f + P;
  Oval.Intensity = 0.9f + 0.3f * P + 0.5f * Ant;
  Oval.P1 = LineWhole;
  Oval.Extra = FVector4f(0.3f, 0.f, 0.5f + 0.5f * Ant, 0.f);
  Oval.Tag = 4200 + Tag;
  Fx.Emit(Oval);

  Fx.LightHold(4000 + Tag, FVector(At, 1.3 * Cm), Pearl, 2.6f * Cm, 0.5f + 0.6f * P + 0.8f * Ant, Hold, 2);

  if (!Beat.bMote) return;
  FRandomStream& Random = Fx.Random();
  const float Angle = Random.FRandRange(0.f, 2.f * UE_PI);
  const float R = CaseRadius * 0.9f;
  FCyberlaneSparkSpec Mote;
  Mote.Kind = ECyberlaneSpark::Ember;
  Mote.Origin = FVector(At.X + FMath::Cos(Angle) * R * Cm, At.Y + FMath::Sin(Angle) * R * Cm, 0.15 * Cm);
  Mote.Velocity = FVector(0.0, 0.0, (1.1 + 1.4 * Ant) * Cm);
  Mote.Colour = Random.FRand() < 0.5f ? Pearl : Ice;
  Mote.Size = 0.06f * Cm;
  Mote.Life = 1.1f;
  Mote.Hdr = 1.5f;
  Mote.Gravity = -0.5f * Cm;
  Mote.Drag = 0.6f;
  Fx.Sparks().Emit(Mote);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  OvalFrame(Fx, 0.26f, At, 1.32f, 0.f, 1.5f, 1.5f, Beat.Team, [](FCyberlaneFxMesh& Frame) {
    Frame.Scale0 = CyberlaneCoords::ThreeToWorld(1.0, 1.5, 1.5);
    Frame.Scale1 = CyberlaneCoords::ThreeToWorld(0.03, 1.9, 1.5);
    Frame.Rot = CyberlaneFxRot(0.0, LEAN);
    Frame.Intensity = 1.8f;
    Frame.Ease = 2.f;
  });
  VerticalLance(Fx, At, true, Beat.Team, 0.05);
  Fx.StarFlare(FVector(At, 1.3 * Cm), FlareWhite, 1.3f * Cm, 0.14f, 2.2f);

  FCyberlaneFxMesh Ground;
  Ground.Pool = GroundPool;
  Ground.Life = 1.1f;
  Ground.At = FVector(At, 0.092 * Cm);
  Ground.Scale0 = FVector(RimRadius, RimRadius, 1.0) * Cm;
  Ground.Team = Beat.Team;
  Ground.Accent = Lilac;
  Ground.P1 = GroundSeal;
  Ground.Intensity = 1.0f;
  Ground.Extra.Y = 0.5f;
  Fx.Emit(Ground);

  Mist(Fx, At, 1.0f, FVector2D::ZeroVector, 10, 1.4f, 1.2f);
  Fx.LightBurst(Beat.Now, FVector(At, 1.4 * Cm), Pearl, 3.4f * Cm, 2.2f, 0.4f, 0.015f, 4);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  const FLinearColor Team = Beat.Team;
  VerticalLance(Fx, At, false, Team, 0.0);

  Fx.Schedule(Beat.Now + 0.1, [At, Team](FCyberlaneFxRuntime& Runtime) {
    OvalFrame(Runtime, 0.5f, At, 1.32f, 0.f, 1.5f, 1.5f, Team, [](FCyberlaneFxMesh& Frame) {
      Frame.Scale0 = CyberlaneCoords::ThreeToWorld(0.03, 1.9, 1.5);
      Frame.Scale1 = CyberlaneCoords::ThreeToWorld(1.5, 1.5, 1.5);
      Frame.Rot = CyberlaneFxRot(0.0, LEAN);
      Frame.Intensity = 1.8f;
      Frame.Ease = 3.f;
    });

    FCyberlaneFxMesh Mirror;
    Mirror.Pool = MirrorPool;
    Mirror.Life = 0.5f;
    Mirror.At = FVector(At.X, At.Y - 0.02 * Cm, 1.32 * Cm);
    Mirror.Scale0 = CyberlaneCoords::ThreeToWorld(0.2, 1.4, 1.0);
    Mirror.Scale1 = CyberlaneCoords::ThreeToWorld(1.4, 1.4, 1.0);
    Mirror.Rot = CyberlaneFxRot(0.0, LEAN);
    Mirror.Team = Team;
    Mirror.Accent = Lilac;
    Mirror.Intensity = 1.3f;
    Mirror.Extra.X = 0.3f;
    Mirror.Ease = 3.f;
    Runtime.Emit(Mirror);

    FCyberlaneFxMesh Ground;
    Ground.Pool = GroundPool;
    Ground.Life = 1.0f;
    Ground.At = FVector(At, 0.092 * Cm);
    Ground.Scale0 = FVector(0.6, 0.6, 1.0) * Cm;
    Ground.Scale1 = FVector(RimRadius, RimRadius, 1.0) * Cm;
    Ground.Team = Team;
    Ground.Accent = Lilac;
    Ground.P1 = GroundSeal;
    Ground.Intensity = 1.2f;
    Ground.Extra.Y = 0.6f;
    Ground.Ease = 3.f;
    Runtime.Emit(Ground);

    Runtime.StarFlare(FVector(At, 1.3 * Cm), FlareWhite, 1.1f * Cm, 0.14f, 2.2f);
    Mist(Runtime, At, 0.8f, FVector2D::ZeroVector, 10, 1.6f, 1.1f);
  });

  Fx.LightBurst(Beat.Now + 0.08, FVector(At, 1.2 * Cm), Pearl, 3.4f * Cm, 2.0f, 0.5f, 0.02f, 4);
}

void BreakChannel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = GroundCm(Beat);
  OvalFrame(Fx, 0.4f, At, 1.32f, 0.f, 1.5f, 1.7f, BreakRed, [](FCyberlaneFxMesh& Frame) {
    Frame.Mode = -1.f;
    Frame.Intensity = 1.1f;
    Frame.Extra.X = 0.8f;
  });
  for (int32 I = 0; I < 3; ++I) {
    FCyberlaneFxMesh Seam;
    Seam.Pool = SeamPool;
    Seam.Delay = I * 0.03;
    Seam.Life = 0.4f;
    Seam.At = FVector(At.X + (I - 1) * 0.5 * Cm, At.Y, (0.5 + I * 0.25) * Cm);
    Seam.Scale0 = CyberlaneCoords::ThreeToWorld(0.045, 1.3, 1.0);
    Seam.Rot = CyberlaneFxRot(0.0, 0.0, (I - 1) * 0.5);
    Seam.Team = Beat.Team;
    Seam.Accent = Lilac;
    Seam.Mode = -1.f;
    Seam.Intensity = 1.3f;
    Seam.P1 = LineClosing;
    Seam.Extra.Y = 1.f;
    Fx.Emit(Seam);
  }
  Fx.SparkBurst(FVector(At, 1.3 * Cm), Pearl, BreakRed, Fx.ScaledCount(10), 6.f * Cm, nullptr, 0.65f, 0.9f, 1.6f);
  Fx.LightBurst(Beat.Now, FVector(At, 1.2 * Cm), BreakRed, 2.6f * Cm, 1.3f, 0.3f, 0.015f, 3);
}
}  // namespace

CYBERLANE_REGISTER(Ability, OpalUplink) {
  static const FName Kit(TEXT("opal"));
  Registry.Add(TEXT("opal.uplinkChannel"), FCyberlaneAbilityEntry{Kit, &Channel});
  // Fx.md §9: the first channel frame supplies the start picture.
  Registry.Add(TEXT("opal.uplinkStart"), FCyberlaneAbilityEntry{Kit, [](FCyberlaneFxRuntime&, const FCyberlaneFxBeat&) {}});
  Registry.Add(TEXT("opal.uplinkDepart"), FCyberlaneAbilityEntry{Kit, &Depart});
  Registry.Add(TEXT("opal.uplinkArrive"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("opal.respawn"), FCyberlaneAbilityEntry{Kit, &Arrive});
  Registry.Add(TEXT("opal.uplinkBreak"), FCyberlaneAbilityEntry{Kit, &BreakChannel});
}
