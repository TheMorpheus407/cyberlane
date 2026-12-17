// Mixer gain smoothing from Audio.md §3.1 and audio/sheet.md §§2.1, 2.3 and 2.4.
// Browser references: audio/engine.ts:255-271 and audio/mixModel.ts:167-202.
// The view supplies targets after preset scaling, player volumes and timed ducking.
#include "Mixer/BusGains.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

float CyberlaneApproach(float Current, float Target, float DeltaSeconds, float TimeConstant) {
  if (TimeConstant <= 0.f) {
    return Target;
  }
  const float Fraction = 1.f - FMath::Exp(-DeltaSeconds / TimeConstant);
  return FMath::Lerp(Current, Target, Fraction);
}

float CyberlaneDbToGain(float Db) {
  return FMath::Pow(10.f, Db / 20.f);
}

float CyberlaneBusTimeConstant(bool bFast) {
  return bFast ? 0.018f : 0.11f;
}

float CyberlaneSubBusGain(float SubBusDb) {
  return CyberlaneDbToGain(-FMath::Abs(SubBusDb));
}

float CyberlaneSubBusTimeConstant(cl::view::SubBus SubBus, float CurrentGain, float TargetGain) {
  using ESubBus = cl::view::SubBus;
  switch (SubBus) {
    case ESubBus::OwnCast:
      return TargetGain < CurrentGain ? 0.012f : 0.065f;
    case ESubBus::Incoming:
      return TargetGain < 0.99f ? 0.012f : 0.09f;
    case ESubBus::Crowd:
    case ESubBus::Ambient:
      return 0.14f;
    case ESubBus::None:
      return 0.f;
  }
  return 0.f;
}

void FCyberlaneBusGains::Apply(const cl::view::Audio& Audio, float DeltaSeconds, FCyberlaneBuses& Buses) {
  const auto Approach = [this, DeltaSeconds](float Current, float Target, float Seconds) {
    return bHasApplied ? CyberlaneApproach(Current, Target, DeltaSeconds, Seconds) : Target;
  };

  MasterGain = Approach(MasterGain, Audio.master, MasterSeconds);
  Buses.SetMasterGain(MasterGain);

  // A proof that measures the effects on a recording silences the bed (rain, city, the
  // walking loops) with -CyberlaneProofMuteBed; a game started without the switch never reads it again.
  static const bool bMuteBed = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneProofMuteBed"));
  for (int32 Index = 0; Index < cl::view::kBusCount; ++Index) {
    float& Current = BusGains[Index];
    Current = Approach(Current, Audio.busGain[Index], CyberlaneBusTimeConstant(Audio.busFast[Index]));
    Buses.SetGain(static_cast<ECyberlaneBus>(Index), bMuteBed && static_cast<ECyberlaneBus>(Index) == ECyberlaneBus::Bed ? 0.f : Current);
  }

  for (int32 Index = 0; Index < UE_ARRAY_COUNT(SubBusGains); ++Index) {
    const auto SubBus = static_cast<cl::view::SubBus>(Index + 1);
    float& Current = SubBusGains[Index];
    const float Target = CyberlaneSubBusGain(Audio.subBusDb[Index]);
    Current = Approach(Current, Target, CyberlaneSubBusTimeConstant(SubBus, Current, Target));
    Buses.SetGain(static_cast<ECyberlaneBus>(cl::view::kBusCount + Index), Current);
  }

  Buses.SetMono(Audio.mono);
  bHasApplied = true;
}

float FCyberlaneBusGains::Gain(ECyberlaneBus Bus) const {
  const int32 Index = static_cast<int32>(Bus);
  if (Index < cl::view::kBusCount) {
    return BusGains[Index];
  }
  return Index < CyberlaneBusNum ? SubBusGains[Index - cl::view::kBusCount] : 0.f;
}

float FCyberlaneBusGains::Master() const {
  return MasterGain;
}
