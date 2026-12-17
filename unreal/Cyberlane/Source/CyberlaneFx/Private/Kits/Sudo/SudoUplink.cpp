// SUDO's Uplink, its two teleports and her re-entry. The channel is told in four states a viewer can tell apart in
// a still: ramp-up (the seal's arc fills and one ribbon climbs around her), peak (the column narrows and
// brightens, the ribbon tightens and spins up), warp (a line shoots up out of the column, a flash at her chest,
// she is gone), aftermath (the seal fades on the road and embers rise). She stays visible throughout: one ribbon,
// no stacked rings, and the seal stands back inside her team ring.
// docs/unreal/modules/fx/sudo.md, "SudoUplink.cpp". Browser reference: sudoFx/uplinkFx.ts:1-206, sudoKit.ts:49-62, 66.
// Fixed: the seal's radius 2.0, the four states and their formulas over progress and anticipation, column and line
// heights, the cat-paw seal on arrival, break red. The mote interval is the kit entry's (SudoKit.cpp).
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Sudo/SudoDraw.h"

namespace SudoUplink {
using namespace SudoDraw;

constexpr double SealRadius = 2.0;
// A channel is drawn anew every frame; its pieces lapse this long after the last frame that drew them.
constexpr float Hold = 0.1f;
constexpr int32 SealPiece = 5, ColumnPiece = 6, RibbonPiece = 7, CrownPiece = 8;

// What stays on the road for a second: the seal of a look fading, embers rising from it.
void Aftermath(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat, double Delay, float Look, float Kind) {
  FCyberlaneFxMesh Fading = SealOn(Beat, Look, 1.1f, Beat.At, 0.092, SealRadius, 1.06 * SealRadius);
  Fading.Delay = Delay;
  Fading.Intensity = 0.9f;
  Fading.Extra.X = Kind;
  Fx.Emit(Fading);
  const FVector Centre = AtHeight(Beat.At, 0.0);
  const FLinearColor Team = Beat.Team;
  const int32 Count = Fx.ScaledCount(12);
  const auto Rise = [Centre, Team, Count](FCyberlaneFxRuntime& Runtime) {
    Runtime.Embers(Centre, static_cast<float>(Cm(0.9 * SealRadius)), Team, Apricot(), Count, 1.3f, static_cast<float>(Cm(0.2)));
  };
  if (Delay > 0.0) Fx.Schedule(Beat.Now + Delay, Rise);
  else Rise(Fx);
}

// One frame of a running channel.
void Channel(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const float Progress = Beat.Progress;
  const float Peak = Beat.Anticipation;
  const double Now = Beat.Now;
  const cl::view::EntityId Unit = Beat.Source;

  FCyberlaneFxMesh Ground = SealOn(Beat, Seal::Uplink, Hold, Beat.At, 0.092, SealRadius, SealRadius);
  Ground.Intensity = 0.95f + 0.3f * Peak;
  // The warning arcs are for a viewer on the other side.
  Ground.Extra = FVector4f(Progress, Peak, Beat.bEnemy ? 1.f : 0.f, 0.f);
  Ground.Tag = Tag(SealPiece, Unit);
  Fx.Emit(Ground);

  const double ColumnRadius = 1.25 - 0.4 * Peak;
  FCyberlaneFxMesh Column = Piece(Pool::Columns, Beat, Hold, AtHeight(Beat.At, 0.06), Size(ColumnRadius, 8.0 + 3.0 * Progress + 2.0 * Peak, ColumnRadius));
  Column.Rot = CyberlaneFxRot(Now * 0.34);
  Column.Mode = 1.f;
  Column.Intensity = 0.45f + 0.4f * Progress + 0.6f * Peak;
  Column.P1 = FMath::Max(Progress, Peak);
  Column.Tag = Tag(ColumnPiece, Unit);
  Fx.Emit(Column);

  const double RibbonRadius = 1.15 - 0.25 * Peak;
  FCyberlaneFxMesh Ribbon = Piece(Pool::Spirals, Beat, Hold, AtHeight(Beat.At, 0.1), Size(RibbonRadius, 0.7 + 3.4 * Progress + 1.2 * Peak, RibbonRadius));
  Ribbon.Rot = CyberlaneFxRot(Now * (1.2 + 1.6 * Progress + 5.0 * Peak));
  Ribbon.P1 = 3.f;
  Ribbon.Intensity = 1.1f + 0.2f * Peak;
  Ribbon.Mode = Stroke::Ribbon;
  Ribbon.Tag = Tag(RibbonPiece, Unit);
  Fx.Emit(Ribbon);

  // The crown sits over her tail tip, drawn toward her so that it stays above her head.
  static const FName TailTip(TEXT("spring_tail_end"));
  FVector Over = AtHeight(Beat.At, 2.48);
  FVector Tip;
  if (Fx.Socket(Unit, TailTip, Tip)) {
    Over = FVector(0.72 * Beat.At.X + 0.28 * Tip.X, 0.72 * Beat.At.Y + 0.28 * Tip.Y, FMath::Max(Cm(2.38), Tip.Z + Cm(0.35)));
  }
  const double CrownSize = 0.42 + 0.1 * Progress + 0.1 * Peak;
  FCyberlaneFxMesh Crown = Piece(Pool::Spinners, Beat, Hold, Over, Size(CrownSize, 0.85, CrownSize));
  Crown.Rot = CyberlaneFxRot(Now * (2.6 + 3.8 * Progress + 5.0 * Peak));
  Crown.P1 = static_cast<float>(Now * (1.2 + 1.8 * Progress));
  Crown.Intensity = 1.2f + 0.3f * Peak;
  Crown.Mode = 1.f;
  Crown.Extra.X = 0.5f;
  Crown.Tag = Tag(CrownPiece, Unit);
  Fx.Emit(Crown);

  if (Beat.bMote) {
    FRandomStream& R = Fx.Random();
    const FVector Out = Circ(R.FRandRange(0.f, UE_TWO_PI));
    FCyberlaneSparkSpec Mote = Spark(Peak > 0.f ? ECyberlaneSpark::Streak : ECyberlaneSpark::Diamond,
                                     AtHeight(Beat.At + Out * Cm(R.FRandRange(0.9f, 1.7f)), R.FRandRange(0.3f, 1.9f)),
                                     Velocity(FVector::ZeroVector, 2.2 + 2.0 * Progress + 5.0 * Peak + R.FRandRange(0.f, 1.5f)),
                                     R.FRand() < 0.4f ? Apricot() : Beat.Team, R.FRandRange(0.1f, 0.18f), R.FRandRange(1.0f, 1.4f), 1.6f);
    Mote.Gravity = static_cast<float>(Cm(-0.9));
    Mote.Drag = 0.45f;
    Fx.Sparks().Emit(Mote);
  }
  Fx.LightHold(Tag(SealPiece, Unit), AtHeight(Beat.At, 1.45), Beat.Team, Cm(2.6), 1.0f + 0.5f * Progress + 0.6f * Peak, 0.09f, 4);
}

// The warp: she leaves. A line up out of the column, a flash at her chest, then the seal fading where she stood.
void Depart(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  FCyberlaneFxMesh Line = Piece(Pool::Lances, Beat, 0.32f, AtHeight(Beat.At, 0.2), Size(1.3, 1.3, 4.0));
  Line.Scale1 = Size(1.3, 1.3, 15.0);
  Line.Rot = CyberlaneFxRot(0.0, -0.5 * UE_PI);  // pointing up
  Line.Mode = 1.f;
  Line.Intensity = 1.2f;
  Line.Ease = 4.f;
  Fx.Emit(Line);

  FCyberlaneFxMesh Column = Piece(Pool::Columns, Beat, 0.4f, AtHeight(Beat.At, 0.05), Size(0.9, 10.0, 0.9));
  Column.Scale1 = Size(0.3, 13.0, 0.3);
  Column.Mode = 2.f;
  Column.Intensity = 1.1f;
  Fx.Emit(Column);

  Fx.StarFlare(AtHeight(Beat.At, 1.3), CoreWhite(), Cm(1.8), 0.14f, 2.5f);
  // The Uplink seal with a full arc.
  Aftermath(Fx, Beat, 0.0, Seal::Uplink, 1.f);

  FRandomStream& R = Fx.Random();
  TArray<FCyberlaneSparkSpec, TInlineAllocator<14>> Streaks;
  const int32 Count = Fx.ScaledCount(14);
  for (int32 I = 0; I < Count; ++I) {
    const FVector Out = Circ(R.FRandRange(0.f, UE_TWO_PI)) * Cm(R.FRandRange(0.f, 0.8f));
    FCyberlaneSparkSpec Streak = Spark(ECyberlaneSpark::Streak, AtHeight(Beat.At + Out, R.FRandRange(0.4f, 2.0f)), Velocity(FVector::ZeroVector, R.FRandRange(9.f, 15.f)),
                                       I % 3 == 0 ? Apricot() : Beat.Team, 0.08, R.FRandRange(0.3f, 0.45f), 1.6f);
    Streak.Gravity = 0.f;
    Streak.Stretch = 6.f;
    Streaks.Add(Streak);
  }
  Fx.Sparks().Emit(Streaks);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.At, 1.6), Beat.Team, Cm(2.8), 2.0f, 0.4f, 0.015f, 4);
}

