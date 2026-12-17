// The program of the match server (server/main.h): options it does not have end the start with a sentence, and a fault
// that got past every handler while it serves is printed, and it serves on.
#include <stdexcept>
#include <string>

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

}  // namespace cl::server
