#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFigureTable.h"
#include "FigureAnimInstance.h"
#include "client/view/entities.h"

/**
 * The state clips of a structure, laid over what it plays (Figures.md 7; structureDirector.ts): `damaged` below half
 * its integrity, a Gate's `shutdown` on the damaged end pose and its `reboot`, the Core's `open` and `close`.
 * These clips key only the joints they move (plates, the lift, the petals); the delivered models are built so that
 * they add up. A layer therefore replaces the pose of the joints its clip moves and leaves the others
 * (FCyberlaneClipTrack::bLayer). One per structure body; it remembers when each state began.
 */
class FCyberlaneStructureLayers {
public:
  /** Fills `Out` with this frame's layers, lowest first. Integrity counts only while the structure is seen. */
  void Update(const FCyberlaneModelInfo& Model, const cl::view::Structure& Body, double Now,
              TFunctionRef<UAnimSequence*(FName)> Sequence, TArray<FCyberlaneClipTrack>& Out);

private:
  bool bStarted = false, bWasDown = false, bWasVulnerable = false;
  double DamagedAt = -1.0, UpAt = -1.0, OpenAt = -1.0, CloseAt = -1.0;
};
