#pragma once
#include "GameFramework/GameModeBase.h"
#include "CyberlaneGameMode.generated.h"

/**
 * Starts the game. With a client (UCyberlaneClientSubsystem) the frame belongs to UCyberlaneMatchSubsystem and
 * this class only takes stills of a recorded match. Without one it is the still of a staged scene: loads the world of a scene file (-CyberlaneScene=<file.json>), puts the match camera on the
 * scene's focus and drives it; with -CyberlaneShot=<file> it waits -CyberlaneWarmup=<seconds>, writes one
 * screenshot, logs the frame time and exits (headless with -RenderOffscreen). -CyberlanePan=<x0,y0,x1,y1,seconds>
 * moves the focus along a line while it waits (frame times in motion). -CyberlaneFxTrial=<ability id>,<per second>
 * plays a registered effect at that rate over the ground in view (niagara plays the engine's RadialBurst instead).
 * -CyberlaneReplay=<file.replay.jsonl> plays a recorded match through the seam (docs/unreal/modules/Game.md).
 */
UCLASS()
class CYBERLANEGAME_API ACyberlaneGameMode : public AGameModeBase {
  GENERATED_BODY()
public:
  ACyberlaneGameMode();
  virtual void StartPlay() override;
  virtual void Tick(float DeltaSeconds) override;

private:
  /** With a client: only the stills of fixed moments of a recorded match are this class's. */
  void TickLive(float DeltaSeconds);
  bool bLive = false;

private:
  UPROPERTY() TObjectPtr<class ACyberlaneCameraRig> Rig;
  UPROPERTY() TObjectPtr<class ACameraActor> TopDown;
  FString ShotFile;
  float Warmup = 12.f;
  double Elapsed = 0.0;
  double ExitAt = -1.0;
  int32 Frames = 0;
  // Frame times after the first five seconds (the world settles before that).
  TArray<float> FrameMs;
  FString FxTrial;
  double FxTrialRate = 1.0, FxTrialDue = 0.0;
  // A recorded match played through the seam (-CyberlaneReplay=<file.replay.jsonl>, Private/Replay): the camera
  // follows the seat's own Operative; -CyberlaneMoments=<s1,s2,...> writes one still per match second named
  // (the shot file's name with -<seconds> appended) and exits after the last.
  class FCyberlaneStreamClient* Replay = nullptr;
  TArray<double> Moments;
  int32 MomentIndex = 0;
  double MomentWait = -1.0;
  int32 MomentFrames = 0;
  bool bPan = false;
  double PanFromX = 0, PanFromY = 0, PanToX = 0, PanToY = 0, PanSeconds = 10;
};
