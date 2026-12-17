// What is to be heard, decided by the client's logic and its tuned tables (packages/client/src/audio/soundMap.ts,
// pool.ts, mixModel.ts, announcerModel.ts, speechChannel.ts, voiceDirector.ts, musicDirector.ts, matchBridge.ts are
// the reference; docs/unreal/modules/audio/sheet.md has their numbers). The audio module owns the files, the
// buses and the voices; it plays what this says and reports back when a spoken line starts and ends.
// The listener is the drawing side's: it listens at the camera's focus with the zoom's factor (sheet, section 4).
#pragma once

#include "client/view/types.h"

namespace cl::view {

/** The buses of the mix. Protected is never ducked and keeps a floor of volume. */
enum class Bus : std::uint8_t { Protected, Sfx, Bed, Music, Announcer, Voice };
inline constexpr int kBusCount = 6;

/** Sub-buses below Protected and Sfx with their own short ducks and trims. */
enum class SubBus : std::uint8_t { None, OwnCast, Incoming, Crowd, Ambient };

/** What a sound ducks while it sounds (mixModel.ts); the amounts per bus are the logic's and arrive in `busGain`. */
enum class Duck : std::uint8_t { None, Threat, Announcer, VoiceLine, PersonalImpact, HeavyImpact, ProgramImpact, Interrupt, IncomingSkillshot };

/** One sound to start. The logic has already decided that it may play (gaps, caps, merges, the 24 voices). */
struct Sound {
  /** Counts up per started sound; names it in `stolen` lists and in VoiceDropped. */
  std::uint32_t serial = 0;
  Text id;  // sound id of the catalogue (art/audio)
  bool positional = false;
  Vec2 pos;
  float gain = 1.f;
  float rate = 1.f;
  float panScale = 1.f;
  /** Decibels of a high shelf at 2.4 kHz on this voice (0 = none). */
  float tiltDb = 0.f;
  Seconds delay = 0;
  Bus bus = Bus::Sfx;
  SubBus subBus = SubBus::None;
  /** The pool's priority as the browser counts it: higher is more important; 8 and above are threats. */
  int priority = 0;
  Duck duck = Duck::None;
  /** A voice this sound takes over: it fades out over 25 ms. 0 = none. */
  std::uint32_t steals = 0;
};

/** A sound that lasts while its cause lasts (a wave's hum, a channel, an Uplink): started, updated, stopped by key. */
struct Loop {
  std::uint32_t key = 0;  // stable while the loop lives
  Text id;
  bool positional = false;
  Vec2 pos;
  float gain = 1.f;
  float rate = 1.f;
  Bus bus = Bus::Bed;
  /** Time constant of gain and position changes, seconds (0.08 for the units' loops). */
  float smoothing = 0.08f;
};

enum class LineKind : std::uint8_t { Announcer, Figure, Preview };

/** A spoken line to start now. One line speaks at a time; the logic queues and sends the next when this one ended. */
struct Line {
  std::uint32_t serial = 0;
  Text id;  // file id: "announcer/<voice>/<file>" or "voices/<figure>/<figure>_<occasion>"
  LineKind kind = LineKind::Announcer;
  bool positional = false;  // a figure's line placed in the world: pan x 0.5, gain 0.62 + 0.38 x spatial gain
  Vec2 pos;
  float gain = 1.f;
};

enum class MusicMode : std::uint8_t { Silent, Menu, Match, MatchEnd };
enum class MusicIntensity : std::uint8_t { Base, Calm, Objective, Core };

struct Music {
  MusicMode mode = MusicMode::Silent;
  MusicIntensity intensity = MusicIntensity::Base;
  /** The low-pass over the music in Hz (18000 open; 680 dead, 2000 in the safe base, 2400 during an own Uplink, 3600 under a Program impact). */
  float lowpassHz = 18000.f;
  /** The bass carve at 85 Hz in dB (0 or -4.8). */
  float bassCarveDb = 0.f;
  /** MatchEnd: the stinger to play after the stems faded and a breath of 1.35 s ("victory" or "defeat"). */
  Text stinger;
  /** Gain of the beds under a match (1; 1.45 once the match is decided). */
  float bedLift = 1.f;
};

struct Audio {
  List<Sound> sounds;  // to start this frame
  List<Loop> loops;    // all loops alive this frame
  List<Line> lines;    // to start this frame (at most one)
  Music music;

  /** Master gain after the player's volume, the preset and mute (0 when muted). */
  float master = 1.f;
  /** Gain of each bus after volumes, preset and ducking, indexed by Bus; and whether it moves fast (0.018 s) or slow (0.11 s). */
  float busGain[kBusCount] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f};
  bool busFast[kBusCount] = {false, false, false, false, false, false};
  /** Gains of the four sub-buses, indexed by SubBus - 1 (own cast, incoming, crowd, ambient), in dB below their bus. */
  float subBusDb[4] = {0.f, 0.f, 0.f, 0.f};
  /** The limiter of the mix preset in force. */
  float limiterThresholdDb = -6.f;
  float limiterRatio = 12.f;
  bool mono = false;
};

}  // namespace cl::view
