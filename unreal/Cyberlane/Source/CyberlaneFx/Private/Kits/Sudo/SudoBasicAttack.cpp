// SUDO's basic attack: the charge at her tail tip, the tail's crescent behind her on a shot or across the target on
// a cleave, the lance to the target and the star at contact.
// docs/unreal/modules/fx/sudo.md, "SudoBasicAttack.cpp". Browser reference: sudoFx/basicAttackFx.ts:1-283.
// Fixed: crescent radii, centres, the mirror per combo step, lives, the lance's start 0.7 m from her, star sizes,
// spark counts before the budget, pushes, hit-stop. The shot itself is the shared bolt (Shared/ShotBolt.cpp).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoBasicAttack {
using namespace SudoDraw;

// Tags of the held pieces.
constexpr int32 PrepPiece = 1;

// Square paint chips peeling off the outside of a crescent (basicAttackFx.ts:25-45).
void Chips(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, const FVector& Centre, double Yaw, double Radius, int32 Count) {
  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<24>> Sparks;
  const int32 Scaled = Fx.ScaledCount(Count);
  for (int32 I = 0; I < Scaled; ++I) {
    const double A = Yaw + UE_PI + R.FRandRange(-0.65f, 0.65f) * UE_PI;
    const FVector Out = Dir(A);
    const FVector At = AtHeight(Centre + Out * Cm(Radius * R.FRandRange(0.92f, 1.14f)), R.FRandRange(1.0f, 1.7f));
    const double Speed = R.FRandRange(1.6f, 4.2f);
    Sparks.Add(Spark(I % 4 == 0 ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond, At, Velocity(Out * Speed, R.FRandRange(0.3f, 1.4f)),
                     I % 3 == 0 ? Apricot() : Beat.Team, R.FRandRange(0.10f, 0.20f), R.FRandRange(0.36f, 0.58f), 1.5f));
  }
  Fx.Sparks().Emit(Sparks);
}

// Every frame of the own wind-up: the spinner at the tail tip closes while the charge builds.
void Prep(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const float Progress = FMath::Clamp(Beat.Progress, 0.f, 1.f);
  const double Diameter = 0.46 - 0.12 * Progress;
  const int32 Held = Tag(PrepPiece, Beat.Source);
  FCyberlaneFxMesh Charge = Ring(Beat, 0.09f, Beat.At, Diameter, 0.72 * Diameter);
  Charge.Rot = CyberlaneFxRot(0.0, 0.36 * UE_PI);
  Charge.Mode = 1.f;
  Charge.P1 = static_cast<float>(Beat.Now * 3.0);
  Charge.Intensity = 1.2f + 0.4f * Progress;
  Charge.Tag = Held;
  Fx.Emit(Charge);
  Fx.LightHold(Held, Beat.At, Beat.Team, Cm(2.2), 0.7f * Progress, 0.08f, 1);
}

// A cleave's wind-up: she steps in so that she is furthest forward on the hit. A shot's wind-up draws nothing.
void Windup(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (!Beat.bMelee) return;
  constexpr float Back = 0.24f;
  const float Rise = FMath::Max(0.02f, static_cast<float>(Beat.Until - Beat.Now));
  const FAim Aim = AimOf(Beat.Dir);
  Shove(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.3, .Tilt = 0.18f, .Life = Rise + Back, .Attack = Rise / (Rise + Back)});
}

