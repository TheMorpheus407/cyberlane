/** The fixed filters of crowd and ambience and the music's two moving ones: Audio.md section 3.1, audio/sheet.md 2.1, 5.6.
 *  Browser: A/engine.ts:189-225, A/musicPlayer.ts:90-102, 160-172. Each is the bus effect of Mixer/BusEffect.h.
 *  The per-voice tilt shelf (A/engine.ts:415-420) is a node of the voice's graph: Voices/VoiceGraphs.h. */
#pragma once

#include "CoreMinimal.h"
#include "Mixer/Buses.h"
#include "UObject/GCObject.h"
#include "client/view/audio.h"

class UCyberlaneBusEffectPreset;

/** By the target cutoff: 0.16 at or below 680 Hz, 0.20 up to 2400 Hz, 0.022 up to 3600 Hz, 0.28 above. */
float CyberlaneMusicLowpassTimeConstant(float TargetHz);
/** 0.022 when TargetDb is below -0.05, else 0.14. */
float CyberlaneBassCarveTimeConstant(float TargetDb);

class FCyberlaneFilters : public FGCObject {
public:
  static constexpr float LowpassQ = 0.707f;
  static constexpr float OpenHz = 18000.f;
  static constexpr float CarveHz = 85.f;
  static constexpr float CarveQ = 1.1f;

  /** Crowd: high-pass 190 Hz, then high shelf 2200 Hz at -5.5 dB. Ambient: high-pass 260 Hz, then low-pass 3400 Hz. Makes the stems' submix below Buses.Submix(Music) with a low-pass (18000 Hz, Q 0.707) and a peaking filter (85 Hz, Q 1.1, 0 dB). Called once, after Buses.Build. */
  void Build(FCyberlaneBuses& Buses);
  /** Hands Music.lowpassHz and Music.bassCarveDb to the stems' filters with the two time constants above when either changed; the filters move on the audio clock. The first call sets them at once. */
  void Apply(const cl::view::Music& Music, float DeltaSeconds);
  /** Where MusicPlayer.cpp sends the four stems (menu themes and stingers go to the music bus itself). */
  USoundSubmix* StemSubmix() const;
  /** The cutoff in force, followed here with the same time constant the filter moves with. */
  float LowpassHz() const;
  float BassCarveDb() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  TObjectPtr<USoundSubmix> Stems = nullptr;
  TObjectPtr<UCyberlaneBusEffectPreset> CrowdPreset = nullptr;
  TObjectPtr<UCyberlaneBusEffectPreset> AmbientPreset = nullptr;
  TObjectPtr<UCyberlaneBusEffectPreset> StemPreset = nullptr;
  float TargetLowpassHz = OpenHz;
  float TargetBassCarveDb = 0.f;
  float CurrentLowpassHz = OpenHz;
  float CurrentBassCarveDb = 0.f;
  bool bHasApplied = false;
};
