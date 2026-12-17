/** What a voice of this module is: a small MetaSound graph built in code, played by a pooled audio component.
 *
 *  The browser gave every sound its own chain of nodes: tilt shelf, voice gain, pan, a start on the audio clock
 *  (A/engine.ts:398-422). An audio component alone has no pan for an unplaced sound, no shelf and no start between two
 *  frames; a graph has all of them, on the audio thread, per voice:
 *
 *    one-shot or loop, mono file:    On Play -> Trigger Delay -> Wave Player -> Biquad (high shelf 2400 Hz, TiltDb)
 *                                    -> x Gain -> Stereo Panner (equal power, Pan) -> left, right
 *    one-shot or loop, stereo file:  On Play -> Trigger Delay -> Wave Player -> x Gain -> left, right
 *                                    (the four stereo effects, the beds and the menu themes are never placed or tilted)
 *    the stems:                      On Play -> four looping Wave Players at once -> x Gain0..3 -> sum -> left, right
 *                                    (one graph, one clock: the four stems cannot drift apart)
 *
 *  A graph's sound is routed to one bus's submix, so there is one sound object per kind and bus, made at Build.
 *  Gain and Pan glide within one block of the graph when they change (loops, crossfades); a fade to silence within
 *  milliseconds is the component's own FadeOut.
 *  Audio.md section 3.1 asked for the tilt in Mixer/Filters and the pan in the pool; both are nodes here. */
#pragma once

#include "CoreMinimal.h"
#include "Mixer/Buses.h"
#include "UObject/GCObject.h"

class UAudioComponent;
class UMetaSoundSourceBuilder;
class USoundBase;
class USoundWave;

/** What one voice plays. */
struct FCyberlaneVoiceStart {
  USoundWave* Wave = nullptr;
  ECyberlaneBus Bus = ECyberlaneBus::Sfx;
  /** Linear, final: catalogue, request and spatial gain. */
  float Gain = 1.f;
  /** -1 left .. 1 right; equal power. Ignored for a stereo file. */
  float Pan = 0.f;
  /** Decibels of the high shelf at 2400 Hz. Ignored for a stereo file. */
  float TiltDb = 0.f;
  /** Playback rate; 1 outside 0.25 .. 4 (A/engine.ts:398). */
  float Rate = 1.f;
  /** Seconds from now to the first sample, on the audio clock. */
  float Delay = 0.f;
  /** Seconds into the file to start at. */
  float StartTime = 0.f;
  bool bLoop = false;
  /** The engine's priority when more sources ask than the device plays: music, lines and loops before one-shots. */
  float Priority = 1.f;
};

class FCyberlaneVoiceGraphs : public FGCObject {
public:
  static constexpr int32 NumStems = 4;
  static constexpr float TiltHz = 2400.f;

  virtual ~FCyberlaneVoiceGraphs() override;
  /** Builds the graphs and their sound objects for every bus, and the stems' on StemSubmix. Called once, after Buses.Build and Filters.Build. */
  void Build(const FCyberlaneBuses& Buses, USoundSubmix* StemSubmix);
  bool IsBuilt() const;

  /** A component to play voices with: unplaced, not auto-destroyed, registered with the world. */
  static UAudioComponent* MakeVoice(UWorld& World);
  /** Starts a voice on a component that is not playing. False (and nothing sounds) without a wave or before Build. */
  bool Start(UAudioComponent& Voice, const FCyberlaneVoiceStart& Start) const;
  /** Starts the four stems together; a null wave is a silent stem. Gains as SetStemGain sets them. */
  bool StartStems(UAudioComponent& Voice, TConstArrayView<USoundWave*> Waves, TConstArrayView<float> Gains) const;

  /** While a voice plays. */
  static void SetGain(UAudioComponent& Voice, float Gain);
  static void SetPan(UAudioComponent& Voice, float Pan);
  static void SetRate(UAudioComponent& Voice, float Rate);
  static void SetStemGain(UAudioComponent& Voice, int32 Stem, float Gain);

  /** Rate when 0.25 < Rate < 4, else 1. */
  static float PlayableRate(float Rate);
  /** The wave player's pitch shift for a rate: 12 log2(rate). */
  static float Semitones(float Rate);

  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  enum EKind : uint8 { MonoShot, StereoShot, MonoLoop, StereoLoop, NumKinds };

  TObjectPtr<USoundBase> Sounds[NumKinds][CyberlaneBusNum];
  TObjectPtr<USoundBase> StemSound;
  /** The builders stay registered with the engine's builder subsystem under these names until this object ends. */
  TArray<FName> BuilderNames;
  TArray<TObjectPtr<UMetaSoundSourceBuilder>> Builders;
};
