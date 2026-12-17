// LUX's self-cast and her ultimate: the ring-light crown. Wind-up: a thin ring of light in her team colour opens
// above her head. Release: the ring drops to the road and runs out to the Program's exact radius. The ultimate is
// the photograph of the whole fight: an iris closes over the area, then the flash, stage lamps come on behind the
// fight and the Lux eye stays on the road in front of her.
// docs/unreal/modules/fx/lux.md, "LuxCrown.cpp". Browser reference: luxFx/crownFx.ts:1-152,
// luxFx/luxFxManager.ts:231-250.
// Fixed: crown sizes and its place 0.3 m above the head, the ring on the road at the exact radius, iris then flash
// 0.16 s later, the eye 0.14 s after the flash at 0.56 r in front of her, four lamps at 0.9 r behind the fight,
// glitter only to the sides and the back.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxCrown {
using namespace LuxDraw;

// Height of the crown above the top of her head, metres.
constexpr double CrownLift = 0.3;
// Seconds from the release to the flash (the time the iris takes to close), and from the flash to the Lux eye.
constexpr double FlashAfter = 0.16, EyeAfterFlash = 0.14;
// Map +y is toward the match camera: she rises along it.
const FVector2D TowardCamera(0.0, 1.0);

struct FLamp {
  double Angle, Lean;
};
// Stage lamps of the ultimate: the angle on the area's rim (pi / 2 is away from the camera) and the lean.
constexpr FLamp StageLamps[] = {{UE_DOUBLE_PI * 0.2, -0.14}, {UE_DOUBLE_PI * 0.4, -0.05}, {UE_DOUBLE_PI * 0.6, 0.05}, {UE_DOUBLE_PI * 0.8, 0.14}};

void CrownRing(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, float Life, double From, double To, bool bHeld) {
  FCyberlaneFxMesh Ring = RoadGlyph(Glyph::Ring, Beat.Team, Life, FVector::ZeroVector, 0.0, From, To);
  CyberlaneLuxOnSocket(Fx, Ring, Beat.Source, TEXT("headTop"), Beat.Origin, FVector(0.0, 0.0, Cm(CrownLift)));
  Ring.Intensity = 1.8f;
  Ring.P1 = bHeld ? 1.f : 0.f;
  Ring.Extra = FVector4f(0.f, 1.6f, 0.f, 1.f);
  Ring.Ease = 2.f;
  Fx.Emit(Ring);
}

// From the key press to the release: the crown opens over her head and light gathers on her.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bUlt = Beat.bUltimate;
  const float W = Beat.Windup;
  CrownRing(Fx, Beat, W + 0.05f, 0.14, bUlt ? 0.62 : 0.46, true);
  // She rises onto her toes while the ring opens.
  Shove(Fx, Beat.Source, Beat.Now, TowardCamera, {.Lift = bUlt ? 0.16 : 0.08, .Life = W + 0.1f, .Attack = 0.9f});
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 2.1), Beat.Team, static_cast<float>(Cm(bUlt ? 3.2 : 2.6)), bUlt ? 0.78f : 0.54f, W + 0.2f, W * 0.7f, 3);
}

