// HALO's Program impact, from docs/unreal/modules/fx/halo.md, "HaloProgramHit.cpp".
// Browser reference: packages/client/src/game/haloFx/programHitFx.ts:18-43.
#include "HaloDraw.h"

#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
constexpr float Cm = 100.f;
constexpr float MillisecondsPerSecond = 1000.f;
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));
const FLinearColor Cobalt = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("2f5bff")));

struct FHitLook {
  float Reach;
  int32 Rings;
  float Life;
  int32 Glints;
  float Speed;
  float LightPeak;
  bool bFloorRing;
};

FHitLook HitLookFor(const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return {1.0f, 3, 0.32f, 8, 8.5f, 1.1f, true};

  struct FShapeLook {
    FName Shape;
    FHitLook Look;
  };
  static const FShapeLook Shapes[] = {
      {TEXT("line"), {1.35f, 4, 0.36f, 22, 12.f, 1.9f, false}},
      {TEXT("cone"), {1.05f, 3, 0.32f, 10, 9.5f, 1.3f, false}},
      {TEXT("circle"), {0.95f, 3, 0.30f, 10, 9.f, 1.3f, true}},
      {TEXT("target"), {1.1f, 3, 0.32f, 12, 9.5f, 1.4f, false}},
  };
  for (const FShapeLook& Entry : Shapes) {
    if (Entry.Shape == Beat.Shape) return Entry.Look;
  }
  return {1.0f, 3, 0.30f, 10, 9.5f, 1.2f, false};
}

void HaloProgramHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FHitLook Look = HitLookFor(Beat);
  const HaloDraw::FAim Aim = HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y);
  const FVector2D Target(Beat.At.X / Cm, Beat.At.Y / Cm);
  const float Height = Beat.At.Z / Cm;
  const FVector2D P = Target - 0.34 * Aim.U;
  const FVector WorldP = FVector(P, Height) * Cm;

  HaloDraw::FRingOpts Standing;
  Standing.Count = Look.Rings;
  Standing.From = 0.22f;
  Standing.GapAt = 0.9f;
  HaloDraw::StandingRings(Fx, Look.Life, P, Height, Aim.Yaw, Look.Reach, Beat.Team, Standing);
  if (Look.bFloorRing) {
    HaloDraw::FRingOpts Floor;
    Floor.Count = 2;
    Floor.From = 0.4f;
    Floor.Weight = 0.8f;
    HaloDraw::GroundRings(Fx, Look.Life + 0.1f, Target, 1.25f * Look.Reach, Beat.Team, Floor);
  }

  Fx.StarFlare(WorldP, Silver, 0.9f * Look.Reach * Cm, 0.12f, 2.3f);
  const FVector GlintDir(Aim.U, 0.28);
  HaloDraw::Glints(Fx, Target, Height, Beat.Team, Look.Glints, Look.Speed, &GlintDir, 0.85f, 1.2f);
  Fx.LightBurst(Beat.Now, WorldP, Cobalt, 2.8f * Cm, Look.LightPeak, 0.34f, 0.015f, 4);

  FCyberlaneBodyPush Push;
  Push.Dir = Aim.U;
  Push.Slide = (Beat.bUltimate ? 0.16f : 0.22f) * Cm;
  Push.Tilt = Beat.bUltimate ? 0.12f : 0.16f;
  Push.Life = 0.28f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Target, Beat.Now, Push);
  Fx.HitStop(Beat.Target, Beat.Now, (Beat.bUltimate ? 44.f : 50.f) / MillisecondsPerSecond);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloProgramHit) {
  Registry.Add(TEXT("halo.programHit"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloProgramHit});
}
