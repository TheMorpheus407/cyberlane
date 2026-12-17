// Announcer and figure lines: Audio.md section 3.1 ("A line of Apply"), audio/sheet.md 6.1 to 6.3.
// Browser: A/engine.ts:553-701 (announcer playback), 717-741 (previews), 782-840 (figure lines).
#include "Speech/SpeechPlayer.h"

#include "Components/AudioComponent.h"
#include "CyberlaneAudioLog.h"
#include "Sound/SoundWave.h"

namespace SpeechPlayer {
namespace {
/** Lines are never the ones the engine drops when too many sources ask: below the music, above loops and one-shots. */
constexpr float EnginePriority = 90.f;
}  // namespace
}  // namespace SpeechPlayer

void FCyberlaneSpeechPlayer::Build(UWorld& World) {
  if (Current) return;
  Current = FCyberlaneVoiceGraphs::MakeVoice(World);
  Fading = FCyberlaneVoiceGraphs::MakeVoice(World);
}

void FCyberlaneSpeechPlayer::Release(float Seconds, TFunctionRef<void(const cl::view::Intent&)> Send) {
  // The component that faded before is long silent (a fade lasts 80 ms at most); a rest of it stops here.
  Fading->Stop();
  Swap(Current, Fading);
  Fading->FadeOut(Seconds, 0.f);
  Send(cl::view::SpeechEnded{Sounding.Serial});
  Sounding.Serial = 0;
}

bool FCyberlaneSpeechPlayer::Start(const FLine& Line, USoundWave& Wave, const FCyberlaneSoundInfo& Info, const cl::view::Audio& Audio, const FCyberlaneListener& Listener, const FCyberlaneVoiceGraphs& Graphs) {
  FCyberlaneVoiceStart Start;
  Start.Wave = &Wave;
  Start.Bus = Info.DefaultBus;
  Start.Gain = Line.Gain;
  Start.Priority = SpeechPlayer::EnginePriority;
  if (Line.bPositional) {
    // Another figure's line: placed where it was asked for, softly (sheet 6.3 "Playback").
    const FCyberlaneSpatial Spatial = CyberlaneSpatialize(Listener, Line.Position, Audio.mono);
    Start.Gain *= PositionalBase + PositionalShare * Spatial.Gain;
    Start.Pan = Spatial.Pan * PositionalPan;
  } else if (Line.Kind != cl::view::LineKind::Figure && Wave.NumChannels == 1) {
    // The browser connected the announcer's lines and the previews to their bus without a panner (A/engine.ts:636,
    // 728), so a mono file sounded whole on both sides; a figure's line in a match went through one (812), as here.
    // The voice graph's equal-power panner gives each side 0.707 at its middle: this gives the browser's level back.
    Start.Gain *= UE_SQRT_2;
  }
  if (!Graphs.Start(*Current, Start)) return false;
  Sounding = Line;
  SoundingBus = Info.DefaultBus;
  return true;
}

void FCyberlaneSpeechPlayer::Apply(const cl::view::Audio& Audio, const FCyberlaneListener& Listener, FCyberlanePreload& Sounds, const FCyberlaneVoiceGraphs& Graphs, TFunctionRef<void(const cl::view::Intent&)> Send) {
  if (!Current) return;
  if (Sounding.Serial != 0 && !Current->IsPlaying()) {
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("line %u ended"), Sounding.Serial);
    Send(cl::view::SpeechEnded{Sounding.Serial});
    Sounding.Serial = 0;
  }

  if (!Audio.lines.empty()) {
    const cl::view::Line& Asked = Audio.lines.front();
    const bool bPreview = Asked.kind == cl::view::LineKind::Preview;
    if ((Sounding.Serial != 0 || Waiting.Serial != 0) && !bPreview) {
      // The logic sends a line only after the one before ended; one that comes anyway is not spoken over it.
      UE_LOG(LogCyberlaneAudio, Verbose, TEXT("line %u refused: line %u is not over"), Asked.serial, Sounding.Serial != 0 ? Sounding.Serial : Waiting.Serial);
      Send(cl::view::SpeechEnded{Asked.serial});
    } else {
      if (Sounding.Serial != 0) Release(PreviewFadeSeconds, Send);
      if (Waiting.Serial != 0) Send(cl::view::SpeechEnded{Waiting.Serial});
      Waiting = FLine{Asked.serial, CyberlaneSoundName(Asked.id), Asked.kind, Asked.positional, FVector2D(Asked.pos.x, Asked.pos.y), Asked.gain};
    }
  }

  if (Waiting.Serial == 0) return;
  USoundWave* Wave = Sounds.Find(Waiting.Id);
  const FCyberlaneSoundInfo* Info = Sounds.Info(Waiting.Id);
  if (!Wave && Info && !Sounds.IsSettled(Waiting.Id)) return;   // its file is on the way
  const FLine Line = Waiting;
  Waiting.Serial = 0;
  if (Wave && Info && Start(Line, *Wave, *Info, Audio, Listener, Graphs)) {
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("line %u %s starts (%.2f s) gain %.2f"), Line.Serial, *Line.Id.ToString(), Info->Seconds, Line.Gain);
    Send(cl::view::SpeechStarted{Line.Serial, Info->Seconds, Info->LeadSilence});
  } else {
    UE_LOG(LogCyberlaneAudio, Verbose, TEXT("line %u %s cannot be played"), Line.Serial, *Line.Id.ToString());
    Send(cl::view::SpeechEnded{Line.Serial});
  }
}

void FCyberlaneSpeechPlayer::Cut(TFunctionRef<void(const cl::view::Intent&)> Send) {
  if (Waiting.Serial != 0) {
    Send(cl::view::SpeechEnded{Waiting.Serial});
    Waiting.Serial = 0;
  }
  if (Sounding.Serial != 0) Release(SoundingBus == ECyberlaneBus::Voice ? FigureCutSeconds : AnnouncerCutSeconds, Send);
}

bool FCyberlaneSpeechPlayer::IsSpeaking() const {
  return Sounding.Serial != 0 && Current->IsPlaying();
}

uint32 FCyberlaneSpeechPlayer::Speaking() const {
  return IsSpeaking() ? Sounding.Serial : 0;
}

void FCyberlaneSpeechPlayer::AddReferencedObjects(FReferenceCollector& Collector) {
  Collector.AddReferencedObject(Current);
  Collector.AddReferencedObject(Fading);
}

FString FCyberlaneSpeechPlayer::GetReferencerName() const {
  return TEXT("FCyberlaneSpeechPlayer");
}
