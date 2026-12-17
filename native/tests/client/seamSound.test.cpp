// The sound outside the match (client/seam/seamSound.h): the menu's music and mix, the previews and their duck, the
// loading screen's music, and the match's own sound only from the screen Match on. The frames go through the seam's
// mapping (seamFrame) as the engine reads them.
#include "client/seam/seamSound.h"

#include <cmath>
#include <string>
#include <variant>
#include <vector>

#include "base/base.h"
#include "base/test.h"
#include "client/audio/voiceDirector.h"
#include "client/seam/seamFrame.h"

namespace cl::client {

namespace {

bool near(double a, double b) {
  return std::abs(a - b) < 1e-4;
}

bool near(float a, double b) {
  return near(static_cast<double>(a), b);
}

/** The music bus's gain in force in a frame. */
double music(const view::Frame& f) {
  return static_cast<double>(f.audio.busGain[static_cast<int>(view::Bus::Music)]);
}

double db(double gain) {
  return 20 * std::log10(gain);
}

AudioSettings defaults() {
  return *DEFAULT_AUDIO_SETTINGS();
}

/** A frame of the client's logic with this screen and, when given, the match's `audio` part (JSON text). */
base::Record<base::Json> logicFrame(const std::string& screen, const std::string& audio = "") {
  base::Record<base::Json> frame{{"screen", screen}};
  if (!audio.empty()) frame.set("audio", base::Json::parse(audio));
  return frame;
}

/** The director's part of one frame: one sound, one line, one loop, the match's music. */
const char* const kMatchAudio = R"({
  "sounds": [{"serial": 7, "id": "match_start_horn", "positional": false, "x": 0, "y": 0, "gain": 0.95, "rate": 1, "panScale": 1,
              "tiltDb": 0, "delay": 0, "bus": "protected_", "subBus": "none", "priority": 10, "duck": "none", "steals": 0}],
  "loops": [{"key": 1, "id": "drone_wave_hum", "positional": true, "x": 10, "y": 20, "gain": 0.5, "rate": 1, "bus": "sfx", "smoothing": 0.08}],
  "lines": [{"serial": 4, "id": "announcer/robot_system/match_start", "kind": "announcer", "positional": false, "x": 0, "y": 0, "gain": 1}],
  "music": {"mode": "match", "intensity": "objective", "lowpassHz": 18000, "bassCarveDb": 0, "stinger": "", "bedLift": 1},
  "master": 0.5, "busGain": [1, 0.5, 0.4, 0.3, 0.9, 0.8], "busFast": [true, false, false, false, true, false],
  "subBusDb": [0, 0, -2.5, -4.5], "limiterThresholdDb": -6, "limiterRatio": 12, "mono": false,
  "subtitles": [], "threats": [], "edgeCues": [], "subtitleScale": 1, "worldStop": "none"
})";

struct Run {
  SeamSound sound;
  SeamFrame seam;
  std::vector<view::Intent> reports;
  double now = 0;

  const view::Frame& step(const base::Record<base::Json>& frame, const AudioSettings& settings = defaults()) {
    now += 1000.0 / 60;
    sound.frame(frame, settings, now, [this](const view::Intent& i) { reports.push_back(i); });
    return seam.fill(base::Json(frame));
  }
};

}  // namespace

CL_TEST("seam sound: every figure has a preview line, the announcer's sample names the chosen voice") {
  for (const std::string figure : {"lux", "hush", "magpie", "halo", "afk", "oma", "opal", "mvp", "sudo", "volty"}) {
    const std::string line = figurePreviewLine(figure);
    test::ok(base::startsWith(line, base::cat("voices/", figure, "/", figure, "_")), base::cat(figure, ": ", line));
  }
  test::equal(figurePreviewLine("lux"), std::string("voices/lux/lux_match_start"));
  test::equal(figurePreviewLine("nobody"), std::string(""));
  test::equal(announcerPreviewLine(AnnouncerVoice::stadium), std::string("announcer/stadium/gate_down_enemy"));
}

