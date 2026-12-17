// Operative hit pose, from Figures.md section 4.5 (Anim/HitReaction).
// Browser references: figureAnim.ts, figures.ts and hitFeedbackModel.ts.
#include "Anim/HitReaction.h"
#include "client/view/events.h"

namespace {
constexpr double ThrottleSeconds = 0.22;
constexpr double RecoilSeconds = 0.22;
constexpr double FlinchPeak = 0.3;
constexpr double PeakHold = 0.05;
constexpr double FlinchEnd = 0.6;
constexpr double SnapSeconds = 0.028;  // 28 ms to full recoil.
constexpr double Cm = 100.0;

const FName Stun(TEXT("stun"));
const FName Dash(TEXT("dash"));
const FName Respawn(TEXT("respawn"));

// Model XYZ Euler rotations, in order. Model up maps to Unreal Z and front to Y.
// Swapping Y and Z reverses the handedness of the axis-angle rotations.
FRotator BoneRecoil(double X, double Y, double Z, double R) {
  const FQuat TurnX(FVector::XAxisVector, -X * R);
  const FQuat TurnY(FVector::ZAxisVector, -Y * R);
  const FQuat TurnZ(FVector::YAxisVector, -Z * R);
  return (TurnX * TurnY * TurnZ).Rotator();
}
}  // namespace

void FCyberlaneHitReaction::Hit(const cl::view::Damage& Damage, FVector2D From, double Now, bool bReducedMotion) {
  if (bReducedMotion) {
    Clear();
    return;
  }
  if (Damage.lethal) return;
  // Flash and recoil follow every hit; only the flinch is throttled.
  LastFlashAt = Now;
  PushDirection = -From.GetSafeNormal();
  // A clock that went back (a jump in a replay) throttles nothing.
  const double SinceFlinch = Now - LastFlinchAt;
  if (SinceFlinch >= 0.0 && SinceFlinch < ThrottleSeconds && (!Damage.heavy || bLastHeavy)) return;
  LastFlinchAt = Now;
  bLastHeavy = Damage.heavy;
  using Priority = cl::view::Damage::Priority;
  bHoldFlinchPeak = Damage.heavy && (Damage.priority == Priority::Personal || Damage.priority == Priority::Danger);
}

void FCyberlaneHitReaction::Clear() {
  LastFlashAt = LastFlinchAt = TNumericLimits<double>::Lowest();
  bLastHeavy = bHoldFlinchPeak = false;
}

FCyberlaneHitPose FCyberlaneHitReaction::Pose(double Now, float RecoilScale, FName PlayingClip) const {
  FCyberlaneHitPose Result{FVector::ZeroVector, FRotator::ZeroRotator, FRotator::ZeroRotator, FRotator::ZeroRotator, 0.f, 0.f, 0.f};
  // The flinch runs on the throttled clock, flash and recoil on the clock of every hit.
  const double Flinch = Now - LastFlinchAt;
  const double Since = Now - LastFlashAt;

  // The body uses this time and weight for the hit clip, additive against its first
  // frame on spine, chest, upper chest, neck, head, shoulders, arms and hands.
  if (Flinch >= 0.0 && PlayingClip != Stun && PlayingClip != Dash && PlayingClip != Respawn) {
    const double Time = bHoldFlinchPeak && Flinch > FlinchPeak ? FMath::Max(FlinchPeak, Flinch - PeakHold) : Flinch;
    if (Time < FlinchEnd) {
      Result.FlinchTime = Time;
      Result.FlinchWeight = 0.96 * FMath::Min(1.0, Flinch / 0.04) * (1.0 - FMath::SmoothStep(0.36, FlinchEnd, Time));
    }
  }

  if (Since >= 0.0 && Since < RecoilSeconds) {
    const double Envelope = Since < SnapSeconds ? FMath::Lerp(0.45, 1.0, Since / SnapSeconds)
                                                : FMath::Square(1.0 - (Since - SnapSeconds) / (RecoilSeconds - SnapSeconds));
    const double R = Envelope * RecoilScale;
    Result.RootPush = FVector(PushDirection, 0.0) * (0.10 * Cm * R);
    Result.Spine = BoneRecoil(-0.26, 0.14, -0.08, R);
    Result.Chest = BoneRecoil(-0.20, 0.08, 0.0, R);
    Result.Head = BoneRecoil(-0.22, -0.10, 0.06, R);
  }

  // HitFlash material parameter.
  constexpr double FlashSeconds = 0.155;
  if (Since >= 0.0 && Since < FlashSeconds) Result.Flash = FMath::Square(1.0 - Since / FlashSeconds);
  return Result;
}
