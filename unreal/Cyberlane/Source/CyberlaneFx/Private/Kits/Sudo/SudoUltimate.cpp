// SUDO's ultimate and her smaller self-cast: a crown that ignites over her, then a dome of wide arches over the
// exact-radius seal. The dome is built to be fought in: its arches stand behind and beside the fight and only skim
// the ground in front, the seal stands back inside every team ring, and nothing is drawn beyond the lane's near edge.
// A cast with bUltimate of any shape is drawn here (the shapes' files forward it, SudoDraw::PlayedAsUltimate).
// docs/unreal/modules/fx/sudo.md, "SudoUltimate.cpp". Browser reference: sudoFx/ultimateFx.ts:1-142, sudoKit.ts:28-45.
// Fixed: the seal at the exact radius, the seven arches' numbers, the cut at the lane's near side, the crown's
// place and sizes, the shards' directions (sides and back only), the lights.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoUltimate {
using namespace SudoDraw;

// One arch: where its crown points (0 toward the camera, pi away), its ellipse and height relative to the radius.
struct FArch {
  double Yaw, Wide, Deep, Tall;
  double Lean;   // sideways, so that the arches cross each other instead of nesting
  double Turn;   // a slow turn while it stands, rad/s
  double Delay;  // seconds after the release at which it starts to sweep in
  bool bWarm;
};
constexpr FArch UltimateArches[] = {
    {UE_PI, 1.9, 1.25, 1.15, 0.1, 0.25, 0.0, false},         {UE_PI + 1.05, 1.6, 1.4, 0.8, -0.3, -0.35, 0.03, false},
    {UE_PI - 1.05, 1.6, 1.4, 0.9, 0.32, 0.3, 0.05, true},    {UE_PI + 0.25, 1.25, 0.95, 1.55, -0.22, -0.2, 0.08, false},
    {0.0, 1.8, 1.1, 0.1, 0.0, 0.15, 0.02, false},
};
constexpr FArch SelfArches[] = {
    {UE_PI, 1.5, 1.1, 0.95, 0.15, 0.3, 0.0, false},
    {UE_PI - 0.9, 1.3, 1.2, 0.75, -0.25, -0.3, 0.04, true},
};

// The crown rides the tail she coils over her head; further up it would cover the unit behind her.
constexpr double CrownHeight = 2.45;
constexpr double CrownBack = 0.35;
// The dome's strokes are cut toward the camera at this share of the radius from her (map +y).
constexpr double NearCut = 1.18;

FVector CrownOf(const FCyberlaneFxBeat& Beat) {
  return AtHeight(Beat.Origin - FVector(0.0, Cm(CrownBack), 0.0), CrownHeight);
}

// From the key press to the release: the crown spins up over her head and light gathers on her.
void Anticipation(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bUltimate = Beat.bUltimate;
  const float Windup = Beat.Windup;
  const double Grown = bUltimate ? 1.25 : 0.9;

  FCyberlaneFxMesh Crown = Piece(Pool::Spinners, Beat, Windup + 0.12f, CrownOf(Beat), Size(0.3, 1.0, 0.3));
  Crown.Scale1 = Size(Grown, 1.0, Grown);
  Crown.Rot = CyberlaneFxRot(0.0, 0.16);
  Crown.Spin = CyberlaneFxRot(6.0);
  Crown.P1 = static_cast<float>(Beat.Now * 2.5);
  Crown.Intensity = 1.25f;
  Crown.Extra.X = 0.5f;
  Crown.Ease = 2.f;
  Fx.Emit(Crown);

  // She rises off the road while the crown spins up.
  Shove(Fx, Beat.Source, Beat.Now, FVector(0.0, 1.0, 0.0), {.Lift = bUltimate ? 0.22 : 0.12, .Life = Windup + 0.1f, .Attack = 0.9f});
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 1.5), Beat.Team, Cm(bUltimate ? 3.4 : 2.8), bUltimate ? 1.2f : 0.9f, Windup + 0.2f, Windup * 0.7f, 3);
  Fx.StarFlare(CrownOf(Beat), CoreWhite(), Cm(bUltimate ? 1.0 : 0.7), Windup + 0.06f, 2.2f);
}

