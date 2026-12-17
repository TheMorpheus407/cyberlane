// What happens to SUDO instead of what she casts: taking a hit, scoring a kill, dying. In all three the figure
// concerned stays the easiest thing to find: the guard arc stands beside her, the kill seal shows its emblem under
// the fallen target, the death seal is dark and its shards leave outward.
// docs/unreal/modules/fx/sudo.md, "SudoReactions.cpp". Browser reference: sudoFx/reactionFx.ts:1-224.
// Fixed: the guard arc beside her (never on her), the tracer's limits 1.6 to 11 m, the kill ring's height 6.2 m,
// seal sizes, colours, the death seal's dark middle.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoReactions {
using namespace SudoDraw;

// A hit on her from the attacker's side: a guard arc in the attacker's colour on the struck side, the tracer that
// ran into it, a small star where they met, sparks glancing off along the arc. The beat's Team is the attacker's
// colour, its Dir runs from the attacker to her and its Distance is how far away the attacker stands (0: unseen).
void TakeHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FAim Aim = AimOf(Beat.Dir);
  const double ToAttacker = FMath::Atan2(-Aim.U.X, -Aim.U.Y);
  const double Away = Beat.Distance / Metre;
  const double Scale = Beat.bHeavy ? 1.15 : 1.0;
  const double Guard = 1.05 * Scale;
  const double Height = Beat.At.Z / Metre;
  const FVector Met = Beat.At - Aim.U * Cm(Guard);

  // Her hit clip throws the chest back; the effect only adds the slide away from the attacker.
  Shove(Fx, Beat.Target, Beat.Now, Aim.U, {.Slide = Beat.bHeavy ? 0.2 : 0.12, .Life = 0.26f, .Attack = 0.2f});

  struct FArc {
    double Radius, Lift;
    float Life;
  };
  for (const FArc& Arc : {FArc{Guard, 0.0, 0.32f}, FArc{1.22 * Guard, 0.12, 0.24f}}) {
    FCyberlaneFxMesh Wisp = Piece(Pool::Wisps, Beat, Arc.Life, AtHeight(Beat.At, Height + Arc.Lift), Size(0.9 * Arc.Radius, 1.0, 0.9 * Arc.Radius));
    Wisp.Accent = CoreWhite();
    Wisp.Scale1 = Size(1.12 * Arc.Radius, 1.0, 1.12 * Arc.Radius);
    Wisp.Rot = CyberlaneFxRot(ToAttacker);
    Wisp.P1 = 6.f;
    Wisp.Intensity = 1.2f;
    Wisp.Mode = Stroke::Ribbon;
    Wisp.Ease = 3.f;
    Fx.Emit(Wisp);
  }
  if (Away > 1.6 && Away < 11.0) {
    FCyberlaneFxMesh Tracer = Piece(Pool::Lances, Beat, 0.22f, Beat.At - Aim.U * Cm(Away - 0.4), Size(0.4 * Scale, 0.32 * Scale, Away - 0.4 - Guard));
    Tracer.Accent = CoreWhite();
    Tracer.Rot = CyberlaneFxRot(Aim.Yaw);
    Tracer.Mode = 1.f;
    Tracer.Intensity = 1.1f;
    Fx.Emit(Tracer);
  }
  FCyberlaneFxMesh Star = Piece(Pool::Starbursts, Beat, 0.26f, Met, Size(0.4 * Scale, 0.36 * Scale, 0.4 * Scale));
  Star.Accent = CoreWhite();
  Star.Scale1 = Size(0.95 * Scale, 0.8 * Scale, 0.95 * Scale);
  Star.Rot = CyberlaneFxRot(ToAttacker, 0.34 * UE_PI, 0.22);
  Star.Spin = CyberlaneFxRot(0.0, 0.0, 0.5);
  Star.Intensity = 1.0f;
  Star.Ease = 3.4f;
  Fx.Emit(Star);
  Fx.StarFlare(Met, CoreWhite(), Cm(0.9 * Scale), 0.11f, 2.3f);

  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<10>> Glancing;
  const int32 Count = Fx.ScaledCount(Beat.bHeavy ? 10 : 7);
  for (int32 I = 0; I < Count; ++I) {
    const double Side = I % 2 == 0 ? 1.0 : -1.0;
    const FVector Along = Aim.N * Side - Aim.U * 0.35;
    Glancing.Add(Spark(ECyberlaneSpark::Streak, Met + FVector(0.0, 0.0, Cm(R.FRandRange(-0.15f, 0.15f))), Velocity(Along * R.FRandRange(6.f, 12.f), R.FRandRange(0.4f, 2.2f)),
                       Beat.Team, R.FRandRange(0.07f, 0.11f), R.FRandRange(0.26f, 0.40f), 1.6f));
  }
  Fx.Sparks().Emit(Glancing);
  Fx.LightBurst(Beat.Now, Met, Beat.Team, Cm(2.0), Beat.bHeavy ? 1.4f : 1.1f, 0.28f, 0.015f, 3);
}

