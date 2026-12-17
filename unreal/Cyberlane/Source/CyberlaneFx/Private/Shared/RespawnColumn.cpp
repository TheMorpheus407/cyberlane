// An Operative comes back on its base: a scan column and a ring that closes onto the spot.
// docs/unreal/modules/fx/shared.md, "RespawnColumn.cpp"; Fx.md 7.1 (`shared.respawnColumn`: the dispatch leaves out
// a figure whose kit replaces the column and plays the kit's `respawn` either way).
// Browser reference: vfx.ts:162-168.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/FrameRead.h"
#include "Shared/Particles.h"

namespace CyberlaneFxRespawnColumn {
using CyberlaneFxParticles::FPiece;
using CyberlaneFxRead::Metres;

// The beat: At the spot, Team the Operative's side's colour.
void SharedRespawnColumn(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName Column(TEXT("shared:particleColumn")), Ring(TEXT("shared:particleRing"));
  const FVector OnRoad = Beat.At + FVector(0.0, 0.0, Metres(CyberlaneFxParticles::GroundHeightMetres));

  // From the road to 4 m.
  FPiece Scan;
  Scan.Pool = Column;
  Scan.At = Beat.At + FVector(0.0, 0.0, Metres(2.0));
  Scan.Size = 0.8;
  Scan.Tall = 2.0;
  Scan.Colour = Beat.Team;
  Scan.Life = 0.9f;
  Scan.Extra = 1.f;  // the bands scroll five band lengths over the life
  CyberlaneFxParticles::Billboard(Fx, Scan);

  // The line runs from 0.9 to 0.95 of a size that halves: 1.71 m closing to 0.90 m.
  FPiece Closing;
  Closing.Pool = Ring;
  Closing.At = OnRoad;
  Closing.Size = 1.9;
  Closing.Grow = 0.5f;
  Closing.Colour = Beat.Team;
  Closing.Life = 0.6f;
  Closing.Extra = 0.9f;
  CyberlaneFxParticles::Ground(Fx, Closing);

  FPiece Opening;
  Opening.Pool = Ring;
  Opening.At = OnRoad;
  Opening.Size = 1.4;
  Opening.Colour = FLinearColor::White;
  Opening.Alpha = 0.8f;
  Opening.Life = 0.5f;
  Opening.Delay = 0.25;
  Opening.Extra = 0.3f;
  CyberlaneFxParticles::Ground(Fx, Opening);

  // Free: the column lights the figure and the base while it scans, and motes rise inside the closing ring.
  Fx.LightBurst(Beat.Now, Beat.At + FVector(0.0, 0.0, Metres(1.4)), Beat.Team, static_cast<float>(Metres(3.2)), 1.0f, 0.9f, 0.08f, 2);
  if (!CyberlaneFxRead::ReducedMotion(CyberlaneFxFrame())) {
    Fx.Embers(Beat.At, static_cast<float>(Metres(0.8)), Beat.Team, FLinearColor::White, Fx.ScaledCount(8), 0.8f, static_cast<float>(Metres(0.2)));
  }
}
}  // namespace CyberlaneFxRespawnColumn

CYBERLANE_REGISTER(Ability, SharedRespawnColumn) {
  Registry.Add(TEXT("shared.respawnColumn"), FCyberlaneAbilityEntry{TEXT("shared"), &CyberlaneFxRespawnColumn::SharedRespawnColumn});
}
