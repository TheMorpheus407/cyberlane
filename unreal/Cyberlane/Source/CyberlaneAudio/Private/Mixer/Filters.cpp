// The filters of the crowd, the ambience and the stems: Audio.md section 3.1, audio/sheet.md 2.1, 5.6.
// Browser: A/engine.ts:189-225 (crowd and ambience), A/musicPlayer.ts:90-102, 160-172 (low-pass and bass carve).
#include "Mixer/Filters.h"

#include "Mixer/BusEffect.h"
#include "Mixer/BusGains.h"
#include "Sound/SoundSubmix.h"

namespace Filters {
namespace {
/** The Q the browser gives a filter whose Q is never set (crowd and ambience). */
constexpr float BrowserDefaultQ = 1.f;

UCyberlaneBusEffectPreset* AddEffect(USoundSubmix& Submix, const FCyberlaneBiquadStage& First, const FCyberlaneBiquadStage& Second) {
  auto* Preset = NewObject<UCyberlaneBusEffectPreset>(&Submix, NAME_None, RF_Transient);
  Preset->Settings.First = First;
  Preset->Settings.Second = Second;
  Preset->Init();
  // Buses.Register hands the submix to the engine, which makes the effect from the preset in its chain.
  Submix.SubmixEffectChain.Add(Preset);
  return Preset;
}

FCyberlaneBiquadStage Stage(ECyberlaneBiquad Type, float Hz, float Q, float GainDb = 0.f, float Seconds = 0.f) {
  FCyberlaneBiquadStage Result;
  Result.Type = Type;
  Result.Hz = Hz;
  Result.Q = Q;
  Result.GainDb = GainDb;
  Result.Seconds = Seconds;
  return Result;
}
}  // namespace
}  // namespace Filters

float CyberlaneMusicLowpassTimeConstant(float TargetHz) {
  if (TargetHz <= 680.f) {
    return 0.16f;
  }
  if (TargetHz <= 2400.f) {
    return 0.20f;
  }
  if (TargetHz <= 3600.f) {
    return 0.022f;
  }
  return 0.28f;
}

float CyberlaneBassCarveTimeConstant(float TargetDb) {
  return TargetDb < -0.05f ? 0.022f : 0.14f;
}

void FCyberlaneFilters::Build(FCyberlaneBuses& Buses) {
  using namespace Filters;
  USoundSubmix* Music = Buses.Submix(ECyberlaneBus::Music);
  USoundSubmix* Crowd = Buses.Submix(ECyberlaneBus::Crowd);
  USoundSubmix* Ambient = Buses.Submix(ECyberlaneBus::Ambient);
  if (Stems || !Music || !Crowd || !Ambient) {
    return;
  }
  CrowdPreset = AddEffect(*Crowd, Stage(ECyberlaneBiquad::Highpass, 190.f, BrowserDefaultQ), Stage(ECyberlaneBiquad::HighShelf, 2200.f, BrowserDefaultQ, -5.5f));
  AmbientPreset = AddEffect(*Ambient, Stage(ECyberlaneBiquad::Highpass, 260.f, BrowserDefaultQ), Stage(ECyberlaneBiquad::Lowpass, 3400.f, BrowserDefaultQ));

  Stems = Buses.AddBelow(ECyberlaneBus::Music, TEXT("Stems"));
  if (!Stems) {
    return;
  }
  StemPreset = AddEffect(*Stems, Stage(ECyberlaneBiquad::Lowpass, CurrentLowpassHz, LowpassQ), Stage(ECyberlaneBiquad::Peaking, CarveHz, CarveQ, CurrentBassCarveDb));
}

void FCyberlaneFilters::Apply(const cl::view::Music& Music, float DeltaSeconds) {
  using namespace Filters;
  // The view has resolved death, base, Uplink, impact and crowd density into these two targets.
  const float LowpassSeconds = bHasApplied ? CyberlaneMusicLowpassTimeConstant(Music.lowpassHz) : 0.f;
  const float CarveSeconds = bHasApplied ? CyberlaneBassCarveTimeConstant(Music.bassCarveDb) : 0.f;
  CurrentLowpassHz = CyberlaneApproach(CurrentLowpassHz, Music.lowpassHz, DeltaSeconds, LowpassSeconds);
  CurrentBassCarveDb = CyberlaneApproach(CurrentBassCarveDb, Music.bassCarveDb, DeltaSeconds, CarveSeconds);
  if (bHasApplied && TargetLowpassHz == Music.lowpassHz && TargetBassCarveDb == Music.bassCarveDb) {
    return;
  }
  TargetLowpassHz = Music.lowpassHz;
  TargetBassCarveDb = Music.bassCarveDb;
  bHasApplied = true;
  if (StemPreset) {
    FCyberlaneBusEffectSettings Settings;
    Settings.First = Stage(ECyberlaneBiquad::Lowpass, TargetLowpassHz, LowpassQ, 0.f, LowpassSeconds);
    Settings.Second = Stage(ECyberlaneBiquad::Peaking, CarveHz, CarveQ, TargetBassCarveDb, CarveSeconds);
    StemPreset->SetSettings(Settings);
  }
}

USoundSubmix* FCyberlaneFilters::StemSubmix() const {
  return Stems.Get();
}

float FCyberlaneFilters::LowpassHz() const {
  return CurrentLowpassHz;
}

float FCyberlaneFilters::BassCarveDb() const {
  return CurrentBassCarveDb;
}

void FCyberlaneFilters::AddReferencedObjects(FReferenceCollector& Collector) {
  Collector.AddReferencedObject(Stems);
  Collector.AddReferencedObject(CrowdPreset);
  Collector.AddReferencedObject(AmbientPreset);
  Collector.AddReferencedObject(StemPreset);
}

FString FCyberlaneFilters::GetReferencerName() const {
  return TEXT("FCyberlaneFilters");
}
