// A small hot glow on a weapon or device that is charging. It has no life of its own: it is drawn for the frames
// its caller asks, at the point the caller gives for that frame. docs/unreal/modules/fx/shared.md, "ChargePulse.cpp";
// Fx.md 7.1 (`shared.chargePulse`: the own heavy basic wind-up and every Uplink channel from the dispatch, a weapon
// charge from Passives.cpp).
// Browser reference: vfx.ts:126-137 (twelve glows made once, written anew every frame).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Shared/Particles.h"

namespace CyberlaneFxChargePulse {

// The browser's twelve: further requests of a frame are dropped.
constexpr int32 MostPerFrame = 12;
// A pool's instance lives at least this long (Fx.md 5: "a life below 0.04 is 0.04"). A glow asked for every frame
// is refreshed under its tag; one that is no longer asked for is gone this long after its last frame.
constexpr float HeldFor = 0.04f;

/** How many glows the frame at `Clock` has asked for. */
struct FAsked {
  double Clock = -1.0;
  int32 Count = 0;
};

// The beat: At the point, Team the colour to draw, Width the scale (a plain number), Progress the level 0..1.
void SharedChargePulse(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName ChargeGlow(TEXT("shared:particleChargeGlow"));
  FAsked& Asked = Fx.Part<FAsked>();
  if (Asked.Clock != Fx.Clock()) Asked = {Fx.Clock(), 0};
  if (Asked.Count >= MostPerFrame) return;
  const float Level = FMath::Clamp(Beat.Progress, 0.f, 1.f);

  CyberlaneFxParticles::FPiece Glow;
  Glow.Pool = ChargeGlow;
  Glow.At = Beat.At;
  Glow.Size = 0.27 * FMath::Min(1.8, static_cast<double>(Beat.Width)) * (0.70 + 0.50 * Level);
  Glow.Colour = Beat.Team;
  Glow.Alpha = 0.92f;
  Glow.Life = HeldFor;
  Glow.Extra = Level;  // brighter and whiter in the middle with the level
  // The frame's n-th request holds the n-th glow, as the browser's n-th request wrote its n-th.
  Glow.Tag = ++Asked.Count;
  CyberlaneFxParticles::Billboard(Fx, Glow);
}
}  // namespace CyberlaneFxChargePulse

CYBERLANE_REGISTER(Ability, SharedChargePulse) {
  Registry.Add(TEXT("shared.chargePulse"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxChargePulse::SharedChargePulse});
}
