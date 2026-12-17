// The world's loops by key: Audio.md section 3.1 ("A loop of the list"), audio/sheet.md section 8.
// Browser: A/engine.ts:446-489.
#include "Voices/Loops.h"

#include "Components/AudioComponent.h"
#include "CyberlaneAudioLog.h"
#include "Engine/World.h"
#include "Sound/SoundWave.h"
#include "Mixer/BusGains.h"

namespace Loops {
namespace {
/** Loops outlast one-shots when the device has more to play than it can: above them, below lines and music. */
constexpr float EnginePriority = 50.f;
/** A gain, pan or rate that moved less than this since it was last sent is not sent again. */
constexpr float SendStep = 5e-4f;

bool Moved(float Sent, float InForce) {
  return FMath::Abs(InForce - Sent) >= SendStep;
}
}  // namespace
}  // namespace Loops

void FCyberlaneLoops::FLoop::Send() {
  if (Loops::Moved(SentGain, Gain)) FCyberlaneVoiceGraphs::SetGain(*Component, SentGain = Gain);
  if (Loops::Moved(SentPan, Pan)) FCyberlaneVoiceGraphs::SetPan(*Component, SentPan = Pan);
  if (Loops::Moved(SentRate, Rate)) FCyberlaneVoiceGraphs::SetRate(*Component, SentRate = Rate);
}

void FCyberlaneLoops::Build(UWorld& InWorld) {
  World = &InWorld;
}

UAudioComponent* FCyberlaneLoops::TakeComponent() {
  if (!Spare.IsEmpty()) return Spare.Pop(EAllowShrinking::No);
  return World.IsValid() ? FCyberlaneVoiceGraphs::MakeVoice(*World) : nullptr;
}

void FCyberlaneLoops::Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds) {
  for (FLoop& Loop : Alive) Loop.bListed = false;

  for (const cl::view::Loop& Asked : Audio.loops) {
    FLoop* Loop = Alive.FindByPredicate([&Asked](const FLoop& Known) { return Known.Key == Asked.key; });
    if (!Loop) {
      Loop = &Alive.AddDefaulted_GetRef();
      Loop->Key = Asked.key;
    }
    Loop->bListed = true;
    Loop->Smoothing = Asked.smoothing;

    FCyberlaneSpatial Spatial;
    if (Asked.positional) Spatial = CyberlaneSpatialize(Listener, FVector2D(Asked.pos.x, Asked.pos.y), Audio.mono);
    const float TargetGain = Asked.gain * Spatial.Gain;

    if (!Loop->bSounding) {
      // It starts silent as soon as its file is there, and rises from the next frame on.
      USoundWave* Wave = Sounds.Find(CyberlaneSoundName(Asked.id));
      if (!Wave) continue;
      if (!Loop->Component) Loop->Component = TakeComponent();
      FCyberlaneVoiceStart Start;
      Start.Wave = Wave;
      Start.Bus = CyberlaneBusOf(Asked.bus, cl::view::SubBus::None);
      Start.Gain = 0.f;
      Start.Pan = Spatial.Pan;
      Start.Rate = Asked.rate;
      Start.bLoop = true;
      Start.Priority = Loops::EnginePriority;
      if (!Loop->Component || !Graphs.Start(*Loop->Component, Start)) continue;
      UE_LOG(LogCyberlaneAudio, Verbose, TEXT("loop %u %s starts on %s"), Asked.key, *Wave->GetName(), CyberlaneBusName(Start.Bus));
      Loop->bSounding = true;
      Loop->Gain = Loop->SentGain = 0.f;
      Loop->Pan = Loop->SentPan = Spatial.Pan;
      Loop->Rate = Loop->SentRate = FCyberlaneVoiceGraphs::PlayableRate(Asked.rate);
      continue;
    }

    const float Rate = FCyberlaneVoiceGraphs::PlayableRate(Asked.rate);
    Loop->Rate = Loop->Gain <= SilentGain ? Rate : CyberlaneApproach(Loop->Rate, Rate, DeltaSeconds, RateSeconds);
    Loop->Gain = CyberlaneApproach(Loop->Gain, TargetGain, DeltaSeconds, Loop->Smoothing);
    Loop->Pan = CyberlaneApproach(Loop->Pan, Spatial.Pan, DeltaSeconds, Loop->Smoothing);
    Loop->Send();
  }

  // A loop that left the list fades with its last time constant and ends in silence.
  for (int32 Index = Alive.Num() - 1; Index >= 0; --Index) {
    FLoop& Loop = Alive[Index];
    if (Loop.bListed) continue;
    if (Loop.bSounding) {
      Loop.Gain = CyberlaneApproach(Loop.Gain, 0.f, DeltaSeconds, Loop.Smoothing);
      if (Loop.Gain > SilentGain) {
        Loop.Send();
        continue;
      }
      Loop.Component->Stop();
    }
    if (Loop.Component) Spare.Add(Loop.Component);
    Alive.RemoveAtSwap(Index, EAllowShrinking::No);
  }
}

void FCyberlaneLoops::StopAll() {
  for (FLoop& Loop : Alive) {
    if (!Loop.Component) continue;
    Loop.Component->Stop();
    Spare.Add(Loop.Component);
  }
  Alive.Reset();
}

int32 FCyberlaneLoops::Num() const {
  return Alive.Num();
}

float FCyberlaneLoops::Gain(uint32 Key) const {
  const FLoop* Loop = Alive.FindByPredicate([Key](const FLoop& Known) { return Known.Key == Key; });
  return Loop ? Loop->Gain : 0.f;
}

void FCyberlaneLoops::AddReferencedObjects(FReferenceCollector& Collector) {
  for (FLoop& Loop : Alive) Collector.AddReferencedObject(Loop.Component);
  Collector.AddReferencedObjects(Spare);
}

FString FCyberlaneLoops::GetReferencerName() const {
  return TEXT("FCyberlaneLoops");
}
