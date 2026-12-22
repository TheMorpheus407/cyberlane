// The flash at the bore of a structure or of a unit without a kit when its shot leaves.
// docs/unreal/modules/fx/shared.md, "Muzzle.cpp"; Fx.md 7.1 (`shared.muzzle`: the dispatch gives the muzzle point,
// the plume's direction and the radius, 0.28 m times the scale). Browser reference: vfx.ts:81-92, game.ts:4244, 4259-4262.
#include "Runtime/Muzzle.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Shared/Particles.h"

namespace CyberlaneFxMuzzle {
void SharedMuzzle(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName Glow(TEXT("shared:particleGlow"));
  static const FLinearColor Bore = CyberlaneFxRead::Hex(TEXT("fff3d1"));
  const double Radius = Beat.Radius / CyberlaneFxRead::Metres(1.0);
  // Three glows along the plume, each smaller and fainter; the first is the bore's own light.
  for (int32 Index = 0; Index < 3; ++Index) {
    CyberlaneFxParticles::FPiece Piece;
    Piece.Pool = Glow;
    Piece.At = Beat.At + Beat.Dir * (Beat.Radius * (0.2 + 0.48 * Index));
    Piece.Size = Radius * (1.0 - 0.2 * Index);
    Piece.Colour = Index == 0 ? Bore : Beat.Team;
    Piece.Alpha = 1.f - 0.13f * Index;
    Piece.Life = 0.052f;
    CyberlaneFxParticles::Billboard(Fx, Piece);
  }
  // Free: the flash lights the road and the bodies around it for as long as it is seen.
  Fx.LightBurst(Beat.Now, Beat.At + Beat.Dir * Beat.Radius, Beat.Team, Beat.Radius * 6.f, 0.5f, 0.09f, 0.012f, 0);
}
}  // namespace CyberlaneFxMuzzle

CYBERLANE_REGISTER(Ability, SharedMuzzle) {
  Registry.Add(TEXT("shared.muzzle"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxMuzzle::SharedMuzzle});
}
