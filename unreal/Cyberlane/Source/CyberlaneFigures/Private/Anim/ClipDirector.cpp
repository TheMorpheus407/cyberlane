#include "ClipDirector.h"
#include "AttackTiming.h"
#include "FallPose.h"
#include "Animation/AnimSequence.h"
#include "Gait.h"

using cl::view::ActionKind;
using cl::view::AimShape;

namespace {
const FName ClipIdle("idle"), ClipRun("run"), ClipMove("move"), ClipDeath("death"), ClipRespawn("respawn"), ClipStun("stun");
const FName ClipChannel("channel"), ClipUplink("uplink"), ClipDash("dash"), ClipVictory("victory"), ClipAttack("attack");
const FName ClipDestroyed("destroyed"), ClipShutdown("shutdown");
const FName MarkerDown("down");
const FName MarkerFire("fire"), MarkerHit("hit"), MarkerCast("cast");

FCyberlaneClipWish Timed(FName Clip, uint32 Serial, double Time) {
  FCyberlaneClipWish Wish;
  Wish.Clip = Clip;
  Wish.Serial = Serial;
  Wish.bTimed = true;
  Wish.Time = FMath::Max(0.0, Time);
  return Wish;
}

FCyberlaneClipWish Looped(FName Clip, float Rate = 1.f) {
  FCyberlaneClipWish Wish;
  Wish.Clip = Clip;
  Wish.Rate = Rate;
  return Wish;
}

float Marker(const FCyberlaneModelInfo& Model, FName Clip, FName Name, float Fallback) {
  const FCyberlaneClipInfo* Info = Model.Clip(Clip);
  const float* At = Info ? Info->Markers.Find(Name) : nullptr;
  return At ? *At : Fallback;
}
}  // namespace

FCyberlaneClipWish CyberlaneOperativeClip(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body, double Now, FCyberlaneClipLength Length) {
  const cl::view::Action& A = Body.action;
  const bool bMoving = Body.speed > 0.35f && Body.speed < 45.f;
  const FCyberlaneClipWish Locomotion = bMoving
    ? Looped(ClipRun, CyberlaneWalkPace(Model, Body).Rate)
    : Looped(ClipIdle);
  switch (A.kind) {
    case ActionKind::Dead: {
      // The fall curve scrubs the clip (4.7): hit, swing and landing within 0.46 s, then it holds.
      const float Len = Length(ClipDeath);
      return Timed(ClipDeath, A.serial, CyberlaneFallClipTime(static_cast<float>(Now - A.startedAt), Marker(Model, ClipDeath, MarkerDown, Len), Len));
    }
    case ActionKind::Spawn: {
      const double T = Now - A.startedAt;
      return (T < Length(ClipRespawn) && !bMoving) ? Timed(ClipRespawn, A.serial, T) : Locomotion;
    }
    case ActionKind::Victory:
      return Timed(ClipVictory, A.serial, Now - A.startedAt);
    case ActionKind::Stunned:
    case ActionKind::Displaced:
      return Looped(ClipStun);
    case ActionKind::Dash:
      return Timed(ClipDash, A.serial, Now - A.startedAt);
    case ActionKind::Channel:
      return Looped(ClipChannel);
    case ActionKind::Uplink:
      return Looped(ClipUplink, 1.f + 0.55f * A.progress);
    case ActionKind::Attack: {
      // The clip, its variant and its place in time are the attack timing's (4.3): the marker falls on the release.
      const FCyberlaneAttackPlay Play = CyberlanePlanAttack(Model, CyberlaneAttackSyncOf(Model.Id), A, Now, nullptr);
      const double T = (Now - Play.StartAt) * Play.Rate;
      // Walking cuts the clip 0.11 s after its marker.
      if (T >= 0.0 && T < Length(Play.Clip) && !(bMoving && T > Play.Marker + 0.11f)) return Timed(Play.Clip, A.serial, T);
      return Locomotion;
    }
    case ActionKind::Cast: {
      FName Clip("cast_self");
      switch (A.shape) {
        case AimShape::Line: Clip = FName("cast_line"); break;
        case AimShape::Cone: Clip = FName("cast_cone"); break;
        case AimShape::Circle: Clip = FName("cast_point"); break;
        case AimShape::Target: Clip = FName("cast_target"); break;
        case AimShape::Move: Clip = ClipDash; break;
        default: break;
      }
      const float Len = Length(Clip);
      const float At = Marker(Model, Clip, MarkerCast, 0.4f * Len);
      const double Windup = A.releaseAt - A.startedAt;
      const double Rate = Windup <= At ? 1.0 : FMath::Max(0.35, At / Windup);
      const double T = Now < A.releaseAt ? At - (A.releaseAt - Now) * Rate : At + (Now - A.releaseAt);
      if (T < Len && !(bMoving && T > At + 0.11f)) return Timed(Clip, A.serial, T);
      return Locomotion;
    }
    default:
      return Locomotion;
  }
}

FCyberlaneClipWish CyberlaneUnitClip(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body, double Now, FCyberlaneClipLength Length) {
  const cl::view::Action& A = Body.action;
  if (A.kind == ActionKind::Dead) return Timed(ClipDeath, A.serial, Now - A.startedAt);
  if (A.kind == ActionKind::Attack) {
    const float At = Marker(Model, ClipAttack, MarkerHit, 0.2f);
    const double T = Now - (A.releaseAt - At);
    if (T >= 0.0 && T < Length(ClipAttack)) return Timed(ClipAttack, A.serial, T);
  }
  if (Body.speed > 0.2f) return Looped(ClipMove, CyberlaneWalkPace(Model, Body).Rate);
  return Looped(ClipIdle);
}