// The release: the seal on the road at the exact radius, the dome's arches, the crown, shards outward.
void Release(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bUltimate = Beat.bUltimate;
  const double Radius = FMath::Max(2.8, Beat.Radius > 0.f ? Beat.Radius / Metre : 3.0);
  const float Hold = bUltimate ? 1.15f : 0.7f;

  // She hangs in the air for the pulse and settles.
  Shove(Fx, Beat.Source, Beat.Now, FVector(0.0, 1.0, 0.0), {.Lift = bUltimate ? 0.34 : 0.18, .Life = Hold * 0.7f, .Attack = 0.12f});

  FCyberlaneFxMesh Ground = SealOn(Beat, Seal::Ultimate, bUltimate ? 1.6f : 0.95f, Beat.Origin, 0.095, 0.98 * Radius, 1.02 * Radius);
  Ground.Spin = CyberlaneFxRot(0.36);
  Ground.Intensity = 1.15f;
  Fx.Emit(Ground);

  const TConstArrayView<FArch> Arches = bUltimate ? MakeArrayView(UltimateArches) : MakeArrayView(SelfArches);
  for (const FArch& Arch : Arches) {
    FCyberlaneFxMesh Arc = Piece(Pool::DomeArcs, Beat, Hold, AtHeight(Beat.Origin, 0.02),
                                    Size(Radius * Arch.Wide * 0.8, Radius * Arch.Tall * 0.7, Radius * Arch.Deep * 0.8));
    Arc.Delay = Arch.Delay;
    if (Arch.bWarm) {
      Arc.Team = Apricot();
      Arc.Accent = WarmWhite();
    }
    Arc.Scale1 = Size(Radius * Arch.Wide, Radius * Arch.Tall, Radius * Arch.Deep);
    Arc.Rot = CyberlaneFxRot(Arch.Yaw, 0.0, Arch.Lean);
    Arc.Spin = CyberlaneFxRot(Arch.Turn);
    Arc.P1 = 4.4f;
    Arc.Intensity = 1.15f;
    Arc.Mode = Stroke::Sweep;
    // The stroke shader cuts at map y = Extra.y + Extra.z, both in metres.
    Arc.Extra = FVector4f(0.f, static_cast<float>(Beat.Origin.Y / Metre), static_cast<float>(Radius * NearCut), 1.f);
    Arc.Ease = 4.f;
    Fx.Emit(Arc);
  }

  const double Crowned = bUltimate ? 1.25 : 0.9;
  FCyberlaneFxMesh Crown = Piece(Pool::Spinners, Beat, Hold, CrownOf(Beat), Size(Crowned, 1.0, Crowned));
  Crown.Scale1 = Size(Crowned + 0.2, 1.0, Crowned + 0.2);
  Crown.Rot = CyberlaneFxRot(0.0, 0.16);
  Crown.Spin = CyberlaneFxRot(4.6);
  Crown.P1 = static_cast<float>(Beat.Now * 2.8);
  Crown.Intensity = 1.35f;
  Crown.Extra.X = 0.85f;
  Fx.Emit(Crown);
  Fx.StarFlare(CrownOf(Beat), CoreWhite(), Cm(bUltimate ? 1.6 : 1.1), 0.16f, 2.4f);

  // Shards leave from the sides and the back of the ring; the near edge stays clear.
  const int32 Shards = bUltimate ? 30 : 16;
  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<30>> Thrown;
  const int32 Count = Fx.ScaledCount(Shards);
  for (int32 I = 0; I < Count; ++I) {
    const double A = UE_PI * (1.0 + static_cast<double>(I) / Shards) + R.FRandRange(-0.25f, 0.25f);
    const double Out = Radius * R.FRandRange(1.0f, 1.5f);
    const FVector From = Beat.Origin + FVector(Cm(FMath::Cos(A) * Out * 1.15), Cm(FMath::Sin(A) * Out * 0.9), 0.0);
    Thrown.Add(Spark(I % 3 == 0 ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond, AtHeight(From, R.FRandRange(0.55f, 2.05f)),
                     Velocity(Circ(A) * R.FRandRange(6.f, 12.f), R.FRandRange(1.2f, 3.7f)), I % 3 == 0 ? Apricot() : Beat.Team, R.FRandRange(0.2f, 0.36f),
                     R.FRandRange(0.5f, 0.76f), 1.6f));
  }
  Fx.Sparks().Emit(Thrown);
  Fx.Embers(AtHeight(Beat.Origin, 0.0), Cm(1.4 * Radius), Beat.Team, Apricot(), Fx.ScaledCount(bUltimate ? 26 : 12), 1.5f, Cm(0.22));

  const float Peak = bUltimate ? 2.0f : 1.4f;
  for (const double Side : {-1.0, 1.0}) {
    Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + FVector(Cm(Side * 1.3 * Radius), Cm(-0.2 * Radius), 0.0), 1.5), Beat.Team, Cm(1.1 * Radius), Peak, Hold, 0.02f, 4);
  }
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + FVector(0.0, Cm(-0.9 * Radius), 0.0), 1.2), Apricot(), Cm(0.9 * Radius), bUltimate ? 1.4f : 0.9f, Hold * 0.8f, 0.02f, 3);
}
}  // namespace SudoUltimate

CYBERLANE_REGISTER(Ability, SudoUltimate) {
  Registry.Add(TEXT("sudo.castSelfAnticipation"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUltimate::Anticipation});
  Registry.Add(TEXT("sudo.castSelfRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUltimate::Release});
}