// A shot leaves: the crescent sweeps behind and over her; the second of a row mirrors it, the third crosses it with a warm stroke.
void RangedRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  const int32 Step = ((Beat.Combo % 3) + 3) % 3;
  const bool bFinisher = Step == 2;
  const double Flip = Step == 1 ? -1.0 : 1.0;
  const double Radius = bFinisher ? 3.6 : Step == 1 ? 3.2 : 3.35;
  const FVector Centre = Beat.Origin - Aim.U * Cm(0.38) + Aim.N * Cm(0.28 * Flip);
  const float Life = bFinisher ? 0.62f : 0.54f;

  Shove(Fx, Beat.Source, Beat.Now, -Aim.U, {.Slide = bFinisher ? 0.12 : 0.07, .Tilt = bFinisher ? 0.1f : 0.06f, .Life = 0.22f, .Attack = 0.25f});

  FCyberlaneFxMesh Crescent = Piece(Pool::Slashes, Beat, Life, AtHeight(Centre, 1.3), Size(-Flip * Radius * 0.86, 1.18, Radius * 0.8));
  Crescent.Scale1 = Size(-Flip * Radius * 1.06, 1.3, Radius);
  Crescent.Rot = CyberlaneFxRot(Aim.Yaw + UE_PI + 0.3 * Flip, -0.18 * Flip, 0.08 * Flip);
  Crescent.Spin = CyberlaneFxRot(-0.9 * Flip);
  Crescent.P1 = 4.4f;
  Crescent.Intensity = 1.18f;
  Crescent.Ease = 3.2f;
  Fx.Emit(Crescent);

  struct FLine {
    double Scale, Lead;
    float LifeScale;
  };
  for (const FLine& Line : {FLine{1.14, 0.5, 0.8f}, FLine{0.7, -0.35, 0.65f}}) {
    const double K = Radius * Line.Scale;
    FCyberlaneFxMesh Arc = Piece(Pool::ArcLines, Beat, Life * Line.LifeScale, AtHeight(Centre, 1.26), Size(-Flip * K * 0.84, 1.0, K * 0.8));
    Arc.Scale1 = Size(-Flip * K * 1.08, 1.0, K * 1.02);
    Arc.Rot = CyberlaneFxRot(Aim.Yaw + UE_PI + (0.3 + Line.Lead) * Flip, -0.2 * Flip, 0.1 * Flip);
    Arc.Spin = CyberlaneFxRot(-1.3 * Flip);
    Arc.P1 = 5.0f;
    Arc.Intensity = 1.0f;
    Arc.Ease = 3.0f;
    Fx.Emit(Arc);
  }
  if (bFinisher) {
    FCyberlaneFxMesh Cross = Piece(Pool::Slashes, Beat, 0.5f, AtHeight(Beat.Origin - Aim.U * Cm(0.22), 1.16), Size(Radius * 0.74, 1.05, Radius * 0.74));
    Cross.Team = Apricot();
    Cross.Accent = Beat.Team;
    Cross.Scale1 = Size(Radius * 0.96, 1.18, Radius * 0.96);
    Cross.Rot = CyberlaneFxRot(Aim.Yaw + UE_PI - 0.2, 0.22, -0.14);
    Cross.Spin = CyberlaneFxRot(0.9);
    Cross.P1 = 5.0f;
    Cross.Intensity = 0.95f;
    Cross.Ease = 3.0f;
    Fx.Emit(Cross);
  }

  Fx.StarFlare(Beat.At, CoreWhite(), static_cast<float>(Cm(bFinisher ? 0.8 : 0.6)), 0.12f, 2.0f);
  Chips(Fx, Beat, Centre, Aim.Yaw, Radius, bFinisher ? 20 : 15);

  Fx.LightBurst(Beat.Now, AtHeight(Centre - Aim.U * Cm(Radius * 0.6), 1.25), Beat.Team, Cm(2.6), 1.5f, Life, 0.02f, 3);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin, 0.6), Apricot(), Cm(1.8), 0.9f, 0.36f, 0.02f, 2);
}

// A cleave lands: one wide stroke that starts behind her and cuts through the target in front; every second one mirrored.
void MeleeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  const bool bSecond = ((Beat.Combo % 2) + 2) % 2 == 1;
  const double Side = bSecond ? -1.0 : 1.0;
  const double Radius = bSecond ? 3.4 : 3.25;
  const FVector Centre = Beat.Origin + Aim.U * Cm(0.45) + Aim.N * Cm(0.2 * Side);
  const double Yaw = Aim.Yaw + 0.5 * UE_PI * Side + (bSecond ? -0.5 : 0.35);

  // Without a wind-up seen (another player's SUDO) the step can only follow the cleave, so it stays small.
  if (!Beat.bStepped) Shove(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.12, .Tilt = 0.1f, .Life = 0.26f, .Attack = 0.2f});

  FCyberlaneFxMesh Cleave = Piece(Pool::Slashes, Beat, 0.46f, AtHeight(Centre, 1.22), Size(-Side * Radius * 0.86, 1.18, Radius * 0.8));
  Cleave.Scale1 = Size(-Side * Radius * 1.06, 1.32, Radius);
  Cleave.Rot = CyberlaneFxRot(Yaw, 0.14 * Side, -0.16 * Side);
  Cleave.Spin = CyberlaneFxRot(-1.5 * Side);
  Cleave.P1 = 4.8f;
  Cleave.Intensity = 1.18f;
  Cleave.Ease = 3.2f;
  Fx.Emit(Cleave);

  struct FLine {
    double Scale, Lead;
  };
  for (const FLine& Line : {FLine{1.13, 0.4}, FLine{0.66, -0.3}}) {
    const double K = Radius * Line.Scale;
    FCyberlaneFxMesh Arc = Piece(Pool::ArcLines, Beat, 0.34f, AtHeight(Centre, 1.2), Size(-Side * K * 0.84, 1.0, K * 0.8));
    Arc.Scale1 = Size(-Side * K * 1.08, 1.0, K * 1.02);
    Arc.Rot = CyberlaneFxRot(Yaw + Line.Lead * Side, 0.16 * Side, -0.18 * Side);
    Arc.Spin = CyberlaneFxRot(-2.0 * Side);
    Arc.P1 = 5.2f;
    Arc.Intensity = 1.0f;
    Arc.Ease = 3.0f;
    Fx.Emit(Arc);
  }

  // The chips leave forward.
  Chips(Fx, Beat, Centre, Aim.Yaw + UE_PI, Radius, 9);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.Origin + Aim.U * Cm(0.6), 1.15), Beat.Team, Cm(2.6), 1.5f, 0.42f, 0.015f, 3);
}

