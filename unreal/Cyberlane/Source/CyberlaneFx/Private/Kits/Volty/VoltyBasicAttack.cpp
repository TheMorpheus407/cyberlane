// VOLTY's basic attack. Ranged: the can fizzes while he squashes down, snaps its tab on the release and throws a
// jagged bolt; where it lands, a comic pop. Up close: the belly-bump is a round shock on the road and the bonk a
// star over the target's head. His clips carry the body (hop, lunge, kickback), so nothing here moves him, and
// the melee wind-up draws nothing (no `volty.basicWindup`).
// docs/unreal/modules/fx/volty.md, "VoltyBasicAttack.cpp". Browser reference: voltyFx/basicAttackFx.ts:1-90.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Volty/VoltyFizz.h"

namespace VoltyBasicAttack {
using namespace VoltyFizz;

/** When the wind-up's fizz was last rolled for (basicPrep is the viewer's own Operative's only). */
struct FPrepFizz {
  double RolledAt = -1.0;
};

// Charge in the can's mouth while he winds up: the bolt sticker swelling, fizz leaking out. Every frame of the wind-up.
void BasicPrep(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D M = Road(Beat.At);
  const double Mh = HeightOf(Beat.At);
  const float P = FMath::Clamp(Beat.Progress, 0.f, 1.f);
  const int32 Held = Tag(EHeld::Prep, Beat.Source);
  HeldMark(Fx, Beat.Team, M, Mh + 0.06, 0.16 + 0.14 * P, Marks::Bolt, Held, 0.9f + 0.5f * P);

  // The sheet's chance of 0.35 + 0.4 p is per frame of the browser (1/60 s): rolled here for the time that has
  // passed, so that the can leaks as much at any frame rate.
  FPrepFizz& Leak = Fx.MatchPart<FPrepFizz>();
  const double Passed = Leak.RolledAt < 0.0 || Fx.Clock() < Leak.RolledAt ? 1.0 / 60.0 : FMath::Min(0.1, Fx.Clock() - Leak.RolledAt);
  Leak.RolledAt = Fx.Clock();
  const double Chance = 1.0 - FMath::Pow(1.0 - (0.35 + 0.4 * P), Passed * 60.0);
  if (Fx.Random().FRand() < Chance) Fizz(Fx, M, Mh, 0.12, 1, Beat.Team, 1.2f);

  HeldLight(Fx, Held, M, Mh, 2.0, 0.6f * P, 0.08f, 1);
}

// Tab-snap at the muzzle, a short bolt down the line, bubbles. The finisher (every third) is bigger and forks.
void BasicRangedRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  const FVector2D U = Aim.U, N = Aim.N, M = Road(Beat.At);
  const double Mh = HeightOf(Beat.At);
  const bool bFinisher = Beat.Combo % 3 == 2;
  const double Reach = bFinisher ? 2.6 : 1.9;

  Mark(Fx, Beat.Team, 0.2f, M + 0.12 * U, Mh, bFinisher ? 0.62 : 0.46, Marks::Pop, {.Grow = 1.5f});
  Mark(Fx, Beat.Team, 0.42f, M, Mh + 0.1, 0.17, Marks::Tab, {.Drift = -1.6 * U + 1.2 * N, .Rise = 2.6});
  Bolt(Fx, Beat.Team, 0.16f, M, M + Reach * U, Mh, bFinisher ? 0.9 : 0.66, Bolts::Lightning, {.bTravels = true});
  if (bFinisher) {
    for (const double Side : {-1.0, 1.0}) {
      Bolt(Fx, Beat.Team, 0.14f, M, M + 1.6 * U + 0.7 * Side * N, Mh, 0.5, Bolts::Lightning, {.bTravels = true, .Intensity = 1.0f});
    }
  }
  Mark(Fx, Beat.Team, 0.5f, M + 0.2 * U, Mh + 0.15, 0.42, Marks::Bubbles, {.Rise = 0.7, .Seed = static_cast<float>(Beat.Combo + 1)});
  Fizz(Fx, M, Mh, 0.2, bFinisher ? 9 : 6, Beat.Team);
  Flare(Fx, M, Mh, bFinisher ? 0.7 : 0.5, 0.1f, 2.0f);
  Light(Fx, Spark(), M + 0.5 * U, Mh, 2.6, bFinisher ? 1.8f : 1.4f, 0.26f, 0.015f, 3);
  Light(Fx, Beat.Team, M, 0.4, 1.8, 0.8f, 0.3f, 0.02f, 2);
}