// The flash of the ultimate and what it leaves standing.
void UltimateFlash(FCyberlaneFxRuntime& Fx, double Now, const FVector& Origin, double R, const FLinearColor& Team, float Hold) {
  Fx.Emit(OnRoad(Road::Pool, Team, Hold, Origin, Size(R, 1.0, R), 1.5f));

  // The Lux eye on the road in front of her: behind her it would lie under her own body and bar as the camera sees them.
  FCyberlaneFxMesh Eye = RoadGlyph(Glyph::Eye, Team, Hold + 0.5f, Origin + FVector(0.0, Cm(0.56 * R), 0.0), 0.11, 1.0, 1.0);
  // A glyph on the road shows its upper edge toward the camera; turned over (negative depth) the eye stands upright.
  Eye.Scale0 = Size(0.42 * R, 1.0, -0.42 * R);
  Eye.Scale1 = Size(0.5 * R, 1.0, -0.5 * R);
  Eye.Accent = Gold();
  Eye.Delay = EyeAfterFlash;
  Eye.Intensity = 1.7f;
  Eye.Extra = FVector4f(0.f, 1.5f, 1.f, 0.f);
  Eye.Ease = 4.f;
  Fx.Emit(Eye);

  for (int32 I = 0; I < UE_ARRAY_COUNT(StageLamps); ++I) {
    const FLamp& Lamp = StageLamps[I];
    const FVector Foot = Origin + FVector(Cm(FMath::Cos(Lamp.Angle) * 0.9 * R), -Cm(FMath::Sin(Lamp.Angle) * 0.9 * R), 0.0);
    FCyberlaneFxMesh Cone = Piece(Pool::Cones, Team, Hold * 0.9f, AtHeight(Foot, 0.02), Size(0.75, 7.0, 0.75));
    Cone.Delay = I * 0.04;
    Cone.Rot = CyberlaneFxRot(0.0, 0.0, Lamp.Lean);
    Cone.Mode = Light::Cone;
    Cone.Intensity = 1.5f;
    Fx.Emit(Cone);
  }
  CyberlaneLuxSparkle(Fx, AtHeight(Origin, 2.3), 1.7f, 0.18f);

  // Glitter leaves from the sides and the back of the ring; the near edge stays clear.
  FRandomStream& Random = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<32>> Glitter;
  const int32 Count = Fx.ScaledCount(26);
  for (int32 I = 0; I < Count; ++I) {
    const double A = UE_DOUBLE_PI * I / 26.0 + Random.FRandRange(-0.2f, 0.2f);
    const double Speed = Random.FRandRange(3.f, 7.f);
    const bool bStreak = I % 3 == 0;
    FCyberlaneSparkSpec& Spark = Glitter.AddDefaulted_GetRef();
    Spark.Kind = bStreak ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond;
    Spark.Origin = AtHeight(Origin + FVector(Cm(FMath::Cos(A) * R), -Cm(FMath::Sin(A) * 0.9 * R), 0.0), Random.FRandRange(0.4f, 1.6f));
    Spark.Velocity = FVector(Cm(FMath::Cos(A) * Speed), -Cm(FMath::Sin(A) * Speed), Cm(Random.FRandRange(1.5f, 4.f)));
    Spark.Colour = bStreak ? Pearl() : Champagne();
    Spark.Size = static_cast<float>(Cm(Random.FRandRange(0.1f, 0.18f)));
    Spark.Life = Random.FRandRange(0.5f, 0.8f);
    Spark.Hdr = 1.7f;
    Spark.Gravity = static_cast<float>(Cm(2.5));
    Spark.Drag = 2.2f;
    Spark.Stretch = bStreak ? 3.8f : 1.f;
  }
  Fx.Sparks().Emit(Glitter);
  EmbersAfter(Fx, Now, 0.0, Origin, 1.2 * R, Pearl(), Champagne(), 22, 1.5f, 0.22);

  Fx.LightBurst(Now, AtHeight(Origin, 2.0), Pearl(), static_cast<float>(Cm(1.6 * R)), 1.56f, 0.5f, 0.01f, 4);
  for (const double Side : {-1.0, 1.0}) {
    Fx.LightBurst(Now, AtHeight(Origin + FVector(Cm(Side * R), -Cm(0.3 * R), 0.0), 1.4), Pearl(), static_cast<float>(Cm(R)), 0.9f, Hold, 0.02f, 4);
  }
}

// The release. The beat's radius is the Program's area.
void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bUlt = Beat.bUltimate;
  const double R = FMath::Max(2.8, Beat.Radius > 0.f ? Metres(Beat.Radius) : 3.0);
  const float Hold = bUlt ? 1.15f : 0.7f;
  Shove(Fx, Beat.Source, Beat.Now, TowardCamera, {.Lift = bUlt ? 0.24 : 0.12, .Life = Hold * 0.7f, .Attack = 0.12f});
  CrownRing(Fx, Beat, Hold, bUlt ? 0.62 : 0.46, bUlt ? 0.7 : 0.5, false);

  // Her one perfect circle: it lands on the road and runs out to the radius (0.9 of its quad), where it stays.
  FCyberlaneFxMesh Circle = RoadGlyph(Glyph::Ring, Beat.Team, bUlt ? 1.5f : 0.9f, Beat.Origin, 0.1, 0.5, 1.1 * R);
  Circle.Intensity = 1.7f;
  Circle.Extra = FVector4f(0.f, 0.7f, 1.f, 0.f);
  Circle.Ease = 7.f;
  Fx.Emit(Circle);

  if (!bUlt) {
    Fx.Emit(OnRoad(Road::Pool, Beat.Team, 0.7f, Beat.Origin, Size(R, 1.0, R), 1.2f));
    CyberlaneLuxSparkle(Fx, AtHeight(Beat.Origin, 1.82 + CrownLift), 0.9f);
    Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 1.4), Pearl(), static_cast<float>(Cm(R)), 0.96f, 0.5f, 0.02f, 4);
    EmbersAfter(Fx, Beat.Now, 0.0, Beat.Origin, 0.9 * R, Pearl(), Champagne(), 10, 1.2f, 0.22);
    return;
  }

  // An iris closes over the area; when it is shut, the flash.
  FCyberlaneFxMesh Iris = RoadGlyph(Glyph::Shutter, Beat.Team, static_cast<float>(FlashAfter) + 0.2f, Beat.Origin, 0.105, 1.1 * R, 1.1 * R);
  Iris.Spin = CyberlaneFxRot(2.2);
  Iris.Intensity = 1.3f;
  Iris.Extra = FVector4f(Glyph::Closes, 0.5f, 1.f, 0.3f);
  Fx.Emit(Iris);
  Fx.Schedule(Beat.Now + FlashAfter, [Origin = Beat.Origin, R, Team = Beat.Team, Hold](FCyberlaneFxRuntime& Runtime) {
    UltimateFlash(Runtime, Runtime.Clock(), Origin, R, Team, Hold);
  });
}
}  // namespace LuxCrown

CYBERLANE_REGISTER(Ability, LuxCrown) {
  Registry.Add(TEXT("lux.castSelfAnticipation"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxCrown::Anticipation});
  Registry.Add(TEXT("lux.castSelfRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxCrown::Release});
}
