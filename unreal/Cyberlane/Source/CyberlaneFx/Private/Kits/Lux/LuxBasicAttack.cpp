// LUX's basic attack. Ranged: a ring of light gathers onto the Applicator's tip, the tip whips through an S-curve
// that bends the other way on each step, a ring frames the dart, PIP strobes on her shoulder. Melee: one wide
// backhand sweep, drawn on the path the tip really takes. Contact: a ring, the sparkle, glitter; a finisher leaves
// the GLOSS lip print.
// docs/unreal/modules/fx/lux.md, "LuxBasicAttack.cpp". Browser reference: luxFx/basicAttackFx.ts:1-168,
// luxFx/luxFxManager.ts:169-226.
// Fixed: ring sizes on the tip, S-curve lengths 2.3 / 3.1 and its mirror on the second step, the sweep on the tip's
// real path from 0.14 s before the hit to 0.08 s after it (half widths 0.19 and 0.3), the lip print on finishers
// only, pushes, hit-stop.
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"
#include "Kits/Lux/LuxDraw.h"

namespace LuxBasicAttack {
using namespace LuxDraw;

const FName Applicator(TEXT("applicator"));
// A wind-up or a stroke that came within this many seconds is the same attack's (luxFxManager.ts WINDUP_WINDOW).
constexpr double SameAttack = 0.3;
// The sweep: the hand leaves her far side this long before the hit and comes to rest this long after it.
constexpr double SwingBeforeHit = 0.14, SwingAfterHit = 0.08;
// PIP's iris closes this long before the flash (marks.ts SHUTTER_LEAD).
constexpr double IrisLead = 0.07;
// Tags of held pieces, per unit (the sheet's numbers).
constexpr int32 TipRecordTag = 7600, GatherRingTag = 7700, PrepLightTag = 1000;

/** The third ranged shot and every second melee hit are the heavy ones. */
bool IsFinisher(int32 Combo, bool bMelee) {
  return bMelee ? Combo % 2 == 1 : Combo % 3 == 2;
}

// The backhand sweep on the tip's path: a lacquered band and a sheer band of light just outside it. Both take up
// what the hidden record of the tip (LuxFigure.cpp) has sampled since the swing began.
void MeleeStroke(FCyberlaneFxRuntime& Fx, double Now, cl::view::EntityId Unit, double HitIn) {
  const float Record = static_cast<float>(HitIn + SwingAfterHit);
  FCyberlaneFxTrail Gloss = Trail(Ribbon::Gloss, 0.19, Record, 0.22f, 0.5f, Pearl(), 1.25f);
  Gloss.TakeUpTag = TipRecordTag + Unit;
  Gloss.TakeUpSince = Now + HitIn - SwingBeforeHit;
  CyberlaneLuxStartTrail(Fx, Unit, Applicator, Gloss);
  FCyberlaneFxTrail Sheer = Trail(Ribbon::Light, 0.3, Record, 0.3f, 0.5f, Pearl(), 1.0f);
  Sheer.TakeUpTag = Gloss.TakeUpTag;
  Sheer.TakeUpSince = Gloss.TakeUpSince;
  CyberlaneLuxStartTrail(Fx, Unit, Applicator, Sheer);
}

// The wind-up's beat: a melee attack steps her in so that she is furthest forward on the hit.
void Windup(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  if (!Beat.bMelee) return;
  FUnitMemory& Unit = Memory(Fx).Units.FindOrAdd(Beat.Source);
  if (Beat.Now - Unit.MeleeWindupAt < SameAttack) return;
  Unit.MeleeWindupAt = Beat.Now;
  const float Rise = static_cast<float>(FMath::Max(0.02, Beat.Until - Beat.Now));
  Shove(Fx, Beat.Source, Beat.Now, CyberlaneLuxAimOf(Beat.Dir).U, {.Slide = 0.22, .Tilt = 0.12f, .Life = Rise + 0.24f, .Attack = Rise / (Rise + 0.24f)});
}

// Every frame of the own wind-up. Melee: the stroke starts when her hand leaves for the sweep. Ranged: light
// gathers on the tip and PIP's iris closes for the flash.
void Prep(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  FUnitMemory& Unit = Memory(Fx).Units.FindOrAdd(Beat.Source);
  const double ReleaseIn = Beat.Until - Beat.Now;
  if (Beat.bMelee) {
    if (ReleaseIn <= SwingBeforeHit && Beat.Now - Unit.MeleeStrokeAt >= SameAttack) {
      Unit.MeleeStrokeAt = Beat.Now;
      MeleeStroke(Fx, Beat.Now, Beat.Source, FMath::Max(0.0, ReleaseIn));
    }
  } else {
    if (Beat.Now - Unit.RangedSeen > SameAttack) {
      Unit.RangedLength = static_cast<float>(ReleaseIn);
      Unit.bIrisAsked = false;
    }
    Unit.RangedSeen = Beat.Now;
    const float Progress = static_cast<float>(FMath::Clamp(1.0 - ReleaseIn / FMath::Max(0.02f, Unit.RangedLength), 0.0, 1.0));
    const FVector Ground = Unit.bDrawn ? Unit.Ground : Beat.Origin;
    const FLinearColor Team = Unit.bDrawn ? Unit.Team : Beat.Team;

    // A ring of light in the team colour gathers onto the tip.
    FCyberlaneFxMesh Ring = Card(Glyph::Ring, Team, 0.08f, FVector::ZeroVector, 0.42 - 0.28 * Progress, 0.42 - 0.28 * Progress);
    CyberlaneLuxOnSocket(Fx, Ring, Beat.Source, Applicator, Ground);
    Ring.Intensity = 0.9f + 0.9f * Progress;
    Ring.P1 = 1.f;
    Ring.Extra = FVector4f(0.f, 1.2f + 0.8f * Progress, 0.f, 1.f);
    Ring.Tag = GatherRingTag + Beat.Source;
    Fx.Emit(Ring);
    // (The wind-up's own pearl light on the tip shares its tag with the prep light below, which is written last
    // and is what the light shows: fx/lux.md, "Unsettled".)
    if (!Unit.bIrisAsked && ReleaseIn <= IrisLead) {
      Unit.bIrisAsked = true;
      CyberlaneLuxPipShutter(Fx, Beat.Source, Ground, Team, static_cast<float>(FMath::Max(0.0, ReleaseIn)));
    }
  }
  Fx.LightHold(PrepLightTag + Beat.Source, Beat.At, Champagne(), static_cast<float>(Cm(1.8)), 0.6f * FMath::Clamp(Beat.Progress, 0.f, 1.f), 0.08f, 1);
}

// The shot leaves: the ring opens on the tip, the S-curve runs out toward the target.
void RangedRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  const bool bFinisher = IsFinisher(Beat.Combo, false);
  const double Side = Beat.Combo % 3 == 1 ? -1.0 : 1.0;
  const FVector Muzzle = Beat.At;
  // The hip pops against the shot.
  Shove(Fx, Beat.Source, Beat.Now, -Aim.U + Aim.N * (0.5 * Side), {.Slide = bFinisher ? 0.09 : 0.05, .Tilt = bFinisher ? 0.08f : 0.05f, .Life = 0.2f, .Attack = 0.25f});

