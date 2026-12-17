#pragma once
#include "CoreMinimal.h"
#include "client/view/frame.h"

class ACyberlaneCameraRig;
class FCyberlaneMatchInput;

/**
 * Drives the rig each frame of a match (Game.md, section 5): locked to the own Operative or free, the centre key,
 * panning by edge and keys at the setting's speed, the wheel, the glide after a relocation, and the kicks that
 * the frame's beats ask for. The numbers are the rig's (camera.ts); this class decides when they apply.
 */
class CYBERLANEGAME_API FCyberlaneCameraDriver {
public:
  enum class EMode : uint8 { Free, Locked, Centre, Gliding, Suspended };

  /**
   * Whether the frame's camera is the match's: from the loading screen on, through the countdown, the match and its
   * result. The browser placed its rig on the own spawn when the match was made (game.ts, constructor), so its
   * loading drew the spawn behind the card, the countdown stood over the match camera, and the match began without
   * a jump. The input stays suspended until the screen is Match, so the camera holds the spawn.
   */
  static bool IsMatchCamera(const cl::view::Frame& Frame);
  void Update(ACyberlaneCameraRig& Rig, const cl::view::Frame& Frame, FCyberlaneMatchInput& Input, double DeltaSeconds, double ViewportHeight);
  /** A new match or a jump in a replay: the next frame starts on the own Operative again. */
  void Reset() { bPlaced = false; }
  EMode Mode() const { return Current; }
  static const TCHAR* ModeName(EMode Mode);

private:
  bool bPlaced = false;
  cl::view::Screen Seen = cl::view::Screen::Boot;
  EMode Current = EMode::Free;
  double ClockMs = 0.0;
};
