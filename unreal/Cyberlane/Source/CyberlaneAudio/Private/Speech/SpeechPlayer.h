/** Announcer and figure lines, one at a time: Audio.md section 3.1, audio/sheet.md 6.1 to 6.3 (playback).
 *  Browser: A/speechChannel.ts, A/engine.ts:553-701, 717-741, 782-840. Queue, breath, follow-ups and subtitles are
 *  the logic's; it sends the next line only after this player reported the end of the one before. */
#pragma once

#include "CoreMinimal.h"
#include "Loading/Preload.h"
#include "UObject/GCObject.h"
#include "Voices/Spatial.h"
#include "Voices/VoiceGraphs.h"
#include "client/view/audio.h"
#include "client/view/intents.h"

class UAudioComponent;

class FCyberlaneSpeechPlayer : public FGCObject {
public:
  static constexpr float PreviewFadeSeconds = 0.080f;
  static constexpr float FigureCutSeconds = 0.040f;
  static constexpr float AnnouncerCutSeconds = 0.060f;
  static constexpr float PositionalBase = 0.62f;
  static constexpr float PositionalShare = 0.38f;
  static constexpr float PositionalPan = 0.5f;

  /** Called once, after Buses.Build: one component for the line and one for a line that fades. */
  void Build(UWorld& World);
  /** Takes the line of Audio.lines (at most one) and reports with Send: SpeechStarted when a line begins to sound, SpeechEnded when it ended, was cut or could not be played. A line whose file is still loading waits for it, as the browser's did. */
  void Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, TFunctionRef<void(const cl::view::Intent&)> Send);
  /** Leaving a match: a line in progress is cut (announcer: silent after 0.06 s; figure: 40 ms), a waiting one is dropped, and SpeechEnded is sent for it. */
  void Cut(TFunctionRef<void(const cl::view::Intent&)> Send);
  bool IsSpeaking() const;
  /** Serial of the line that sounds, 0 for none. */
  uint32 Speaking() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  /** A line taken from the frame: the frame's own record does not outlive its call. */
  struct FLine {
    uint32 Serial = 0;
    FName Id;
    cl::view::LineKind Kind = cl::view::LineKind::Announcer;
    bool bPositional = false;
    FVector2D Position = FVector2D::ZeroVector;
    float Gain = 1.f;
  };
  /** Fades the sounding line out over Seconds on the second component and reports its end. */
  void Release(float Seconds, TFunctionRef<void(const cl::view::Intent&)> Send);
  bool Start(const FLine& Line, USoundWave& Wave, const FCyberlaneSoundInfo& Info, const cl::view::Audio& Audio, const FCyberlaneListener& Listener, const FCyberlaneVoiceGraphs& Graphs);

  TObjectPtr<UAudioComponent> Current = nullptr;
  TObjectPtr<UAudioComponent> Fading = nullptr;
  /** The line that sounds; Serial 0 for none. */
  FLine Sounding;
  /** The bus the sounding line plays on decides its cut: Voice for a figure's line. */
  ECyberlaneBus SoundingBus = ECyberlaneBus::Announcer;
  /** A line whose file is being loaded; Serial 0 for none. */
  FLine Waiting;
};
