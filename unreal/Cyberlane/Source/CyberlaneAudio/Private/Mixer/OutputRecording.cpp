// The recording of the finished mix for the checks of Audio.md section 5 (the engine's own submix recording).
#include "Mixer/OutputRecording.h"

#include "CyberlaneAudioLog.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Mixer/Buses.h"
#include "Sound/SoundSubmix.h"

void FCyberlaneOutputRecording::Prepare(FCyberlaneBuses& Buses) {
  if (!FParse::Value(FCommandLine::Get(), TEXT("CyberlaneAudioRecord="), File)) return;
  USoundSubmix* Tap = Buses.AddOutputTap();
  if (!Tap) return;
  // The engine stops rendering a submix that is silent, and a recording would lose the silences: not the tap.
  Tap->bAutoDisable = false;
  Recorded = Tap;
}

void FCyberlaneOutputRecording::Begin() {
  USoundSubmix* Tap = Recorded.Get();
  if (!Tap) return;
  float Seconds = 0.f;
  FParse::Value(FCommandLine::Get(), TEXT("CyberlaneAudioRecordSeconds="), Seconds);
  EndSeconds = Seconds;
  Tap->StartRecordingOutput(Tap->GetOuter(), Seconds);
  UE_LOG(LogCyberlaneAudio, Display, TEXT("Recording the output to %s"), *File);
}

void FCyberlaneOutputRecording::Step(double NowSeconds) {
  if (EndSeconds > 0.0 && NowSeconds >= EndSeconds) End();
}

void FCyberlaneOutputRecording::End() {
  if (USoundSubmix* Tap = Recorded.Get()) {
    Tap->StopRecordingOutput(Tap->GetOuter(), EAudioRecordingExportType::WavFile, FPaths::GetBaseFilename(File), FPaths::GetPath(File));
    UE_LOG(LogCyberlaneAudio, Display, TEXT("Recording ended: %s"), *File);
  }
  Recorded.Reset();
}
