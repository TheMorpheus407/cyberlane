// HALO's hit guard, kill autograph and death flatline. Sheet: fx/halo.md, "HaloReactions.cpp".
// Browser reference: packages/client/src/game/haloFx/reactionFx.ts:10-53.
#include "HaloDraw.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
constexpr float Cm = 100.f;
constexpr float SignWrite = 0.55f;
constexpr float SignLife = 1.7f;
constexpr float SignHalfWidth = 1.5f;
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));

FVector WorldPoint(const FVector2D& Ground, float Height) {
  return FVector(Ground, Height) * Cm;
}

FCyberlaneFxMesh GroundMark(FName Pool, const FCyberlaneFxBeat& Beat, FVector Position, FVector SheetScale, float Life, float Intensity) {
  FCyberlaneFxMesh Mesh;
  Mesh.Pool = Pool;
  Mesh.At = Position;
  // Sheet Y is up and Z is forward. In Unreal these map to Z and Y respectively.
  Mesh.Scale0 = FVector(SheetScale.X, SheetScale.Z, SheetScale.Y) * Cm;
  Mesh.Team = Beat.Team;
  Mesh.Accent = Beat.Accent;
  Mesh.Life = Life;
  Mesh.Intensity = Intensity;
  return Mesh;
}

void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bHeavy = Beat.bHeavy;
  const auto Aim = HaloDraw::AimOf(Beat.Dir.X, Beat.Dir.Y);
  FCyberlaneBodyPush Push;
  Push.Dir = Aim.U;
  Push.Slide = (bHeavy ? 0.2f : 0.12f) * Cm;
  Push.Tilt = bHeavy ? 0.14f : 0.08f;
  Push.Life = 0.26f;
  Push.Attack = 0.2f;
  Fx.Push(Beat.Target, Beat.Now, Push);

  const float Guard = bHeavy ? 0.95f : 0.8f;
  const FVector2D Impact = FVector2D(Beat.At) / Cm - Aim.U * Guard;
  const float Height = Beat.At.Z / Cm;
  const FVector ImpactWorld = WorldPoint(Impact, Height);
  HaloDraw::FRingOpts Rings;
  Rings.Count = bHeavy ? 3 : 2;
  Rings.From = 0.3f;
  Rings.GapAt = -1.2f;
  Rings.Weight = 0.9f;
  HaloDraw::StandingRings(Fx, bHeavy ? 0.32f : 0.26f, Impact, Height, Aim.Yaw, bHeavy ? 0.9f : 0.7f, Beat.Team, Rings);
  Fx.StarFlare(ImpactWorld, Silver, (bHeavy ? 0.8f : 0.55f) * Cm, 0.1f, 2.0f);

  const int32 Count = Fx.ScaledCount(bHeavy ? 10 : 6);
  const FVector Scatter(-Aim.U, 0.4f);
  Fx.SparkBurst(ImpactWorld, Beat.Team, Silver, Count, 6 * Cm, &Scatter, 1.0f, 0.9f, 1.6f);
  Fx.LightBurst(Beat.Now, ImpactWorld, Beat.Team, 2.0f * Cm, bHeavy ? 1.4f : 1.1f, 0.28f, 0.015f, 3);
}

void GroundRings(FCyberlaneFxRuntime& Fx, const FVector2D& Ground, const FLinearColor& Team, float Life, float Radius, float From, float GapAt,
                 float Weight, float Hdr) {
  HaloDraw::FRingOpts Rings;
  Rings.Count = 2;
  Rings.From = From;
  Rings.GapAt = GapAt;
  Rings.Weight = Weight;
  Rings.Hdr = Hdr;
  HaloDraw::GroundRings(Fx, Life, Ground, Radius, Team, Rings);
}