// She arrives (the base pad after an Uplink, or her re-entry): a line comes down, the paw seal marks the spot, one
// ribbon unwinds.
void Arrive(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  FCyberlaneFxMesh Line = Piece(Pool::Lances, Beat, 0.3f, AtHeight(Beat.At, 14.0), Size(1.3, 1.3, 14.0));
  Line.Rot = CyberlaneFxRot(0.0, 0.5 * UE_PI);  // pointing down
  Line.Mode = 1.f;
  Line.Intensity = 1.2f;
  Fx.Emit(Line);

  FCyberlaneFxMesh Column = Piece(Pool::Columns, Beat, 0.5f, AtHeight(Beat.At, 0.05), Size(0.5, 12.0, 0.5));
  Column.Scale1 = Size(1.2, 9.0, 1.2);
  Column.Mode = 2.f;
  Column.Intensity = 1.0f;
  Fx.Emit(Column);

  FCyberlaneFxMesh Ribbon = Piece(Pool::Spirals, Beat, 0.8f, AtHeight(Beat.At, 0.1), Size(0.9, 3.6, 0.9));
  Ribbon.Delay = 0.06;
  Ribbon.Scale1 = Size(1.5, 2.2, 1.5);
  Ribbon.Spin = CyberlaneFxRot(-3.0);
  Ribbon.P1 = 4.f;
  Ribbon.Intensity = 1.1f;
  Ribbon.Mode = Stroke::Sweep;
  Fx.Emit(Ribbon);

  const FVector Chest = AtHeight(Beat.At, 1.3);
  Fx.Schedule(Beat.Now + 0.05, [Chest](FCyberlaneFxRuntime& Runtime) { Runtime.StarFlare(Chest, CoreWhite(), static_cast<float>(Cm(1.6)), 0.14f, 2.5f); });
  // The re-entry seal with the cat paw.
  Aftermath(Fx, Beat, 0.05, Seal::Stamp, Seal::StampReentry);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.At, 1.4), Beat.Team, Cm(2.8), 2.0f, 0.6f, 0.02f, 4);
}

