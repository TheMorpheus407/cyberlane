// The output limiter as the engine's dynamics processor (a preset in the output submix's chain: the engine makes the
// effect). Audio.md section 3.1, audio/sheet.md 2.2, 2.3; A/engine.ts:162-168, 259-260.
#include "Mixer/Limiter.h"

#include "Mixer/BusGains.h"
#include "Sound/SoundSubmix.h"
#include "SubmixEffects/AudioMixerSubmixEffectDynamicsProcessor.h"

namespace Limiter {
namespace {
/** A threshold or ratio nearer than this to its target has arrived. */
constexpr float Arrived = 0.005f;

// The static curve of the browser's compressor (Blink's DynamicsCompressorKernel, which Gecko shares): linear below
// the threshold, an exponential knee of KneeDb above it, the ratio's slope beyond the knee.
struct FBrowserCurve {
  double LinearThreshold, KneeThreshold, KneeThresholdDb, Slope, K, YKneeThresholdDb;

  static double ToDb(double Linear) { return 20.0 * FMath::LogX(10.0, FMath::Max(Linear, 1e-12)); }
  static double ToLinear(double Db) { return FMath::Pow(10.0, Db / 20.0); }

  double Knee(double X, double WithK) const {
    return X < LinearThreshold ? X : LinearThreshold + (1.0 - FMath::Exp(-WithK * (X - LinearThreshold))) / WithK;
  }
  double SlopeAt(double X, double WithK) const {
    if (X < LinearThreshold) return 1.0;
    const double X2 = X * 1.001;
    return (ToDb(Knee(X2, WithK)) - ToDb(Knee(X, WithK))) / (ToDb(X2) - ToDb(X));
  }
  FBrowserCurve(double ThresholdDb, double Ratio, double KneeDb) {
    LinearThreshold = ToLinear(ThresholdDb);
    KneeThresholdDb = ThresholdDb + KneeDb;
    KneeThreshold = ToLinear(KneeThresholdDb);
    Slope = 1.0 / FMath::Max(Ratio, 1.0);
    // The knee's steepness K is the one whose slope at the knee's end is the ratio's: fifteen bisections, as there.
    double MinK = 0.1, MaxK = 10000.0;
    K = 5.0;
    for (int32 Step = 0; Step < 15; ++Step) {
      (SlopeAt(KneeThreshold, K) < Slope ? MaxK : MinK) = K;
      K = FMath::Sqrt(MinK * MaxK);
    }
    YKneeThresholdDb = ToDb(Knee(KneeThreshold, K));
  }
  double Out(double X) const {
    return X < KneeThreshold ? Knee(X, K) : ToLinear(YKneeThresholdDb + Slope * (ToDb(X) - KneeThresholdDb));
  }
};
}  // namespace
}  // namespace Limiter

float CyberlaneLimiterMakeupDb(float ThresholdDb, float Ratio, float KneeDb) {
  const Limiter::FBrowserCurve Curve(ThresholdDb, Ratio, KneeDb);
  // Its make-up is the gain that would bring full scale back to full scale, to the power of 0.6.
  return static_cast<float>(-0.6 * Limiter::FBrowserCurve::ToDb(Curve.Out(1.0)));
}

FCyberlaneLimiterFit CyberlaneLimiterFit(float ThresholdDb, float Ratio, float KneeDb) {
  // Beyond its knee the browser's curve is the line through (threshold + knee, the knee's end) with the ratio's slope;
  // the engine's is the line through (its threshold, its threshold). The two are the same line for this threshold:
  const Limiter::FBrowserCurve Curve(ThresholdDb, Ratio, KneeDb);
  const double Slope = Curve.Slope;
  if (Slope >= 1.0) return {ThresholdDb, 0.f};
  const double EngineThresholdDb = (Curve.YKneeThresholdDb - Curve.KneeThresholdDb * Slope) / (1.0 - Slope);
  // and the engine's knee lies around its threshold, so it begins where the browser's does when it is this wide.
  const double EngineKneeDb = FMath::Max(0.0, 2.0 * (EngineThresholdDb - ThresholdDb));
  return {static_cast<float>(FMath::Min(EngineThresholdDb, 0.0)), static_cast<float>(EngineKneeDb)};
}

void FCyberlaneLimiter::Build(FCyberlaneBuses& Buses) {
  USoundSubmix* Output = Buses.Output();
  if (Preset || !Output) {
    return;
  }
  Preset = NewObject<USubmixEffectDynamicsProcessorPreset>(Output, NAME_None, RF_Transient);
  FSubmixEffectDynamicsProcessorSettings& Settings = Preset->Settings;
  Settings.DynamicsProcessorType = ESubmixEffectDynamicsProcessorType::Compressor;
  // The browser's compressor follows the louder channel's peak and turns both channels down alike.
  Settings.PeakMode = ESubmixEffectDynamicsPeakMode::Peak;
  Settings.LinkMode = ESubmixEffectDynamicsChannelLinkMode::Peak;
  // The two compressors mean different things by attack and release: the engine's smooth the level its detector reads,
  // the browser's the gain it applies. With the sheet's 2 ms and 120 ms the engine let the peaks of six horns at once
  // through 3 dB hotter than the browser (the audition at 50 s, clipped); with these, as times to 99 %, its level and
  // its peaks are the browser's within half a dB.
  Settings.bAnalogMode = false;
  Settings.AttackTimeMsec = DetectorAttackSeconds * 1000.f;
  Settings.ReleaseTimeMsec = DetectorReleaseSeconds * 1000.f;
  Settings.LookAheadMsec = LookAheadSeconds * 1000.f;
  Settings.InputGainDb = 0.f;
  Settings.bBypass = false;
  Send();
  Preset->Init();
  // Buses.Register hands the submix to the engine, which makes the effect from the preset in its chain.
  Output->SubmixEffectChain.Add(Preset);
}

