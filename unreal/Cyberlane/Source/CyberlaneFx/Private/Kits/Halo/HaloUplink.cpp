// HALO's Uplink stage and respawn, from docs/unreal/modules/fx/halo.md, "HaloUplink.cpp".
// Browser counterparts: haloFx/uplinkFx.ts:14-87 and haloFx/haloKit.ts:75.
#include "HaloDraw.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "CyberlaneFxSparks.h"

namespace {
constexpr double Cm = 100.0;
constexpr float StageRadius = 1.9f;
constexpr float BarRadius = 1.596f;
constexpr float MoteRadius = 1.52f;
constexpr float EmberRadius = 1.52f;
constexpr float Hold = 0.1f;
constexpr int32 RingProgress = 3;
constexpr int32 BarBeat = 0;
constexpr int32 BarLevel = 1;
constexpr int32 BarFlatline = 2;
const FLinearColor Cobalt = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#2f5bff")));
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#e4ecff")));
const FLinearColor BreakRed = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("#ff3b5c")));

FVector2D Ground(const FCyberlaneFxBeat& Beat) {
  return FVector2D(Beat.At.X, Beat.At.Y) / Cm;
}

FVector WorldAt(const FVector2D& At, double Height) {
  return FVector(At, Height) * Cm;
}

void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  const float Progress = Beat.Progress;
  const float Ant = Beat.Anticipation;
  const int32 Unit = Beat.Source;

  HaloDraw::FSpotOpts Spot;
  Spot.bHeld = true;
  // The channel spot gains this much HDR over the full progress span (halo.md, uplinkChannel).
  constexpr float SpotProgressHdrGain = 0.35f;
  Spot.Hdr = 0.85f + SpotProgressHdrGain * Progress + 0.6f * Ant;
  Spot.Shafts = 1.2f;
  Spot.Tag = 4000 + Unit;
  HaloDraw::Spot(Fx, Hold, At, 1.25f - 0.55f * Ant, 6.5f, Beat.Team, Spot);

  HaloDraw::FRingOpts Rings;
  Rings.Mode = RingProgress;
  Rings.Span = Progress;
  Rings.Weight = 1 + Ant;
  Rings.Hdr = 1.05f + 0.4f * Ant;
  Rings.Tag = 4100 + Unit;
  HaloDraw::GroundRings(Fx, Hold, At, StageRadius, Beat.Team, Rings);

  HaloDraw::FBarOpts Bars;
  Bars.Mode = BarLevel;
  Bars.Level = FMath::Min(1.f, 1.08f * FMath::Max(0.f, Progress) + 0.04f);
  Bars.Hdr = 1.0f + 0.3f * Ant;
  Bars.Tag = 4200 + Unit;
  HaloDraw::BarRing(Fx, Hold, At, BarRadius, 0.9f + 0.5f * Ant, Beat.Team, Bars);
  Fx.LightHold(Spot.Tag, WorldAt(At, 1.5), Cobalt, 2.6f * Cm, 0.9f + 0.5f * Progress + 0.6f * Ant, 0.09f, 4);

  // HaloKit supplies MoteInterval to dispatch, which delivers each elapsed interval as bMote.
  if (!Beat.bMote) {
    return;
  }
  const float Angle = FMath::FRandRange(0.f, 2 * UE_PI);
  const FVector2D Radial(FMath::Sin(Angle), FMath::Cos(Angle));
  static const FName MicSocket(TEXT("socket_hand_r"));
  FCyberlaneSparkSpec Mote;
  Mote.Kind = ECyberlaneSpark::Diamond;
  if (Fx.Socket(Beat.Source, MicSocket, Mote.Origin)) {
    Mote.Origin.Z += 0.1 * Cm;
  } else {
    Mote.Origin = WorldAt(At + Radial * MoteRadius, 0.2);
  }
  const float Lift = FMath::FRandRange(0.f, 1.4f);
  Mote.Velocity = FVector(Radial * 0.5, 1.6f + Lift + 2 * Ant) * Cm;
  const float ColourRoll = FMath::FRand();
  Mote.Colour = ColourRoll < 0.5f ? Silver : Beat.Team;
  Mote.Size = 0.07f * Cm;
  Mote.Life = 0.7f;
  Mote.Hdr = 1.7f;
  Mote.Gravity = -0.4f * Cm;
  Mote.Drag = 0.6f;
  Fx.Sparks().Emit(Mote);
}

