// The pool of one-shots: Audio.md section 3.1 ("One sound of Apply"), audio/sheet.md 2.1 and 3.
// Browser: A/engine.ts:378-444 (play), 433-444 (the 25 ms fade of a voice taken over).
#include "Voices/VoicePool.h"

#include "Components/AudioComponent.h"
#include "CyberlaneAudioLog.h"

namespace VoicePool {
namespace {
/** The engine's priority of a one-shot from the logic's (0 .. about 12): above 1, below the loops' 50. */
float EnginePriority(int Priority) {
  return 1.f + FMath::Clamp(static_cast<float>(Priority), 0.f, 40.f);
}
}  // namespace
}  // namespace VoicePool

void FCyberlaneVoicePool::Build(UWorld& World) {
  if (!Voices.IsEmpty()) return;
  Voices.SetNum(NumVoices + NumSpare);
  for (FVoice& Voice : Voices) Voice.Component = FCyberlaneVoiceGraphs::MakeVoice(World);
}

int32 FCyberlaneVoicePool::PlayingIndex(uint32 Serial) const {
  if (Serial == 0) return INDEX_NONE;
  return Voices.IndexOfByPredicate([Serial](const FVoice& Voice) { return Voice.Serial == Serial && Voice.Component->IsPlaying(); });
}

bool FCyberlaneVoicePool::Start(uint32 Serial, FName Id, const FCyberlaneVoiceStart& Start, const FCyberlaneVoiceGraphs& Graphs) {
  FVoice* Voice = Voices.FindByPredicate([](const FVoice& Candidate) { return !Candidate.Component->IsPlaying(); });
  if (!Voice || !Graphs.Start(*Voice->Component, Start)) {
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("sound %u %s dropped: no voice"), Serial, *Id.ToString());
    return false;
  }
  UE_LOG(LogCyberlaneAudio, Verbose, TEXT("sound %u %s on %s gain %.3f pan %.2f rate %.2f tilt %.1f delay %.3f"), Serial, *Id.ToString(),
         CyberlaneBusName(Start.Bus), Start.Gain, Start.Pan, Start.Rate, Start.TiltDb, Start.Delay);
  Voice->Serial = Serial;
  Voice->Id = Id;
  return true;
}

