// The sound that is not the match's (seamSound.h has what it answers to in the browser).
#include "client/seam/seamSound.h"

#include <variant>

#include "base/inexact.h"
#include "client/audio/mixModel.h"
#include "client/audio/soundMap.h"
#include "client/audio/voiceDirector.h"
#include "client/frame/audio.h"

namespace cl::client {

namespace {

/** How long a preview that said it started but never said it ended ducks at most, after its length. */
constexpr double PREVIEW_MARGIN_MS = 250;
/** A preview whose length is unknown ducks this long at most. */
constexpr double PREVIEW_UNKNOWN_MS = 12000;
/** The countdown's beats: one at each of its last three whole seconds. */
constexpr double COUNTDOWN_TICKS = 3;

double gainToDb(double gain) {
  return 20 * base::inexact::log10(gain);
}

bool isPreviewSerial(std::uint32_t serial) {
  return static_cast<double>(serial) >= PREVIEW_SERIAL_BASE;
}

}  // namespace

std::string figurePreviewLine(const std::string& figure) {
  // engine.ts previewOperative: the figure's line for the occasion "select" (its match start, else its death).
  const auto line = VoiceDirector::lineFor(figure, VoiceOccasion::select);
  if (!line.has() || (*line).empty()) return "";
  return base::cat("voices/", figure, "/", *line);
}

std::string announcerPreviewLine(AnnouncerVoice voice) {
  return base::cat("announcer/", base::str(voice), "/gate_down_enemy");
}

bool SeamSound::intent(const view::Intent& intent, const AudioSettings& settings, double nowMs) {
  if (const auto* voice = std::get_if<view::VoicePreview>(&intent)) {
    const std::string id = figurePreviewLine(voice->figure);
    if (!id.empty()) ask(id, false);
    return true;
  }
  if (const auto* picked = std::get_if<view::RoomFigure>(&intent)) {
    // lobby.ts pick: the figure is chosen and heard.
    const std::string id = figurePreviewLine(picked->id);
    if (!id.empty()) ask(id, false);
    return false;
  }
  if (std::holds_alternative<view::AnnouncerPreview>(intent)) {
    // engine.ts previewAnnouncer: a sample of the voice chosen in the settings.
    ask(announcerPreviewLine(settings.announcer), true);
    return true;
  }
  if (const auto* started = std::get_if<view::SpeechStarted>(&intent)) {
    if (!isPreviewSerial(started->serial)) return false;
    if (static_cast<double>(started->serial) == outSerial)
      outUntil = nowMs + (started->seconds > 0 ? static_cast<double>(started->seconds) * 1000 + PREVIEW_MARGIN_MS : PREVIEW_UNKNOWN_MS);
    return true;
  }
  if (const auto* dropped = std::get_if<view::VoiceDropped>(&intent)) {
    // A countdown beat the audio module could not start: nothing of the match's pool holds it.
    return isPreviewSerial(dropped->serial);
  }
  if (const auto* ended = std::get_if<view::SpeechEnded>(&intent)) {
    if (!isPreviewSerial(ended->serial)) return false;
    if (static_cast<double>(ended->serial) == outSerial) {
      outSerial = 0;
      outUntil = 0;
    }
    return true;
  }
  return false;
}

bool SeamSound::previewSounds(double nowMs) const {
  return outSerial != 0 && outUntil > 0 && nowMs < outUntil;
}

void SeamSound::ask(const std::string& id, bool announcer) {
  waitingId = id;
  waitingSerial = nextSerial++;
  waitingAnnouncer = announcer;
}

base::Json SeamSound::takePreview() {
  const base::Json line =
      base::JsonObject{{"serial", waitingSerial}, {"id", waitingId}, {"kind", "preview"}, {"positional", false}, {"x", 0}, {"y", 0}, {"gain", 1}};
  outSerial = waitingSerial;
  outAnnouncer = waitingAnnouncer;
  outUntil = 0;
  waitingId.clear();
  waitingSerial = 0;
  return line;
}

base::Json SeamSound::part(const AudioSettings& settings, bool menu, double nowMs) {
  // engine.ts apply with nothing of a match: only a preview ducks (an announcer's as the announcer, a figure's as a line).
  const bool sounds = previewSounds(nowMs);
  const bool announcer = sounds && outAnnouncer;
  const bool voice = sounds && !outAnnouncer;
  const auto gains = computeBusGains(base::make(settings), base::make<DuckState>({.threat = false, .announcer = announcer, .voice = voice}), menu);
  const auto incoming = incomingDuckGain(base::make<IncomingDuckGainActive>({.announcer = announcer, .voice = voice, .interrupt = false}));
  const auto trim = crowdTrimGains(0);
  const auto out = base::make<AudioFrame>({
      .sounds = {},
      .loops = {},
      .lines = {},
      // main.ts music("menu") outside a match; matchBridge.ts music("match") from the match's start, calm.
      .music = base::make<AudioMusic>({.mode = menu ? AudioMusicMode::menu : AudioMusicMode::match,
                                       .intensity = MatchMusicIntensity::calm,
                                       .lowpassHz = 18000,
                                       .bassCarveDb = 0,
                                       .stinger = "",
                                       .bedLift = 1}),
      .master = gains->master,
      .busGain = {gains->protected_, gains->sfx, gains->bed, gains->music, gains->announcer, gains->voice},
      // As audio/frame's AudioDirector::frame: an announcer moves the ducked buses fast.
      .busFast = {true, announcer, announcer, announcer, true, false},
      .subBusDb = {0, gainToDb(incoming), gainToDb(trim->crowd), gainToDb(trim->ambient)},
      .limiterThresholdDb = gains->limiterThresholdDb,
      .limiterRatio = gains->limiterRatio,
      .mono = settings.monoAudio,
      .subtitles = {},
      .threats = {},
      .edgeCues = {},
      .subtitleScale = settings.subtitleScale,
      .worldStop = AudioFrameWorldStop::none,
  });
  const base::Json json = base::toJson(out);
  if (!waitingId.empty()) json["lines"].asArray().push(takePreview());
  return json;
}

base::Null<base::Json> SeamSound::countdownTick(const base::Record<base::Json>& frame, const std::string& screen, double nowMs) {
  const base::Json loading = frame.get("loading").orElse(base::Json{});
  const base::Json endsAt = loading.isObject() ? loading.asObject().get("countdownEndsAt").orElse(base::Json{}) : base::Json{};
  const double left = screen == "Loading" && endsAt.isNumber() && endsAt.asNumber() > 0 ? endsAt.asNumber() - nowMs : 0;
  // The second the countdown shows: 3, 2, 1; 0 outside it.
  const double second = left > 0 ? base::min(COUNTDOWN_TICKS, base::ceil(left / 1000)) : 0;
  const bool tick = second > 0 && second != countdownSecond;
  countdownSecond = second;
  if (!tick) return base::none;
  const auto info = SOUNDS().get("countdown_tick");
  if (!info) return base::none;
  // The last second's beat a major third higher: the ear counts down with the digits.
  return base::Json(base::JsonObject{{"serial", nextSerial++},
                                     {"id", "countdown_tick"},
                                     {"positional", false},
                                     {"x", 0},
                                     {"y", 0},
                                     {"gain", (*info)->gain},
                                     {"rate", second == 1 ? 1.26 : 1},
                                     {"panScale", 1},
                                     {"tiltDb", 0},
                                     {"delay", 0},
                                     {"bus", "protected"},
                                     {"subBus", "none"},
                                     {"priority", (*info)->priority},
                                     {"duck", "none"},
                                     {"steals", 0}});
}

void SeamSound::frame(const base::Record<base::Json>& frame, const AudioSettings& settings, double nowMs,
                      const std::function<void(const view::Intent&)>& report) {
  const base::Json screenValue = frame.get("screen").orElse(base::Json{});
  const std::string screen = screenValue.isString() ? screenValue.asString() : "Boot";
  const base::Null<base::Json> tick = countdownTick(frame, screen, nowMs);
  layFrame(frame, screen, settings, nowMs, report);
  if (!tick.has()) return;
  // The countdown's beat is the seam's, as the previews are: the match's director starts with the screen Match.
  const base::JsonObject audio = frame.get("audio").orElse(base::Json{}).asObject().clone();
  const base::JsonArray sounds = audio.get("sounds").orElse(base::JsonArray{}).asArray().slice();
  sounds.push(*tick);
  audio.set("sounds", sounds);
  frame.set("audio", audio);
}

void SeamSound::layFrame(const base::Record<base::Json>& frame, const std::string& screen, const AudioSettings& settings, double nowMs,
                         const std::function<void(const view::Intent&)>& report) {
  if (screen == "Boot" || screen == "Home" || screen == "Room") {
    held = base::none;
    frame.set("audio", part(settings, true, nowMs));
    return;
  }
  // A preview asked for while a match loads is not kept for the match.
  if (screen == "Loading") waitingId.clear();
  const base::Json given = frame.get("audio").orElse(base::Json{});
  if (!given.isObject()) {
    // The loading screen, and the frames of the screen Match before the match's first view: its music goes on.
    frame.set("audio", held.has() ? *held : part(settings, false, nowMs));
    return;
  }
  const base::JsonObject audio = given.asObject();
  if (screen == "Loading") {
    // Not heard: what the match decided goes back to it as not played.
    for (const base::Json& sound : audio.get("sounds").orElse(base::JsonArray{}).asArray())
      report(view::VoiceDropped{static_cast<std::uint32_t>(sound["serial"].asNumber())});
    for (const base::Json& line : audio.get("lines").orElse(base::JsonArray{}).asArray())
      report(view::SpeechEnded{static_cast<std::uint32_t>(line["serial"].asNumber())});
    audio.set("sounds", base::JsonArray{});
    audio.set("lines", base::JsonArray{});
    audio.set("loops", base::JsonArray{});
  } else if (!waitingId.empty() && audio.get("lines").orElse(base::JsonArray{}).asArray().length() == 0) {
    // The settings inside a match: the announcer's sample takes over a line that sounds (the audio module fades it).
    audio.set("lines", base::JsonArray{takePreview()});
  }
  const base::JsonObject kept = audio.clone();
  kept.set("sounds", base::JsonArray{});
  kept.set("lines", base::JsonArray{});
  kept.set("loops", base::JsonArray{});
  kept.set("worldStop", "none");
  held = base::Json(kept);
}

}  // namespace cl::client