void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Victim = FVector2D(Beat.At) / Cm;
  static const FName SignPool(TEXT("halo:sign"));
  auto Sign = GroundMark(SignPool, Beat, WorldPoint(Victim, 0.1f), FVector(SignHalfWidth, 1, SignHalfWidth), SignLife, 1.25f);
  Sign.P1 = SignWrite / SignLife;
  Fx.Emit(Sign);

  GroundRings(Fx, Victim, Beat.Team, 0.7f, 2.3f, 0.5f, 2.6f, 0.8f, 1.0f);

  HaloDraw::FSpotOpts Spot;
  Spot.Hdr = 0.9f;
  Spot.RadiusEnd = 1.2f;
  HaloDraw::Spot(Fx, 1.2f, Victim, 1.6f, 6, Beat.Team, Spot);

  // The flare stays at the first point of the stroke while the sign shader advances the nib.
  constexpr float PenX = -1.41f;
  constexpr float PenY = 1.14f;
  // Compared within a hair: MSVC folds the products in single precision in the game target (/fp:fast) and lands one
  // unit in the last place beside the literals.
  constexpr auto Near = [](float A, double B) { return A - float(B) < 1.e-5f && float(B) - A < 1.e-5f; };
  static_assert(Near(PenX, -0.94 * SignHalfWidth) && Near(PenY, 0.76 * SignHalfWidth));
  const FVector2D PenStart = Victim + FVector2D(PenX, PenY);
  Fx.StarFlare(WorldPoint(PenStart, 0.16f), Silver, 0.5f * Cm, 0.14f, 2.2f);
  const int32 Count = Fx.ScaledCount(10);
  Fx.Embers(WorldPoint(Victim, 0), 1.6f * Cm, Silver, Beat.Team, Count, 1.4f, 0.22f * Cm);
  Fx.LightBurst(Beat.Now, WorldPoint(Victim, 1.2f), Beat.Accent, 2.8f * Cm, 1.8f, 0.9f, 0.015f, 4);
}

void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D Fallen = FVector2D(Beat.At) / Cm;
  HaloDraw::FSpotOpts Spot;
  Spot.RadiusEnd = 0.08f;
  Spot.Hdr = 1.1f;
  Spot.Shafts = 0.6f;
  HaloDraw::Spot(Fx, 0.9f, Fallen, 1.5f, 6.5f, Beat.Team, Spot);

  HaloDraw::FBarOpts Bars;
  Bars.Mode = 2;  // Flatline.
  Bars.Hdr = 1.1f;
  HaloDraw::BarRow(Fx, 1.5f, Fallen + FVector2D(0, 1.25), 1.7f, 1.25f, Beat.Team, Bars);

  GroundRings(Fx, Fallen, Beat.Team, 0.8f, 2.2f, 0.6f, 1.0f, 0.7f, 0.85f);

  static const FName CodePool(TEXT("halo:code"));
  const FVector CodeAt = WorldPoint(Fallen + FVector2D(-1.1, -1.0), 0.07f);
  auto Code = GroundMark(CodePool, Beat, CodeAt, FVector(0.5, 1, 2.2), 1.3f, 0.9f);
  Code.Delay = 0.2;
  // Positive sheet ry turns map +Y toward +X, a negative Unreal yaw about +Z.
  Code.Rot.Yaw = -FMath::RadiansToDegrees(UE_PI / 2);
  Fx.Emit(Code);

  HaloDraw::Glints(Fx, Fallen, 1.0f, Beat.Team, 12, 5, &FVector::UpVector, 1.2f, 0.9f);
  Fx.LightBurst(Beat.Now, WorldPoint(Fallen, 1.2f), Beat.Accent, 2.6f * Cm, 1.4f, 0.9f, 0.02f, 3);
}
}  // namespace

CYBERLANE_REGISTER(Ability, HaloReactions) {
  Registry.Add(TEXT("halo.takeHit"), FCyberlaneAbilityEntry{TEXT("halo"), &TakeHit});
  Registry.Add(TEXT("halo.kill"), FCyberlaneAbilityEntry{TEXT("halo"), &Kill});
  Registry.Add(TEXT("halo.death"), FCyberlaneAbilityEntry{TEXT("halo"), &Death});
}
