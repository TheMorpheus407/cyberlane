// HALO's self cast and the Encore shared by all ultimates, from fx/halo.md, "HaloEncore.cpp".
// Browser reference: packages/client/src/game/haloFx/encoreFx.ts:11-50.
#include "HaloEncore.h"

#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "HaloCountIn.h"
#include "HaloDraw.h"

namespace {
constexpr float Cm = 100.f;
constexpr int32 Closing = 4;
// Radius of the cobalt wind-up light in the ultimate column of castSelfAnticipation.
constexpr float UltimateAnticipationLightRadius = 3.4f;
const FLinearColor Cobalt = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("2f5bff")));
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));

struct FLamp {
  float X, Z, LeanX, LeanZ;
};

// Ground offsets per metre of stand-off. Negative Z here faces away from the camera (map north).
constexpr FLamp Lamps[] = {
    {-1, -0.75f, -0.2f, -0.3f},
    {1, -0.75f, -0.2f, 0.3f},
    {-0.55f, -1.15f, -0.32f, -0.16f},
    {0.55f, -1.15f, -0.32f, 0.16f},
};

void DrawLamps(FCyberlaneFxRuntime& Fx, FVector2D Origin, const FLinearColor& Team, int32 Count, float StandOff, float Life, float Radius,
               float Height, float LeanScale, float RadiusEnd, float Hdr, float Shafts) {
  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = RadiusEnd;
  Spot.Hdr = Hdr;
  Spot.Shafts = Shafts;
  for (int32 Index = 0; Index < Count; ++Index) {
    const FLamp& Lamp = Lamps[Index];
    Spot.LeanX = LeanScale * Lamp.LeanX;
    Spot.LeanZ = LeanScale * Lamp.LeanZ;
    const FVector2D Foot = Origin + FVector2D(Lamp.X, Lamp.Z) * StandOff;
    HaloDraw::Spot(Fx, Life, Foot, Radius, Height, Team, Spot);
  }
}

void ScheduleBarRing(FCyberlaneFxRuntime& Fx, double Due, FVector2D Origin, FLinearColor Team, float Life, float Radius, float Height, float Hdr,
                     float Yaw = 0.f) {
  Fx.Schedule(Due, [=](FCyberlaneFxRuntime& Runtime) {
    HaloDraw::FBarOpts Bars;
    Bars.Mode = 0;  // Beat.
    Bars.Hdr = Hdr;
    Bars.Yaw = Yaw;
    HaloDraw::BarRing(Runtime, Life, Origin, Radius, Height, Team, Bars);
  });
}

FVector WorldAt(FVector2D Origin, float Height) {
  return FVector(Origin, Height) * Cm;
}

}  // namespace

void CyberlaneHaloEncoreAnticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bUltimate = Beat.bUltimate;
  const float Windup = Beat.Windup;
  const FVector2D Origin(Beat.Origin.X / Cm, Beat.Origin.Y / Cm);

  DrawLamps(Fx, Origin, Beat.Team, bUltimate ? 4 : 2, bUltimate ? 2.3f : 1.6f, Windup + 0.5f, bUltimate ? 0.95f : 0.7f, bUltimate ? 5.2f : 4.4f, -1.f,
            bUltimate ? 0.7f : 0.5f, bUltimate ? 0.85f : 0.75f, 1.4f);

  HaloDraw::FRingOpts Rings;
  Rings.Mode = Closing;
  Rings.Count = bUltimate ? 4 : 2;
  Rings.Weight = 0.8f;
  HaloDraw::GroundRings(Fx, Windup + 0.1f, Origin, bUltimate ? 2.6f : 1.8f, Beat.Team, Rings);

  FCyberlaneBodyPush Push;
  Push.Dir = FVector2D(0, 1);
  Push.Lift = (bUltimate ? 0.16f : 0.08f) * Cm;
  Push.Life = Windup + 0.1f;
  Push.Attack = 0.9f;
  Fx.Push(Beat.Source, Beat.Now, Push);

  Fx.LightBurst(Beat.Now, WorldAt(Origin, 1.6f), Cobalt, (bUltimate ? UltimateAnticipationLightRadius : 2.6f) * Cm, bUltimate ? 1.3f : 0.9f,
                Windup + 0.2f, 0.7f * Windup, 3);
  Fx.StarFlare(WorldAt(Origin, 2.3f), Silver, (bUltimate ? 0.9f : 0.6f) * Cm, Windup + 0.06f, 2.2f);
}

