#include "FallPose.h"

namespace {
float Progress(float Age, float Start, float End) {
  return FMath::Clamp((Age - Start) / (End - Start), 0.f, 1.f);
}

// Radians about the model's x, y (up) and z (front), applied in that order (three.js Euler XYZ), as a turn in
// Unreal's axes: the model's up is Z and its front Y here, and the swap of two axes reverses the sense of a turn
// (the same conversion as the recoil of Anim/HitReaction.cpp).
FQuat ModelTurn(float X, float Y, float Z, float Share) {
  return FQuat(FVector::XAxisVector, -X * Share) * FQuat(FVector::ZAxisVector, -Y * Share) * FQuat(FVector::YAxisVector, -Z * Share);
}

struct FFallJoint {
  const TCHAR* Bone;
  float Recoil[3];
  float Swing[3];
};
// vfxFallPose.ts 6-14: the shoulders counterturn, one arm cuts across the ribs, the other opens to catch the landing.
const FFallJoint kFallJoints[] = {
  {TEXT("spine"), {-0.25f, 0.20f, -0.16f}, {0.05f, -0.16f, 0.12f}},
  {TEXT("head"), {-0.12f, -0.28f, 0.11f}, {0.18f, 0.12f, -0.08f}},
  {TEXT("rightUpperArm"), {-0.46f, -0.22f, -0.30f}, {0.26f, 0.15f, -0.64f}},
  {TEXT("leftUpperArm"), {0.18f, 0.10f, 0.48f}, {-0.29f, -0.18f, 0.36f}},
  {TEXT("rightLowerArm"), {-0.43f, 0.03f, 0.15f}, {0.15f, 0.10f, -0.20f}},
  {TEXT("leftUpperLeg"), {-0.12f, 0.03f, 0.04f}, {-0.42f, 0.03f, 0.15f}},
  {TEXT("leftLowerLeg"), {0.12f, 0.f, 0.f}, {0.58f, 0.f, 0.f}},
};
}  // namespace

float CyberlaneFallClipTime(float SecondsSinceDeath, float DownMarker, float ClipLength) {
  const float Swing = Progress(SecondsSinceDeath, 0.070f, 0.165f);
  const float Landing = Progress(SecondsSinceDeath, 0.19f, 0.28f);
  const float Fall = 0.27f + 0.43f * Swing + 0.30f * Landing * Landing;
  const float Settle = Progress(SecondsSinceDeath, 0.28f, 0.46f);
  const float Down = DownMarker > 0.f && DownMarker <= ClipLength ? DownMarker : ClipLength * (1.2f / 2.2f);
  return Down * Fall + (ClipLength - Down) * Settle;
}

float CyberlaneFallLedPower(float SecondsSinceDeath) {
  return (1.f - Progress(SecondsSinceDeath, 0.045f, 0.125f) * 0.62f) * (1.f - Progress(SecondsSinceDeath, 0.19f, 0.32f));
}

void CyberlaneFallTurns(float SecondsSinceDeath, TArray<FCyberlaneJointTurn>& Out) {
  Out.Reset();
  const float Contact = 1.f - Progress(SecondsSinceDeath, 0.070f, 0.15f);
  const float Sweep = Progress(SecondsSinceDeath, 0.070f, 0.165f) * (1.f - Progress(SecondsSinceDeath, 0.22f, 0.36f));
  if (SecondsSinceDeath < 0.f || (Contact <= 0.f && Sweep <= 0.f)) return;
  for (const FFallJoint& Joint : kFallJoints) {
    // slerp(identity, q, share) of a turn made of Euler angles is not the turn of the scaled angles; the browser
    // slerped, so the turn is made in full and then slerped.
    const FQuat Recoil = FQuat::Slerp(FQuat::Identity, ModelTurn(Joint.Recoil[0], Joint.Recoil[1], Joint.Recoil[2], 1.f), Contact);
    const FQuat Swing = FQuat::Slerp(FQuat::Identity, ModelTurn(Joint.Swing[0], Joint.Swing[1], Joint.Swing[2], 1.f), Sweep);
    Out.Add(FCyberlaneJointTurn{FName(Joint.Bone), (Recoil * Swing).GetNormalized()});
  }
}
