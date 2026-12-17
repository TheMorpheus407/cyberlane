#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFxRuntime.h"
#include "Subsystems/WorldSubsystem.h"
#include "client/view/frame.h"
#include "CyberlaneFxSubsystem.generated.h"

/**
 * Plays the effects of the frame's beats: one runtime, the kits and abilities registered with it.
 * CyberlaneGame calls ApplyFrame once per drawn frame, after the client advanced, in the order
 * World, Figures, Fx, Audio, UI. The frame and the events are valid only during the call.
 */
UCLASS()
class CYBERLANEFX_API UCyberlaneFxSubsystem : public UTickableWorldSubsystem {
  GENERATED_BODY()
public:
  void ApplyFrame(const cl::view::Frame& Frame);
  /** Plays a registered ability ("sudo.basicHit") for a beat; false if nothing is registered under the id. */
  bool Play(FName Ability, const FCyberlaneFxBeat& Beat);
  FCyberlaneFxRuntime& Runtime();
  /**
   * Behind the loading card (CyberlaneGame, Flow/ScreenFlow.cpp): every pool built for the match's roster is drawn
   * once at the map point without being seen, so that no effect of the match compiles a pipeline or loads a texture
   * when it first plays; false takes that away again. Returns how many pools are built.
   */
  int32 WarmPools(bool bOn, const FVector2D& MapPoint);

  virtual void Tick(float DeltaSeconds) override;
  virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCyberlaneFxSubsystem, STATGROUP_Tickables); }

private:
  void StepEffects(float DeltaSeconds);
  TUniquePtr<FCyberlaneFxRuntime> RuntimePtr;
  /** A frame of a client has been applied in this world: the effects run on its clock from then on. */
  bool bFrameApplied = false;
};
