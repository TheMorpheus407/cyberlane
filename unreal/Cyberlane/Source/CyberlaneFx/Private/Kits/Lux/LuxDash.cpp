// LUX's dash: a runway glide. A strip of runway lights comes on along the path ahead, a flash freezes her pose where
// she left (the exposure she leaves behind), two S-curves run down the strip beside her, and the fibre of her
// ponytail draws the line she took (LuxFigure.cpp). Nothing is drawn on the figure itself.
// docs/unreal/modules/fx/lux.md, "LuxDash.cpp". Browser reference: luxFx/runwayDashFx.ts:1-77,
// luxFx/luxFxManager.ts:276-282.
// Fixed: runway width 0.72 and length 1.04 of the dash, two S-curves, afterimage life, nothing on the figure.
// As meant (Fx.md 9): the S-curves and the second light come after the wind-up at any wind-up's length.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxDash {
using namespace LuxDraw;

// How long the launch picture stands after the wind-up; the dash itself takes about a tenth of a second.
constexpr float LaunchHold = 0.5f;
constexpr double RunwayHalfWidth = 0.72;
constexpr int32 DashLightTag = 3000;

void Launch(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  const FVector Along = Flat(Aim.U), Right = Flat(Aim.N);
  const float W = Beat.Windup;
  const double D = Metres(Beat.DashLength);
  const float Life = W + LaunchHold;
  // She leans into the glide and straightens as she arrives.
  Shove(Fx, Beat.Source, Beat.Now + W, Aim.U, {.Tilt = 0.22f, .Life = 0.36f, .Attack = 0.2f});
  Fx.Kick(Beat.Source, Aim.U, 3.2f, 100.f);

  // The runway from where she stands to just past where she lands.
  const double Half = 1.04 * D / 2.0;
  FCyberlaneFxMesh Runway = OnRoad(Road::Runway, Beat.Team, Life, Beat.Origin + Along * Cm(Half), Size(RunwayHalfWidth, 1.0, Half), 1.3f);
  Runway.Rot = CyberlaneFxRot(Aim.Yaw);
  Runway.Extra.X = static_cast<float>(Half / RunwayHalfWidth);
  Fx.Emit(Runway);
  Fx.Ghost(Beat.Source, Beat.Team, Champagne(), Life, 1.5f, TEXT("lux:afterimage"));
  CyberlaneLuxSparkle(Fx, AtHeight(Beat.Origin, 1.5), 0.7f, 0.12f);

  // Two S-curves run down the strip beside her.
  for (const double Side : {-1.0, 1.0}) {
    FCyberlaneFxMesh Curve = Piece(Pool::Ribbons, Beat.Team, LaunchHold * 0.8f, AtHeight(Beat.Origin - Right * Cm(Side * 0.5), 0.75), Size(Side * 0.4 * D, 0.3 * D, 0.96 * D));
    Curve.Delay = W;
    Curve.Rot = CyberlaneFxRot(Aim.Yaw);
    Curve.P1 = 0.3f;
    Curve.Intensity = 1.2f;
    Curve.Mode = Ribbon::Gloss;
    Fx.Emit(Curve);
  }
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 1.1), Pearl(), static_cast<float>(Cm(2.4)), 0.9f, Life, 0.015f, 4);
  LightAfter(Fx, Beat.Now, W, AtHeight(Beat.Origin + Along * Cm(0.6 * D), 0.6), Pearl(), 2.2, 0.72f, LaunchHold, 0.03f, 3);
}

// At the release: glitter left hanging where she stood.
void Peak(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  CyberlaneLuxGlitter(Fx, AtHeight(Beat.Origin, 1.0), FVector(-Aim.U.X, -Aim.U.Y, 0.3), 10, 3.5f, 0.9f);
  EmbersAfter(Fx, Beat.Now, 0.0, Beat.Origin + Flat(Aim.U) * Cm(1.2), 1.3, Pearl(), Champagne(), 6, 0.9f, 0.22);
}

// While she is moving: a light under her and a little glitter left behind, none ahead of or on her.
void Frame(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  Memory(Fx).Units.FindOrAdd(Beat.Source).DashSeen = Beat.Now;
  Fx.LightHold(DashLightTag + Beat.Source, AtHeight(Beat.At, 0.88), Pearl(), static_cast<float>(Cm(2.4)), 0.84f, 0.09f, 3);
  if (!Beat.bEmit) return;
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  FRandomStream& Random = Fx.Random();
  const int32 Count = Fx.ScaledCount(2);
  for (int32 I = 0; I < Count; ++I) {
    const double Side = Random.FRandRange(-0.45f, 0.45f);
    FCyberlaneSparkSpec Flake;
    Flake.Kind = ECyberlaneSpark::Diamond;
    Flake.Origin = AtHeight(Beat.At - Flat(Aim.U) * Cm(0.6) - Flat(Aim.N) * Cm(Side), Random.FRandRange(0.4f, 1.4f));
    Flake.Velocity = FVector(-Aim.U.X * Cm(2.0), -Aim.U.Y * Cm(2.0), Cm(0.4));
    Flake.Colour = I == 0 ? Pearl() : Champagne();
    Flake.Size = static_cast<float>(Cm(Random.FRandRange(0.07f, 0.12f)));
    Flake.Life = 0.4f;
    Flake.Hdr = 1.6f;
    Flake.Gravity = static_cast<float>(Cm(1.5));
    Flake.Drag = 3.f;
    Fx.Sparks().Emit(Flake);
  }
}
}  // namespace LuxDash

CYBERLANE_REGISTER(Ability, LuxDash) {
  Registry.Add(TEXT("lux.castMoveAnticipation"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxDash::Launch});
  Registry.Add(TEXT("lux.castMoveRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxDash::Peak});
  Registry.Add(TEXT("lux.dash"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxDash::Frame});
}
