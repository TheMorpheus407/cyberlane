// The match's sound follows the player's sound settings (Session::sound): the skirmish tape played with "Mute all sound"
// and the music's volume set before the match starts; the browser's engine read the player's settings in a match too.
#include <cmath>

#include "base/test.h"
#include "client/session/client.h"
#include "tests/client/seamTapeFile.h"

namespace cl::client {

namespace {

class TapeTransport : public Transport {
 public:
  void open(std::string /*url*/) override {}
  void send(std::string /*text*/) override {}
  void close() override {}
  base::Array<TransportEvent> poll() override { return pending.splice(0); }

  base::Array<TransportEvent> pending;
};

class MemoryStore : public Store {
 public:
  base::Null<std::string> get(std::string key) override {
    const auto value = values.get(key);
    return value.has() ? base::Null<std::string>(*value) : base::Null<std::string>(base::none);
  }
  void set(std::string key, std::string value) override { values.set(key, value); }

  base::Map<std::string, std::string> values;
};

base::Array<TransportEvent> eventsOf(const base::Json& rx) {
  const base::Array<TransportEvent> out{};
  for (const auto& ev : rx.asArray()) {
    const std::string kind = ev["kind"].asString();
    if (kind == "open") {
      out.push(TransportEvent(base::make<TransportEventOpen>({})));
    } else if (kind == "message") {
      out.push(TransportEvent(base::make<TransportEventMessage>({.text = ev["text"].asString()})));
    } else {
      out.push(TransportEvent(base::make<TransportEventClose>({.code = ev["code"].asNumber()})));
    }
  }
  return out;
}

struct Heard {
  double matchFrames = 0;
  double silent = 0;
  double music = -1;
};

/** Plays the tape's first `frames` frames; `settings` are sent at its fifth frame. */
Heard play(const base::Array<PlayerIntent>& settings, double frames) {
  const base::Array<std::string> lines = base::split(base::readTextFile(tapeFile("skirmish.tape.jsonl")), "\n");
  const double frameSeconds = base::Json::parse(lines[0])["frameSeconds"].asNumber();
  const auto transport = base::create<TapeTransport>();
  const auto client = base::create<HeadlessClient>(
      base::make<ClientOptions>({.serverUrl = "ws://tape/ws", .transport = transport, .store = base::create<MemoryStore>()}));
  Heard heard;
  double now = 0;
  for (double i = 1; i < lines.length() && i <= frames; i++) {
    if (lines[i].empty()) continue;
    const base::Json line = base::Json::parse(lines[i]);
    transport->pending = eventsOf(line["rx"]);
    for (const auto& intent : line["in"].asArray()) client->send(intent.asObject());
    if (i == 5)
      for (const auto& setting : settings) client->send(setting);
    now += frameSeconds * 1000;
    base::setClock([now] { return now; });
    const base::Record<base::Json> frame = client->advance(frameSeconds);
    if (frame.get("screen").orElse(base::Json{}) != "Match" || !frame.has("audio")) continue;
    heard.matchFrames++;
    const base::Json audio = frame["audio"];
    if (audio["master"].asNumber() == 0) heard.silent++;
    heard.music = audio["busGain"][3].asNumber();
  }
  return heard;
}

}  // namespace

CL_TEST("the match's sound follows the player's settings: muted, and the music's volume") {
  const Heard plain = play({}, 2400);
  test::ok(plain.matchFrames > 300, base::cat("the match is played (", plain.matchFrames, " frames)"));
  test::equal(plain.silent, 0.0, "with the defaults the match sounds");
  test::ok(std::abs(plain.music - 0.65 * 0.86) < 0.05, base::cat("the default music volume: bus ", plain.music));

  const PlayerIntent muted{{"type", "SettingSet"}, {"id", "muted"}, {"on", true}, {"value", 0}, {"choice", ""}};
  const PlayerIntent quiet{{"type", "SettingSet"}, {"id", "musicVolume"}, {"on", false}, {"value", 0.2}, {"choice", ""}};
  const Heard set = play({muted, quiet}, 2400);
  test::ok(set.matchFrames > 300, base::cat("the match is played (", set.matchFrames, " frames)"));
  test::equal(set.silent, set.matchFrames, "muted in the menu: every frame of the match has master 0");
  test::ok(std::abs(set.music - 0.2 * 0.86) < 0.05, base::cat("the music's volume reaches the match: bus ", set.music));
}

}  // namespace cl::client