void FCyberlaneLimiter::Send() {
  if (!Preset) {
    return;
  }
  FSubmixEffectDynamicsProcessorSettings Settings = Preset->Settings;
  const FCyberlaneLimiterFit Fit = CyberlaneLimiterFit(CurrentThresholdDb, CurrentRatio, KneeDb);
  Settings.ThresholdDb = Fit.ThresholdDb;
  Settings.KneeBandwidthDb = Fit.KneeDb;
  Settings.Ratio = CurrentRatio;
  Settings.OutputGainDb = CyberlaneLimiterMakeupDb(CurrentThresholdDb, CurrentRatio, KneeDb);
  Preset->Settings = Settings;
  Preset->SetSettings(Settings);
}

void FCyberlaneLimiter::Apply(const cl::view::Audio& Audio, float DeltaSeconds) {
  const float TargetDb = Audio.limiterThresholdDb;
  const float TargetRatio = FMath::Max(Audio.limiterRatio, 1.f);
  if (bApplied && CurrentThresholdDb == TargetDb && CurrentRatio == TargetRatio) {
    return;
  }
  const auto Move = [this, DeltaSeconds](float Current, float Target) {
    if (!bApplied || FMath::Abs(Target - Current) < Limiter::Arrived) return Target;
    return CyberlaneApproach(Current, Target, DeltaSeconds, MoveSeconds);
  };
  CurrentThresholdDb = Move(CurrentThresholdDb, TargetDb);
  CurrentRatio = Move(CurrentRatio, TargetRatio);
  bApplied = true;
  Send();
}

float FCyberlaneLimiter::ThresholdDb() const {
  return CurrentThresholdDb;
}

float FCyberlaneLimiter::Ratio() const {
  return CurrentRatio;
}

void FCyberlaneLimiter::AddReferencedObjects(FReferenceCollector& Collector) {
  Collector.AddReferencedObject(Preset);
}

FString FCyberlaneLimiter::GetReferencerName() const {
  return TEXT("FCyberlaneLimiter");
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace Limiter {
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneLimiterTest, "Cyberlane.Audio.Limiter", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneLimiterTest::RunTest(const FString&) {
  // Below the threshold the browser's curve is the identity, so its make-up is the level a quiet passage gains.
  const FBrowserCurve Standard(-6.0, 12.0, 6.0);
  TestEqual(TEXT("identity below the threshold"), Standard.Out(0.25), 0.25, 1e-9);
  TestTrue(TEXT("the knee compresses"), Standard.Out(1.0) < 1.0 && Standard.Out(1.0) > Standard.LinearThreshold);
  TestEqual(TEXT("slope at the knee's end"), Standard.SlopeAt(Standard.KneeThreshold, Standard.K), 1.0 / 12.0, 0.002);
  const float StandardDb = CyberlaneLimiterMakeupDb(-6.f, 12.f, 6.f);
  const float BroadcastDb = CyberlaneLimiterMakeupDb(-5.f, 10.f, 6.f);
  const float NightDb = CyberlaneLimiterMakeupDb(-16.f, 16.f, 6.f);
  AddInfo(FString::Printf(TEXT("make-up: standard %.2f dB, broadcast %.2f dB, night %.2f dB"), StandardDb, BroadcastDb, NightDb));
  TestTrue(TEXT("standard make-up between 1 and 3 dB"), StandardDb > 1.f && StandardDb < 3.f);
  TestTrue(TEXT("broadcast below standard"), BroadcastDb < StandardDb && BroadcastDb > 0.5f);
  TestTrue(TEXT("night make-up between 6 and 9 dB"), NightDb > 6.f && NightDb < 9.f);
  TestEqual(TEXT("no compression, no make-up"), CyberlaneLimiterMakeupDb(0.f, 1.f, 0.f), 0.f, 0.01f);
  // Measured in Chromium (a tone 44 dB below the threshold).
  TestEqual(TEXT("standard make-up as measured"), StandardDb, 2.13f, 0.02f);
  TestEqual(TEXT("broadcast make-up as measured"), BroadcastDb, 1.54f, 0.02f);
  TestEqual(TEXT("night make-up as measured"), NightDb, 7.86f, 0.02f);

  // The engine's curve with the fitted threshold and knee (its soft knee is a parabola around the threshold) stays
  // within 0.3 dB of the browser's from far below the threshold to 6 dB over full scale.
  for (const FVector2f Preset : {FVector2f(-6.f, 12.f), FVector2f(-5.f, 10.f), FVector2f(-16.f, 16.f)}) {
    const FBrowserCurve Browser(Preset.X, Preset.Y, 6.0);
    const FCyberlaneLimiterFit Fit = CyberlaneLimiterFit(Preset.X, Preset.Y, 6.f);
    for (double InDb = -40.0; InDb <= 6.0; InDb += 1.0) {
      const double Over = InDb - Fit.ThresholdDb + Fit.KneeDb / 2.0;
      const double EngineDb = Over <= 0.0 ? InDb : Over >= Fit.KneeDb ? Fit.ThresholdDb + (InDb - Fit.ThresholdDb) / Preset.Y
                                                                      : InDb + (1.0 / Preset.Y - 1.0) * Over * Over / (2.0 * Fit.KneeDb);
      TestEqual(*FString::Printf(TEXT("curve of threshold %.0f at %.0f dB"), Preset.X, InDb), EngineDb, FBrowserCurve::ToDb(Browser.Out(FBrowserCurve::ToLinear(InDb))), 0.3);
    }
  }
  return true;
}
}  // namespace Limiter
#endif
