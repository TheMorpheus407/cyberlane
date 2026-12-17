// The audition's sequence (Audition.h).
#include "Proof/Audition.h"

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace Audition {
namespace {
using namespace std::string_view_literals;
/** A short, bright mono effect for levels, pan, delay, tilt and rate; a long one for the take-over and the limiter. */
constexpr std::string_view Tick = "confirm_lasthit"sv;
constexpr std::string_view Horn = "match_start_horn"sv;
/** The screen's edge at the default zoom: the placed pan's limit of 0.85 (sheet, section 4). */
constexpr float EdgeMetres = 13.5f;
/** Seconds at which the short effect sounds for nothing but to mark the time (beside its uses at 2, 5 and 9.5 s). */
constexpr double ClockAnchors[] = {13.5, 20.5, 30.3, 49.7, 53.0};
}  // namespace
}  // namespace Audition

void FCyberlaneAudition::Begin() {
  bOn = FParse::Param(FCommandLine::Get(), TEXT("CyberlaneAudioAudition"));
}

bool FCyberlaneAudition::IsOn() const {
  return bOn;
}

cl::view::Sound& FCyberlaneAudition::Play(std::string_view Id) {
  cl::view::Sound Sound;
  Sound.serial = ++SoundSerial;
  Sound.id = Id;
  Sound.bus = cl::view::Bus::Protected;
  return Sounds.emplace_back(Sound);
}

void FCyberlaneAudition::Say(std::string_view Id) {
  cl::view::Line Line;
  Line.serial = ++LineSerial;
  Line.id = Id;
  Lines.push_back(Line);
}

const cl::view::Audio& FCyberlaneAudition::Step(double Prev, double Now) {
  using namespace Audition;
  using cl::view::MusicIntensity;
  using cl::view::MusicMode;
  Sounds.clear();
  Lines.clear();
  const auto Due = [Prev, Now](double At) { return Prev < At && At <= Now; };
  const auto Within = [Now](double From, double To) { return Now >= From && Now < To; };

  // 0.2  Both effects once, silent: their files are loaded by the asking.
  if (Due(0.2)) {
    Play(Tick).gain = 0.f;
    Play(Horn).gain = 0.f;
  }
  // 2    Level and pan law: unplaced, gain 1.
  if (Due(2.0)) Play(Tick);
  // 3, 4 The placed pan: at the screen's left and right edge.
  for (const float Side : {-1.f, 1.f}) {
    if (!Due(Side < 0.f ? 3.0 : 4.0)) continue;
    cl::view::Sound& Placed = Play(Tick);
    Placed.positional = true;
    Placed.pos = {Side * EdgeMetres, 0.f};
  }
  // 5    A delay on the audio clock: the same effect now and 0.25 s later, asked in one frame.
  if (Due(5.0)) {
    Play(Tick);
    Play(Tick).delay = 0.25;
  }
  // 6, 7 The tilt shelf at 2400 Hz: +6 dB, -6 dB.
  if (Due(6.0)) Play(Tick).tiltDb = 6.f;
  if (Due(7.0)) Play(Tick).tiltDb = -6.f;
  // 8    Rate 2: an octave up in half the time.
  if (Due(8.0)) Play(Tick).rate = 2.f;
  // 9    A voice taken over: the horn, and half a second later an effect that takes its voice (25 ms).
  if (Due(9.0)) HornSerial = Play(Horn).serial;
  if (Due(9.5)) Play(Tick).steals = HornSerial;
  // 11   One voice at a time: a line, a second one 0.3 s later (refused), a third after the first has ended.
  if (Due(11.0)) Say("announcer/robot_system/victory"sv);
  if (Due(11.3)) Say("announcer/robot_system/defeat"sv);
  if (Due(12.6)) Say("announcer/robot_system/defeat"sv);
  // 14   The match's music and beds, calm; 20 objective (the next half bar, 0.85 s); 24 the low-pass of the dead
  //      (680 Hz), 27 open again; 29 the bass carve for a second; 31 the end: stems out, beds lifted, the stinger
  //      after 1.35 s; 41 silence.
  cl::view::Music& Music = Audio.music;
  Music.mode = Within(14.0, 31.0) ? MusicMode::Match : Within(31.0, 41.0) ? MusicMode::MatchEnd : MusicMode::Silent;
  Music.intensity = Within(20.0, 31.0) ? MusicIntensity::Objective : MusicIntensity::Calm;
  Music.lowpassHz = Within(24.0, 27.0) ? 680.f : 18000.f;
  Music.bassCarveDb = Within(29.0, 30.0) ? -4.8f : 0.f;
  Music.stinger = "victory"sv;
  Music.bedLift = Within(31.0, 41.0) ? 1.45f : 1.f;
  // 42   Mono: the stereo stinger, played as an effect, is the same on both sides until 49.5.
  Audio.mono = Within(42.0, 49.5);
  if (Due(42.2)) Play("victory"sv);
  // 50   The limiter: six horns at once, 9 dB over full scale before it.
  if (Due(50.0)) {
    for (int32 Copy = 0; Copy < 6; ++Copy) Play(Horn);
  }

  // The clock: the effect once more at quiet places through the sequence. A recording runs on the audio device's
  // clock, and the check finds these to know where a moment of the game's clock is in it.
  for (const double Anchor : ClockAnchors) {
    if (Due(Anchor)) Play(Tick);
  }

  Audio.sounds = Sounds;
  Audio.lines = Lines;
  return Audio;
}
