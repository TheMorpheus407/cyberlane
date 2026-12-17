/** The audition: the module's contact sheet. Started with -CyberlaneAudioAudition, the subsystem plays this fixed
 *  sequence of requests in place of the frame's sound, with every gain at 1, so that a recording
 *  (-CyberlaneAudioRecord) can be held against the numbers: level and pan law, the placed pan to both sides, a delay on
 *  the audio clock, the tilt shelf, a rate, a voice taken over, a second line refused while one speaks, the stems and
 *  a change of intensity, the music's low-pass and bass carve, the end's stinger with the beds lifted, mono, the
 *  limiter. A script that reads the recording can say what holds.
 *  The times below are the module's clock. */
#pragma once

#include <string_view>
#include <vector>

#include "CoreMinimal.h"
#include "client/view/audio.h"

class FCyberlaneAudition {
public:
  /** Seconds of the sequence; after them it asks for nothing. */
  static constexpr double Seconds = 54.0;

  /** Reads the command line. Called once. */
  void Begin();
  bool IsOn() const;
  /** What the sequence asks for in the frame that ends at NowSeconds and began at PrevSeconds. The result lives until the next call. */
  const cl::view::Audio& Step(double PrevSeconds, double NowSeconds);

private:
  cl::view::Sound& Play(std::string_view Id);
  void Say(std::string_view Id);

  bool bOn = false;
  uint32 SoundSerial = 0;
  uint32 LineSerial = 0;
  uint32 HornSerial = 0;
  cl::view::Audio Audio;
  std::vector<cl::view::Sound> Sounds;
  std::vector<cl::view::Line> Lines;
};