void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = 0.05f;
  Spot.Hdr = 2.0f;
  Spot.Shafts = 0;
  HaloDraw::Spot(Fx, 0.3f, At, 0.7f, 9, Beat.Team, Spot);

  HaloDraw::FRingOpts Rings;
  Rings.Count = 3;
  Rings.From = 0.5f;
  Rings.GapAt = 2.4f;
  Rings.Hdr = 1.2f;
  HaloDraw::GroundRings(Fx, 0.5f, At, 2.85f, Beat.Team, Rings);

  HaloDraw::FBarOpts Bars;
  Bars.Mode = BarFlatline;
  Bars.Hdr = 1.1f;
  HaloDraw::BarRing(Fx, 0.5f, At, BarRadius, 1.4f, Beat.Team, Bars);

  FCyberlaneFxMesh Code;
  Code.Pool = TEXT("halo:code");
  Code.Delay = 0.1;
  Code.Life = 1.0f;
  Code.At = WorldAt(At + FVector2D(-1.0, +0.5), 0.07);
  // Local forward is Unreal Y, and the sheet's positive yaw turns forward toward +X.
  Code.Scale0 = FVector(0.5, 2.0, 1) * Cm;
  Code.Rot.Yaw = -FMath::RadiansToDegrees(UE_PI / 2);
  Code.Team = Beat.Team;
  Code.Accent = Cobalt;
  Code.Intensity = 1.0f;
  Fx.Emit(Code);

  Fx.StarFlare(WorldAt(At, 1.3), Silver, 1.5f * Cm, 0.12f, 2.5f);
  HaloDraw::Glints(Fx, At, 1.2f, Beat.Team, 16, 7, &FVector::UpVector, 0.9f, 1);
  Fx.LightBurst(Beat.Now, WorldAt(At, 1.4), Cobalt, 3.0f * Cm, 2.2f, 0.3f, 0.01f, 4);
}

void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  const FLinearColor Team = Beat.Team;
  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = 1.3f;
  Spot.Hdr = 1.5f;
  Spot.Shafts = 1.4f;
  HaloDraw::Spot(Fx, 0.7f, At, 0.2f, 7, Team, Spot);

  HaloDraw::FRingOpts Rings;
  Rings.Count = 3;
  Rings.From = 0.2f;
  Rings.GapAt = 0.7f;
  Rings.Pool = 0.8f;
  Rings.Hdr = 1.2f;
  HaloDraw::GroundRings(Fx, 0.55f, At, StageRadius, Team, Rings);

  Fx.Schedule(Beat.Now + 0.05, [At, Team](FCyberlaneFxRuntime& Runtime) {
    HaloDraw::FBarOpts Bars;
    Bars.Mode = BarBeat;
    Bars.Hdr = 1.1f;
    HaloDraw::BarRing(Runtime, 0.75f, At, BarRadius, 1.3f, Team, Bars);
    Runtime.StarFlare(WorldAt(At, 1.3), Silver, 1.4f * Cm, 0.14f, 2.5f);
  });
  HaloDraw::Glints(Fx, At, 0.3f, Team, 14, 6, &FVector::UpVector, 1.2f, 1);
  const int32 Count = Fx.ScaledCount(8);
  Fx.Embers(WorldAt(At, 0), EmberRadius * Cm, Team, Silver, Count, 1.1f, 0.2f * Cm);
  Fx.LightBurst(Beat.Now, WorldAt(At, 1.4), Cobalt, 2.8f * Cm, 2.0f, 0.6f, 0.02f, 4);
}

void Break(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D At = Ground(Beat);
  HaloDraw::FBarOpts Bars;
  Bars.Mode = BarFlatline;
  Bars.Hdr = 1.0f;
  HaloDraw::BarRing(Fx, 0.5f, At, BarRadius, 1.1f, BreakRed, Bars);
  HaloDraw::BarRow(Fx, 0.55f, At + FVector2D(0, +0.9), 1.3f, 0.8f, BreakRed, Bars);

  const int32 Count = Fx.ScaledCount(10);
  constexpr float UnusedRadialSpread = 0.65f;  // SparkBurst only reads spread with a direction.
  Fx.SparkBurst(WorldAt(At, 1.1), BreakRed, Beat.Team, Count, 7 * Cm, nullptr, UnusedRadialSpread, 1.0f, 1.6f);
  Fx.LightBurst(Beat.Now, WorldAt(At, 1.0), BreakRed, 2.4f * Cm, 1.2f, 0.34f, 0.015f, 2);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloUplink) {
  Registry.Add(TEXT("halo.uplinkChannel"), FCyberlaneAbilityEntry{TEXT("halo"), &Channel});
  Registry.Add(TEXT("halo.uplinkDepart"), FCyberlaneAbilityEntry{TEXT("halo"), &Depart});
  Registry.Add(TEXT("halo.uplinkArrive"), FCyberlaneAbilityEntry{TEXT("halo"), &Arrive});
  Registry.Add(TEXT("halo.respawn"), FCyberlaneAbilityEntry{TEXT("halo"), &Arrive});
  Registry.Add(TEXT("halo.uplinkBreak"), FCyberlaneAbilityEntry{TEXT("halo"), &Break});
}
