// The program of the match server (server/main.h): options it does not have end the start with a sentence, and a fault
// that got past every handler while it serves is printed, and it serves on.
#include <csignal>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#include <windows.h>
#endif

#include "base/test.h"
#include "net/loop.h"
#include "server/main.h"

namespace cl::server {

CL_TEST("main: an option of accounts or queues ends the start with a sentence") {
  test::throws([] { refuseUnimplemented(base::Array<std::string>{"--port", "0", "--rated-queue"}); },
               "^--rated-queue: this server has no accounts and no queues yet$");
  test::throws([] { refuseUnimplemented(base::Array<std::string>{"--queue-modes=1v1"}); }, "^--queue-modes:");
  test::equal(runMain(base::Array<std::string>{"--port", "0", "--no-log", "--rated-queue"}), 1.0);
}

CL_TEST("main: a standard exception that got past every handler does not end the server") {
  net::setTimeout([] { throw std::length_error("vector too long"); }, 1);
  net::setTimeout([] { net::stop(); }, 200);
  test::equal(runMain(base::Array<std::string>{"--port", "0", "--no-log"}), 0.0);
}

CL_TEST("main: the limits of the command line, and what only a server for strangers has") {
  const auto own = limitsOf(base::Array<std::string>{}, false);
  test::ok(!own->idleRoomMs.has() && !own->idleMatchMs.has(), "a player's own server waits for its player");
  const auto open = limitsOf(base::Array<std::string>{}, true);
  test::equal(*open->idleRoomMs, 15 * 60000.0);
  test::equal(*open->idleMatchMs, 5 * 60000.0);
  const auto set = limitsOf(base::Array<std::string>{"--max-seats", "24", "--address-rooms=3", "--idle-room-minutes", "0", "--logs-mb", "2"}, true);
  test::equal(*set->maxSeats, 24.0);
  test::equal(*set->maxAddressRooms, 3.0);
  test::equal(*set->idleRoomMs, 0.0);
  test::equal(*set->maxLogBytes, 2.0 * 1024 * 1024);
  for (const auto& bad : base::Array<base::Array<std::string>>{
           {"--max-seats"}, {"--max-seats", "many"}, {"--max-seats=-1"}, {"--max-seats="}, {"--max-seats", "1.5"}, {"--max-seats", "--no-log"}})
    test::throws([&] { limitsOf(bad, true); }, "^--max-seats must be a whole number");
  test::ok(!own->startDelayMs.has() && !own->addressOneTeam.has(), "nor does it keep anybody from starting");
  test::equal(*open->startDelayMs, 5000.0);
  test::equal(*open->addressOneTeam, true);
  const auto free = limitsOf(base::Array<std::string>{"--start-delay-seconds", "0", "--address-one-team", "0"}, true);
  test::equal(*free->startDelayMs, 0.0);
  test::equal(*free->addressOneTeam, false);
  test::ok(!loadingOf(base::Array<std::string>{}, false)->capMs.has() && !loadingOf(base::Array<std::string>{}, false)->step.has(),
           "among friends a match waits for a slow line as before");
  test::equal(*loadingOf(base::Array<std::string>{}, true)->capMs, 180000.0);
  test::equal(*loadingOf(base::Array<std::string>{}, true)->step, 0.05);
  test::equal(*loadingOf(base::Array<std::string>{"--loading-seconds=90"}, true)->capMs, 90000.0);
  test::throws([] { limitsOf(base::Array<std::string>{"--max-rooms", "0"}, true); }, "^--max-rooms must be a whole number, at least 1$");
}

/** Asks this process to end as whoever started the server does: SIGTERM, on Windows the event of net::onInterrupt. */
static void askToEnd() {
#ifdef _WIN32
  const std::wstring name = L"Local\\cyberlane-stop-" + std::to_wstring(GetCurrentProcessId());
  const HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str());
  test::ok(event != nullptr, "the server listens for the request to stop");
  SetEvent(event);
  CloseHandle(event);
#else
  std::raise(SIGTERM);
#endif
}

CL_TEST("main: SIGTERM ends the server with 0") {
  net::setTimeout([] { askToEnd(); }, 200);
  test::equal(runMain(base::Array<std::string>{"--port", "0", "--no-log", "--drain-minutes", "10"}), 0.0);
}

}  // namespace cl::server
