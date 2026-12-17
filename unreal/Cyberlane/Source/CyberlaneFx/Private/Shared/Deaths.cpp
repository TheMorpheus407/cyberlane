// A Drone, neutral or summon goes down in smoke and shards; an Operative's gear sheds flakes at the shoulder and two
// lit seams on its arms go dark as it falls. docs/unreal/modules/fx/shared.md, "Deaths.cpp"; Fx.md 7.1
// (`shared.unitDeath`, `shared.operativeDeath`). The fall itself and the dimming of the figure's own lights are Figures'.
// Browser reference: vfx.ts:145-160, vfxElimination.ts:2-10, vfxGearSeams.ts:4-66.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxPoolRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Runtime/FrameRead.h"
#include "Shared/Particles.h"

namespace CyberlaneFxDeaths {
using CyberlaneFxRead::Metres;

const FName SeamPool(TEXT("shared:gearSeam"));
// Two seams per falling Operative; ten Operatives.
constexpr int32 SeamCount = 20;
// The browser drew the seams before its other effects (order 5), on the figure.
constexpr float SeamOrder = 5.f;
constexpr double SeamLife = 0.32;
constexpr double SeamTowardsCamera = 0.13;  // metres nearer to the camera than the bone

// The strip's outline as (share of the way along the bone, metres across), filled by three triangles
// (vfxGearSeams.ts). The shape runs along its side axis from 0 to 1 and across on its up axis: as a ribbon-billboard
// along the bone, "across" is measured on the screen. UV.y carries the across value for the shader's three faces.
void Seam(FCyberlaneFxShape& Shape) {
  static const FVector2f Outline[] = {{0.05f, 0.f}, {0.19f, 0.073f}, {0.76f, 0.049f}, {0.93f, -0.008f}, {0.34f, -0.068f}};
  for (const FVector2f& Corner : Outline) {
    Shape.Positions.Add(FVector3f(Corner.X, 0.f, Corner.Y));
    Shape.UVs.Add(Corner);
  }
  Shape.Triangles = {0, 1, 2, 0, 2, 4, 4, 2, 3};
}

// Full for 45 ms, down to 38 % by 125 ms, held, then to nothing between 190 and 320 ms.
float SeamPower(double Age) {
  const auto Ramp = [Age](double From, double To) { return FMath::Clamp((Age - From) / (To - From), 0.0, 1.0); };
  return static_cast<float>((1.0 - 0.62 * Ramp(0.045, 0.125)) * (1.0 - Ramp(0.19, SeamLife)));
}

/** The seams of one falling Operative, redrawn every frame on its arms. */
struct FSeams {
  cl::view::EntityId Unit = cl::view::kNoEntity;
  double Born = 0.0;
  FLinearColor Team = FLinearColor::White;
};

void DrawSeams(FCyberlaneFxRuntime& Fx, const FSeams& Seams) {
  const double Age = Fx.Clock() - Seams.Born;
  if (Age >= SeamLife || Age < 0.0) return;
  static const FName Bones[2][2] = {{TEXT("rightUpperArm"), TEXT("rightLowerArm")}, {TEXT("leftLowerArm"), TEXT("leftHand")}};
  FVector Eye;
  FQuat Camera;
  const float Power = SeamPower(Age);
  if (Power > 0.f && Fx.View(Eye, Camera)) {
    for (int32 Arm = 0; Arm < 2; ++Arm) {
      FVector From, To;
      // A bone that does not answer: no seam on that arm.
      if (!Fx.Socket(Seams.Unit, Bones[Arm][0], From) || !Fx.Socket(Seams.Unit, Bones[Arm][1], To) || From.Equals(To, 0.1)) continue;
      FCyberlaneFxMesh Strip;
      Strip.Pool = SeamPool;
      Strip.Tag = (Seams.Unit + 1) * 2 + Arm;
      Strip.Life = 0.1f;
      Strip.At = From + (Eye - From).GetSafeNormal() * Metres(SeamTowardsCamera);
      Strip.bBillboard = true;
      Strip.Axis = To - From;
      // The outline's x is a share of the bone, its across value metres.
      Strip.Scale0 = FVector((To - From).Size(), 100.0, 100.0);
      Strip.Team = Seams.Team;
      Strip.Extra = FVector4f(0.f, 0.f, Power, 0.f);
      Fx.Emit(Strip);
    }
  }
  Fx.Schedule(Fx.Clock(), [Seams](FCyberlaneFxRuntime& Next) { DrawSeams(Next, Seams); });
}

// The beat: At where the unit stood, Radius its radius, Team its colour.
void SharedUnitDeath(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName Smoke(TEXT("shared:particleSmoke")), Shards(TEXT("shared:particleShards"));
  static const FLinearColor SmokeGrey = CyberlaneFxRead::Hex(TEXT("ab9a91"));
  const double Size = FMath::Clamp(Beat.Radius / Metres(1.0), 0.85, 1.0);
  const FVector At(Beat.At.X, Beat.At.Y, Metres(Size));

  CyberlaneFxParticles::FPiece Puff;
  Puff.Pool = Smoke;
  Puff.At = At;
  Puff.Size = Size;
  Puff.Grow = 1.7f;
  Puff.Colour = SmokeGrey;
  Puff.Alpha = 0.65f;
  Puff.Life = 0.42f;
  Puff.Rise = 0.95;
  CyberlaneFxParticles::Billboard(Fx, Puff);

  CyberlaneFxParticles::FPiece Burst;
  Burst.Pool = Shards;
  Burst.At = At;
  Burst.Size = Size;
  Burst.Colour = Beat.Team;
  Burst.Life = 0.19f;
  Burst.Extra = 5.f;  // five slivers
  CyberlaneFxParticles::Billboard(Fx, Burst);
}

// The beat: Source the Operative, At where it stood, Team its colour.
void SharedOperativeDeath(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  static const FName Flakes(TEXT("shared:particleGearFlakes")), Shoulder(TEXT("rightShoulder"));
  CyberlaneFxParticles::FPiece Gear;
  Gear.Pool = Flakes;
  if (!Fx.Socket(Beat.Source, Shoulder, Gear.At)) Gear.At = FVector(Beat.At.X, Beat.At.Y, Metres(1.25));
  Gear.Size = 0.93;
  Gear.Tall = 0.64;
  Gear.Colour = Beat.Team;
  Gear.Life = static_cast<float>(SeamLife);
  CyberlaneFxParticles::Billboard(Fx, Gear);

  DrawSeams(Fx, {Beat.Source, Beat.Now, Beat.Team});
}
}  // namespace CyberlaneFxDeaths

CYBERLANE_REGISTER(FxPool, SharedDeaths) {
  using namespace CyberlaneFxDeaths;
  Registry.Add(SeamPool, {SeamCount, SeamOrder, false, TEXT("Shared/GearSeam"), &Seam});
}

CYBERLANE_REGISTER(Ability, SharedDeaths) {
  using namespace CyberlaneFxDeaths;
  Registry.Add(TEXT("shared.unitDeath"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedUnitDeath});
  Registry.Add(TEXT("shared.operativeDeath"), FCyberlaneAbilityEntry{TEXT("shared"), &SharedOperativeDeath});
}
