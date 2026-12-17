// The module's parts and the order of a frame: docs/unreal/modules/Audio.md section 3.2.
#include "CyberlaneAudioSubsystem.h"

#include "Engine/World.h"
#include "Loading/Preload.h"
#include "Mixer/BusGains.h"
#include "Mixer/Buses.h"
#include "Mixer/Filters.h"
#include "Mixer/Limiter.h"
#include "Mixer/OutputRecording.h"
#include "Music/MusicPlayer.h"
#include "Proof/Audition.h"
#include "Speech/SpeechPlayer.h"
#include "Voices/Loops.h"
#include "Voices/Spatial.h"
#include "Voices/VoiceGraphs.h"
#include "Voices/VoicePool.h"

struct FCyberlaneAudioParts {
  FCyberlaneBuses Buses;
  FCyberlaneBusGains Gains;
  FCyberlaneLimiter Limiter;
  FCyberlaneFilters Filters;
  FCyberlaneVoiceGraphs Graphs;
  FCyberlanePreload Preload;
  FCyberlaneVoicePool Pool;
  FCyberlaneLoops Loops;
  FCyberlaneSpeechPlayer Speech;
  FCyberlaneMusicPlayer Music;
  FCyberlaneOutputRecording Recording;
  FCyberlaneAudition Audition;
  FCyberlaneListener Listener;
  /** SetListener was called: until then the own Operative is where the viewer listens. */
  bool bHasListener = false;
  TFunction<void(const cl::view::Intent&)> Send;
  double Now = 0.0;
  cl::view::MusicMode LastMode = cl::view::MusicMode::Silent;
  TArray<uint32> Dropped;
};

namespace CyberlaneAudioSubsystem {
namespace {
/** The parts of a world that lives; none are made for a world that is being torn down. */
FCyberlaneAudioParts* PartsOf(FCyberlaneAudioParts*& Parts, const UWorld* World) {
  if (!Parts && World && !World->bIsTearingDown) Parts = new FCyberlaneAudioParts;
  return Parts;
}
}  // namespace
}  // namespace CyberlaneAudioSubsystem

void UCyberlaneAudioSubsystem::ApplyFrame(const cl::view::Frame& Frame) {
  FCyberlaneAudioParts* Made = CyberlaneAudioSubsystem::PartsOf(Parts, GetWorld());
  if (!Made) return;
  FCyberlaneAudioParts& P = *Made;
  if (!P.Buses.IsBuilt()) {
    UWorld& World = *GetWorld();
    P.Buses.Build(World);
    P.Limiter.Build(P.Buses);
    P.Filters.Build(P.Buses);
    P.Recording.Prepare(P.Buses);
    P.Buses.Register();
    P.Graphs.Build(P.Buses, P.Filters.StemSubmix());
    P.Preload.Build();
    P.Pool.Build(World);
    P.Loops.Build(World);
    P.Speech.Build(World);
    P.Music.Build(World);
    P.Recording.Begin();
    P.Audition.Begin();
  }

  P.Now += Frame.delta;
  const float DeltaSeconds = static_cast<float>(Frame.delta);
  const cl::view::Audio& Audio = P.Audition.IsOn() ? P.Audition.Step(P.Now - Frame.delta, P.Now) : Frame.audio;
  if (!P.bHasListener) {
    // CyberlaneGame has not handed its camera over (Audio.md section 6): the match camera rests on the own Operative
    // at its default distance, so that is where the viewer listens until it does.
    if (const cl::view::Entity* Own = Frame.find(Frame.self.entity)) P.Listener = {FVector2D(Own->pos.x, Own->pos.y), 1.f};
  }
  P.Gains.Apply(Audio, DeltaSeconds, P.Buses);
  P.Limiter.Apply(Audio, DeltaSeconds);
  P.Filters.Apply(Audio.music, DeltaSeconds);
  P.Preload.Apply(Frame);

  const auto Report = [&P](const cl::view::Intent& Intent) {
    if (P.Send) P.Send(Intent);
  };
  using cl::view::MusicMode;
  const MusicMode Mode = Audio.music.mode;
  if (Mode != P.LastMode) {
    const bool bWasMatch = P.LastMode == MusicMode::Match || P.LastMode == MusicMode::MatchEnd;
    if (Mode == MusicMode::MatchEnd) {
      // Sheet 5.8, step 2: the world's effects fade, the Core's fall sounds on.
      static const FName CoreDestroyed(TEXT("core_destroyed"));
      P.Pool.FadeAllExcept(CoreDestroyed, FCyberlaneVoicePool::EndFadeSeconds);
      P.Loops.StopAll();
    } else if (bWasMatch && (Mode == MusicMode::Menu || Mode == MusicMode::Silent)) {
      // Sheet 5.8, "Leaving the match".
      P.Pool.StopAll();
      P.Loops.StopAll();
      P.Speech.Cut(Report);
    }
    P.LastMode = Mode;
  }

  P.Pool.Apply(Audio, P.Listener, P.Preload, P.Graphs, DeltaSeconds, P.Dropped);
  for (uint32 Serial : P.Dropped) Report(cl::view::VoiceDropped{Serial});
  P.Dropped.Reset();
  P.Loops.Apply(Audio, P.Listener, P.Preload, P.Graphs, DeltaSeconds);
  P.Speech.Apply(Audio, P.Listener, P.Preload, P.Graphs, Report);
  P.Music.Apply(Audio.music, P.Preload, P.Graphs, P.Now, DeltaSeconds);
  P.Recording.Step(P.Now);
}

void UCyberlaneAudioSubsystem::SetListener(const FVector2D& FocusMetres, float Zoom, float Width) {
  if (FCyberlaneAudioParts* Made = CyberlaneAudioSubsystem::PartsOf(Parts, GetWorld())) {
    Made->Listener = {FocusMetres, Zoom, Width};
    Made->bHasListener = true;
  }
}

void UCyberlaneAudioSubsystem::SetSend(TFunction<void(const cl::view::Intent&)> Send) {
  if (FCyberlaneAudioParts* Made = CyberlaneAudioSubsystem::PartsOf(Parts, GetWorld())) Made->Send = MoveTemp(Send);
}

void UCyberlaneAudioSubsystem::PreloadProgress(int32& OutDone, int32& OutTotal) const {
  OutDone = Parts ? Parts->Preload.NumDone() : 0;
  OutTotal = Parts ? Parts->Preload.NumTotal() : 0;
}

void UCyberlaneAudioSubsystem::Deinitialize() {
  if (Parts) {
    // Nothing sounds into a bus that is about to go.
    Parts->Pool.StopAll();
    Parts->Loops.StopAll();
    Parts->Recording.End();
  }
  delete Parts;
  Parts = nullptr;
  Super::Deinitialize();
}

bool UCyberlaneAudioSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const {
  return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}
