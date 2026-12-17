#pragma once
#include "CoreMinimal.h"
#include "CyberlaneFigureTable.h"
#include "FigureAnimInstance.h"
#include "client/view/entities.h"

/** What a body should play now, decided from the frame alone (no state of its own). */
struct FCyberlaneClipWish {
  FName Clip;
  /** A new serial starts the same clip anew (a second attack after the first). */
  uint32 Serial = 0;
  /** True: `Time` is where the clip stands now, computed from the display clock (one-shots lined up with a
      release, the death). False: the clip runs on at `Rate` and loops. */
  bool bTimed = false;
  float Time = 0.f;
  float Rate = 1.f;
};

/** Length of a model's clip in seconds, 0 when the model has none of that name. */
using FCyberlaneClipLength = TFunctionRef<float(FName)>;

/**
 * Which clip an Operative, a unit or a structure plays, from its action and speed (Figures.md 4.2 to 4.4, 6, 7).
 * The spine: the priorities and the placing of attacks, casts and deaths on the display clock. What the per-figure
 * files add later (pre-coil of the own attack, HALO's and OMA's dash coil, hit reactions, the fall curve, uplink
 * depart and arrive) hooks in here.
 */
FCyberlaneClipWish CyberlaneOperativeClip(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body, double Now, FCyberlaneClipLength Length);
FCyberlaneClipWish CyberlaneUnitClip(const FCyberlaneModelInfo& Model, const cl::view::Entity& Body, double Now, FCyberlaneClipLength Length);
FCyberlaneClipWish CyberlaneStructureClip(const FCyberlaneModelInfo& Model, const cl::view::Structure& Body, double Now, double DownSince, FCyberlaneClipLength Length);

/**
 * Blends from clip to clip (Figures.md 4.2, "Blending"): the new clip fades in over its fade-in while the others
 * fade out, weights sum to 1, at most four tracks, a fade-in of 0 cuts.
 */
class FCyberlaneClipDirector {
public:
  /** `Sequence` gives the loaded sequence of a clip of this model, or nullptr. Fills `Out` for the anim instance. */
  void Update(const FCyberlaneModelInfo& Model, const FCyberlaneClipWish& Wish, float DeltaSeconds,
              TFunctionRef<UAnimSequence*(FName)> Sequence, TArray<FCyberlaneClipTrack>& Out);
  FName Current() const { return Live.Num() ? Live.Last().Clip : NAME_None; }

private:
  struct FLive {
    FName Clip;
    uint32 Serial = 0;
    UAnimSequence* Sequence = nullptr;
    float Time = 0.f, Weight = 0.f, Length = 0.f, FadeIn = 0.1f;
    bool bLoop = false;
  };
  TArray<FLive> Live;  // newest last
  /** The one-shot this body last left before its end (walking cut it), and where it stood: it does not come back. */
  FName LeftClip;
  uint32 LeftSerial = 0;
  float LeftTime = 0.f;
};