// Step 1, the belly-bump: a round shock on the road in front of him. Step 2, the bonk: the can's arc over the top
// from his right shoulder and a star over the target's head.
void BasicMeleeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  const FVector2D U = Aim.U, O = Road(Beat.Origin);
  const bool bBonk = Beat.Combo % 2 == 1;
  const FVector2D C = O + 0.95 * U;
  if (bBonk) {
    Bolt(Fx, Beat.Team, 0.2f, O - 0.35 * Aim.N, C, 1.55, 0.6, Bolts::Lightning, {.bTravels = true});
    Mark(Fx, Beat.Team, 0.22f, C, 1.75, 0.5, Marks::Pop, {.Grow = 1.35f});
  } else {
    Sheet(Fx, Beat.Team, 0.36f, C - 0.25 * U, 1.25, Sheets::Shock, {.Yaw = Aim.Yaw});
    Mark(Fx, Beat.Team, 0.2f, C - 0.2 * U, 0.75, 0.55, Marks::Pop, {.Grow = 1.5f});
  }
  const double Height = bBonk ? 1.5 : 0.7;
  Fizz(Fx, C, Height, 0.3, 5, Beat.Team);
  Light(Fx, Beat.Team, C, Height, 2.6, 1.5f, 0.34f, 0.015f, 3);
}

// Contact, on the server's hit: the pop on the near side of the target, jagged sparks thrown past it, and for a
// shot the bolt from his can. Finishers and melee hits are heavier and hold the target for a moment.
void BasicHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector2D U = AimOf(Beat.Dir).U, T = Road(Beat.At);
  const double Th = HeightOf(Beat.At);
  const bool bHeavy = Beat.bMelee || Beat.Combo % 3 == 2;
  const double Scale = bHeavy ? 1.25 : 1.0;
  const FVector2D Near = T - 0.32 * U;

  if (!Beat.bMelee) {
    // The dispatch raises the hit only for a shooter it has a place of: `Origin`.
    const FVector2D Shooter = Road(Beat.Origin);
    const double Distance = FVector2D::Distance(Near, Shooter);
    if (Distance > 1.4) {
      const FVector2D Towards = (Near - Shooter) / Distance;
      Bolt(Fx, Beat.Team, bHeavy ? 0.2f : 0.16f, Shooter + 0.8 * Towards, Near, Th, bHeavy ? 0.8 : 0.6, Bolts::Lightning);
    }
  }
  Mark(Fx, Beat.Team, bHeavy ? 0.3f : 0.24f, Near, Th + 0.05, 0.5 * Scale, Marks::Pop, {.Grow = 1.7f});
  Mark(Fx, Beat.Team, 0.55f, T, Th + 0.35, 0.4 * Scale, Marks::Bubbles, {.Rise = 0.9, .Seed = static_cast<float>(Beat.Target + Beat.Combo)});
  if (bHeavy) Sheet(Fx, Beat.Team, 0.34f, T, 1.15 * Scale, Sheets::Shock);
  Flare(Fx, Near, Th, (Beat.bMelee ? 1.0 : 1.3) * Scale, bHeavy ? 0.14f : 0.11f, 2.3f);
  Zap(Fx, T, Th, U, bHeavy ? 22 : 14, Beat.Team, bHeavy ? 10.f : 8.5f);

  Light(Fx, Spark(), Near, Th, bHeavy ? 3.2 : 2.7, bHeavy ? 2.0f : 1.6f, 0.34f, 0.015f, 4);
  Light(Fx, Beat.Team, T + 0.6 * U, 0.42, 1.8, 1.0f, 0.28f, 0.015f, 3);

  Knock(Fx, Beat.Target, U,
        {.Slide = bHeavy ? 0.28 : 0.13, .Lift = Beat.bMelee ? 0.08 : 0.0, .Tilt = bHeavy ? 0.2f : 0.1f, .Life = bHeavy ? 0.32f : 0.22f,
         .HitStop = bHeavy ? 0.05f : 0.028f});
}
}  // namespace VoltyBasicAttack

CYBERLANE_REGISTER(Ability, VoltyBasicAttack) {
  static const FName Kit(TEXT("volty"));
  Registry.Add(TEXT("volty.basicPrep"), FCyberlaneAbilityEntry{Kit, &VoltyBasicAttack::BasicPrep});
  Registry.Add(TEXT("volty.basicRangedRelease"), FCyberlaneAbilityEntry{Kit, &VoltyBasicAttack::BasicRangedRelease});
  Registry.Add(TEXT("volty.basicMeleeRelease"), FCyberlaneAbilityEntry{Kit, &VoltyBasicAttack::BasicMeleeRelease});
  Registry.Add(TEXT("volty.basicHit"), FCyberlaneAbilityEntry{Kit, &VoltyBasicAttack::BasicHit});
}
