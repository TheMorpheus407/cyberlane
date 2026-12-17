// Audio settings schema, defaults, preset identifiers and URL query overrides (pure: no DOM, no Web Audio).
#include "client/audio/settingsModel.h"

namespace cl::client {

base::Array<base::Ref<MixPresetsEntry>> MIX_PRESETS() {
  static thread_local const base::Array<base::Ref<MixPresetsEntry>> value = {
      base::make<MixPresetsEntry>({.value = MixPreset::standard, .label = "Standard", .note = "Balanced competitive mix (-24 LUFS target)"}),
      base::make<MixPresetsEntry>({.value = MixPreset::focused, .label = "Focused", .note = "Higher combat & alert clarity, quieter music and bed"}),
      base::make<MixPresetsEntry>({.value = MixPreset::broadcast, .label = "Broadcast", .note = "Fuller MERIDIAN music and prominent announcer"}),
      base::make<MixPresetsEntry>({.value = MixPreset::night, .label = "Night / Quiet", .note = "Reduced peaks and softer overall dynamics"}),
  };
  return value;
}

base::Array<base::Ref<AnnouncerVoicesEntry>> ANNOUNCER_VOICES() {
  static thread_local const base::Array<base::Ref<AnnouncerVoicesEntry>> value = {
      base::make<AnnouncerVoicesEntry>({.value = AnnouncerVoice::robot_system, .label = "Robot · System"}),
      base::make<AnnouncerVoicesEntry>({.value = AnnouncerVoice::stadium, .label = "Stadium · Harrison"}),
      base::make<AnnouncerVoicesEntry>({.value = AnnouncerVoice::anchor, .label = "Anchor · Nolan"}),
      base::make<AnnouncerVoicesEntry>({.value = AnnouncerVoice::system, .label = "System · Vera"}),
      base::make<AnnouncerVoicesEntry>({.value = AnnouncerVoice::robot_arena, .label = "Robot · Arena"}),
      base::make<AnnouncerVoicesEntry>({.value = AnnouncerVoice::robot_mascot, .label = "Robot · Mascot (Arcade)"}),
  };
  return value;
}

base::Array<base::Ref<SubtitleScalesEntry>> SUBTITLE_SCALES() {
  static thread_local const base::Array<base::Ref<SubtitleScalesEntry>> value = {
      base::make<SubtitleScalesEntry>({.value = 1, .label = "100%"}),
      base::make<SubtitleScalesEntry>({.value = 1.5, .label = "150%"}),
      base::make<SubtitleScalesEntry>({.value = 2, .label = "200%"}),
  };
  return value;
}

base::Ref<AudioSettings> DEFAULT_AUDIO_SETTINGS() {
  static thread_local const base::Ref<AudioSettings> value = base::make<AudioSettings>({
      .masterVolume = 0.85,
      .sfxVolume = 0.85,
      .announcerVolume = 0.95,
      .voiceVolume = 0.85,
      .musicVolume = 0.65,
      .muted = false,
      .mixPreset = MixPreset::standard,
      .announcer = AnnouncerVoice::robot_system,
      .monoAudio = false,
      .subtitles = true,
      .subtitleScale = 1,
      .visualCues = true,
      .moreLines = false,
  });
  return value;
}

MixPreset parseMixPreset(base::Json v) {
  return v == "standard" || v == "focused" || v == "broadcast" || v == "night" ? *base::enumFrom<MixPreset>(v.asString())
                                                                               : DEFAULT_AUDIO_SETTINGS()->mixPreset;
}

AnnouncerVoice parseAnnouncerVoice(base::Json v) {
  const auto voice = ANNOUNCER_VOICES().find([&](base::Ref<AnnouncerVoicesEntry> voice) { return base::str(voice->value) == v; });
  return voice.has() ? (*voice)->value : DEFAULT_AUDIO_SETTINGS()->announcer;
}

SubtitleScale parseSubtitleScale(base::Json v) {
  const double n = v.isNumber() ? v.asNumber() : v.isNull() ? 0 : v.isBool() ? (v.asBool() ? 1 : 0) : base::toNumber(base::str(v));
  return n == 1.5 ? 1.5 : n == 2 ? 2 : 1;
}

double clampVolume(base::Json v, double fallback) {
  const double n = v.isNumber() ? v.asNumber() : v.isNull() ? 0 : v.isBool() ? (v.asBool() ? 1 : 0) : base::toNumber(base::str(v));
  return base::isFinite(n) ? base::max(0, base::min(1, n)) : fallback;
}

}  // namespace cl::client
