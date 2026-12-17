// Audio settings schema, defaults, preset identifiers and URL query overrides (pure: no DOM, no Web Audio).
#pragma once

#include <string>

#include "base/base.h"

namespace cl::client {

CL_ENUM(MixPreset, standard, focused, broadcast, night);
CL_ENUM(AnnouncerVoice, stadium, anchor, system, robot_arena, robot_system, robot_mascot);
using SubtitleScale = double;

struct AudioSettings {
  double masterVolume;
  double sfxVolume;
  double announcerVolume;
  double voiceVolume;
  double musicVolume;
  bool muted;
  MixPreset mixPreset;
  AnnouncerVoice announcer;
  bool monoAudio;
  bool subtitles;
  SubtitleScale subtitleScale;
  bool visualCues;
  /** The figures speak on every occasion of their bibles; off: only their take-down line (voiceDirector.ts). */
  bool moreLines;
};
CL_FIELDS(AudioSettings, masterVolume, sfxVolume, announcerVolume, voiceVolume, musicVolume, muted, mixPreset, announcer, monoAudio, subtitles,
          subtitleScale, visualCues, moreLines);

struct MixPresetsEntry {
  MixPreset value;
  std::string label;
  std::string note;
};
CL_FIELDS(MixPresetsEntry, value, label, note);
base::Array<base::Ref<MixPresetsEntry>> MIX_PRESETS();

struct AnnouncerVoicesEntry {
  AnnouncerVoice value;
  std::string label;
};
CL_FIELDS(AnnouncerVoicesEntry, value, label);
base::Array<base::Ref<AnnouncerVoicesEntry>> ANNOUNCER_VOICES();

struct SubtitleScalesEntry {
  SubtitleScale value;
  std::string label;
};
CL_FIELDS(SubtitleScalesEntry, value, label);
base::Array<base::Ref<SubtitleScalesEntry>> SUBTITLE_SCALES();

base::Ref<AudioSettings> DEFAULT_AUDIO_SETTINGS();

MixPreset parseMixPreset(base::Json v);
AnnouncerVoice parseAnnouncerVoice(base::Json v);
SubtitleScale parseSubtitleScale(base::Json v);
double clampVolume(base::Json v, double fallback);

}  // namespace cl::client