void FCyberlaneVoicePool::Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, float DeltaSeconds, TArray<uint32>& OutDropped) {
  // A voice that has ended is told to the logic, whose pool counts it as sounding until then: the logic knows no
  // file's length (the browser's pool counted the buffer's), so without this report every voice it ever admitted
  // stayed in its pool, and once 24 were held only a sound of at least their priority was let in: a Node's fall
  // (priority 8) and every routine sound of a match went unheard behind hits and warnings long over.
  for (FVoice& Voice : Voices) {
    if (Voice.Serial == 0 || Voice.Component->IsPlaying()) continue;
    OutDropped.Add(Voice.Serial);
    Voice.Serial = 0;
  }

  // Sounds whose file was on its way when they were asked for: started when it has come within LoadWaitSeconds.
  for (int32 Index = 0; Index < Waiting.Num(); ++Index) {
    FWaiting& Late = Waiting[Index];
    Late.Waited += DeltaSeconds;
    Late.Start.Wave = Sounds.Find(Late.Id);
    // While the match's first tier is still being loaded nothing is given up: the horn of the first frame waits for it.
    if (!Late.Start.Wave && !Sounds.IsSettled(Late.Id) && (Late.Waited <= LoadWaitSeconds || Sounds.Tier() == 1)) continue;
    Late.Start.Delay = FMath::Max(0.f, Late.Start.Delay - Late.Waited);
    if (!Late.Start.Wave) UE_LOG(LogCyberlaneAudio, Verbose, TEXT("sound %u %s dropped: not loaded"), Late.Serial, *Late.Id.ToString());
    if (!Late.Start.Wave || !Start(Late.Serial, Late.Id, Late.Start, Graphs)) OutDropped.Add(Late.Serial);
    Waiting.RemoveAt(Index--, EAllowShrinking::No);
  }

  for (const cl::view::Sound& Sound : Audio.sounds) {
    // 1. The voice this sound takes over fades on its own component and no longer counts.
    if (const int32 Taken = PlayingIndex(Sound.steals); Taken != INDEX_NONE) {
      Voices[Taken].Component->FadeOut(StealFadeSeconds, 0.f);
      Voices[Taken].Serial = 0;
    }
    // 2. Gain and pan are fixed when the sound is asked for: a one-shot does not follow the listener.
    const FName Id = CyberlaneSoundName(Sound.id);
    FCyberlaneSpatial Spatial;
    if (Sound.positional) {
      Spatial = CyberlaneSpatialize(Listener, FVector2D(Sound.pos.x, Sound.pos.y), Audio.mono);
      UE_LOG(LogCyberlaneAudio, Verbose, TEXT("sound %u %s at %.1f/%.1f, listener %.1f/%.1f zoom %.2f width %.2f: spatial gain %.3f pan %.2f"), Sound.serial,
             *Id.ToString(), Sound.pos.x, Sound.pos.y, Listener.Focus.X, Listener.Focus.Y, Listener.Zoom, Listener.Width, Spatial.Gain, Spatial.Pan);
    }
    if (Spatial.Gain <= SilentGain) {
      UE_LOG(LogCyberlaneAudio, Verbose, TEXT("sound %u %s dropped: out of hearing"), Sound.serial, *Id.ToString());
      OutDropped.Add(Sound.serial);
      continue;
    }
    FCyberlaneVoiceStart Asked;
    Asked.Bus = CyberlaneBusOf(Sound.bus, Sound.subBus);
    Asked.Gain = Sound.gain * Spatial.Gain;
    Asked.Pan = Spatial.Pan * Sound.panScale;
    Asked.TiltDb = Sound.tiltDb;
    Asked.Rate = Sound.rate;
    Asked.Delay = static_cast<float>(Sound.delay);
    Asked.Priority = VoicePool::EnginePriority(Sound.priority);
    // 3. The file; asking starts its loading when it is not there yet.
    Asked.Wave = Sounds.Find(Id);
    if (!Asked.Wave && !Sounds.IsSettled(Id)) {
      Waiting.Add(FWaiting{Sound.serial, Id, Asked, 0.f});
      continue;
    }
    if (!Asked.Wave) UE_LOG(LogCyberlaneAudio, Verbose, TEXT("sound %u %s dropped: no such file"), Sound.serial, *Id.ToString());
    // 4. A silent component.
    if (!Asked.Wave || !Start(Sound.serial, Id, Asked, Graphs)) OutDropped.Add(Sound.serial);
  }
}

void FCyberlaneVoicePool::FadeAllExcept(FName KeepId, float Seconds) {
  for (FVoice& Voice : Voices) {
    if (Voice.Serial == 0 || Voice.Id == KeepId || !Voice.Component->IsPlaying()) continue;
    Voice.Component->FadeOut(Seconds, 0.f);
    Voice.Serial = 0;
  }
  Waiting.RemoveAll([KeepId](const FWaiting& Late) { return Late.Id != KeepId; });
}

void FCyberlaneVoicePool::StopAll() {
  for (FVoice& Voice : Voices) {
    Voice.Component->Stop();
    Voice.Serial = 0;
  }
  Waiting.Reset();
}

int32 FCyberlaneVoicePool::NumPlaying() const {
  int32 Num = 0;
  for (const FVoice& Voice : Voices) Num += Voice.Serial != 0 && Voice.Component->IsPlaying();
  return Num;
}

bool FCyberlaneVoicePool::IsPlaying(uint32 Serial) const {
  return PlayingIndex(Serial) != INDEX_NONE;
}

void FCyberlaneVoicePool::AddReferencedObjects(FReferenceCollector& Collector) {
  for (FVoice& Voice : Voices) Collector.AddReferencedObject(Voice.Component);
}

FString FCyberlaneVoicePool::GetReferencerName() const {
  return TEXT("FCyberlaneVoicePool");
}
