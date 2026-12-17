// HALO's basic attack beats, from docs/unreal/modules/fx/halo.md, section HaloBasicAttack.cpp.
// Browser counterpart: packages/client/src/game/haloFx/basicAttackFx.ts, lines 12–127.
#include "HaloDraw.h"
#include "HaloMic.h"
#include "CyberlaneAbilityRegistry.h"
#include "CyberlaneFxRuntime.h"

namespace {
namespace HaloBasic {
constexpr double Cm = 100.0;
constexpr float SecondsPerMillisecond = 0.001f;
constexpr float CollarHeight = 1.5f;
constexpr float ArmHeight = 1.28f;
constexpr float DrawHeight = 1.39f;
static_assert(DrawHeight == (CollarHeight + ArmHeight) * 0.5f);
constexpr float WhipBefore = 0.12f;
constexpr float WhipAfter = 0.12f;
constexpr float MicOut = 0.8f;
constexpr float PulseLength = 1.7f;
// basicHit specifies the heavy variants in parentheses for glint speed (m/s) and target push tilt (radians).
constexpr float HeavyHitGlintSpeed = 9.5f;
constexpr float HeavyHitTilt = 0.18f;
constexpr int32 HeldRings = 1;
constexpr int32 HeldWave = 2;
constexpr int32 RibbonArc = 1;
const FLinearColor Silver = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("e4ecff")));

FVector2D Ground(const FVector& World) {
  return FVector2D(World.X, World.Y) / Cm;
}

FVector WorldPoint(const FVector2D& GroundPoint, double Height) {
  return FVector(GroundPoint, Height) * Cm;
}

HaloDraw::FAim Aim(const FCyberlaneFxBeat& B) {
  return HaloDraw::AimOf(B.Dir.X, B.Dir.Y);
}

int32 ComboStep(const FCyberlaneFxBeat& B) {
  return B.Combo % 3;
}

void Push(FCyberlaneFxRuntime& Fx, cl::view::EntityId Unit, double Now, const FVector2D& Dir, float Slide, float Tilt, float Life, float Attack) {
  FCyberlaneBodyPush Motion;
  Motion.Dir = Dir;
  Motion.Slide = Slide * Cm;
  Motion.Tilt = Tilt;
  Motion.Life = Life;
  Motion.Attack = Attack;
  Fx.Push(Unit, Now, Motion);
}

void GroundBurst(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B, float Life, const FVector2D& At, float Radius, float From) {
  HaloDraw::FRingOpts Rings;
  Rings.Count = 2;
  Rings.From = From;
  Rings.Weight = 0.8f;
  HaloDraw::GroundRings(Fx, Life, At, Radius, B.Team, Rings);
}

void BasicPrep(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const float P = FMath::Clamp(B.Progress, 0.f, 1.f);
  NotePrep(B.Source, B.Now);
  SwingRibbon(B.Source, B.Now, 0.1f, 0.26f);

  HaloDraw::FRingOpts Rings;
  Rings.Mode = HeldRings;
  Rings.Count = 2;
  Rings.Hdr = 0.9f + 0.5f * P;
  Rings.Weight = 0.8f;
  Rings.Tag = 1000 + B.Source;
  HaloDraw::StandingRings(Fx, 0.09f, Ground(B.At), B.At.Z / Cm, 0.f, 0.34f - 0.1f * P, B.Team, Rings);
  Fx.LightHold(Rings.Tag, B.At, B.Accent, 2.0f * Cm, 0.6f * P, 0.08f, 1);
}

void BasicWindup(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  if (!B.bMelee) return;
  const float ReleaseIn = B.Until - B.Now;
  const float Rise = FMath::Max(0.02f, ReleaseIn);
  const float Life = Rise + 0.22f;
  Push(Fx, B.Source, B.Now, Aim(B).U, 0.24f, 0.12f, Life, Rise / Life);
  const float RibbonLife = FMath::Max(0.f, ReleaseIn - WhipBefore) + WhipBefore + WhipAfter;
  SwingRibbon(B.Source, B.Now, RibbonLife, 0.34f);
}

void BasicRangedRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const auto A = Aim(B);
  const int32 Step = ComboStep(B);
  const bool Finisher = Step == 2;
  const int32 Side = Step == 1 ? -1 : 1;
  const FVector2D Origin = Ground(B.Origin);
  const FVector2D Muzzle = Ground(B.At);
  const float H = B.At.Z / Cm;
  Push(Fx, B.Source, B.Now, -A.U, Finisher ? 0.10f : 0.06f, Finisher ? 0.08f : 0.05f, 0.2f, 0.25f);
  SwingRibbon(B.Source, B.Now, 0.08f, 0.26f);
  if (!SawPrep(B.Source, B.Now)) {
    HaloDraw::FArcOpts Arc;
    Arc.Side = Side;
    Arc.Mode = RibbonArc;
    Arc.Turns = 3.5f;
    Arc.Bank = -0.22f;
    Arc.Swing = 0.5f;
    HaloDraw::Arc(Fx, 0.3f, Origin, DrawHeight, A.Yaw - 0.95f * Side, 0.95f, B.Team, Arc);
  }
  HaloDraw::FRingOpts Rings;
  Rings.Count = Finisher ? 3 : 2;
  Rings.From = 0.3f;
  Rings.GapAt = 1.2f * Side;
  HaloDraw::StandingRings(Fx, Finisher ? 0.3f : 0.24f, Muzzle + A.U * 0.12, H, A.Yaw, Finisher ? 0.85f : 0.6f, B.Team, Rings);
  Fx.StarFlare(B.At, Silver, (Finisher ? 0.7f : 0.5f) * Cm, 0.1f, 2.0f);
  const FVector Dir(A.U, 0.25);
  HaloDraw::Glints(Fx, Muzzle, H, B.Team, Finisher ? 10 : 6, 5.5f, &Dir, 0.6f, 0.8f);
  if (Finisher) GroundBurst(Fx, B, 0.42f, Origin, 1.5f, 0.35f);
  Fx.LightBurst(B.Now, B.At, B.Accent, 2.4f * Cm, Finisher ? 1.5f : 1.1f, 0.26f, 0.015f, 3);
  Fx.LightBurst(B.Now, WorldPoint(Origin + A.U * 0.8, 0.5), B.Team, 1.9f * Cm, 0.8f, 0.3f, 0.02f, 2);
}

void BasicShot(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const auto A = Aim(B);
  const bool Finisher = ComboStep(B) == 2;
  const float Length = Finisher ? 2.295f : PulseLength;
  const int32 Tag = 20000 + 2 * (B.Id % 4000);
  const FVector2D Head = Ground(B.At);
  const float H = B.At.Z / Cm;

  HaloDraw::FWaveOpts Wave;
  Wave.Mode = HeldWave;
  Wave.PerMetre = 1.3f;
  Wave.Amp = 0.85f;
  Wave.Hdr = Finisher ? 1.4f : 1.2f;
  Wave.Tag = Tag;
  HaloDraw::Wave(Fx, 0.07f, Head - A.U * Length, H, A.Yaw, Length, Finisher ? 0.62f : 0.46f, B.Team, Wave);
  HaloDraw::FRingOpts Rings;
  Rings.Mode = HeldRings;
  Rings.Count = 1;
  Rings.Weight = 0.9f;
  Rings.Hdr = 1.2f;
  Rings.Tag = Tag + 1;
  HaloDraw::StandingRings(Fx, 0.07f, Head, H, A.Yaw, Finisher ? 0.34f : 0.26f, B.Team, Rings);
  Fx.LightHold(Tag, B.At, B.Accent, 2.0f * Cm, Finisher ? 1.2f : 0.9f, 0.08f, 2);
}

void BasicMeleeRelease(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const auto A = Aim(B);
  const FVector2D Origin = Ground(B.Origin);
  const int32 Side = B.Combo % 2 != 0 ? 1 : -1;
  if (!B.bStepped) Push(Fx, B.Source, B.Now, A.U, 0.1f, 0.08f, 0.24f, 0.2f);
  SwingRibbon(B.Source, B.Now, WhipAfter, 0.34f);

  const auto Head = MicHeadOf(B.Source, B.Now);
  if (Head && FVector2D::DotProduct(Ground(*Head) - Origin, A.U) < MicOut) {
    // The mic is still coiling. Its crack belongs to the contact beat.
    Fx.LightBurst(B.Now, WorldPoint(Origin + A.U * 1.2, 1.1), B.Accent, 2.5f * Cm, 1.2f, 0.34f, 0.06f, 3);
    return;
  }
  const FVector Tip = Head ? *Head : WorldPoint(Origin + A.U * 1.4, ArmHeight);
  const FVector2D At = Ground(Tip);
  const float H = Tip.Z / Cm;
  HaloDraw::FRingOpts Rings;
  Rings.Count = 2;
  Rings.From = 0.25f;
  Rings.Weight = 0.8f;
  Rings.GapAt = Side;
  HaloDraw::StandingRings(Fx, 0.22f, At, H, A.Yaw, 0.5f, B.Team, Rings);
  Fx.StarFlare(Tip, Silver, 0.55f * Cm, 0.1f, 2.1f);
  const FVector Dir(A.U * 0.5 + A.N * Side, 0.3);
  HaloDraw::Glints(Fx, At, H, B.Team, 7, 6.5f, &Dir, 0.6f, 0.8f);
  Fx.LightBurst(B.Now, Tip, B.Accent, 2.5f * Cm, 1.4f, 0.34f, 0.015f, 3);
}

