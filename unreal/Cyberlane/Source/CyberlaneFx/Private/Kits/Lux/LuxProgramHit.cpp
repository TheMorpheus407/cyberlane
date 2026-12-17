// LUX's Program contact, from "LuxProgramHit.cpp" in docs/unreal/modules/fx/lux.md
// and the kit table in Fx.md. Browser counterpart: luxFx/programHitFx.ts (lines 1-65).
#include "LuxMarks.h"
#include "CyberlaneAbilityRegistry.h"

namespace {
constexpr double Cm = 100.0;
constexpr float SecondsPerMillisecond = 0.001f;
const FLinearColor Pearl(FColor::FromHex(TEXT("fff4e4")));
const FName TargetShape(TEXT("target"));

struct FHitLook {
  float Ring;
  float Life;
  int32 Glitter;
  float Speed;
  float Light;
};

FHitLook HitLook(const FCyberlaneFxBeat& Beat) {
  if (Beat.bUltimate) return {0.7f, 0.3f, 6, 6.5f, 1.1f};
  if (Beat.Shape == TEXT("line")) return {1.1f, 0.34f, 18, 11.f, 2.0f};
  if (Beat.Shape == TEXT("cone")) return {0.8f, 0.3f, 9, 7.5f, 1.3f};
  if (Beat.Shape == TEXT("circle")) return {0.8f, 0.3f, 9, 7.f, 1.3f};
  if (Beat.Shape == TargetShape) return {0.9f, 0.32f, 10, 8.f, 1.5f};
  return {0.8f, 0.3f, 9, 7.5f, 1.2f};
}

void PlayProgramHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FHitLook Look = HitLook(Beat);
  const FVector2D U = CyberlaneLuxAimOf(Beat.Dir).U;
  const FVector Forward(U, 0.0);
  // The beat supplies the target contact point. The socket lookups and trails in the
  // LuxMarks.cpp glossary belong to recipes that follow a moving bone.
  const FVector P = Beat.At - Forward * (0.3 * Cm);

  CyberlaneLuxRingPop(Fx, P, Beat.Team, 0.25f * Look.Ring, Look.Ring, Look.Life);
  CyberlaneLuxSparkle(Fx, P, 1.3f * Look.Ring);
  CyberlaneLuxGlitter(Fx, Beat.At, FVector(U, 0.3), Look.Glitter, Look.Speed, 0.8f);

  if (Beat.bUltimate || Beat.Shape == TargetShape) {
    FCyberlaneFxMesh Glyph;
    Glyph.Pool = TEXT("lux:glyphs");
    Glyph.Team = Beat.Team;
    Glyph.Accent = Beat.Accent;
    Glyph.bBillboard = true;
    if (Beat.bUltimate) {
      Glyph.Life = 0.45f;
      Glyph.At = Beat.At + FVector::UpVector * (0.05 * Cm);
      Glyph.Scale0 = FVector(1.3 * Cm);
      Glyph.Scale1 = FVector(0.85 * Cm);
      Glyph.Mode = 4.f;  // Viewfinder brackets
      Glyph.Intensity = 1.5f;
      Glyph.Extra.X = 1.f;
      Glyph.Ease = 5.f;
    } else {
      Glyph.Life = 0.6f;
      Glyph.At = Beat.At + Forward * (0.1 * Cm) + FVector::UpVector * (0.6 * Cm);
      Glyph.Velocity.Z = 0.3 * Cm;
      Glyph.Scale0 = FVector(0.6 * Cm);
      Glyph.Scale1 = FVector(0.42 * Cm);
      Glyph.Rot = CyberlaneFxRot(0.0, 0.0, -0.22);  // a billboard turns by its roll in the screen plane
      Glyph.Mode = 3.f;  // GLOSS lip print
      Glyph.Intensity = 1.4f;
      Glyph.Ease = 4.f;
    }
    Fx.Emit(Glyph);
  }

  Fx.LightBurst(Beat.Now, P, Pearl, 2.6 * Cm, Look.Light, Look.Life + 0.04f, 0.015f, 4);

  FCyberlaneBodyPush Push;
  Push.Dir = U;
  Push.Slide = (Beat.bUltimate ? 0.28f : 0.2f) * Cm;
  Push.Tilt = Beat.bUltimate ? 0.2f : 0.15f;
  Push.Life = 0.32f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Target, Beat.Now, Push);
  Fx.HitStop(Beat.Target, Beat.Now, (Beat.bUltimate ? 55.f : 44.f) * SecondsPerMillisecond);
}
}  // namespace

CYBERLANE_REGISTER(Ability, LuxProgramHit) {
  Registry.Add(TEXT("lux.programHit"), FCyberlaneAbilityEntry{TEXT("lux"), &PlayProgramHit});
}
