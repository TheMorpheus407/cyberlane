// The bus effect of BusEffect.h: the Web Audio biquad formulas (https://www.w3.org/TR/webaudio/#filters-characteristics)
// and their processing on the audio thread.
#include "Mixer/BusEffect.h"

namespace BusEffect {
namespace {
/** Below this a move has arrived (Hz or dB). */
constexpr double Arrived = 1e-3;

double Approach(double Current, double Target, double StepSeconds, double TimeConstant) {
  if (TimeConstant <= 0.0 || FMath::Abs(Target - Current) < Arrived) return Target;
  return Current + (Target - Current) * (1.0 - FMath::Exp(-StepSeconds / TimeConstant));
}
}  // namespace
}  // namespace BusEffect

FCyberlaneBiquadCoefficients CyberlaneBiquad(ECyberlaneBiquad Type, double Hz, double Q, double GainDb, double SampleRate) {
  if (Type == ECyberlaneBiquad::None || SampleRate <= 0.0) return {};
  // The browser keeps the frequency inside the Nyquist range the same way.
  const double W0 = 2.0 * UE_DOUBLE_PI * FMath::Clamp(Hz, 1.0, SampleRate * 0.5 - 1.0) / SampleRate;
  const double Cos = FMath::Cos(W0);
  const double Sin = FMath::Sin(W0);
  const double A = FMath::Pow(10.0, GainDb / 40.0);
  double B0 = 1.0, B1 = 0.0, B2 = 0.0, A0 = 1.0, A1 = 0.0, A2 = 0.0;
  switch (Type) {
    case ECyberlaneBiquad::Lowpass:
    case ECyberlaneBiquad::Highpass: {
      // Q is in decibels for these two kinds.
      const double Alpha = Sin / (2.0 * FMath::Pow(10.0, Q / 20.0));
      const bool bLow = Type == ECyberlaneBiquad::Lowpass;
      B0 = B2 = (bLow ? 1.0 - Cos : 1.0 + Cos) / 2.0;
      B1 = bLow ? 1.0 - Cos : -(1.0 + Cos);
      A0 = 1.0 + Alpha;
      A1 = -2.0 * Cos;
      A2 = 1.0 - Alpha;
      break;
    }
    case ECyberlaneBiquad::Peaking: {
      const double Alpha = Sin / (2.0 * FMath::Max(Q, 1e-4));
      B0 = 1.0 + Alpha * A;
      B1 = -2.0 * Cos;
      B2 = 1.0 - Alpha * A;
      A0 = 1.0 + Alpha / A;
      A1 = -2.0 * Cos;
      A2 = 1.0 - Alpha / A;
      break;
    }
    case ECyberlaneBiquad::HighShelf: {
      // Shelf slope 1: alpha_S = sin(w0) / 2 * sqrt(2).
      const double Beta = 2.0 * (Sin / 2.0 * UE_DOUBLE_SQRT_2) * FMath::Sqrt(A);
      B0 = A * ((A + 1.0) + (A - 1.0) * Cos + Beta);
      B1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * Cos);
      B2 = A * ((A + 1.0) + (A - 1.0) * Cos - Beta);
      A0 = (A + 1.0) - (A - 1.0) * Cos + Beta;
      A1 = 2.0 * ((A - 1.0) - (A + 1.0) * Cos);
      A2 = (A + 1.0) - (A - 1.0) * Cos - Beta;
      break;
    }
    case ECyberlaneBiquad::None:
      break;
  }
  return {B0 / A0, B1 / A0, B2 / A0, A1 / A0, A2 / A0};
}

