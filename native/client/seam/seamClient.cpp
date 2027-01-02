// The seam's door: cl::view::Client::create (native/client/view/client.h). It puts the client's logic
// (native/client/session/client.h: the reference's HeadlessClient, translated) behind the seam's three calls,
// turns the seam's typed intents into the records the logic takes (seamIntent), lays the frame the logic returns
// as JSON into the seam's structs (seamFrame), and is the place where every exception is caught: the engine's
// modules are built without exceptions and must never see one.
//
// The language's row among the settings (session/language.h) and the sound outside the match (the menu's music, the
// previews, the loading screen's music; seamSound.h) are laid into the frame here, after the logic built it.
//
// The client is a function of what it is handed: its clock is the sum of the seconds given to advance(), and that
// clock is what base::nowMs() answers while it runs. With ClientConfig::replayFile set, the socket and the player
// are a tape of port/client/record.ts: every advance() plays one recorded frame.
#include <cstdlib>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "base/base.h"
#include "client/seam/netTransport.h"
#include "client/seam/seamFrame.h"
#include "client/seam/seamIntent.h"
#include "client/seam/seamSound.h"
#include "client/session/client.h"
#include "client/session/language.h"
#include "client/view/client.h"
#include "client/words/say.h"

namespace cl::client {

namespace {

/** A socket that delivers what a tape recorded, frame by frame. */
class TapeTransport : public Transport {
 public:
  void open(std::string /*url*/) override {}
  void send(std::string /*text*/) override {}
  void close() override {}
  base::Array<TransportEvent> poll() override { return pending.splice(0); }

  base::Array<TransportEvent> pending;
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

void setContentDirectory(const std::string& directory) {
  if (directory.empty()) return;
#ifdef _WIN32
  _putenv_s("CL_CONTENT", directory.c_str());
#else
  setenv("CL_CONTENT", directory.c_str(), 1);  // NOLINT(concurrency-mt-unsafe): once, before the client exists
#endif
}

class SeamClient : public view::Client {
 public:
  explicit SeamClient(const view::ClientConfig& config) : words_(config.words) {
    try {
      useWords(words_);
      setContentDirectory(config.contentDir);
      base::Ref<Transport> transport = createNetTransport();
      if (!config.replayFile.empty()) {
        tapeLines_ = base::split(base::readTextFile(config.replayFile), "\n");
        tape_ = base::create<TapeTransport>();
        transport = *tape_;
        const base::Json header = base::Json::parse(tapeLines_[0]);
        tapeSeconds_ = header["frameSeconds"].asNumber();
      }
      const base::Ref<Store> store = config.replayFile.empty() ? createFileStore(config.userDir) : createMemoryStore();
      language_.emplace(store, words_);
      base::setClock([] { return 0.0; });
      const auto lan = base::make<LanOptions>({.serverProgram = config.lanServer,
                                               .logDir = config.lanLogDir.empty() ? config.userDir : config.lanLogDir,
                                               .port = config.lanPort > 0 ? static_cast<double>(config.lanPort) : net::LAN_PORT});
      client_ = base::create<HeadlessClient>(
          base::make<ClientOptions>({.serverUrl = config.serverUrl, .transport = transport, .store = store, .lan = lan}));
      // The engine's loading screen stands for seconds after the match's first view: the start is heard with the match.
      (*client_)->session->startWaitsForScreen = true;
      // And the engine's match gives every event its own sound (AudioDirector::everyEvent).
      (*client_)->session->everyEventSounds = true;
    } catch (const std::exception& e) {
      failed(e.what());
    }
  }

  const view::Frame& advance(double seconds) override {
    if (!client_.has()) return seam_.last();
    try {
      double step = seconds;
      if (tape_.has()) {
        // One recorded frame per advance: its seconds, its socket events, its intents.
        step = tapeSeconds_;
        tapeAt_ += 1;
        if (tapeAt_ < tapeLines_.length() && !tapeLines_[tapeAt_].empty()) {
          const base::Json line = base::Json::parse(tapeLines_[tapeAt_]);
          (*tape_)->pending = eventsOf(line["rx"]);
          for (const auto& intent : line["in"].asArray()) (*client_)->send(intent.asObject());
        }
      }
      now_ += step * 1000;
      base::setClock([at = now_] { return at; });
      useWords(words_);
      const base::Record<base::Json> frame = (*client_)->advance(step);
      (*client_)->takeSent();
      sound_.frame(frame, *(*client_)->session->desk->settings(), now_,
                   [this](const view::Intent& report) { (*client_)->send(intentJson(report).asObject()); });
      language_->frame(frame, static_cast<bool>((*client_)->session->match));
      return seam_.fill(base::Json(frame), (*client_)->session->match, now_);
    } catch (const std::exception& e) {
      failed(e.what());
      return seam_.last();
    }
  }

  const view::Frame& frame() const override { return seam_.last(); }

  void send(const view::Intent& intent) override {
    if (!client_.has()) return;
    // A tape carries its own intents; what the audio module reports (a line that started or ended, a voice that
    // ended) is no recorded input and is taken from the caller, who then plays that module's part.
    const bool report = std::holds_alternative<view::SpeechStarted>(intent) || std::holds_alternative<view::SpeechEnded>(intent) ||
                        std::holds_alternative<view::VoiceDropped>(intent);
    if (tape_.has() && !report) return;
    try {
      if (language_->intent(intent)) return;
      if (sound_.intent(intent, *(*client_)->session->desk->settings(), now_)) return;
      (*client_)->send(intentJson(intent).asObject());
    } catch (const std::exception& e) {
      failed(e.what());
    }
  }

 private:
  /** A failure inside the logic: said once per text, the last frame stays up. */
  void failed(const std::string& what) {
    if (what == lastFailure_) return;
    lastFailure_ = what;
    base::consoleError(base::cat("cyberlane client: ", what));
  }

  std::shared_ptr<view::Words> words_;
  std::optional<LanguageChoice> language_;
  base::Opt<base::Ref<HeadlessClient>> client_ = base::none;
  base::Opt<base::Ref<TapeTransport>> tape_ = base::none;
  base::Array<std::string> tapeLines_;
  double tapeSeconds_ = 1.0 / 60;
  double tapeAt_ = 0;
  double now_ = 0;
  SeamFrame seam_;
  SeamSound sound_;
  std::string lastFailure_;
};

}  // namespace

}  // namespace cl::client

namespace cl::view {

std::unique_ptr<Client> Client::create(const ClientConfig& config) {
  return std::make_unique<cl::client::SeamClient>(config);
}

}  // namespace cl::view
