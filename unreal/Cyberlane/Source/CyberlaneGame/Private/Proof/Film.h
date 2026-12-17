#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Film.generated.h"

/**
 * A row of stills over time from a recorded match, for proofs of motion (contact sheets, a video for a second
 * opinion). It does nothing unless the game was started with -CyberlaneFilm=<file prefix>:
 *
 *   -CyberlaneFilm=<dir/name>       stills <dir/name>-000.png, -001.png, ...
 *   -CyberlaneFilmAt=<seconds>      the match time of the first still
 *   -CyberlaneFilmFrames=<n>        how many (default 30)
 *   -CyberlaneFilmFps=<n>           stills per match second (default 30); the game runs at that fixed step, so the
 *                                   stills are exactly that far apart whatever a frame costs
 *   -CyberlaneFilmOn=<entity id>    the camera stays on that body (default: the seat's own Operative)
 *   -CyberlaneFilmClose=<distance>[,<pitch degrees>[,<field of view>]]
 *                                   leaves the match camera for a close view of the body
 *
 * It needs a recorded match (-CyberlaneReplay=, -CyberlaneInMatch). Each still is logged with the match time and
 * where the body stands in the picture ("CYBERLANE film ..."), so that a sheet can be cut around it.
 */
UCLASS()
class UCyberlaneFilmSubsystem : public UTickableWorldSubsystem {
  GENERATED_BODY()
public:
  virtual void Tick(float DeltaSeconds) override;
  virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UCyberlaneFilmSubsystem, STATGROUP_Tickables); }

private:
  bool bAsked = false, bActive = false, bSought = false, bClose = false;
  FString Prefix;
  double At = 0.0, CloseDistance = 7.0, ClosePitch = 24.0, CloseFov = 35.0;
  int32 Count = 30, Fps = 30, On = -1;
  int32 Warm = 0, Shot = 0, After = 0;
};
