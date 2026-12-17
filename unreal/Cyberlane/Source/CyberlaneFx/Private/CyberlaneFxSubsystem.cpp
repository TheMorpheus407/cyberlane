// The effect clock and the steps of a frame. docs/unreal/modules/Fx.md, section 5, "A frame";
// fx/shared.md, "CyberlaneFxSubsystem.cpp". Browser reference: sudoFx/sudoFxManager.ts:376-410.
#include "CyberlaneFxSubsystem.h"
#include "CyberlaneAbilityRegistry.h"
#include "Engine/World.h"
#include "Runtime/BeatDispatch.h"
#include "Runtime/Holograms.h"
#include "Runtime/MeshPools.h"
#include "Runtime/Strips.h"

void UCyberlaneFxSubsystem::ApplyFrame(const cl::view::Frame& Frame) {
  bFrameApplied = true;
  FCyberlaneFxRuntime& R = Runtime();
  R.SetClock(Frame.now);
  R.UpdateFigureWindows(Frame);
  CyberlaneFxDispatchFrame(*this, Frame);
  StepEffects(static_cast<float>(Frame.delta));
}

// Steps 4 to 10 of "A frame".
void UCyberlaneFxSubsystem::StepEffects(float DeltaSeconds) {
  FCyberlaneFxRuntime& R = Runtime();
  R.RunScheduled();
  FCyberlaneFxMeshPools& Pools = CyberlaneFxMeshPools(R);
  // Both live counts are those of the previous frame's steps. The spark pool reports none (Fx.md, section 9).
  R.StepBudget(Pools.Live() + R.LiveTrails(), 0, DeltaSeconds);
  Pools.Step(R.Clock(), R.Budget(), R);
  R.StepTrails();
  CyberlaneFxStrips::EndFrame(R);
  R.StepGhosts();
  R.Tick(R.Clock());
  CyberlaneFxHolograms(R).Step(R.Clock());
}

FCyberlaneFxRuntime& UCyberlaneFxSubsystem::Runtime() {
  if (!RuntimePtr) RuntimePtr = MakeUnique<FCyberlaneFxRuntime>(GetWorld());
  return *RuntimePtr;
}

int32 UCyberlaneFxSubsystem::WarmPools(bool bOn, const FVector2D& MapPoint) {
  if (!RuntimePtr) return 0;
  // A metre above the ground at the point: inside the match camera's view of it.
  return CyberlaneFxMeshPools(*RuntimePtr).Warm(bOn, FVector(MapPoint.X * 100.0, MapPoint.Y * 100.0, 100.0));
}

bool UCyberlaneFxSubsystem::Play(FName Ability, const FCyberlaneFxBeat& Beat) {
  const FCyberlaneAbilityEntry* Entry = CyberlaneAbilityRegistry().Find(Ability);
  if (!Entry || !Entry->Play) return false;
  FCyberlaneFxRuntime& R = Runtime();
  FCyberlaneFxRuntime::FKitScope Scope(R, Entry->Kit);
  Entry->Play(R, Beat);
  return true;
}

void UCyberlaneFxSubsystem::Tick(float DeltaSeconds) {
  Super::Tick(DeltaSeconds);
  // Only a world without a client steps here (the trial -CyberlaneFxTrial plays beats by hand), and only once
  // something has made the runtime: a menu's world carries no pools and no lights for nothing.
  if (bFrameApplied || !RuntimePtr) return;
  RuntimePtr->SetClock(GetWorld()->GetTimeSeconds());
  StepEffects(DeltaSeconds);
}