void CyberlaneHaloEncorePeak(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bUltimate = Beat.bUltimate;
  const FVector2D Origin(Beat.Origin.X / Cm, Beat.Origin.Y / Cm);
  const FLinearColor Team = Beat.Team;
  const float Radius = FMath::Max(bUltimate ? 3.f : 1.6f, Beat.Radius);

  Fx.Kick(Beat.Source, FVector2D(0, 1), bUltimate ? 7 : 4, bUltimate ? 150 : 110);

  HaloDraw::FRingOpts Rings;
  Rings.Count = bUltimate ? 5 : 3;
  Rings.From = 0.25f;
  Rings.GapAt = 2.2f;
  Rings.Pool = bUltimate ? 1.f : 0.6f;
  Rings.Hdr = 1.3f;
  Rings.H = 0.1f;
  HaloDraw::GroundRings(Fx, bUltimate ? 0.8f : 0.55f, Origin, Radius, Team, Rings);

  ScheduleBarRing(Fx, Beat.Now + 0.03, Origin, Team, bUltimate ? 1.3f : 0.8f, 0.98f * Radius, bUltimate ? 2.4f : 1.4f, 1.25f);
  if (bUltimate) {
    ScheduleBarRing(Fx, Beat.Now + 0.1, Origin, Team, 1.0f, 0.55f * Radius, 1.1f, 0.95f, 0.11f);
    DrawLamps(Fx, Origin, Team, 4, 2.3f, 0.9f, 0.7f, 5.6f, 0.6f, 1.1f, 0.8f, 1.6f);
  }

  Fx.StarFlare(WorldAt(Origin, 2.4f), Silver, (bUltimate ? 1.8f : 1.1f) * Cm, 0.16f, 2.8f);
  HaloDraw::Glints(Fx, Origin, 1.6f, Team, bUltimate ? 46 : 18, bUltimate ? 10 : 7, &FVector::UpVector, 1.5f, 1.2f);
  const int32 EmberCount = Fx.ScaledCount(bUltimate ? 22 : 8);
  Fx.Embers(WorldAt(Origin, 0), 0.8f * Radius * Cm, Team, Silver, EmberCount, 1.2f, 0.4f * Cm);

  Fx.LightBurst(Beat.Now, WorldAt(Origin, 1.4f), Cobalt, FMath::Max(4.f, 1.1f * Radius) * Cm, bUltimate ? 2.8f : 1.9f, bUltimate ? 0.8f : 0.5f,
                0.015f, 5);
  const double TeamLightAt = Beat.Now + 0.12;
  Fx.Schedule(TeamLightAt, [Origin, Radius, Team, TeamLightAt](FCyberlaneFxRuntime& Runtime) {
    Runtime.LightBurst(TeamLightAt, WorldAt(Origin, 0.5f), Team, FMath::Max(3.f, Radius) * Cm, 1.2f, 0.9f, 0.06f, 3);
  });
}

CYBERLANE_REGISTER(Ability, HaloEncore) {
  // Each self entry adds its cast gesture before playing the recipe shared by every ultimate shape.
  Registry.Add(TEXT("halo.castSelfAnticipation"), FCyberlaneAbilityEntry{TEXT("halo"), [](FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
                                                                           HaloCountIn(Fx, Beat, TEXT("self"), Beat.bUltimate);
                                                                           CyberlaneHaloEncoreAnticipation(Fx, Beat);
                                                                         }});
  Registry.Add(TEXT("halo.castSelfRelease"), FCyberlaneAbilityEntry{TEXT("halo"), [](FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
                                                                      const FCyberlaneFxBeat Cast = HaloAtMic(Beat, Beat.Now);
                                                                      CyberlaneHaloEncorePeak(Fx, Cast);
                                                                    }});
}