double CyberlaneBiquadResponseDb(const FCyberlaneBiquadCoefficients& C, double Hz, double SampleRate) {
  const double W = 2.0 * UE_DOUBLE_PI * Hz / SampleRate;
  const double Cos1 = FMath::Cos(W), Sin1 = FMath::Sin(W), Cos2 = FMath::Cos(2.0 * W), Sin2 = FMath::Sin(2.0 * W);
  const double NumRe = C.B0 + C.B1 * Cos1 + C.B2 * Cos2, NumIm = -(C.B1 * Sin1 + C.B2 * Sin2);
  const double DenRe = 1.0 + C.A1 * Cos1 + C.A2 * Cos2, DenIm = -(C.A1 * Sin1 + C.A2 * Sin2);
  // The denominator is zero only at a pole on the unit circle, which a stable filter does not have.
  return 10.0 * FMath::LogX(10.0, FMath::Max((NumRe * NumRe + NumIm * NumIm) / (DenRe * DenRe + DenIm * DenIm), 1e-30));
}

void FCyberlaneBusEffect::FStage::Step(double StepSeconds, double Rate) {
  if (Target.Type == ECyberlaneBiquad::None) return;
  const double NewHz = BusEffect::Approach(Hz, Target.Hz, StepSeconds, Target.Seconds);
  const double NewDb = BusEffect::Approach(GainDb, Target.GainDb, StepSeconds, Target.Seconds);
  if (NewHz == Hz && NewDb == GainDb) return;
  Hz = NewHz;
  GainDb = NewDb;
  Coefficients = CyberlaneBiquad(Target.Type, Hz, Target.Q, GainDb, Rate);
}

void FCyberlaneBusEffect::FStage::Process(float* Interleaved, int32 NumFrames, int32 NumChannels) {
  if (Target.Type == ECyberlaneBiquad::None) return;
  const FCyberlaneBiquadCoefficients C = Coefficients;
  for (int32 Channel = 0; Channel < NumChannels; ++Channel) {
    // Transposed direct form II: it stays quiet while the coefficients move.
    double S1 = State1[Channel], S2 = State2[Channel];
    float* Sample = Interleaved + Channel;
    for (int32 Frame = 0; Frame < NumFrames; ++Frame, Sample += NumChannels) {
      const double In = *Sample;
      const double Out = C.B0 * In + S1;
      S1 = C.B1 * In - C.A1 * Out + S2;
      S2 = C.B2 * In - C.A2 * Out;
      *Sample = static_cast<float>(Out);
    }
    // A denormal tail would cost the audio thread its time.
    State1[Channel] = FMath::Abs(S1) < 1e-30 ? 0.0 : S1;
    State2[Channel] = FMath::Abs(S2) < 1e-30 ? 0.0 : S2;
  }
}

void FCyberlaneBusEffect::Init(const FSoundEffectSubmixInitData& InitData) {
  SampleRate = InitData.SampleRate > 0.f ? InitData.SampleRate : 48000.0;
}

void FCyberlaneBusEffect::OnPresetChanged() {
  GET_EFFECT_SETTINGS(CyberlaneBusEffect);
  Pending.SetParams(Settings);
}

void FCyberlaneBusEffect::Take(const FCyberlaneBusEffectSettings& Settings) {
  const FCyberlaneBiquadStage* Targets[2] = {&Settings.First, &Settings.Second};
  for (int32 Index = 0; Index < 2; ++Index) {
    FStage& Stage = Stages[Index];
    const bool bJump = !bHasSettings || Stage.Target.Type != Targets[Index]->Type || Stage.Target.Q != Targets[Index]->Q;
    Stage.Target = *Targets[Index];
    if (bJump) {
      Stage.Hz = Stage.Target.Hz;
      Stage.GainDb = Stage.Target.GainDb;
      Stage.Coefficients = CyberlaneBiquad(Stage.Target.Type, Stage.Hz, Stage.Target.Q, Stage.GainDb, SampleRate);
    }
  }
  bMono = Settings.bMono;
  bHasSettings = true;
}

