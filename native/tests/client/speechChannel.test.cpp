// The speech channel on the level of events (src/audio/speechChannel.ts): which lines start, end and are dropped,
// and when, with several lines arriving at once. Heard in play: at the start of a match only "Thank you
// for holding" was heard of SUDO's line.
#include "client/audio/speechChannel.h"
#include "base/test.h"
#include "client/audio/announcerModel.h"
#include "client/audio/voiceDirector.h"

namespace cl::client {

namespace {

struct ArrivalAnnounce {
  double at;
  AnnouncerEvent announce;
};
CL_FIELDS(ArrivalAnnounce, at, announce);

struct ArrivalFigure {
  double at;
  std::string figure;
  VoiceOccasion occasion;
  double priority;
};
CL_FIELDS(ArrivalFigure, at, figure, occasion, priority);

using Arrival = base::Union<ArrivalAnnounce, ArrivalFigure>;

}  // namespace

static base::Array<base::Ref<SpeechEvent>> play(base::Array<Arrival> arrivals, base::Record<double> seconds, double until);

/** Plays the arrivals through one channel in steps of 50 ms, as the engine does each frame; a line lasts `seconds[line]`. */
static base::Array<base::Ref<SpeechEvent>> play(base::Array<Arrival> arrivals, base::Record<double> seconds, double until) {
  const auto announcer = base::create<AnnouncerQueue>();
  const auto voices = base::create<VoiceDirector>();
  const auto channel = base::create<SpeechChannel<std::nullptr_t>>();
  double endsAt = base::Infinity;
  for (double step = 0; step * 0.05 <= until; step++) {
    const double now = step * 5 / 100;
    for (const auto& a : arrivals.filter([&](Arrival x) { return base::abs(CL_GET(x, at) - now) < 1e-6; })) {
      if (const auto aAnnounce = a.tryAs<ArrivalAnnounce>()) {
        announcer->enqueue(now, aAnnounce->announce);
      } else {
        const auto aFigure = a.as<ArrivalFigure>();
        const auto go = voices->request(now, aFigure->figure, aFigure->occasion, aFigure->priority);
        if (go) channel->wait((*go)->line, aFigure->priority, now + VOICE_STALE()[aFigure->occasion], nullptr);
      }
    }
    if (now >= endsAt - 1e-6) {
      channel->ended(now);
      endsAt = base::Infinity;
    }
    const auto next = channel->next(now, announcer);
    if (next) {
      const std::string line =
          (*next).is<NextLineAnnouncer>() ? (*next).as<NextLineAnnouncer>()->call->file : (*next).as<NextLineVoice<std::nullptr_t>>()->line;
      channel->started(now, line);
      endsAt = now + seconds[line];
    }
  }
  return channel->history;
}

CL_TEST("match start: the announcer's call, SUDO's start line and the first wave are each heard to their end, in turn") {
  const auto events = play(
      {
          base::make<ArrivalFigure>(
              {.at = 2.15, .figure = "sudo", .occasion = VoiceOccasion::matchStart, .priority = VOICE_PRIORITY()->ownMatchStart}),
          base::make<ArrivalAnnounce>({.at = 2.15, .announce = AnnouncerEvent::match_start}),
          base::make<ArrivalAnnounce>({.at = 5, .announce = AnnouncerEvent::first_wave}),
      },
      {{"match_start", 1.9}, {"sudo_match_start", 4.2}, {"first_wave", 1.3}}, 12);
  test::deepEqual(events, base::Array<base::Ref<SpeechEvent>>{
                              base::make<SpeechEvent>({.at = 2.15, .kind = SpeechEventKind::start, .line = "match_start"}),
                              base::make<SpeechEvent>({.at = 4.05, .kind = SpeechEventKind::end, .line = "match_start"}),
                              base::make<SpeechEvent>({.at = 4.35, .kind = SpeechEventKind::start, .line = "sudo_match_start"}),
                              base::make<SpeechEvent>({.at = 8.55, .kind = SpeechEventKind::end, .line = "sudo_match_start"}),
                              base::make<SpeechEvent>({.at = 8.85, .kind = SpeechEventKind::start, .line = "first_wave"}),
                              base::make<SpeechEvent>({.at = 10.15, .kind = SpeechEventKind::end, .line = "first_wave"}),
                          });
}

CL_TEST("a take-down: the announcer first, then the killer's own line; a line that waited too long is dropped") {
  const auto events = play(
      {
          base::make<ArrivalFigure>({.at = 20, .figure = "magpie", .occasion = VoiceOccasion::kill, .priority = VOICE_PRIORITY()->other}),
          base::make<ArrivalFigure>({.at = 20, .figure = "hush", .occasion = VoiceOccasion::kill, .priority = VOICE_PRIORITY()->own}),
          base::make<ArrivalAnnounce>({.at = 20, .announce = AnnouncerEvent::kill_you}),
          base::make<ArrivalAnnounce>({.at = 20.5, .announce = AnnouncerEvent::gate_down_enemy}),
      },
      {{"kill_you", 0.8}, {"gate_down_enemy", 1.5}, {"hush_kill", 2.6}, {"magpie_kill_steal", 2.4}}, 30);
  test::deepEqual(events, base::Array<base::Ref<SpeechEvent>>{
                              base::make<SpeechEvent>({.at = 20, .kind = SpeechEventKind::start, .line = "kill_you"}),
                              base::make<SpeechEvent>({.at = 20.8, .kind = SpeechEventKind::end, .line = "kill_you"}),
                              base::make<SpeechEvent>({.at = 21.1, .kind = SpeechEventKind::start, .line = "gate_down_enemy"}),
                              base::make<SpeechEvent>({.at = 22.6, .kind = SpeechEventKind::end, .line = "gate_down_enemy"}),
                              base::make<SpeechEvent>({.at = 22.9, .kind = SpeechEventKind::start, .line = "hush_kill"}),
                              base::make<SpeechEvent>({.at = 23.55, .kind = SpeechEventKind::drop, .line = "magpie_kill_steal"}),
                              base::make<SpeechEvent>({.at = 25.5, .kind = SpeechEventKind::end, .line = "hush_kill"}),
                          });
}

}  // namespace cl::client