  FCyberlaneFxMesh Ring = Card(Glyph::Ring, Beat.Team, bFinisher ? 0.3f : 0.24f, FVector::ZeroVector, 0.14, bFinisher ? 0.6 : 0.44);
  CyberlaneLuxOnSocket(Fx, Ring, Beat.Source, Applicator, Beat.Origin);
  // Without the figure (another world's shot, a figure not drawn) the ring stands at the muzzle the beat gives.
  FVector Tip;
  if (!CyberlaneLuxSocketPoint(Fx, Beat.Source, Applicator, Beat.Origin, Tip)) {
    if (Ring.AnchorUnit == cl::view::kNoEntity) Ring.At = Muzzle;
    else Ring.AnchorStart = Muzzle;
  }
  Ring.Intensity = 1.6f;
  Ring.Extra.Y = 1.5f;
  Ring.Ease = 3.4f;
  Fx.Emit(Ring);

  // The S-curve leaves the tip toward the target; each step of the combo bends the other way.
  const double Length = bFinisher ? 3.1 : 2.3;
  FCyberlaneFxMesh Curve = Piece(Pool::Ribbons, Beat.Team, bFinisher ? 0.42f : 0.36f, Muzzle, Size(Side * Length * 1.1, Length, Length * 0.85));
  Curve.Scale1 = Size(Side * Length * 1.25, Length, Length);
  Curve.Rot = CyberlaneFxRot(Aim.Yaw);
  Curve.P1 = 0.3f;
  Curve.Intensity = 1.25f;
  Curve.Mode = Ribbon::Gloss;
  Curve.Ease = 3.f;
  Fx.Emit(Curve);
  CyberlaneLuxStartTrail(Fx, Beat.Source, Applicator, Trail(Ribbon::Gloss, 0.06, 0.14f, 0.2f, 0.3f, Beat.Team, 1.2f));

  CyberlaneLuxSparkle(Fx, Muzzle, bFinisher ? 0.7f : 0.5f, 0.12f);
  CyberlaneLuxPipFlash(Fx, Beat.Now, Beat.Source, Beat.Origin, Beat.Team, bFinisher);
  CyberlaneLuxGlitter(Fx, Muzzle, FVector(Aim.U.X, Aim.U.Y, 0.25), bFinisher ? 8 : 5, 5.5f, 0.5f);
  Fx.LightBurst(Beat.Now, Muzzle + Flat(Aim.U) * Cm(0.4), Pearl(), static_cast<float>(Cm(1.8)), bFinisher ? 0.9f : 0.65f, 0.22f, 0.015f, 3);
}

