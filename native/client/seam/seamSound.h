// The sound that is not the match's: what Frame::audio says on the screens Boot, Home and Room and while a match is
// being loaded, and the previews of a figure's voice and of an announcer voice.
//
// The browser's audio engine played these for the page, outside the match's bridge: packages/client/src/main.ts asks
// for the menu's music when the page starts and when a match is left; audio/matchBridge.ts switches to the match's
// music when the match starts, so its calm stem and the beds rise under the loading screen (the bridge is made with
// the match, before its loading); audio/engine.ts previewOperative and previewAnnouncer play a figure's select line
// and the announcer's sample over the music and duck it; lobby.ts plays the figure's line when a figure is picked
// and when its voice button is pressed. The browser had no sound of its own for hovering, clicking, opening or
// closing a screen, for the room or for the countdown: there is none here either, but for the countdown, whose last
// three seconds each have a beat since every event has a sound of its own (countdownTick).
//
// The match's own sound (audio/frame, AudioDirector) reaches the frame from the screen Match on. The server sends the
// match's first view when the match starts, before its loading; the browser played the horn with it, and its loading
// was short. The engine's loading screen stands for seconds: the seam has the director wait for the screen Match with
// the horn (Session::startWaitsForScreen), and the start's announcer call and the own figure's line follow the horn
// as they did. Whatever else the director hands out while the loading screen stands (the views of a match that runs
// already, for a player who joins it late) is not played and is reported back as not played, as the audio module
// reports a sound or a line it cannot play, so its pool and its speech channel go on.
#pragma once

#include <functional>
#include <string>

#include "base/base.h"
#include "client/audio/settingsModel.h"
#include "client/view/intents.h"

namespace cl::client {

/** Serials of the previews' lines: far above the match's, which audio/frame counts from 1. */
inline constexpr double PREVIEW_SERIAL_BASE = 1073741824;

/** A figure's preview line as the audio module names it ("voices/lux/lux_match_start"); empty for a figure without lines. */
std::string figurePreviewLine(const std::string& figure);

/** The announcer's preview as the audio module names it (engine.ts previewAnnouncer: "Enemy Gate breached."). */
std::string announcerPreviewLine(AnnouncerVoice voice);

class SeamSound {
 public:
  /**
   * An intent that concerns the sound outside the match: VoicePreview and AnnouncerPreview ask for a preview,
   * RoomFigure asks for the picked figure's (lobby.ts pick), SpeechStarted and SpeechEnded of a preview's serial say
   * when it sounds. Returns true when the client's logic has nothing to do with the intent (all of these but
   * RoomFigure, which picks the figure as well); false for every other intent.
   */
  bool intent(const view::Intent& intent, const AudioSettings& settings, double nowMs);

  /**
   * Lays the frame's `audio`. Boot, Home, Room: the menu's music, the menu's mix, the preview asked for. Loading:
   * the match's music and mix without anything the match decided. Match, Result: the match's part as the logic gave
   * it, with the preview asked for when no line of the match starts in the same frame; the frames between the
   * screen Match and the match's first view keep the match's music. `report` hands an intent to the client's logic.
   */
  void frame(const base::Record<base::Json>& frame, const AudioSettings& settings, double nowMs,
             const std::function<void(const view::Intent&)>& report);

  /** A preview's line sounds now (between its SpeechStarted and its end): the music and the beds duck under it. */
  bool previewSounds(double nowMs) const;

 private:
  /** `frame` without the countdown's beat. */
  void layFrame(const base::Record<base::Json>& frame, const std::string& screen, const AudioSettings& settings, double nowMs,
                const std::function<void(const view::Intent&)>& report);

  /**
   * The countdown's beat (the three seconds before the horn were silent, in the
   * browser too): the sound `countdown_tick` in the frame in which the countdown reaches each of its last three
   * whole seconds, the last one a major third higher; the horn follows with the screen Match. A sound of the frame
   * with a serial of the previews' range, or nothing.
   */
  base::Null<base::Json> countdownTick(const base::Record<base::Json>& frame, const std::string& screen, double nowMs);

  /** The countdown's second the last frame stood in (3, 2, 1), 0 outside the countdown. */
  double countdownSecond = 0;

  /** `audio` outside the match's: the music's mode, the mix of the menu (`menu`) or of a match, the waiting preview. */
  base::Json part(const AudioSettings& settings, bool menu, double nowMs);

  /** The preview asked for, as a line of the frame; moves it from `waiting` to `out`. */
  base::Json takePreview();

  void ask(const std::string& id, bool announcer);

  double nextSerial = PREVIEW_SERIAL_BASE;
  /** Asked for and not yet in a frame. */
  std::string waitingId;
  double waitingSerial = 0;
  bool waitingAnnouncer = false;
  /** Handed out and not ended. */
  double outSerial = 0;
  bool outAnnouncer = false;
  /** From its SpeechStarted: when it ends at the latest (its length and a margin), in ms; 0 before it sounds. */
  double outUntil = 0;
  /** The match's last part without what starts once: kept for the frames of a match that carry none. */
  base::Null<base::Json> held = base::none;
};

}  // namespace cl::client
