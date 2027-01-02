// The guest's name outlives the game: typed in the menu, written to the store (client.json in the user directory),
// in the menu and in the first hello of the next start.
#include <filesystem>

#include "base/test.h"
#include "client/seam/netTransport.h"
#include "client/session/client.h"

namespace cl::client {

namespace {

/** A socket that opens at once and hears nothing. */
class OpenTransport : public Transport {
 public:
  void open(std::string /*url*/) override { events.push(TransportEvent(base::make<TransportEventOpen>({}))); }
  void send(std::string /*text*/) override {}
  void close() override {}
  base::Array<TransportEvent> poll() override { return events.splice(0); }

 private:
  base::Array<TransportEvent> events;
};

struct Start {
  std::string menu;
  std::string hello;
};

/** One start of the game with the values kept in `directory`; `typed` is written into the name field, one text after the other. */
Start start(std::string directory, base::Array<std::string> typed = {}, base::Opt<std::string> given = base::none) {
  const auto client = base::create<HeadlessClient>(base::make<ClientOptions>(
      {.serverUrl = "ws://test/ws", .transport = base::create<OpenTransport>(), .store = createFileStore(directory), .name = given}));
  const auto frame = client->advance(1.0 / 60);
  Start out;
  out.menu = client->session->name;
  test::equal(frame["screen"].asString(), "Boot", "no server has answered yet");
  for (const auto& msg : client->takeSent())
    if (const auto hello = msg.tryAs<protocol::ClientMessageHello>()) out.hello = hello->name;
  for (const auto& text : typed) client->send(PlayerIntent{{"type", "SetName"}, {"name", text}});
  client->advance(1.0 / 60);
  return out;
}

/** A user directory of this run's own, removed at the end. */
struct Directory {
  std::string path = base::cat((std::filesystem::temp_directory_path() / "cl-player-name-").string(), base::floor(base::nowMs() * 1000));
  Directory() { std::filesystem::create_directories(path); }
  ~Directory() {
    std::error_code ignored;
    std::filesystem::remove_all(path, ignored);
  }
  Directory(const Directory&) = delete;
  Directory& operator=(const Directory&) = delete;
};

}  // namespace

CL_TEST("name: the name typed in one start is the menu's and the first hello's in the next") {
  const Directory dir;
  const auto first = start(dir.path, {"M", "Mo", "Morgan"});
  test::equal(first.menu, "Player", "nothing kept yet");
  test::equal(first.hello, "Player");
  const auto second = start(dir.path);
  test::equal(second.menu, "Morgan");
  test::equal(second.hello, "Morgan", "the first connection already carries it");
}

CL_TEST("name: an emptied or blank name is the usual one again") {
  for (const auto& blank : base::Array<std::string>{"", "   "}) {
    const Directory dir;
    start(dir.path, {"Morgan"});
    start(dir.path, {blank});
    const auto next = start(dir.path);
    test::equal(next.menu, "Player");
    test::equal(next.hello, "Player");
  }
}

CL_TEST("name: a name given at the start counts for that start and is not kept") {
  const Directory dir;
  start(dir.path, {"Morgan"});
  test::equal(start(dir.path, {}, "Given").hello, "Given");
  test::equal(start(dir.path).hello, "Morgan");
}

}  // namespace cl::client
