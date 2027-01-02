// A scripted WebSocket client for the server tests (helpers.h).
#include "tests/server/helpers.h"

#include "net/loop.h"
#include "sim/systems/transaction.h"
#include "sim/types.h"

namespace cl::server {

static base::Ref<net::WebSocketOptions> forwardedFor(base::Opt<std::string> address) {
  const auto options = base::make<net::WebSocketOptions>({});
  if (address.has()) options->headers = base::Record<std::string>{{"X-Forwarded-For", *address}};
  return options;
}

TestClient::TestClient(std::string url, base::Opt<std::string> address) : ws(net::connect(url, forwardedFor(address))) {}

TestClient::~TestClient() {
  // The socket may outlive the test that made the client (the loop holds it until it is closed): it forgets the client.
  ws->onOpen(nullptr);
  ws->onMessage(nullptr);
  ws->onError(nullptr);
  ws->onClose(nullptr);
  ws->terminate();
}

void TestClient::listen() {
  // The handlers hold the client weakly: a strong reference would keep client and socket alive in a circle.
  const base::WeakRef<TestClient> weak = base::self(this);
  ws->onMessage([weak](std::string data, bool isBinary) {
    const base::Ref<TestClient> self = weak.lock();
    if (!self) return;
    const std::string raw = isBinary ? "<binary>" : data;
    const base::Json msg = base::Json::parse(raw);
    self->received.push(base::make<Received>({.raw = raw, .msg = msg}));
    const std::string t = msg["t"].asString();
    if (t == "welcome") self->token = msg["token"].asString();
    if (t == "room") self->room = base::fromJson<base::Ref<protocol::RoomInfo>>(msg["room"], "room");
    if (t == "lobby") self->room = base::none;
    if (t == "start") {
      self->start = base::fromJson<base::Ref<protocol::MatchStart>>(msg["match"], "match");
      self->decoder->reset();
      if (self->autoReady) self->send(json({{"t", "ready"}}));
    }
    if (t == "loading") self->loading = base::fromJson<base::Ref<protocol::MatchLoading>>(msg["loading"], "loading");
    if (t == "view") {
      const base::Ref<protocol::ViewMessage> view = base::make<protocol::ViewMessage>({
          .key = msg["key"].asBool(),
          .s = msg["s"].asObject(),
          .e = base::fromJson<base::Array<sim::ViewEvent>>(msg["e"], "e"),
      });
      const auto v = self->decoder->apply(view);
      if (v) self->views.push(*v);
    }
  });
  ws->onClose([weak](double code, std::string reason) {
    const base::Ref<TestClient> self = weak.lock();
    if (!self) return;
    self->closed = true;
    self->closeCode = code;
    self->closeReason = reason;
  });
}

void TestClient::opened() {
  if (ws->readyState() == 1) return;
  const base::Ref<net::WebSocket> socket = ws;
  if (!net::runUntil([socket] { return socket->readyState() != 0; }, 10000) || ws->readyState() != 1)
    throw base::Error("the connection did not open");
}

void TestClient::sendRaw(std::string data, bool binary) {
  if (binary) {
    ws->sendBinary(data);
  } else {
    ws->send(data);
  }
}

void TestClient::send(base::Json msg) {
  ws->send(msg.stringify());
}

double TestClient::cmd(base::Json cmd) {
  const double number = n++;
  send(json({{"t", "cmd"}, {"n", number}, {"cmd", cmd}}));
  return number;
}

void TestClient::until(base::Fn<bool()> pred, double ms, std::string what) {
  if (!net::runUntil(pred, ms)) throw base::Error(base::cat("timed out waiting for ", what));
}

double TestClient::sentCommands() {
  return n;
}

double TestClient::answeredCommands() {
  return received
      .filter(
          [](base::Ref<Received> r) { return r->msg["t"].asString() == "ack" || (r->msg["t"].asString() == "error" && !r->msg["n"].isUndefined()); })
      .length();
}

double TestClient::flush(double ms) {
  const double c = ++pings;
  send(json({{"t", "ping"}, {"c", c}}));
  const auto isPong = [c](base::Ref<Received> r) {
    return r->msg["t"].asString() == "pong" && r->msg["c"].asNumber() == c;
  };
  const base::WeakRef<TestClient> weak = base::self(this);
  until(
      [weak, isPong] {
        const base::Ref<TestClient> self = weak.lock();
        return self && self->received.some(isPong);
      },
      ms, base::cat("pong ", c));
  return (*received.find(isPong))->msg["tick"].asNumber();
}

base::Json TestClient::last(std::string t) {
  for (double i = received.length() - 1; i >= 0; i--) {
    if (received[i]->msg["t"].asString() == t) return received[i]->msg;
  }
  return base::Json();
}

double TestClient::count(std::string t) {
  return received.filter([t](base::Ref<Received> r) { return r->msg["t"].asString() == t; }).length();
}

base::Array<std::string> TestClient::errors() {
  return received.filter([](base::Ref<Received> r) { return r->msg["t"].asString() == "error"; }).map([](base::Ref<Received> r) {
    return r->msg["code"].asString();
  });
}

base::Opt<base::Ref<sim::PlayerView>> TestClient::view() {
  if (views.length() == 0) return base::none;
  return views[views.length() - 1];
}

void TestClient::close() {
  ws->close();
}

base::Ref<TestClient> connect(std::string url, std::string name, base::Opt<std::string> token, bool ready, base::Opt<std::string> address) {
  const base::Ref<TestClient> c = base::create<TestClient>(url, address);
  c->listen();
  c->autoReady = ready;
  c->opened();
  if (token.has()) {
    c->send(json({{"t", "hello"}, {"v", protocol::PROTOCOL_VERSION}, {"name", name}, {"token", *token}}));
  } else {
    c->send(json({{"t", "hello"}, {"v", protocol::PROTOCOL_VERSION}, {"name", name}}));
  }
  const base::WeakRef<TestClient> weak = c;
  c->until(
      [weak] {
        const base::Ref<TestClient> self = weak.lock();
        return self && !self->token.empty();
      },
      5000, "welcome");
  return c;
}

void sleep(double ms) {
  net::runFor(ms);
}

base::Json json(std::initializer_list<std::pair<std::string, base::Json>> members) {
  const base::JsonObject out;
  for (const auto& [key, value] : members) out.set(key, value);
  return base::Json(out);
}

}  // namespace cl::server
