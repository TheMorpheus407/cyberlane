// LUX's targeted Program: PIP frames the target, the Applicator locks on it dead straight. Wind-up: viewfinder
// brackets close in on the target, a hairline holds from the Applicator's tip to it. Release: the brackets lock gold,
// the shot runs down the hairline, the shutter clicks on the target.
// docs/unreal/modules/fx/lux.md, "LuxTarget.cpp". Browser reference: luxFx/targetLockFx.ts:1-80.
// Fixed: bracket sizes, chest height 1.15, lock hairline and shot from the tip to the target, the click 0.03 s after
// the release.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxTarget {
using namespace LuxDraw;

const FName Applicator(TEXT("applicator")), Pip(TEXT("pip"));
// Height on a target the frame and the lock are centred on, metres.
constexpr double Chest = 1.15;

// The line from the tip to the target's chest, riding the tip.
FCyberlaneFxMesh LineToTarget(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, float Life, double HalfWidth, float Look, float Intensity) {
  FCyberlaneFxMesh Line = Piece(Pool::Beams, Beat.Team, Life, FVector::ZeroVector, Size(HalfWidth, HalfWidth, 1.0));
  CyberlaneLuxOnSocket(Fx, Line, Beat.Source, Applicator, Beat.Origin);
  Line.Aim = AtHeight(Beat.Aim, Chest);
  Line.Mode = Look;
  Line.Intensity = Intensity;
  Line.Extra.X = static_cast<float>(Metres(FVector::Dist2D(Beat.Aim, Beat.Origin)));
  return Line;
}

void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, false)) return;
  const float W = Beat.Windup;
  const FVector Target = AtHeight(Beat.Aim, Chest);

  // Viewfinder brackets with the record dot close in.
  FCyberlaneFxMesh Frame = Card(Glyph::Brackets, Beat.Team, W + 0.03f, Target, 1.7, 1.0);
  Frame.Intensity = 1.5f;
  Frame.P1 = 1.f;
  Frame.Ease = 2.4f;
  Fx.Emit(Frame);
  Fx.Emit(LineToTarget(Fx, Beat, W + 0.03f, 0.05, Beam::Lock, 1.3f));

  // PIP's ring light comes up while it frames.
  FCyberlaneFxMesh Ring = Card(Glyph::Ring, Beat.Team, W + 0.03f, FVector::ZeroVector, 0.16, 0.26);
  CyberlaneLuxOnSocket(Fx, Ring, Beat.Source, Pip, Beat.Origin);
  Ring.Intensity = 1.7f;
  Ring.P1 = 1.f;
  Ring.Extra = FVector4f(0.f, 1.8f, 0.f, 1.f);
  Fx.Emit(Ring);

  FVector Lens;
  CyberlaneLuxSocketPoint(Fx, Beat.Source, Pip, Beat.Origin, Lens);
  Fx.LightBurst(Beat.Now, Lens, Beat.Team, static_cast<float>(Cm(1.8)), 0.54f, W + 0.1f, W * 0.8f, 2);
  CyberlaneLuxPipShutterAhead(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, W);
}

void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (PlayedAsUltimate(Fx, Beat, true)) return;
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  const FVector Target = AtHeight(Beat.Aim, Chest);
  Shove(Fx, Beat.Source, Beat.Now, -Aim.U, {.Slide = 0.08, .Tilt = 0.06f, .Life = 0.2f, .Attack = 0.25f});
  Fx.Kick(Beat.Source, Aim.U, 3.4f, 100.f);

  // Locked: the brackets turn gold and the centre ring appears.
  FCyberlaneFxMesh Frame = Card(Glyph::Brackets, Beat.Team, 0.42f, Target, 1.0, 0.9);
  Frame.Intensity = 1.7f;
  Frame.Extra.X = 1.f;
  Frame.Ease = 4.f;
  Fx.Emit(Frame);
  Fx.Emit(LineToTarget(Fx, Beat, 0.3f, 0.15, Beam::Shot, 1.4f));

  FVector Muzzle;
  CyberlaneLuxSocketPoint(Fx, Beat.Source, Applicator, Beat.Origin, Muzzle);
  CyberlaneLuxSparkle(Fx, Muzzle, 0.6f);
  CyberlaneLuxPipFlash(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, true);
  CyberlaneLuxShutterClick(Fx, Beat.Now, 0.03f, Target, Beat.Team, 0.75f);
  Fx.LightBurst(Beat.Now, Target, Pearl(), static_cast<float>(Cm(2.6)), 1.02f, 0.3f, 0.03f, 4);
}
}  // namespace LuxTarget

CYBERLANE_REGISTER(Ability, LuxTarget) {
  Registry.Add(TEXT("lux.castTargetAnticipation"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxTarget::Anticipation});
  Registry.Add(TEXT("lux.castTargetRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxTarget::Release});
}
