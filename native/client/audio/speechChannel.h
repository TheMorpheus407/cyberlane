// One speech channel for MERIDIAN and the figures (pure). When several voices came at once, one was sometimes cut
// off: at a match's start "Thank you for holding" was all that was heard. So nothing cuts a line
// that has started. Lines that come while one is spoken wait; when it has ended and a breath has passed, the
// announcer's calls go first (AnnouncerQueue orders them and drops what waited too long), then the figures' lines
// by priority and arrival. A figure's line that has waited past its stale time is dropped, not played late.
#pragma once

#include <string>

#include "base/base.h"
#include "client/audio/announcerModel.h"

namespace cl::client {

CL_ENUM(SpeechEventKind, start, end, drop);

struct SpeechEvent {
  double at;
  SpeechEventKind kind;
  std::string line;
};
CL_FIELDS(SpeechEvent, at, kind, line);

CL_ENUM(NextLineTag, announcer, voice);

struct NextLineAnnouncer {
  NextLineTag kind = NextLineTag::announcer;
  base::Ref<AnnouncerPlay> call;
};
CL_FIELDS(NextLineAnnouncer, kind, call);
CL_TAG(NextLineAnnouncer, kind);

template <class T>
struct NextLineVoice {
  NextLineTag kind = NextLineTag::voice;
  std::string line;
  T payload;

  friend void clEachField(auto&& object, auto&& visit)
    requires std::same_as<std::remove_cvref_t<decltype(object)>, NextLineVoice>
  {
    CL_FOR_EACH(CL_FIELD_VISIT, kind, line, payload)
  }
  friend constexpr auto clTagName(const NextLineVoice*) { return "kind"; }
  friend constexpr auto clTagMember(const NextLineVoice*) { return &NextLineVoice::kind; }
};

template <class T>
using NextLine = base::Union<NextLineAnnouncer, NextLineVoice<T>>;

template <class T>
struct Waiting {
  std::string line;
  double priority;
  double seq;
  double staleAt;
  T payload;

  friend void clEachField(auto&& object, auto&& visit)
    requires std::same_as<std::remove_cvref_t<decltype(object)>, Waiting>
  {
    CL_FOR_EACH(CL_FIELD_VISIT, line, priority, seq, staleAt, payload)
  }
};

template <class T>
class SpeechChannel {
 public:
  /** Rest between two lines, seconds. */
  const double breath;

 private:
  base::Null<std::string> speaking = base::none;
  double freeAt = 0;
  double seq = 0;
  const base::Array<base::Ref<Waiting<T>>> waiting;

 public:
  /** What started, ended and was dropped, with times (the latest only). */
  const base::Array<base::Ref<SpeechEvent>> history;

  explicit SpeechChannel(double breath = 0.3) : breath(breath) {}

  /** A figure's line waits for the channel until `staleAt`. */
  void wait(std::string line, double priority, double staleAt, T payload) {
    waiting.push(base::make<Waiting<T>>({.line = line, .priority = priority, .seq = seq++, .staleAt = staleAt, .payload = payload}));
  }

  /** The line to start now, or null while a line is spoken, during the breath after it, or when nothing waits. */
  base::Null<NextLine<T>> next(double now, base::Ref<AnnouncerQueue> announcer) {
    for (const auto& call : announcer->expire(now)) note(now, SpeechEventKind::drop, call->file);
    for (double i = waiting.length() - 1; i >= 0; i--) {
      if (waiting[i]->staleAt < now) note(now, SpeechEventKind::drop, waiting.splice(i, 1)[0]->line);
    }
    // A microsecond of slack: an end time plus the breath must not miss the frame that lands on it by rounding.
    if (speaking.has() || now < freeAt - 1e-6) return base::none;
    const auto call = announcer->next(now);
    if (call) return base::make<NextLineAnnouncer>({.kind = NextLineTag::announcer, .call = *call});
    // A call held back by the announcer's own rest still goes before the figures.
    if (announcer->pendingCount() > 0 || waiting.length() == 0) return base::none;
    waiting.sort([](base::Ref<Waiting<T>> a, base::Ref<Waiting<T>> b) { return base::truthyOr(b->priority - a->priority, a->seq - b->seq); });
    const auto first = *waiting.shift();
    return base::make<NextLineVoice<T>>({.kind = NextLineTag::voice, .line = first->line, .payload = first->payload});
  }

  void started(double now, std::string line) {
    speaking = line;
    note(now, SpeechEventKind::start, line);
  }

  void ended(double now) {
    if (speaking == base::none) return;
    note(now, SpeechEventKind::end, *speaking);
    speaking = base::none;
    freeAt = now + breath;
  }

  /** Forgets the figures' waiting lines (the match has ended). */
  void dropWaiting(double now) {
    for (const auto& w : waiting.splice(0)) note(now, SpeechEventKind::drop, w->line);
  }

  void reset() {
    speaking = base::none;
    freeAt = 0;
    waiting.setLength(0);
  }

 private:
  void note(double at, SpeechEventKind kind, std::string line) {
    /** Events kept for the audio report. */
    constexpr double HISTORY = 60;
    history.push(base::make<SpeechEvent>({.at = base::round(at * 100) / 100, .kind = kind, .line = line}));
    if (history.length() > HISTORY) history.shift();
  }
};

}  // namespace cl::client