// A kill by SUDO, at the victim's place: the gold seal with her emblem on the road, a slim column, a ring high above.
void Kill(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FVector Victim = Beat.At;

  FCyberlaneFxMesh Emblem = SealOn(Beat, Seal::Stamp, 1.6f, Victim, 0.095, 1.7, 2.5);
  Emblem.Accent = KillGold();
  Emblem.Spin = CyberlaneFxRot(0.3);
  Emblem.Intensity = 1.15f;
  Emblem.Extra.X = Seal::StampKill;
  Emblem.Ease = 4.f;
  Fx.Emit(Emblem);

  FCyberlaneFxMesh Column = Piece(Pool::Columns, Beat, 0.8f, AtHeight(Victim, 0.05), Size(0.95, 9.0, 0.95));
  Column.Accent = KillGold();
  Column.Scale1 = Size(0.45, 12.0, 0.45);
  Column.Spin = CyberlaneFxRot(3.0);
  Column.Mode = 2.f;
  Column.Intensity = 1.0f;
  Fx.Emit(Column);

  // The ring hangs far above the credit text that appears over the victim.
  FCyberlaneFxMesh Above = Piece(Pool::Spinners, Beat, 0.9f, AtHeight(Victim - FVector(0.0, Cm(0.6), 0.0), 6.2), Size(0.5, 1.0, 0.5));
  Above.Velocity = FVector(0.0, 0.0, Cm(0.9));
  Above.Team = KillGold();
  Above.Scale1 = Size(0.95, 1.0, 0.95);
  Above.Spin = CyberlaneFxRot(5.0);
  Above.P1 = static_cast<float>(Beat.Now * 2.8);
  Above.Intensity = 1.25f;
  Above.Mode = 2.f;
  Above.Extra.X = 0.6f;
  Above.Ease = 3.f;
  Fx.Emit(Above);

  FCyberlaneFxMesh Star = Piece(Pool::Starbursts, Beat, 0.36f, AtHeight(Victim - FVector(0.0, Cm(0.3), 0.0), 2.6), Size(0.6, 0.6, 0.6));
  Star.Team = KillGold();
  Star.Accent = CoreWhite();
  Star.Scale1 = Size(1.5, 1.2, 1.5);
  Star.Rot = CyberlaneFxRot(0.4, 0.26 * UE_PI);
  Star.Spin = CyberlaneFxRot(0.0, 0.0, 0.5);
  Star.Intensity = 1.0f;
  Star.Ease = 3.2f;
  Fx.Emit(Star);

  constexpr int32 Sparks = 16;
  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<Sparks>> Rising;
  const int32 Count = Fx.ScaledCount(Sparks);
  for (int32 I = 0; I < Count; ++I) {
    const double A = static_cast<double>(I) / Sparks * UE_TWO_PI + R.FRandRange(-0.15f, 0.15f);
    const FVector Out = Circ(A);
    const FVector Drift(Out.X * R.FRandRange(2.f, 5.f), Out.Y * R.FRandRange(2.f, 5.f), 0.0);
    FCyberlaneSparkSpec Chip = Spark(I % 3 == 0 ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond, AtHeight(Victim + Out * Cm(R.FRandRange(1.5f, 2.3f)), R.FRandRange(0.5f, 1.9f)),
                                     Velocity(Drift, R.FRandRange(3.f, 7.f)), I % 2 == 0 ? KillGold() : Beat.Team, R.FRandRange(0.12f, 0.20f), R.FRandRange(0.7f, 1.0f), 1.6f);
    Chip.Gravity = static_cast<float>(Cm(-1.2));
    Chip.Drag = 0.6f;
    Rising.Add(Chip);
  }
  Fx.Sparks().Emit(Rising);
  Fx.Embers(AtHeight(Victim, 0.0), Cm(2.0), KillGold(), Beat.Team, Fx.ScaledCount(14), 1.5f, Cm(0.22));
  Fx.LightBurst(Beat.Now, AtHeight(Victim, 1.5), KillGold(), Cm(2.8), 1.9f, 0.9f, 0.015f, 4);
}

