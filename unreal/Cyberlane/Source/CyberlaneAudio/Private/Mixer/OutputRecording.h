/** The proof's ear: writes the finished mix (behind the output's limiter and ceiling) to a WAV file.
 *  Audio.md section 5 checks the mix on rendered audio; the game is started with
 *    -CyberlaneAudioRecord=<file.wav> [-CyberlaneAudioRecordSeconds=<n>]
 *  and the file is written when the seconds have passed, or else when the world ends. Without the switch this does
 *  nothing and the buses have no tap. The file has the device's channels; an unplaced mix is in its front pair. */
#pragma once

#include "CoreMinimal.h"

class FCyberlaneBuses;
class USoundSubmix;

class FCyberlaneOutputRecording {
public:
  /** Reads the command line; when a recording is asked for, makes the tap behind the output and keeps it rendering through silence. Called once, between Buses.Build and Buses.Register. */
  void Prepare(FCyberlaneBuses& Buses);
  /** Starts the recording that Prepare found asked for. Called once, after Buses.Register. */
  void Begin();
  /** Ends the recording once its seconds have passed. NowSeconds is the module's clock. */
  void Step(double NowSeconds);
  /** Writes the file if a recording still runs. */
  void End();

private:
  TWeakObjectPtr<USoundSubmix> Recorded;
  FString File;
  double EndSeconds = 0.0;
};