// Contact: a small white core on the near side of the target, spikes and shards thrown past it, and for a shot the
// lance from her. Cleaves and the third hit of a row get the wider star and the longer hit-stop.
void Hit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const bool bHeavy = Beat.bMelee || ((Beat.Combo % 3) + 3) % 3 == 2;
  const double K = bHeavy ? 1.2 : 1.0;
  const FAim Aim = AimOf(Beat.Dir);
  const double Height = Beat.At.Z / Metre;
  const FVector Target = AtHeight(Beat.At, Height);
  const FVector Contact = Target - Aim.U * Cm(0.32);

  // The shooter's place is the beat's Origin: a hit is raised only for an attacker that has been seen.
  if (!Beat.bMelee) {
    const FVector FromShooter(Contact.X - Beat.Origin.X, Contact.Y - Beat.Origin.Y, 0.0);
    const double Distance = FromShooter.Size() / Metre;
    if (Distance > 1.4) {
      const FVector Along = FromShooter / (Distance * Metre);
      FCyberlaneFxMesh Lance = Piece(Pool::Lances, Beat, bHeavy ? 0.3f : 0.26f, AtHeight(Beat.Origin + Along * Cm(0.7), Height + 0.02),
                                     Size(bHeavy ? 1.4 : 1.2, bHeavy ? 0.8 : 0.65, Distance - 0.7));
      Lance.Rot = CyberlaneFxRot(FMath::Atan2(Along.X, Along.Y));
      Lance.Mode = 1.f;
      Lance.Intensity = 1.15f;
      Fx.Emit(Lance);
    }
  }

  const double Reach = Beat.bMelee ? 1.7 : 2.1;
  FCyberlaneFxMesh Star = Piece(Pool::Starbursts, Beat, bHeavy ? 0.38f : 0.32f, Contact, Size(0.7 * K, 0.6 * K, 0.7 * K));
  Star.Scale1 = Size(Reach * K, (Beat.bMelee ? 1.2 : 1.35) * K, Reach * K);
  Star.Rot = CyberlaneFxRot(Aim.Yaw, 0.28 * UE_PI, 0.22);
  Star.Spin = CyberlaneFxRot(0.0, 0.0, 0.5);
  Star.Intensity = 1.0f;
  Star.Ease = 3.4f;
  Fx.Emit(Star);

  if (!Beat.bMelee) {
    FCyberlaneFxMesh Spinner = Ring(Beat, bHeavy ? 0.36f : 0.3f, Target + Aim.U * Cm(0.25), 0.5 * K, 1.15 * K);
    Spinner.Rot = CyberlaneFxRot(Aim.U.X >= 0.0 ? -0.18 : 0.18, 0.34 * UE_PI);
    Spinner.Spin = CyberlaneFxRot(1.3);
    Spinner.P1 = static_cast<float>(Beat.Now * 2.5);
    Spinner.Intensity = 1.05f;
    Spinner.Ease = 3.0f;
    Fx.Emit(Spinner);
  }
  Fx.StarFlare(Contact, CoreWhite(), static_cast<float>(Cm((Beat.bMelee ? 1.1 : 1.5) * K)), bHeavy ? 0.14f : 0.12f, 2.4f);

  const FVector Spray = Aim.U + FVector(0.0, 0.0, 0.26);
  Fx.SparkBurst(Target, Beat.Team, Apricot(), Fx.ScaledCount(bHeavy ? 26 : 18), static_cast<float>(Cm(bHeavy ? 10.5 : 9.0)), &Spray, 0.85f,
                static_cast<float>(1.5 * K), 1.7f);
  Fx.Embers(AtHeight(Target, 0.0), static_cast<float>(Cm(1.2)), Beat.Team, Apricot(), Fx.ScaledCount(bHeavy ? 7 : 4), 0.8f, static_cast<float>(Cm(0.42)));

  Fx.LightBurst(Beat.Now, Contact, Beat.Team, static_cast<float>(Cm(bHeavy ? 3.2 : 2.8)), bHeavy ? 2.0f : 1.7f, 0.36f, 0.015f, 4);
  Fx.LightBurst(Beat.Now, AtHeight(Target + Aim.U * Cm(0.6), 0.42), Apricot(), Cm(1.8), 1.1f, 0.28f, 0.015f, 3);

  Shove(Fx, Beat.Target, Beat.Now, Aim.U, {.Slide = bHeavy ? 0.26 : 0.13, .Tilt = bHeavy ? 0.2f : 0.1f, .Life = bHeavy ? 0.3f : 0.22f, .Attack = 0.2f});
  Fx.HitStop(Beat.Target, Beat.Now, bHeavy ? 0.05f : 0.028f);
}
}  // namespace SudoBasicAttack

CYBERLANE_REGISTER(Ability, SudoBasicAttack) {
  Registry.Add(TEXT("sudo.basicPrep"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoBasicAttack::Prep});
  Registry.Add(TEXT("sudo.basicWindup"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoBasicAttack::Windup});
  Registry.Add(TEXT("sudo.basicRangedRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoBasicAttack::RangedRelease});
  Registry.Add(TEXT("sudo.basicMeleeRelease"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoBasicAttack::MeleeRelease});
  Registry.Add(TEXT("sudo.basicHit"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoBasicAttack::Hit});
}