CL_TEST("seam sound: the menu plays its music in the menu's mix, the player's volumes and mute included") {
  Run run;
  const view::Frame& home = run.step(logicFrame("Home"));
  test::ok(home.audio.music.mode == view::MusicMode::Menu, "Home: the menu's music");
  test::equal(home.audio.sounds.size(), std::size_t{0});
  test::equal(home.audio.lines.size(), std::size_t{0});
  // mixModel.ts, standard: master 0.85 x 0.80, music 0.65 x 1.32 in the menu.
  test::ok(near(home.audio.master, 0.68), base::cat("master ", static_cast<double>(home.audio.master)));
  test::ok(near(home.audio.busGain[static_cast<int>(view::Bus::Music)], 0.858), base::cat("music ", music(home)));
  test::ok(near(home.audio.limiterThresholdDb, -6) && near(home.audio.limiterRatio, 12), "the standard preset's limiter");
  for (const char* screen : {"Boot", "Room"}) test::ok(run.step(logicFrame(screen)).audio.music.mode == view::MusicMode::Menu, screen);

  AudioSettings quiet = defaults();
  quiet.musicVolume = 0.2;
  quiet.mixPreset = MixPreset::focused;
  quiet.monoAudio = true;
  const view::Frame& turned = run.step(logicFrame("Room"), quiet);
  test::ok(near(music(turned), 0.2 * 0.96), base::cat("the music follows its volume and the preset ", music(turned)));
  test::ok(turned.audio.mono, "mono");
  quiet.muted = true;
  test::ok(near(run.step(logicFrame("Room"), quiet).audio.master, 0), "muted: the master is 0");
}

CL_TEST("seam sound: a figure's preview is a line of its own, ducks the music while it sounds and is not the logic's") {
  Run run;
  const AudioSettings s = defaults();
  test::equal(run.sound.intent(view::VoicePreview{"oma"}, s, run.now), true, "VoicePreview is taken here");
  const view::Frame& asked = run.step(logicFrame("Room"));
  test::equal(asked.audio.lines.size(), std::size_t{1});
  const view::Line line = asked.audio.lines[0];
  test::ok(line.kind == view::LineKind::Preview, "a preview fades a line that sounds");
  test::equal(std::string(line.id), std::string("voices/oma/oma_match_start"));
  test::ok(static_cast<double>(line.serial) >= PREVIEW_SERIAL_BASE, "its serial is none of the match's");
  test::ok(!line.positional && near(line.gain, 1), "unplaced, gain 1 (engine.ts previewOperative)");
  const double open = music(run.step(logicFrame("Room")));
  test::equal(run.step(logicFrame("Room")).audio.lines.size(), std::size_t{0}, "asked once, handed out once");

  test::equal(run.sound.intent(view::SpeechStarted{line.serial, 3.f, 0.1f}, s, run.now), true, "its report is taken here");
  const view::Frame& under = run.step(logicFrame("Room"));
  test::ok(near(db(music(under) / open), -4.5), base::cat("a line ducks the music by 4.5 dB: ", db(music(under) / open)));
  test::ok(!under.audio.busFast[3], "a figure's line moves the music slowly");
  test::equal(run.sound.intent(view::SpeechEnded{line.serial}, s, run.now), true);
  test::ok(near(music(run.step(logicFrame("Room"))), open), "after its end the music is back");

  // lobby.ts pick: choosing a figure plays its line, and the logic still takes the choice.
  test::equal(run.sound.intent(view::RoomFigure{"sudo"}, s, run.now), false, "RoomFigure goes on to the logic");
  test::equal(std::string(run.step(logicFrame("Room")).audio.lines[0].id), std::string("voices/sudo/sudo_match_start"));
  // A report of the match's own lines is the logic's.
  test::equal(run.sound.intent(view::SpeechEnded{4}, s, run.now), false);
  test::equal(run.sound.intent(view::VoiceDropped{7}, s, run.now), false);
}

CL_TEST("seam sound: the announcer's sample speaks in the chosen voice and ducks fast; a stuck report ducks no longer than its length") {
  Run run;
  AudioSettings s = defaults();
  s.announcer = AnnouncerVoice::stadium;
  test::equal(run.sound.intent(view::AnnouncerPreview{}, s, run.now), true);
  const view::Frame& asked = run.step(logicFrame("Home"), s);
  test::equal(std::string(asked.audio.lines[0].id), std::string("announcer/stadium/gate_down_enemy"));
  const double open = music(asked);
  run.sound.intent(view::SpeechStarted{asked.audio.lines[0].serial, 1.5f, 0.f}, s, run.now);
  const view::Frame& under = run.step(logicFrame("Home"), s);
  test::ok(near(db(music(under) / open), -5.5), base::cat("the announcer ducks the music by 5.5 dB: ", db(music(under) / open)));
  test::ok(under.audio.busFast[1] && under.audio.busFast[2] && under.audio.busFast[3], "and moves the ducked buses fast");
  for (int i = 0; i < 120; ++i) run.step(logicFrame("Home"), s);
  test::ok(near(music(run.step(logicFrame("Home"), s)), open), "no end reported: the duck ends after the sample's length");
}

