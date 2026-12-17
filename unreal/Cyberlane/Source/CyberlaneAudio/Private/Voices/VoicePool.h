/** The one-shots: Audio.md section 3.1, audio/sheet.md sections 2.1 (voice gain, routing) and 3.
 *  Browser: A/pool.ts, A/engine.ts:378-444. Admission and the choice of a voice to take over are the logic's; this
 *  pool plays what the frame lists and names what it could not start. */
#pragma once

#include "CoreMinimal.h"
#include "Loading/Preload.h"
#include "UObject/GCObject.h"
#include "Voices/Spatial.h"
#include "Voices/VoiceGraphs.h"
#include "client/view/audio.h"

class UAudioComponent;

class FCyberlaneVoicePool : public FGCObject {
public:
  /** The logic admits at most 24 one-shots at once. */
  static constexpr int32 NumVoices = 24;
  /** A voice taken over still fades while its successor starts: eight more components for those. */
  static constexpr int32 NumSpare = 8;
  static constexpr float StealFadeSeconds = 0.025f;
  static constexpr float EndFadeSeconds = 0.040f;
  /** A placed sound at or below this spatial gain is not started (A/engine.ts:390). */
  static constexpr float SilentGain = 0.01f;

  /** Makes the 32 audio components. Called once, after Buses.Build. */
  void Build(UWorld& World);
  /** A sound whose file is still being loaded when it is asked for starts when the file has come within this time
   *  (two or three frames from a local disk: the match's horn at the first frame), its delay shortened by the wait;
   *  after it the sound is dropped. The browser dropped such a sound at once and loaded its horn by a rule of its own. */
  static constexpr float LoadWaitSeconds = 0.25f;

  /** Starts every sound of Audio.sounds, in the list's order; the serial of each sound it does not start is added to OutDropped. */
  void Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds, TArray<uint32>& OutDropped);
  /** Fades every playing or waiting voice whose sound id is not KeepId to silence over Seconds and frees it. */
  void FadeAllExcept(FName KeepId, float Seconds);
  /** Stops every voice at once. */
  void StopAll();
  /** Voices that sound or wait for their delay; fading ones are not counted. */
  int32 NumPlaying() const;
  bool IsPlaying(uint32 Serial) const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  struct FVoice {
    TObjectPtr<UAudioComponent> Component;
    /** The sound it plays; 0 once it ended, was taken over or fades. */
    uint32 Serial = 0;
    FName Id;
  };
  /** A sound asked for while its file was being loaded. Its wave is looked up again each frame, never kept. */
  struct FWaiting {
    uint32 Serial = 0;
    FName Id;
    FCyberlaneVoiceStart Start;
    float Waited = 0.f;
  };
  /** The index of the voice of a serial that still plays, or INDEX_NONE. */
  int32 PlayingIndex(uint32 Serial) const;
  /** Plays on a component that is silent (neither playing nor fading); false when there is none. */
  bool Start(uint32 Serial, FName Id, const FCyberlaneVoiceStart& Start, const FCyberlaneVoiceGraphs& Graphs);

  TArray<FVoice> Voices;
  TArray<FWaiting> Waiting;
};
