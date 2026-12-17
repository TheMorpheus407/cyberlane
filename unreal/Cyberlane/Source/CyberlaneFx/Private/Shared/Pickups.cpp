// A camp buff taken, a purchase gone through, Credits earned by a last hit. docs/unreal/modules/fx/shared.md,
// "Pickups.cpp"; Fx.md 7.1 (`shared.pickup`, `shared.purchase`, `shared.credits`). The dispatch gives the place: the
// unit that took the buff, the living own Operative's drawn position, the last hit's target (unknown: the own
// Operative). The number beside the Credits diamond and the "denied" text are the interface's.
// Browser reference: vfx.ts:14-15, 207-225.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Shared/Particles.h"

namespace CyberlaneFxPickups {
using CyberlaneFxParticles::FPiece;
using CyberlaneFxRead::Metres;

const FName Ring(TEXT("shared:particleRing")), Shards(TEXT("shared:particleShards")), Diamond(TEXT("shared:particleDiamond"));

const FLinearColor& Gold() {
  static const FLinearColor Colour = CyberlaneFxRead::Hex(TEXT("ffd34d"));
  return Colour;
}

FVector Above(const FVector& Feet, double Up, double East = 0.0) {
  return Feet + FVector(Metres(East), 0.0, Metres(Up));
}

// Cool-white rings rise along the figure, each later and smaller, and slivers leave its middle (vfx.ts pickup).
void SharedPickup(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FLinearColor Cool = CyberlaneFxRead::Hex(TEXT("dcefff"));
  for (int32 Index = 0; Index < 3; ++Index) {
    FPiece Hoop;
    Hoop.Pool = Ring;
    Hoop.At = Above(Beat.At, 0.2);
    Hoop.Size = 0.95 - 0.12 * Index;
    Hoop.Grow = 0.8f;
    Hoop.Colour = Cool;
    Hoop.Life = 0.55f;
    Hoop.Delay = 0.09 * Index;
    Hoop.Rise = 3.2;
    Hoop.Extra = 0.8f;  // the line starts at this share of the size
    CyberlaneFxParticles::Ground(Fx, Hoop);
  }
  FPiece Slivers;
  Slivers.Pool = Shards;
  Slivers.At = Above(Beat.At, 1.2);
  Slivers.Size = 1.3;
  Slivers.Colour = Cool;
  Slivers.Life = 0.4f;
  Slivers.Extra = 8.f;  // eight slivers
  CyberlaneFxParticles::Billboard(Fx, Slivers);

  // Free: the buff lights the figure that took it while the rings pass, and motes rise with them.
  Fx.LightBurst(Beat.Now, Slivers.At, Cool, static_cast<float>(Metres(2.6)), 0.7f, 0.5f, 0.04f, 1);
  if (!CyberlaneFxRead::ReducedMotion(CyberlaneFxFrame())) {
    Fx.Embers(Beat.At, static_cast<float>(Metres(0.7)), Cool, FLinearColor::White, Fx.ScaledCount(8), 0.6f, static_cast<float>(Metres(0.2)));
  }
}

// A gold ring at the Operative's feet and four diamonds rising from it in a row, every second one higher and with a
// filled centre (vfx.ts purchase).
void SharedPurchase(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  FPiece Line;
  Line.Pool = Ring;
  Line.At = Above(Beat.At, CyberlaneFxParticles::GroundHeightMetres);
  Line.Size = 1.6;
  Line.Colour = Gold();
  Line.Life = 0.5f;
  Line.Extra = 0.3f;
  CyberlaneFxParticles::Ground(Fx, Line);

  for (int32 Index = 0; Index < 4; ++Index) {
    const bool bOdd = Index % 2 == 1;
    FPiece Coin;
    Coin.Pool = Diamond;
    Coin.At = Above(Beat.At, bOdd ? 1.2 : 0.9, 0.36 * (Index - 1.5));
    Coin.Size = 0.2;
    Coin.Colour = Gold();
    Coin.Life = 0.6f;
    Coin.Delay = 0.06 * Index;
    Coin.Rise = 2.2;
    Coin.Extra = bOdd ? 1.f : 0.f;  // the centre's fill
    CyberlaneFxParticles::Billboard(Fx, Coin);
  }

  // Free: a short gold light on the buyer.
  Fx.LightBurst(Beat.Now, Above(Beat.At, 1.0), Gold(), static_cast<float>(Metres(2.4)), 0.6f, 0.45f, 0.03f, 1);
}

// One small gold diamond where the number rises (vfx.ts credits). No light: it comes with every last hit.
void SharedCredits(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  FPiece Coin;
  Coin.Pool = Diamond;
  Coin.At = Above(Beat.At, 1.25);
  Coin.Size = 0.17;
  Coin.Colour = Gold();
  Coin.Life = 0.5f;
  Coin.Rise = 1.3;
  Coin.Extra = 1.f;
  CyberlaneFxParticles::Billboard(Fx, Coin);
}
}  // namespace CyberlaneFxPickups

CYBERLANE_REGISTER(Ability, SharedPickups) {
  using namespace CyberlaneFxPickups;
  Registry.Add(TEXT("shared.pickup"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedPickup});
  Registry.Add(TEXT("shared.purchase"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedPurchase});
  Registry.Add(TEXT("shared.credits"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedCredits});
}
