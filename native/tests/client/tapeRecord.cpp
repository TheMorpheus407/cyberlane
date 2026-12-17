// The recorder of tapeRecord.h. A run repeats although client and server speak over a real socket: the server's
// matches run on a clock this file moves, the hand sees only frames and seed, the wire waits for the answer to a ping
// of its own before the clock moves, and a message arrives a delay drawn from the seed later. The server's random
// token and room code are written as fixed words. The thread's clock is the client's frame time throughout, so what
// the server reads of it (the scripts' time budget, the rate limit) does not depend on load.
#include "tests/client/tapeRecord.h"

#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <set>
#include <string_view>
#include <utility>

#include "client/seam/netTransport.h"
#include "client/session/client.h"
#include "client/world/random.h"
#include "net/loop.h"
#include "net/websocket.h"
#include "server/server.h"
#include "sim/systems/transaction.h"
#include "tests/client/seamTapeFile.h"
#include "tests/client/tapeReplay.h"
#include "tests/client/valueHash.h"
#include "tests/server/clock.h"

namespace cl::client {

namespace {

constexpr double FRAME_SECONDS = 1.0 / 60;
constexpr double LAG_MS = 45;

std::string line(base::JsonObject o) {
  return base::Json(std::move(o)).stringify();
}

/** Serves the loop until `done` holds; the server has 30 s of real time to answer. */
void waitFor(const base::Fn<bool()>& done, const std::string& what) {
  for (const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30); !done(); net::runOnce(100)) {
    if (std::chrono::steady_clock::now() > until) base::fail(base::cat("tape: no ", what, " within 30 s"));
  }
}

/** The socket between the client and the server, with a delay each way and a clock the recorder moves. */
class Wire : public Transport {
 public:
  explicit Wire(double seed) : delay_(seededRandom(seed * 31 + 1)) {}

  /** The clock's time: what has arrived by then is delivered. */
  double now = 0;
  /** What `poll` handed out, as the tape writes the socket's events. */
  base::JsonArray delivered;

  void open(std::string url) override {
    close();
    const base::Cell<bool> live(true);
    live_ = live;
    greeted_ = false;
    const auto ws = net::connect(url);
    ws_ = ws;
    ws->onOpen([this, live] {
      if (live.get()) arrive(base::JsonObject{{"kind", "open"}});
    });
    ws->onMessage([this, live](std::string data, bool /*isBinary*/) {
      if (live.get()) receive(data);
    });
    ws->onClose([this, live](double code, std::string /*reason*/) {
      if (live.get()) arrive(base::JsonObject{{"kind", "close"}, {"code", code}});
    });
  }

  void send(std::string text) override {
    for (const auto& [word, fixed] : fixed_) text = base::replaceAll(text, fixed, word);
    lastUp_ = lag(lastUp_);
    outbox_.emplace_back(lastUp_, text);
  }

  void close() override {
    live_.set(false);
    if (ws_.has()) (*ws_)->close();
    ws_ = base::none;
  }

  base::Array<TransportEvent> poll() override {
    const double from = delivered.length();
    for (; !inbox_.empty() && inbox_.front().first <= now; inbox_.pop_front()) delivered.push(inbox_.front().second);
    return eventsOf(delivered.slice(from));
  }

  /** Hands the server what has reached it by now and waits until it has answered all of it. */
  void flush() {
    if (!ws_.has()) return;
    const auto ws = *ws_;
    waitFor([ws] { return ws->readyState() != net::WebSocket::CONNECTING; }, "answer to the connection");
    if (ws->readyState() != net::WebSocket::OPEN) return;
    while (!outbox_.empty() && outbox_.front().first <= now) {
      ws->send(outbox_.front().second);
      outbox_.pop_front();
      greeted_ = true;
    }
    // The server answers nothing before the hello: until it is on the wire there is nothing to wait for.
    if (!greeted_) return;
    barrier_--;
    answered_ = false;
    ws->send(line({{"t", "ping"}, {"c", barrier_}}));
    waitFor([this, ws] { return answered_ || ws->readyState() != net::WebSocket::OPEN; }, "answer to a ping");
  }

 private:
  double lag(double last) { return base::max(last, now + LAG_MS + delay_() * LAG_MS); }

  void arrive(base::Json event) {
    lastDown_ = lag(lastDown_);
    inbox_.emplace_back(lastDown_, event);
  }

