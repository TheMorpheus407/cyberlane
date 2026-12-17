// The client's socket on native/net and its file store (see netTransport.h).
#include "client/seam/netTransport.h"

#include <fstream>
#include <sstream>

#include "base/fspath.h"
#include "net/loop.h"
#include "net/websocket.h"

namespace cl::client {

namespace {

class NetTransport : public Transport {
 public:
  void open(std::string url) override {
    drop();
    const double mine = ++generation_;
    const base::Array<TransportEvent> events = events_;
    // The handlers hold the list and the generation they were made for, never this object: a socket that outlives
    // the transport, or one that was dropped, appends to nothing anybody reads.
    const base::Cell<double> current = current_;
    current.set(mine);
    try {
      socket_ = net::connect(url);
    } catch (const base::Error& e) {
      // An address that cannot be resolved or is refused at once is a connection that closed.
      events.push(TransportEvent(base::make<TransportEventClose>({.code = net::CLOSE_ABNORMAL, .why = whyOf(e.message())})));
      return;
    }
    // What the socket said went wrong before it closed (a connection that was never made says why).
    const base::Cell<std::string> failure("");
    const base::Cell<bool> opened(false);
    (*socket_)->onOpen([=] {
      opened.set(true);
      if (current.get() == mine) events.push(TransportEvent(base::make<TransportEventOpen>({})));
    });
    (*socket_)->onMessage([=](std::string data, bool isBinary) {
      if (current.get() == mine && !isBinary) events.push(TransportEvent(base::make<TransportEventMessage>({.text = data})));
    });
    (*socket_)->onClose([=](double code, std::string /*reason*/) {
      if (current.get() == mine)
        events.push(TransportEvent(base::make<TransportEventClose>({.code = code, .why = opened.get() ? std::string() : whyOf(failure.get())})));
    });
    (*socket_)->onError([=](std::string message) { failure.set(message); });
  }

  void send(std::string text) override {
    if (socket_.has()) (*socket_)->send(text);
  }

  void close() override { drop(); }

  base::Array<TransportEvent> poll() override {
    net::runOnce(0);
    return events_.splice(0);
  }

 private:
  /** native/net's words for a connection that was not made, as TransportEventClose::why names them. */
  static std::string whyOf(const std::string& message) {
    if (base::includes(message, "connection refused")) return "refused";
    if (base::includes(message, "connection unreachable")) return "unreachable";
    if (base::includes(message, "timed out")) return "timed out";
    if (base::includes(message, "cannot resolve")) return "unknown host";
    return "";
  }

  void drop() {
    current_.set(0);
    if (socket_.has()) (*socket_)->terminate();
    socket_ = base::none;
    events_.setLength(0);
  }

  base::Opt<base::Ref<net::WebSocket>> socket_ = base::none;
  base::Array<TransportEvent> events_;
  base::Cell<double> current_{0};
  double generation_ = 0;
};

class MemoryStore : public Store {
 public:
  base::Null<std::string> get(std::string key) override {
    const auto value = values_.get(key);
    return value.has() ? base::Null<std::string>(*value) : base::Null<std::string>(base::none);
  }
  void set(std::string key, std::string value) override { values_.set(key, value); }

 protected:
  base::Map<std::string, std::string> values_;
};

class FileStore : public MemoryStore {
 public:
  explicit FileStore(std::string directory) : path_(directory.empty() ? "client.json" : directory + "/client.json") {
    std::ifstream in(base::fsPath(path_));
    if (!in) return;
    std::stringstream text;
    text << in.rdbuf();
    try {
      const base::Json stored = base::Json::parse(text.str());
      if (!stored.isObject()) return;
      const base::JsonObject o = stored.asObject();
      for (const auto& key : o.keys()) {
        if (o[key].isString()) values_.set(key, o[key].asString());
      }
    } catch (const base::Error& e) {
      // A damaged file is an empty store; the next change writes a sound one.
    }
  }

  void set(std::string key, std::string value) override {
    const auto before = values_.get(key);
    if (before.has() && *before == value) return;
    values_.set(key, value);
    const base::JsonObject o;
    for (const auto& [k, v] : values_) o.set(k, base::Json(v));
    std::ofstream out(base::fsPath(path_ + ".tmp"), std::ios::trunc);
    if (!out) return;
    out << base::Json(o).stringify(1);
    out.close();
    // std::filesystem::rename replaces the old file on every system; std::rename does not on Windows, where every
    // change after the first was lost.
    std::error_code ignored;
    std::filesystem::rename(base::fsPath(path_ + ".tmp"), base::fsPath(path_), ignored);
  }

 private:
  std::string path_;
};

}  // namespace

base::Ref<Transport> createNetTransport() {
  return base::create<NetTransport>();
}

base::Ref<Store> createFileStore(std::string directory) {
  return base::create<FileStore>(directory);
}

base::Ref<Store> createMemoryStore() {
  return base::create<MemoryStore>();
}

}  // namespace cl::client