// The channel was cut: the seal breaks in the break colour.
void Break(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  FCyberlaneFxMesh Broken = SealOn(Beat, Seal::Stamp, 0.52f, Beat.At, 0.095, SealRadius, 1.15 * SealRadius);
  Broken.Team = BreakRed();
  Broken.Accent = Beat.Team;
  Broken.Intensity = 1.0f;
  Broken.Extra.X = Seal::StampDeath;
  Fx.Emit(Broken);
  Fx.SparkBurst(AtHeight(Beat.At, 1.1), BreakRed(), Beat.Team, Fx.ScaledCount(12), Cm(7.5), nullptr, 0.65f, 1.0f, 1.6f);
  Fx.LightBurst(Beat.Now, AtHeight(Beat.At, 1.0), BreakRed(), Cm(2.4), 1.2f, 0.34f, 0.015f, 2);
}
}  // namespace SudoUplink

CYBERLANE_REGISTER(Ability, SudoUplink) {
  Registry.Add(TEXT("sudo.uplinkChannel"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUplink::Channel});
  Registry.Add(TEXT("sudo.uplinkDepart"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUplink::Depart});
  Registry.Add(TEXT("sudo.uplinkArrive"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUplink::Arrive});
  Registry.Add(TEXT("sudo.uplinkBreak"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUplink::Break});
  // Her re-entry is the arrival's recipe.
  Registry.Add(TEXT("sudo.respawn"), FCyberlaneAbilityEntry{TEXT("sudo"), &SudoUplink::Arrive});
}
