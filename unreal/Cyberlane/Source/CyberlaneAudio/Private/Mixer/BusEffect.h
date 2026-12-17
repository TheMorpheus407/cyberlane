/** The module's one submix effect: up to two filters of the browser's kind and the mono fold (audio/sheet.md 2.1, 5.6).
 *  It is a class with a preset because the engine runs a submix effect only through its preset
 *  (FSoundEffectSubmix::ProcessAudio): a bus gets a `UCyberlaneBusEffectPreset` in its
 *  USoundSubmix::SubmixEffectChain, and the engine makes the effect from it.
 *  The filters are the Web Audio BiquadFilterNode's, coefficient for coefficient (A/engine.ts:189-225,
 *  A/musicPlayer.ts:90-102): how the crowd, the ambience and the muffled music sound is fixed, and the
 *  engine's own submix filters have neither a shelf nor the browser's Q. */
#pragma once

#include "CoreMinimal.h"
#include "DSP/Dsp.h"
#include "Sound/SoundEffectSubmix.h"

#include "BusEffect.generated.h"

UENUM()
enum class ECyberlaneBiquad : uint8 { None, Lowpass, Highpass, Peaking, HighShelf };

/** One filter. Hz and GainDb move towards a changed value with the time constant Seconds, on the audio clock. */
USTRUCT()
struct FCyberlaneBiquadStage {
  GENERATED_BODY()

  UPROPERTY()
  ECyberlaneBiquad Type = ECyberlaneBiquad::None;
  UPROPERTY()
  float Hz = 1000.f;
  /** As the browser reads it: decibels of resonance for Lowpass and Highpass (its default is 1), a plain Q for Peaking, unused for HighShelf. */
  UPROPERTY()
  float Q = 1.f;
  UPROPERTY()
  float GainDb = 0.f;
  /** Time constant of a move of Hz and GainDb; 0 = at once. */
  UPROPERTY()
  float Seconds = 0.f;
};

USTRUCT()
struct FCyberlaneBusEffectSettings {
  GENERATED_BODY()

  UPROPERTY()
  FCyberlaneBiquadStage First;
  UPROPERTY()
  FCyberlaneBiquadStage Second;
  /** After the filters both front channels carry (left + right) / 2. */
  UPROPERTY()
  bool bMono = false;
};

/** Normalised coefficients of one filter: y = B0 x + B1 x1 + B2 x2 - A1 y1 - A2 y2. */
struct FCyberlaneBiquadCoefficients {
  double B0 = 1.0, B1 = 0.0, B2 = 0.0, A1 = 0.0, A2 = 0.0;
};

/** The Web Audio specification's formulas for the four kinds (None: the identity). Pure. */
FCyberlaneBiquadCoefficients CyberlaneBiquad(ECyberlaneBiquad Type, double Hz, double Q, double GainDb, double SampleRate);
/** The gain in dB of these coefficients at a frequency. Pure; for tests. */
double CyberlaneBiquadResponseDb(const FCyberlaneBiquadCoefficients& Coefficients, double Hz, double SampleRate);

class FCyberlaneBusEffect : public FSoundEffectSubmix {
public:
  virtual void Init(const FSoundEffectSubmixInitData& InitData) override;
  virtual void OnPresetChanged() override;
  virtual void OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData) override;

private:
  static constexpr int32 MaxChannels = 8;
  /** Frames between two steps of a moving filter. */
  static constexpr int32 StepFrames = 64;
  struct FStage {
    FCyberlaneBiquadStage Target;
    double Hz = 0.0;
    double GainDb = 0.0;
    FCyberlaneBiquadCoefficients Coefficients;
    double State1[MaxChannels] = {};
    double State2[MaxChannels] = {};
    void Step(double StepSeconds, double SampleRate);
    void Process(float* Interleaved, int32 NumFrames, int32 NumChannels);
  };
  void Take(const FCyberlaneBusEffectSettings& Settings);

  Audio::TParams<FCyberlaneBusEffectSettings> Pending;
  FStage Stages[2];
  double SampleRate = 48000.0;
  bool bMono = false;
  bool bHasSettings = false;
};

UCLASS()
class UCyberlaneBusEffectPreset : public USoundEffectSubmixPreset {
  GENERATED_BODY()

public:
  EFFECT_PRESET_METHODS(CyberlaneBusEffect)

  void SetSettings(const FCyberlaneBusEffectSettings& InSettings);

  UPROPERTY()
  FCyberlaneBusEffectSettings Settings;
};