  void receive(std::string text) {
    const base::Json msg = base::Json::parse(text);
    const std::string t = msg["t"].isString() ? msg["t"].asString() : "";
    if (t == "pong" && msg["c"].isNumber() && msg["c"].asNumber() < 0) {
      if (msg["c"].asNumber() == barrier_) answered_ = true;
      return;
    }
    if (t == "welcome" && msg["token"].isString() && !msg["token"].asString().empty()) fixed_.emplace_back(msg["token"].asString(), "TOKEN");
    if (t == "room" && msg["room"].isObject()) fixed_.emplace_back(msg["room"]["code"].asString(), "ROOM");
    for (const auto& [word, fixed] : fixed_) text = base::replaceAll(text, word, fixed);
    arrive(base::JsonObject{{"kind", "message"}, {"text", text}});
  }

  base::Fn<double()> delay_;
  base::Opt<base::Ref<net::WebSocket>> ws_ = base::none;
  base::Cell<bool> live_{false};
  std::deque<std::pair<double, base::Json>> inbox_;
  std::deque<std::pair<double, std::string>> outbox_;
  double lastDown_ = 0;
  double lastUp_ = 0;
  double barrier_ = -1;
  bool answered_ = false;
  bool greeted_ = false;
  /** The words the server drew and the fixed ones the tape holds instead. */
  std::deque<std::pair<std::string, std::string>> fixed_;
};

/** One value hash per part, as the replay holds the frame against the tape (tapeReplay.h); the script side has none. */
base::JsonObject hashes(const base::Record<base::Json>& frame) {
  const base::Json parts = partsOf(frame);
  const base::JsonObject out;
  for (const auto& part : parts.asObject().keys()) {
    if (!scriptSide(part)) out.set(part, valueHash(referenceShape(part, parts[part], parts)));
  }
  return out;
}

/** The socket's events for the wire file: a view cut down to its envelope. */
base::JsonArray envelopes(const base::JsonArray& rx) {
  return rx.map([](base::Json ev) -> base::Json {
    if (ev["kind"].asString() != "message") return ev;
    const base::Json msg = base::Json::parse(ev["text"].asString());
    if (!msg["t"].isString() || msg["t"].asString() != "view") return ev;
    return base::JsonObject{{"kind", "message"}, {"text", line({{"t", "view"}, {"key", msg["key"]}})}};
  });
}

/** The frames file is written as port/client/samples.py wrote it, through Python's json.dumps. A number as Python writes what JSON.stringify gave it: alike, except below 1e-4, with an exponent as C writes it. */
std::string pyNumber(double x) {
  if (!std::isfinite(x)) return "null";
  if (x == 0 || std::fabs(x) >= 1e-4) return base::str(x);
  std::array<char, 40> buffer{};
  const auto end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), x, std::chars_format::scientific).ptr;
  return {buffer.data(), end};
}

/** A string with every character outside printable ASCII escaped (`ensure_ascii`). */
std::string pyString(const std::string& s) {
  std::string out = "\"";
  for (const char16_t u : base::toUtf16(s)) {
    const auto at = std::u16string_view(u"\"\\\n\r\t\b\f").find(u);
    if (at != std::u16string_view::npos) {
      out += base::cat("\\", std::string(1, "\"\\nrtbf"[at]));
    } else if (u >= 0x20 && u < 0x7f) {
      out += static_cast<char>(u);
    } else {
      out += base::cat("\\u", base::padStart(base::toString(u, 16), 4, "0"));
    }
  }
  return out + "\"";
}

std::string pyDump(const base::Json& v) {
  if (v.isNullish()) return "null";
  if (v.isBool()) return v.asBool() ? "true" : "false";
  if (v.isNumber()) return pyNumber(v.asNumber());
  if (v.isString()) return pyString(v.asString());
  std::string out;
  for (const auto& item : v.isArray() ? v.asArray() : base::JsonArray()) out += base::cat(out.empty() ? "" : ", ", pyDump(item));
  if (v.isArray()) return base::cat("[", out, "]");
  for (const auto& [k, item] : v.asObject()) {
    if (!item.isUndefined()) out += base::cat(out.empty() ? "" : ", ", pyString(k), ": ", pyDump(item));
  }
  return base::cat("{", out, "}");
}

/** What Python takes for true: not null, false, 0, "", [] or {}. */
bool pyTrue(const base::Json& v) {
  return v.isArray() ? v.asArray().length() > 0 : v.isObject() ? v.asObject().keys().length() > 0 : v.truthy();
}