CL_TEST("seam sound: the loading screen has the match's music and mix, and nothing the match decided") {
  Run run;
  const view::Frame& loading = run.step(logicFrame("Loading"));
  test::ok(loading.audio.music.mode == view::MusicMode::Match, "matchBridge.ts music(\"match\") with the match's start");
  test::ok(loading.audio.music.intensity == view::MusicIntensity::Calm, "calm");
  test::ok(near(music(loading), 0.65 * 0.86), base::cat("the match's mix: music ", music(loading)));
  test::ok(near(loading.audio.music.lowpassHz, 18000) && near(loading.audio.music.bedLift, 1), "open, no lift");

  // A player who joins late: the match's views arrive while the loading screen stands.
  const view::Frame& late = run.step(logicFrame("Loading", kMatchAudio));
  test::equal(late.audio.sounds.size(), std::size_t{0}, "the horn under the loading screen is not played");
  test::equal(late.audio.lines.size(), std::size_t{0}, "nor the announcer's line");
  test::equal(late.audio.loops.size(), std::size_t{0}, "nor a loop");
  test::ok(late.audio.music.mode == view::MusicMode::Match && late.audio.music.intensity == view::MusicIntensity::Objective, "the match's music");
  test::ok(near(late.audio.master, 0.5), "and the match's mix");
  test::equal(run.reports.size(), std::size_t{2}, "both go back to the logic as not played");
  test::ok(std::holds_alternative<view::VoiceDropped>(run.reports[0]) && std::get<view::VoiceDropped>(run.reports[0]).serial == 7, "the sound");
  test::ok(std::holds_alternative<view::SpeechEnded>(run.reports[1]) && std::get<view::SpeechEnded>(run.reports[1]).serial == 4, "the line");

  // A preview asked for while the match loads is not kept for the match.
  run.sound.intent(view::AnnouncerPreview{}, defaults(), run.now);
  run.step(logicFrame("Loading"));
  const char* const quiet = R"({"sounds": [], "lines": [], "loops": [], "music": {"mode": "match"}})";
  test::equal(run.step(logicFrame("Match", quiet)).audio.lines.size(), std::size_t{0}, "no sample when the match begins");
}

CL_TEST("seam sound: from the screen Match on the match's sound is played as the logic gave it") {
  Run run;
  run.step(logicFrame("Loading"));
  // The screen is Match from the end of the countdown; the first view comes a tick later.
  const view::Frame& gap = run.step(logicFrame("Match"));
  test::ok(gap.audio.music.mode == view::MusicMode::Match, "before the first view the match's music goes on");
  const view::Frame& first = run.step(logicFrame("Match", kMatchAudio));
  test::equal(first.audio.sounds.size(), std::size_t{1});
  test::equal(std::string(first.audio.sounds[0].id), std::string("match_start_horn"), "the horn");
  test::equal(first.audio.lines.size(), std::size_t{1});
  test::equal(first.audio.loops.size(), std::size_t{1});
  test::equal(run.reports.size(), std::size_t{0}, "nothing is reported");
  const view::Frame& without = run.step(logicFrame("Result"));
  test::ok(without.audio.music.mode == view::MusicMode::Match && without.audio.music.intensity == view::MusicIntensity::Objective,
           "a frame without the match's part keeps its music");
  test::equal(without.audio.sounds.size() + without.audio.lines.size(), std::size_t{0}, "and starts nothing twice");
  test::ok(near(without.audio.master, 0.5), "in the match's mix");

  // The announcer's sample from the settings inside a match: after the match's line, never in the same frame.
  run.sound.intent(view::AnnouncerPreview{}, defaults(), run.now);
  const view::Frame& busy = run.step(logicFrame("Match", kMatchAudio));
  test::equal(busy.audio.lines.size(), std::size_t{1});
  test::equal(std::string(busy.audio.lines[0].id), std::string("announcer/robot_system/match_start"), "the match's line first");
  const view::Frame& next = run.step(logicFrame("Match", R"({"sounds": [], "lines": [], "loops": [], "music": {"mode": "match"}})"));
  test::equal(next.audio.lines.size(), std::size_t{1});
  test::ok(next.audio.lines[0].kind == view::LineKind::Preview, "then the sample");

  // Back in the room: the menu's music again.
  test::ok(run.step(logicFrame("Room")).audio.music.mode == view::MusicMode::Menu, "leaving the match");
}

}  // namespace cl::client
