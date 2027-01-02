// What the home screen says when the server is full: the server's own sentence where the game knows it.
#include <string>

#include "base/host.h"
#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"

namespace cl::client {

namespace {

class ScriptedTransport : public Transport {
 public:
  void open(std::string /*url*/) override {}
  void send(std::string /*text*/) override {}
  void close() override {}
  base::Array<TransportEvent> poll() override { return pending.splice(0); }

  base::Array<TransportEvent> pending;
};

/** The line on the home screen after the server refused something with `serverFull` and these words. */
std::string shownFor(const std::string& detail) {
  const auto transport = base::create<ScriptedTransport>();
  const auto client = base::create<HeadlessClient>(
      base::make<ClientOptions>({.serverUrl = "ws://scripted/ws", .transport = transport, .store = createMemoryStore()}));
  base::setClock([] { return 1000.0; });
  client->advance(1.0 / 60);
  const base::Json error = base::JsonObject{{"t", "error"}, {"code", "serverFull"}, {"detail", detail}};
  transport->pending.push(TransportEvent(base::make<TransportEventOpen>({})));
  transport->pending.push(TransportEvent(base::make<TransportEventMessage>({.text = error.stringify()})));
  const base::Json frame(client->advance(1.0 / 60));
  return frame["home"]["error"].asString();
}

}  // namespace

CL_TEST("home: a full server says what is full where the game knows it, and is simply full otherwise") {
  for (const std::string known :
       {"the server is about to restart", "the server is playing as many matches as it can; try again when one has ended",
        "too many matches from your address are running; try again when one has ended", "too many rooms from your address are open"}) {
    test::equal(shownFor(known), known);
    test::ok(base::readTextFile(base::repoPath("native/server/server.cpp")).find("\"" + known + "\"") != std::string::npos,
             "the server says it so: " + known);
  }
  test::equal(shownFor("too many sessions"), "The server is full.");
}

}  // namespace cl::client