// The hit of the sweep: glitter off the stroke, and the sparkle where her hand comes to rest.
void MeleeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  const bool bSecond = IsFinisher(Beat.Combo, true);
  FUnitMemory& Unit = Memory(Fx).Units.FindOrAdd(Beat.Source);
  // Another player's LUX has no wind-up on the client: her stroke starts on the hit and takes up the 0.14 s the tip travelled.
  if (Beat.Now - Unit.MeleeStrokeAt >= SameAttack) {
    Unit.MeleeStrokeAt = Beat.Now;
    MeleeStroke(Fx, Beat.Now, Beat.Source, 0.0);
  }
  // Without a wind-up seen the step can only follow the sweep, so it stays small.
  if (!Beat.bStepped) Shove(Fx, Beat.Source, Beat.Now, Aim.U, {.Slide = 0.1, .Tilt = 0.08f, .Life = 0.24f, .Attack = 0.2f});

  const FVector Reach = Beat.Origin + Flat(Aim.U) * Cm(0.9);
  FVector Hand;
  CyberlaneLuxSocketPoint(Fx, Beat.Source, Applicator, Reach, Hand);
  CyberlaneLuxGlitter(Fx, Hand, FVector(Aim.U.X, Aim.U.Y, 0.25), 6, 4.5f, 0.7f);
  Fx.LightBurst(Beat.Now, Hand, Pearl(), static_cast<float>(Cm(2.2)), 0.8f, 0.3f, 0.015f, 3);
  Fx.Schedule(Beat.Now + SwingAfterHit, [Unit = Beat.Source, Reach, bSecond](FCyberlaneFxRuntime& Runtime) {
    FVector Rest;
    CyberlaneLuxSocketPoint(Runtime, Unit, Applicator, Reach, Rest);
    CyberlaneLuxSparkle(Runtime, Rest, bSecond ? 0.7f : 0.5f);
  });
}

// Contact, on the server's hit: the ring opens on the near side of the target, the sparkle sits in it, glitter is
// thrown past. A finisher stamps the lip print above the target.
void Hit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneLuxAim Aim = CyberlaneLuxAimOf(Beat.Dir);
  const FVector Along = Flat(Aim.U);
  const bool bHeavy = Beat.bMelee || IsFinisher(Beat.Combo, false);
  const FVector Near = Beat.At - Along * Cm(0.3);

  CyberlaneLuxRingPop(Fx, Near, Beat.Team, 0.18f, bHeavy ? 0.85f : 0.6f, bHeavy ? 0.3f : 0.24f);
  CyberlaneLuxSparkle(Fx, Near, bHeavy ? 1.1f : 0.8f);
  CyberlaneLuxGlitter(Fx, Beat.At, FVector(Aim.U.X, Aim.U.Y, 0.3), bHeavy ? 14 : 8, bHeavy ? 8.5f : 7.f, 0.75f);
  if (IsFinisher(Beat.Combo, Beat.bMelee)) {
    FCyberlaneFxMesh Lips = Card(Glyph::Lips, Beat.Team, 0.55f, Beat.At + Along * Cm(0.1) + FVector(0.0, 0.0, Cm(0.55)), 0.5, 0.36);
    Lips.Velocity = FVector(0.0, 0.0, Cm(0.3));
    Lips.Rot = CyberlaneFxRot(0.0, 0.0, -0.22);
    Lips.Intensity = 1.4f;
    Lips.Ease = 4.f;
    Fx.Emit(Lips);
  }
  Fx.LightBurst(Beat.Now, Near, Pearl(), static_cast<float>(Cm(bHeavy ? 2.6 : 2.2)), bHeavy ? 1.1f : 0.8f, 0.28f, 0.015f, 4);
  Shove(Fx, Beat.Target, Beat.Now, Aim.U, {.Slide = bHeavy ? 0.22 : 0.11, .Tilt = bHeavy ? 0.18f : 0.09f, .Life = bHeavy ? 0.3f : 0.22f, .Attack = 0.2f});
  Fx.HitStop(Beat.Target, Beat.Now, bHeavy ? 0.048f : 0.028f);
}
}  // namespace LuxBasicAttack

CYBERLANE_REGISTER(Ability, LuxBasicAttack) {
  Registry.Add(TEXT("lux.basicWindup"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxBasicAttack::Windup});
  Registry.Add(TEXT("lux.basicPrep"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxBasicAttack::Prep});
  Registry.Add(TEXT("lux.basicRangedRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxBasicAttack::RangedRelease});
  Registry.Add(TEXT("lux.basicMeleeRelease"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxBasicAttack::MeleeRelease});
  Registry.Add(TEXT("lux.basicHit"), FCyberlaneAbilityEntry{TEXT("lux"), &LuxBasicAttack::Hit});
}
