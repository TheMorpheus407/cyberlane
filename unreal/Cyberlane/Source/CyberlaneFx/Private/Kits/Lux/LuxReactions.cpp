// What happens to LUX rather than what she casts: taking a hit, scoring a kill, dying. In all three the figure
// concerned stays the easiest thing to find: glitter is knocked off her on the struck side, the kill is sealed with
// the GLOSS lip print on the road under a framed click, and her death is the feed being cut: the iris closes dark
// under her and her crown falls.
// docs/unreal/modules/fx/lux.md, "LuxReactions.cpp". Browser reference: luxFx/reactionFx.ts:1-116.
// Fixed: ring on the struck side in the attacker's colour, the kill's frame, click, lip print and ring with their
// delays, the death's iris, broken ring and falling crown. As meant (Fx.md 9): the kill's pearl light is drawn.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxReactions {
using namespace LuxDraw;

// A hit on LUX from the attacker's direction: a ring in the attacker's colour opens on the struck side and her own
// glitter flies off past her. The beat's team slot carries the attacker's colour.
void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  const bool bHeavy = Beat.bHeavy;
  Shove(Fx, Beat.Target, Beat.Now, Aim.U, {.Slide = bHeavy ? 0.18 : 0.1, .Tilt = bHeavy ? 0.1f : 0.05f, .Life = 0.26f, .Attack = 0.2f});
  const FVector Struck = Beat.At - Flat(Aim.U) * Cm(0.55);
  CyberlaneLuxRingPop(Fx, Struck, Beat.Team, 0.16f, bHeavy ? 0.7f : 0.5f, 0.24f);
  Fx.StarFlare(Struck, Pearl(), static_cast<float>(Cm(bHeavy ? 0.8 : 0.55)), 0.1f, 2.1f);
  CyberlaneLuxGlitter(Fx, Beat.At, FVector(Aim.U.X, Aim.U.Y, 0.35), bHeavy ? 12 : 7, 6.5f, 0.8f);
  Fx.LightBurst(Beat.Now, Struck, Beat.Team, static_cast<float>(Cm(2.0)), bHeavy ? 0.78f : 0.6f, 0.26f, 0.015f, 3);
}

// A kill by LUX at the victim's place: "Clip that." The frame snaps on, the shutter clicks, the lip print seals the road.
void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector Victim = AtHeight(Beat.At, 0.0);
  const FVector Chest = AtHeight(Victim, 1.2);
  FCyberlaneFxMesh Frame = Card(Glyph::Brackets, Beat.Team, 0.55f, Chest, 1.9, 1.15);
  Frame.Intensity = 1.7f;
  Frame.Extra.X = 1.f;
  Frame.Ease = 5.f;
  Fx.Emit(Frame);
  CyberlaneLuxShutterClick(Fx, Beat.Now, 0.08f, Chest, Beat.Team, 0.9f);

  // The seal lies a little toward the camera (map +y), upright for it.
  const FVector Seal = Victim + FVector(0.0, Cm(0.2), 0.0);
  FCyberlaneFxMesh Lips = RoadGlyph(Glyph::Lips, Beat.Team, 1.7f, Seal, 0.1, 1.5, 1.25);
  Lips.Delay = 0.12;
  Lips.Accent = Gold();
  Lips.Rot = CyberlaneFxRot(UE_DOUBLE_PI - 0.22);
  Lips.Intensity = 1.35f;
  Lips.Extra.Z = 1.f;
  Lips.Ease = 6.f;
  Fx.Emit(Lips);
  FCyberlaneFxMesh Ring = RoadGlyph(Glyph::Ring, Beat.Team, 1.5f, Seal, 0.095, 1.4, 2.0);
  Ring.Delay = 0.12;
  Ring.Intensity = 1.5f;
  Ring.Extra = FVector4f(0.f, 0.9f, 1.f, 0.f);
  Ring.Ease = 5.f;
  Fx.Emit(Ring);
  FCyberlaneFxMesh Cone = Piece(Pool::Cones, Beat.Team, 0.9f, AtHeight(Victim, 0.02), Size(1.1, 7.0, 1.1));
  Cone.Delay = 0.12;
  Cone.Mode = Light::Cone;
  Cone.Intensity = 1.4f;
  Fx.Emit(Cone);
  EmbersAfter(Fx, Beat.Now, 0.15, Victim, 1.6, Gold(), Pearl(), 14, 1.5f, 0.22);
  LightAfter(Fx, Beat.Now, 0.12, AtHeight(Victim, 1.5), Pearl(), 2.8, 1.2f, 0.8f, 0.015f, 4);
}

// LUX falls: "Cut the feed." The iris shuts dark around her, a broken ring in the cut colour, her crown tumbles down.
void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector Spot = AtHeight(Beat.At, 0.0);
  constexpr double R = 2.1;
  FCyberlaneFxMesh Iris = RoadGlyph(Glyph::Shutter, Beat.Team, 1.5f, Spot, 0.1, R, R);
  Iris.Spin = CyberlaneFxRot(0.5);
  Iris.Intensity = 0.9f;
  Iris.Extra = FVector4f(Glyph::Closes, 0.8f, 1.f, 0.55f);
  Fx.Emit(Iris);
  FCyberlaneFxMesh Broken = RoadGlyph(Glyph::Ring, CutRed(), 1.3f, Spot, 0.095, R * 1.02, R * 1.12);
  Broken.Accent = CutRed();
  Broken.Intensity = 1.1f;
  Broken.Extra = FVector4f(0.7f, 0.9f, 1.f, 1.f);
  Fx.Emit(Broken);
  // The crown: it leaves her head, tumbles and goes out before it lands.
  FCyberlaneFxMesh Crown = RoadGlyph(Glyph::Ring, Beat.Team, 0.8f, Spot, 2.1, 0.45, 0.4);
  Crown.Velocity = FVector(Cm(0.5), 0.0, -Cm(1.9));
  Crown.Spin = CyberlaneFxRot(0.0, 5.5, 2.0);
  Crown.Intensity = 1.2f;
  Crown.Extra = FVector4f(0.f, 2.2f, 0.f, 1.f);
  Fx.Emit(Crown);
  Fx.StarFlare(AtHeight(Spot, 1.4), CutRed(), static_cast<float>(Cm(1.0)), 0.12f, 2.0f);
  CyberlaneLuxGlitter(Fx, AtHeight(Spot, 1.2), FVector(0.0, 0.0, 0.8), 16, 5.5f, 1.2f);
  EmbersAfter(Fx, Beat.Now, 0.2, Spot, R, Pearl(), CutRed(), 10, 1.4f, 0.24);
  Fx.LightBurst(Beat.Now, AtHeight(Spot, 1.0), CutRed(), static_cast<float>(Cm(2.6)), 0.72f, 0.9f, 0.02f, 4);
}
}  // namespace LuxReactions

CYBERLANE_REGISTER(Ability, LuxReactions) {
  Registry.Add(TEXT("lux.takeHit"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxReactions::TakeHit});
  Registry.Add(TEXT("lux.kill"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxReactions::Kill});
  Registry.Add(TEXT("lux.death"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxReactions::Death});
}