// She falls: a dark broken seal under her, thin spikes and shards in the break colour leaving from its rim.
void Death(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  constexpr double Radius = 2.1;
  constexpr int32 Spikes = 7;
  const FVector Fallen = Beat.At;

  // The seal starts outside the lying figure.
  FCyberlaneFxMesh Broken = SealOn(Beat, Seal::Stamp, 1.7f, Fallen, 0.095, 0.8 * Radius, Radius);
  Broken.Team = BreakRed();
  Broken.Accent = Beat.Team;
  Broken.Intensity = 0.8f;
  Broken.Extra.X = Seal::StampDeath;
  Broken.Ease = 3.f;
  Fx.Emit(Broken);

  for (int32 I = 0; I < Spikes; ++I) {
    const double A = static_cast<double>(I) / Spikes * UE_TWO_PI + 0.5;
    const double Back = 0.5 - 0.5 * FMath::Sin(A);
    FCyberlaneFxMesh Spike = Piece(Pool::Lances, Beat, 0.5f, AtHeight(Fallen + Circ(A) * Cm(0.92 * Radius), 0.05), Size(0.3, 0.3, 0.4));
    Spike.Delay = I * 0.02;
    Spike.Team = I % 3 == 0 ? GlitchViolet() : BreakRed();
    Spike.Accent = BreakRed();
    Spike.Scale1 = Size(0.3, 0.3, 1.0 + 1.6 * Back);
    Spike.Rot = CyberlaneFxRot(A, -0.5 * UE_PI);
    Spike.Mode = 1.f;
    Spike.Intensity = 0.95f;
    Spike.Ease = 4.f;
    Fx.Emit(Spike);
  }

  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<14>> Leaving;
  const int32 Count = Fx.ScaledCount(14);
  for (int32 I = 0; I < Count; ++I) {
    const FVector Out = Circ(R.FRandRange(0.f, UE_TWO_PI));
    const FVector Drift(Out.X * R.FRandRange(1.5f, 4.f), Out.Y * R.FRandRange(1.5f, 4.f), 0.0);
    FCyberlaneSparkSpec Shard = Spark(I % 4 == 0 ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond,
                                      AtHeight(Fallen + Out * Cm(Radius * R.FRandRange(0.85f, 1.25f)), R.FRandRange(0.3f, 1.3f)), Velocity(Drift, R.FRandRange(1.5f, 4.5f)),
                                      I % 3 == 0 ? GlitchViolet() : BreakRed(), R.FRandRange(0.09f, 0.16f), R.FRandRange(0.7f, 1.1f), 1.3f);
    Shard.Gravity = static_cast<float>(Cm(-0.6));
    Shard.Drag = 1.2f;
    Leaving.Add(Shard);
  }
  Fx.Sparks().Emit(Leaving);
  Fx.Embers(AtHeight(Fallen, 0.0), Cm(Radius), BreakRed(), GlitchViolet(), Fx.ScaledCount(12), 1.5f, Cm(0.26));
  Fx.LightBurst(Beat.Now, AtHeight(Fallen, 1.0), BreakRed(), Cm(2.6), 1.3f, 1.0f, 0.02f, 4);
}
}  // namespace SudoReactions

CYBERLANE_REGISTER(Ability, SudoReactions) {
  Registry.Add(TEXT("sudo.takeHit"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoReactions::TakeHit});
  Registry.Add(TEXT("sudo.kill"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoReactions::Kill});
  Registry.Add(TEXT("sudo.death"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoReactions::Death});
}