FCyberlaneClipWish CyberlaneStructureClip(const FCyberlaneModelInfo& Model, const cl::view::Structure& Body, double Now, double DownSince, FCyberlaneClipLength Length) {
  if (Body.status != cl::view::StructureStatus::Up) {
    // A Gate that is down shuts off; everything else falls. The clip holds at its end.
    const FName Clip = Model.Clip(ClipDestroyed) && Body.status == cl::view::StructureStatus::Destroyed ? ClipDestroyed
                     : Model.Clip(ClipShutdown) ? ClipShutdown : ClipDestroyed;
    return Timed(Clip, 1, Now - DownSince);
  }
  const cl::view::Action& A = Body.action;
  if (A.kind == ActionKind::Attack) {
    const float At = Marker(Model, ClipAttack, MarkerHit, 0.45f);
    const double T = Now - (A.releaseAt - At);
    if (T >= 0.0 && T < Length(ClipAttack)) return Timed(ClipAttack, A.serial, T);
  }
  return Looped(ClipIdle);
}

void FCyberlaneClipDirector::Update(const FCyberlaneModelInfo& Model, const FCyberlaneClipWish& Asked, float DeltaSeconds,
                                    TFunctionRef<UAnimSequence*(FName)> Sequence, TArray<FCyberlaneClipTrack>& Out) {
  const float Dt = FMath::Min(DeltaSeconds, 0.25f);
  // A one-shot that was left is over (figureAnim.ts ends the action when walking cuts its clip). The wish is decided
  // from the frame alone and names the same attack or cast again when the body stops inside the clip's length: the
  // clip would come back in the middle of its recovery. Such a wish is only made of a body that stands, so it idles.
  FCyberlaneClipWish Wish = Asked;
  if (Wish.bTimed && Wish.Clip == LeftClip && Wish.Serial == LeftSerial && Wish.Time > LeftTime && Model.Clip(ClipIdle)) Wish = Looped(ClipIdle);
  if (!Live.Num() || Live.Last().Clip != Wish.Clip || Live.Last().Serial != Wish.Serial) {
    if (Live.Num() && !Live.Last().bLoop && Live.Last().Time < Live.Last().Length - 0.002f) {
      LeftClip = Live.Last().Clip;
      LeftSerial = Live.Last().Serial;
      LeftTime = Live.Last().Time;
    }
    if (UAnimSequence* Asset = Sequence(Wish.Clip)) {
      const FCyberlaneClipInfo* Info = Model.Clip(Wish.Clip);
      FLive Next;
      Next.Clip = Wish.Clip;
      Next.Serial = Wish.Serial;
      Next.Sequence = Asset;
      Next.Length = Asset->GetPlayLength();
      Next.FadeIn = Info ? Info->FadeIn : 0.1f;
      Next.bLoop = !Wish.bTimed;
      if (!Live.Num() || Next.FadeIn <= 0.f) {
        Live.Reset();
        Next.Weight = 1.f;
      }
      Live.Add(Next);
      if (Live.Num() > 4) Live.RemoveAt(0);
    }
  }
  if (!Live.Num()) {
    Out.Reset();
    return;
  }
  // Clocks: the newest follows the wish, the older ones run out where they were.
  FLive& Top = Live.Last();
  const bool bFollows = Top.Clip == Wish.Clip && Top.Serial == Wish.Serial;
  if (bFollows && Wish.bTimed) {
    Top.Time = FMath::Min(Wish.Time, FMath::Max(0.f, Top.Length - 0.001f));
  } else {
    Top.Time += Dt * (bFollows ? Wish.Rate : 1.f);
    Top.Time = Top.bLoop && Top.Length > 0.f ? FMath::Fmod(Top.Time, Top.Length) : FMath::Min(Top.Time, FMath::Max(0.f, Top.Length - 0.001f));
  }
  for (int32 I = 0; I + 1 < Live.Num(); ++I) {
    FLive& Old = Live[I];
    Old.Time += Dt;
    Old.Time = Old.bLoop && Old.Length > 0.f ? FMath::Fmod(Old.Time, Old.Length) : FMath::Min(Old.Time, FMath::Max(0.f, Old.Length - 0.001f));
  }
  // Weights: the newest rises over its fade-in, the others share what is left in their old proportions.
  Top.Weight = Top.FadeIn > 0.f ? FMath::Min(1.f, Top.Weight + Dt / Top.FadeIn) : 1.f;
  float Others = 0.f;
  for (int32 I = 0; I + 1 < Live.Num(); ++I) Others += Live[I].Weight;
  const float Scale = Others > 0.f ? (1.f - Top.Weight) / Others : 0.f;
  for (int32 I = Live.Num() - 2; I >= 0; --I) {
    Live[I].Weight *= Scale;
    if (Live[I].Weight < 0.002f) Live.RemoveAt(I);
  }
  if (Live.Num() == 1) Live[0].Weight = 1.f;
  Out.Reset(Live.Num());
  for (const FLive& L : Live) Out.Add(FCyberlaneClipTrack{L.Sequence, L.Time, L.Weight});
}