void FCyberlaneBusEffect::OnProcessAudio(const FSoundEffectSubmixInputData& InData, FSoundEffectSubmixOutputData& OutData) {
  FCyberlaneBusEffectSettings Changed;
  if (Pending.GetParams(&Changed)) Take(Changed);

  const int32 NumChannels = InData.NumChannels;
  const int32 NumSamples = InData.NumFrames * NumChannels;
  if (OutData.AudioBuffer->Num() < NumSamples || InData.AudioBuffer->Num() < NumSamples) return;
  float* Out = OutData.AudioBuffer->GetData();
  FMemory::Memcpy(Out, InData.AudioBuffer->GetData(), NumSamples * sizeof(float));
  if (NumChannels > MaxChannels) return;   // more channels than the engine mixes: passed through

  for (int32 Frame = 0; Frame < InData.NumFrames; Frame += StepFrames) {
    const int32 Frames = FMath::Min(StepFrames, InData.NumFrames - Frame);
    for (FStage& Stage : Stages) {
      Stage.Step(Frames / SampleRate, SampleRate);
      Stage.Process(Out + Frame * NumChannels, Frames, NumChannels);
    }
  }
  if (bMono && NumChannels >= 2) {
    for (float* Sample = Out; Sample < Out + NumSamples; Sample += NumChannels) {
      Sample[0] = Sample[1] = (Sample[0] + Sample[1]) * 0.5f;
    }
  }
}

void UCyberlaneBusEffectPreset::SetSettings(const FCyberlaneBusEffectSettings& InSettings) {
  UpdateSettings(InSettings);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace BusEffect {
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCyberlaneBusEffectTest, "Cyberlane.Audio.BusEffect", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCyberlaneBusEffectTest::RunTest(const FString&) {
  constexpr double Rate = 48000.0;
  const auto Db = [](ECyberlaneBiquad Type, double Hz, double Q, double Gain, double At) {
    return CyberlaneBiquadResponseDb(CyberlaneBiquad(Type, Hz, Q, Gain, Rate), At, Rate);
  };
  // The crowd's shelf (sheet 2.1): -5.5 dB far above 2200 Hz, half of it at 2200 Hz, nothing far below.
  TestEqual(TEXT("shelf above"), Db(ECyberlaneBiquad::HighShelf, 2200., 1., -5.5, 18000.), -5.5, 0.05);
  TestEqual(TEXT("shelf at its frequency"), Db(ECyberlaneBiquad::HighShelf, 2200., 1., -5.5, 2200.), -2.75, 0.05);
  TestEqual(TEXT("shelf below"), Db(ECyberlaneBiquad::HighShelf, 2200., 1., -5.5, 60.), 0., 0.05);
  // A low-pass and a high-pass with the browser's Q in decibels: the response at the cutoff is Q dB.
  TestEqual(TEXT("low-pass at its cutoff"), Db(ECyberlaneBiquad::Lowpass, 680., 0.707, 0., 680.), 0.707, 0.01);
  TestEqual(TEXT("low-pass passes below"), Db(ECyberlaneBiquad::Lowpass, 680., 0.707, 0., 40.), 0., 0.05);
  TestEqual(TEXT("low-pass two octaves above"), Db(ECyberlaneBiquad::Lowpass, 680., 0.707, 0., 2720.), -24., 0.6);
  TestEqual(TEXT("high-pass at its cutoff"), Db(ECyberlaneBiquad::Highpass, 190., 1., 0., 190.), 1., 0.01);
  TestEqual(TEXT("high-pass passes above"), Db(ECyberlaneBiquad::Highpass, 190., 1., 0., 6000.), 0., 0.05);
  // The bass carve (sheet 5.6): -4.8 dB at 85 Hz, nothing four octaves away.
  TestEqual(TEXT("carve at 85 Hz"), Db(ECyberlaneBiquad::Peaking, 85., 1.1, -4.8, 85.), -4.8, 0.01);
  TestEqual(TEXT("carve far away"), Db(ECyberlaneBiquad::Peaking, 85., 1.1, -4.8, 1400.), 0., 0.05);
  TestEqual(TEXT("no filter"), Db(ECyberlaneBiquad::None, 85., 1.1, -4.8, 85.), 0., 1e-9);
  return true;
}
}  // namespace BusEffect
#endif