void BasicHit(FCyberlaneFxRuntime& Fx, const FCyberlaneFxBeat& B) {
  const auto A = Aim(B);
  const bool Heavy = B.bMelee || ComboStep(B) == 2;
  const float Scale = Heavy ? 1.2f : 1.0f;
  const FVector2D Target = Ground(B.At);
  const float TargetHeight = B.At.Z / Cm;
  FVector Contact = WorldPoint(Target - A.U * 0.34, TargetHeight);
  // Dispatch supplies the located shooter's feet in Origin for this beat.
  if (B.bMelee && B.Source != cl::view::kNoEntity) {
    const auto Head = MicHeadNear(B.Origin, B.Now);
    if (Head && FVector::Dist2D(*Head, B.At) < 1.1 * Cm) {
      Contact = *Head;
      Contact.Z = FMath::Max(0.5 * Cm, Contact.Z);
    }
  }
  HaloDraw::FRingOpts Rings;
  Rings.Count = Heavy ? 4 : 3;
  Rings.From = 0.22f;
  Rings.GapAt = B.Combo % 2 == 0 ? 0.9f : -0.9f;
  HaloDraw::StandingRings(Fx, Heavy ? 0.36f : 0.3f, Ground(Contact), Contact.Z / Cm, A.Yaw, (B.bMelee ? 0.8f : 0.95f) * Scale, B.Team, Rings);
  Fx.StarFlare(Contact, Silver, (B.bMelee ? 0.9f : 1.1f) * Scale * Cm, Heavy ? 0.13f : 0.11f, 2.3f);
  const FVector Dir(A.U, 0.28);
  HaloDraw::Glints(Fx, Target, TargetHeight, B.Team, Heavy ? 20 : 13, Heavy ? HeavyHitGlintSpeed : 8.0f, &Dir, 0.8f, 1.2f * Scale);
  if (Heavy) GroundBurst(Fx, B, 0.4f, Target, 1.25f, 0.4f);
  const int32 EmberCount = Fx.ScaledCount(Heavy ? 5 : 3);
  Fx.Embers(WorldPoint(Target, 0), 1.0f * Cm, B.Team, Silver, EmberCount, 0.7f, 0.4f * Cm);
  Fx.LightBurst(B.Now, Contact, B.Accent, (Heavy ? 3.0f : 2.6f) * Cm, Heavy ? 1.9f : 1.6f, 0.34f, 0.015f, 4);
  Fx.LightBurst(B.Now, WorldPoint(Target + A.U * 0.6, 0.42), B.Team, 1.8f * Cm, 1.0f, 0.28f, 0.015f, 3);
  Push(Fx, B.Target, B.Now, A.U, Heavy ? 0.24f : 0.12f, Heavy ? HeavyHitTilt : 0.09f, Heavy ? 0.3f : 0.22f, 0.2f);
  Fx.HitStop(B.Target, B.Now, (Heavy ? 50 : 28) * SecondsPerMillisecond);
}
}  // namespace HaloBasic
}  // namespace

CYBERLANE_REGISTER(Ability, HaloBasicAttack) {
  Registry.Add(TEXT("halo.basicPrep"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloBasic::BasicPrep});
  Registry.Add(TEXT("halo.basicWindup"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloBasic::BasicWindup});
  Registry.Add(TEXT("halo.basicRangedRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloBasic::BasicRangedRelease});
  Registry.Add(TEXT("halo.basicShot"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloBasic::BasicShot});
  Registry.Add(TEXT("halo.basicMeleeRelease"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloBasic::BasicMeleeRelease});
  Registry.Add(TEXT("halo.basicHit"), FCyberlaneAbilityEntry{TEXT("halo"), &HaloBasic::BasicHit});
}
