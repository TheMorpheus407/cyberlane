/** The limiter on the output: Audio.md section 3.1, audio/sheet.md sections 2.2 and 2.3.
 *  Browser: A/engine.ts:162-168, 259-260 (a DynamicsCompressorNode after the master gain), A/mixModel.ts:53-102. */
#pragma once

#include "CoreMinimal.h"
#include "Mixer/Buses.h"
#include "UObject/GCObject.h"
#include "client/view/audio.h"

class USubmixEffectDynamicsProcessorPreset;

/** The gain the browser's compressor adds behind its curve, in dB: (1 / curve(0 dBFS))^0.6 (the DynamicsCompressorNode
 *  has no control for it, so the sheet could not name it; the four presets were tuned through it: +2.1 dB for the
 *  standard and the focused mix, +1.5 dB for broadcast, +7.9 dB for the night's). Pure. */
float CyberlaneLimiterMakeupDb(float ThresholdDb, float Ratio, float KneeDb);

/** The engine's threshold and knee width that draw the browser's curve. The browser's knee begins at its threshold
 *  and ends KneeDb above it in a curve of its own; the engine's is a parabola around its threshold. Fitted so that
 *  both begin to compress at the same level and are the same line beyond the knee. Pure. */
struct FCyberlaneLimiterFit {
  float ThresholdDb = 0.f;
  float KneeDb = 0.f;
};
FCyberlaneLimiterFit CyberlaneLimiterFit(float ThresholdDb, float Ratio, float KneeDb);

/** Compressor after the master gain and before the fixed output ceiling: the engine's dynamics processor. */
class FCyberlaneLimiter : public FGCObject {
public:
  static constexpr float KneeDb = 6.f;
  /** The browser's attack and release (sheet 2.2), as its compressor understands them. */
  static constexpr float AttackSeconds = 0.002f;
  static constexpr float ReleaseSeconds = 0.12f;
  /** The engine's detector times (to 99 %) with which its compressor does to a loud mix what the browser's did. */
  static constexpr float DetectorAttackSeconds = 0.001f;
  static constexpr float DetectorReleaseSeconds = 0.4f;
  /** Time constant of a move of threshold and ratio. */
  static constexpr float MoveSeconds = 0.05f;
  /** The browser's compressor looks 6 ms ahead (its fixed pre-delay). */
  static constexpr float LookAheadSeconds = 0.006f;

  /** Puts one compressor on Buses.Output(), before its volume, with threshold -6 dB and ratio 12. Called once, after Buses.Build. */
  void Build(FCyberlaneBuses& Buses);
  /** Moves threshold and ratio towards Audio.limiterThresholdDb and Audio.limiterRatio with MoveSeconds; the first call sets them at once. */
  void Apply(const cl::view::Audio& Audio, float DeltaSeconds);
  float ThresholdDb() const;
  float Ratio() const;
  virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
  virtual FString GetReferencerName() const override;

private:
  void Send();

  TObjectPtr<USubmixEffectDynamicsProcessorPreset> Preset = nullptr;
  float CurrentThresholdDb = -6.f;
  float CurrentRatio = 12.f;
  bool bApplied = false;
};