base::Json get(const base::Json& v, const std::string& key) {
  return v.isObject() ? v[key] : base::Json();
}

double count(const base::Json& v) {
  return v.isArray() ? v.asArray().length() : 0;
}

/** port/client/samples.py: the first full frame of every screen and of every part of the interface, in the order seen. */
struct Samples {
  std::set<std::string> taken;
  std::string text;
  void see(double f, const base::Json& fr) {
    const auto take = [&](const std::string& name) {
      if (!taken.insert(name).second) return;
      text += base::cat("{\"what\": ", pyString(name), ", \"f\": ", pyNumber(f), ", \"frame\": ", pyDump(fr), "}\n");
    };
    const auto any = [](const base::Json& list, const auto& test) {
      return count(list) > 0 && list.asArray().some([&](base::Json item) { return test(item); });
    };
    take(base::cat("screen:", fr["screen"].asString()));
    const base::Json oe = get(fr, "orderEditor");
    if (pyTrue(oe) && pyTrue(get(oe, "open"))) take("orderEditor");
    const base::Json s = get(fr, "shop");
    if (pyTrue(s) && pyTrue(get(s, "open"))) {
      take("shop");
      if (get(s, "phase") != "idle") take("shopBusy");
      const base::Json slots = get(get(s, "sheet"), "programSlots");
      if (any(slots, [&](const base::Json& p) { return get(p, "kind") != "empty"; })) take("shopProgram");
      // The row images: a starter drawer open, and an equipped Program.
      if (any(slots, [&](const base::Json& p) { return get(p, "kind") == "empty" && pyTrue(get(p, "open")); })) take("shopStarters");
      if (any(slots, [&](const base::Json& p) { return get(p, "kind") != "empty"; })) take("shopEquipped");
    }
    const base::Json e = get(fr, "editor");
    if (pyTrue(e) && get(e, "view") == "EditorList") take("editorList");
    if (pyTrue(e) && get(e, "view") == "EditorProgram") take("editorProgram");
    const base::Json h = get(fr, "hud");
    if (pyTrue(h)) {
      for (const char* part : {"scoreboard", "recap", "banner", "killFeed"}) {
        if (pyTrue(h[part])) take(part);
      }
      if (count(h["numbers"]) >= 3) take("numbers");
    }
    const base::Json a = get(fr, "audio");
    if (pyTrue(a) && pyTrue(a["sounds"]) && pyTrue(a["lines"])) take("audioLine");
    if (pyTrue(a) && count(a["loops"]) >= 2 && pyTrue(a["subtitles"])) take("audioLoops");
    if (count(get(fr, "events")) >= 4) take("events");
    if (any(get(fr, "entities"), [&](const base::Json& entity) { return pyTrue(get(entity, "predicted")); })) take("predicted");
    if (pyTrue(get(fr, "zones"))) take("zones");
  }
};

/** `xz -9` of a file beside it, as the tree keeps the tapes. */
void pack(const std::string& path) {
  // NOLINTNEXTLINE(concurrency-mt-unsafe,cert-env33-c,bugprone-command-processor)
  if (std::system(base::cat("xz -9 -c \"", path, "\" > \"", path, ".xz\"").c_str()) != 0) base::fail(base::cat("cannot pack ", path));
}

/** The first line in which two texts differ, both cut to 300 characters, under `name`; empty if they are the same. */
std::string firstDifferentLine(const std::string& name, const std::string& expected, const std::string& actual) {
  if (expected == actual) return "";
  const base::Array<std::string> a = base::split(expected, "\n");
  const base::Array<std::string> b = base::split(actual, "\n");
  double at = 0;
  while (at < a.length() && at < b.length() && a[at] == b[at]) at++;
  const auto cut = [&](const base::Array<std::string>& lines) {
    if (at >= lines.length()) return std::string("(no line)");
    return base::length(lines[at]) > 300 ? base::cat(base::slice(lines[at], 0, 300), "…") : lines[at];
  };
  return base::cat(name, ": different from line ", at + 1, "\n  expected: ", cut(a), "\n  recorded: ", cut(b), "\n");
}

}  // namespace

TapeFiles recordTape(const TapeSession& session) {
  base::setClock([] { return 0.0; });
  const auto clock = base::create<server::ManualClock>();
  const auto options = base::make<server::ServerOptions>({});
  options->port = 0;
  options->clock = base::Ref<server::MatchClock>(clock);
  options->loading = base::make<server::LoadingTimesPatch>({.countdownMs = 3000});
  options->logDir = base::Opt<base::Null<std::string>>(base::Null<std::string>(base::none));
  if (session.contentDir.has()) options->contentDir = *session.contentDir;
  options->limits = base::make<server::LimitsPatch>({.messagesPerSecond = 1e9, .messageBurst = 1e9});
  options->seed = session.seed;
  options->log = base::Fn<void(std::string)>([](std::string /*line*/) {});
  const auto server = server::startServer(options);
  const auto wire = base::create<Wire>(session.seed);
  const auto client =
      base::create<HeadlessClient>(base::make<ClientOptions>({.serverUrl = server->wsUrl, .transport = wire, .store = createMemoryStore()}));
  const TapeHand hand = session.hand(seededRandom(session.seed));

  const base::Array<std::string> lines{line({{"tape", 1},
                                             {"scenario", session.scenario},
                                             {"seed", session.seed},
                                             {"seconds", session.seconds},
                                             {"frameSeconds", FRAME_SECONDS},
                                             {"lagMs", LAG_MS}})};
  const base::Array<std::string> wireLines{
      line({{"wire", 1}, {"scenario", session.scenario}, {"seed", session.seed}, {"frameSeconds", FRAME_SECONDS}})};
  Samples samples;
  base::Array<base::Record<base::Json>> intents;
  double afterResult = -1;
  double clientMs = 0;
  const double total = base::round(session.seconds / FRAME_SECONDS);
  for (double i = 0; i < total; i++) {
    // The server's side of this frame: what the client sent arrives, the clock moves, the answers are collected.
    wire->flush();
    clock->advance(FRAME_SECONDS * 1000);
    wire->now = clock->now();
    wire->flush();
    // The client's side, on its own clock (the sum of the seconds, as the replay adds them).
    wire->delivered = base::JsonArray();
    for (const auto& intent : intents) client->send(intent);
    clientMs += FRAME_SECONDS * 1000;
    base::setClock([clientMs] { return clientMs; });
    const base::Record<base::Json> frame = client->advance(FRAME_SECONDS);
    const base::JsonArray rx = wire->delivered;
    const base::JsonArray tx = client->takeSent().map([](protocol::ClientMessage msg) { return base::toJson(msg); });
    lines.push(line({{"f", i},
                     {"in", intents.map([](base::Record<base::Json> intent) { return base::Json(intent); })},
                     {"rx", rx},
                     {"tx", tx},
                     {"h", hashes(frame)}}));
    if (rx.length() > 0 || tx.length() > 0) wireLines.push(line({{"f", i}, {"rx", envelopes(rx)}, {"tx", tx}}));
    if (session.samples) samples.see(i, base::Json(frame));
    intents = hand(frame, i);
    // A session that ends by itself: two seconds after the result was left, the tape is over.
    const std::string screen = frame["screen"].asString();
    if (screen == "Result") afterResult = 0;
    if (afterResult >= 0 && screen == "Home" && ++afterResult >= 120) break;
  }
  wire->close();
  server->close();
  base::setClock({});
  net::runFor(50);
  return TapeFiles{.tape = base::cat(lines.join("\n"), "\n"), .wire = base::cat(wireLines.join("\n"), "\n"), .frames = samples.text};
}

void writeTape(const TapeFiles& files, const std::string& scenario) {
  for (const auto& [kind, text] :
       {std::pair{".wire.jsonl", files.wire}, std::pair{".tape.jsonl", files.tape}, std::pair{".frames.jsonl", files.frames}}) {
    const std::string path = base::repoPath(base::cat("native/tests/client/tapes/", scenario, kind));
    if (!text.empty()) base::writeTextFile(path, text);
    if (!text.empty() && std::string_view(kind) != ".wire.jsonl") pack(path);
  }
}

std::string checkTape(const TapeFiles& files, const std::string& scenario) {
  std::string out;
  for (const auto& [kind, text] :
       {std::pair{".tape.jsonl", files.tape}, std::pair{".wire.jsonl", files.wire}, std::pair{".frames.jsonl", files.frames}}) {
    if (!text.empty()) out += firstDifferentLine(base::cat(scenario, kind), base::readTextFile(tapeFile(base::cat(scenario, kind))), text);
  }
  return out;
}

}  // namespace cl::client
